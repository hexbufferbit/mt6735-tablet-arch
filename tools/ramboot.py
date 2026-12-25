# Minimal fastboot client for the Q78's old MediaTek LK, which hangs on modern fastboot's
# "getvar is-userspace". Sends only: getvar product, download:, flash:, erase:, reboot.
# Usage: mini_fastboot.py flash <partition> <sparse-or-raw image>
#        mini_fastboot.py erase <partition> | reboot | getvar <name>
import struct, sys, time
import usb.core, usb.util

MAX = 120 * 1024 * 1024          # LK max-download-size is 128 MiB; stay under it
SPARSE_MAGIC = 0xED26FF3A
RAW, FILL, DONT_CARE, CRC = 0xCAC1, 0xCAC2, 0xCAC3, 0xCAC4


def log(*a):
    print(time.strftime('%H:%M:%S'), *a, flush=True)


def open_dev():
    for dev in usb.core.find(find_all=True):
        for cfg in dev:
            for intf in cfg:
                if (intf.bInterfaceClass, intf.bInterfaceSubClass, intf.bInterfaceProtocol) == (0xFF, 0x42, 0x03):
                    try:
                        if dev.is_kernel_driver_active(intf.bInterfaceNumber):
                            dev.detach_kernel_driver(intf.bInterfaceNumber)
                    except Exception:
                        pass
                    usb.util.claim_interface(dev, intf.bInterfaceNumber)
                    ep_out = usb.util.find_descriptor(intf, custom_match=lambda e: usb.util.endpoint_direction(e.bEndpointAddress) == usb.util.ENDPOINT_OUT)
                    ep_in = usb.util.find_descriptor(intf, custom_match=lambda e: usb.util.endpoint_direction(e.bEndpointAddress) == usb.util.ENDPOINT_IN)
                    return dev, ep_out, ep_in
    sys.exit('no fastboot device')


if sys.argv[1:2] != ['check']:
    DEV, OUT, IN = open_dev()


def cmd(c, timeout=60000):
    OUT.write(c.encode(), timeout=5000)
    while True:
        r = bytes(IN.read(256, timeout=timeout))
        tag, body = r[:4], r[4:].decode(errors='replace')
        if tag == b'INFO':
            log('  (bootloader)', body); continue
        if tag == b'FAIL':
            sys.exit('FAIL: %s -> %s' % (c, body))
        return tag, body


def download(data):
    tag, body = cmd('download:%08x' % len(data))
    if tag != b'DATA':
        sys.exit('unexpected %r %s' % (tag, body))
    for i in range(0, len(data), 1 << 20):
        OUT.write(data[i:i + (1 << 20)], timeout=30000)
    tag, body = read_resp()
    if tag != b'OKAY':
        sys.exit('download not OKAY: %r %s' % (tag, body))


def read_resp(timeout=600000):
    while True:
        r = bytes(IN.read(256, timeout=timeout))
        tag, body = r[:4], r[4:].decode(errors='replace')
        if tag == b'INFO':
            log('  (bootloader)', body); continue
        if tag == b'FAIL':
            sys.exit('FAIL: ' + body)
        return tag, body


def sparse_pieces(path, count_only=False):
    """Yield sparse images (bytes) of <= MAX that together cover the whole input image."""
    f = open(path, 'rb')
    hdr = f.read(28)
    magic, maj, mnr, fh, ch, blk, total_blks, total_chunks, _ = struct.unpack('<IHHHHIIII', hdr)
    if magic != SPARSE_MAGIC:
        # raw image: treat as one big RAW chunk list
        import os
        size = os.path.getsize(path); f.seek(0)
        blk = 4096; total_blks = (size + blk - 1) // blk
        chunks = []
        off = 0
        while off < total_blks:
            n = min(total_blks - off, (MAX - 4096) // blk)
            chunks.append((RAW, n, ('file', off * blk, n * blk)))
            off += n
    else:
        f.seek(fh)
        chunks = []
        for _ in range(total_chunks):
            ctype, _r, csz, tsz = struct.unpack('<HHII', f.read(ch))
            dlen = tsz - ch
            if ctype == RAW:
                pos = f.tell(); f.seek(dlen, 1)
                # split big raw chunks
                b = 0
                step = (MAX - 4096) // blk
                while b < csz:
                    n = min(step, csz - b)
                    chunks.append((RAW, n, ('file', pos + b * blk, n * blk)))
                    b += n
            elif ctype == FILL:
                chunks.append((FILL, csz, f.read(dlen)))
            elif ctype == DONT_CARE:
                f.seek(dlen, 1); chunks.append((DONT_CARE, csz, None))
            else:
                f.seek(dlen, 1)  # CRC: skip
    # group into pieces
    pieces, cur, cur_size, cur_start, blk_pos = [], [], 0, 0, 0
    for ctype, n, payload in chunks:
        csize = 12 + (payload[2] if ctype == RAW else (4 if ctype == FILL else 0))
        if cur and cur_size + csize > MAX - 1024:
            pieces.append((cur_start, cur)); cur, cur_size = [], 0
        if not cur:
            cur_start = blk_pos
        cur.append((ctype, n, payload)); cur_size += csize; blk_pos += n
    if cur:
        pieces.append((cur_start, cur))
    for start, cl in pieces:
        if count_only:
            yield b''; continue
        nblk = sum(n for _, n, _ in cl)
        body = []
        if start:
            body.append(struct.pack('<HHII', DONT_CARE, 0, start, 12))
        for ctype, n, payload in cl:
            if ctype == RAW:
                f.seek(payload[1]); data = f.read(payload[2])
                if len(data) < n * blk:
                    data += b'\0' * (n * blk - len(data))
                body.append(struct.pack('<HHII', RAW, 0, n, 12 + len(data))); body.append(data)
            elif ctype == FILL:
                body.append(struct.pack('<HHII', FILL, 0, n, 16)); body.append(payload)
            else:
                body.append(struct.pack('<HHII', DONT_CARE, 0, n, 12))
        rest = total_blks - start - nblk
        if rest:
            body.append(struct.pack('<HHII', DONT_CARE, 0, rest, 12))
        nchunks = (1 if start else 0) + len(cl) + (1 if rest else 0)
        hdr = struct.pack('<IHHHHIIII', SPARSE_MAGIC, 1, 0, 28, 12, blk, total_blks, nchunks, 0)
        yield hdr + b''.join(body)
    yield None


def check(path, outpath):
    # apply every piece to an output file, like the bootloader would; compare with simg2img
    o = open(outpath, 'wb')
    for p in sparse_pieces(path):
        if p is None: break
        magic, _, _, fh, ch, blk, tb, tc, _ = struct.unpack('<IHHHHIIII', p[:28])
        pos, b = 28, 0
        for _ in range(tc):
            ct, _r, cs, ts = struct.unpack('<HHII', p[pos:pos+12]); d = p[pos+12:pos+ts]; pos += ts
            if ct == RAW: o.seek(b * blk); o.write(d)
            elif ct == FILL: o.seek(b * blk); o.write(d * (cs * blk // 4))
            b += cs
        assert b == tb and pos == len(p), (b, tb, pos, len(p))
        print('piece ok', len(p))
    o.truncate(tb * blk); o.close()


def main():
    a = sys.argv[1:]
    if a[0] == 'check':
        return check(a[1], a[2])
    log('device:', cmd('getvar:product'))
    if a[0] == 'getvar':
        log(cmd('getvar:' + a[1]))
    elif a[0] == 'erase':
        log('erase', a[1], cmd('erase:' + a[1], timeout=600000))
    elif a[0] == 'reboot':
        log(cmd('reboot'))
    elif a[0] == 'flash':
        part, path = a[1], a[2]
        n = sum(1 for _ in sparse_pieces(path, count_only=True)) - 1
        log('%d pieces' % n)
        t0 = time.time()
        pieces = [None] * n
        for i, p in enumerate(sparse_pieces(path), 1):
            if p is None: break
            log('piece %d/%d: sending %.1f MB' % (i, len(pieces), len(p) / 1e6))
            download(p)
            log('piece %d/%d: writing' % (i, len(pieces)))
            OUT.write(('flash:' + part).encode(), timeout=5000)
            tag, body = read_resp()
            log('piece %d/%d: %s %s  (%.0fs elapsed)' % (i, len(pieces), tag.decode(), body, time.time() - t0))
        log('DONE')



log('device:', cmd('getvar:product')); download(open(sys.argv[2],'rb').read()); log('downloaded')
OUT.write(b'boot', timeout=5000)
try: log('boot ->', read_resp(timeout=15000))
except Exception as e: log('no reply after boot:', e)
