// usbdisk DEV PORT : attach the disk image the Mac serves over a USB serial port as an NBD device
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <termios.h>
#include <poll.h>
#include <stdint.h>
#include <signal.h>
#include <endian.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/mman.h>
#include <linux/nbd.h>
#include <linux/usb/ch9.h>
#include <linux/usb/functionfs.h>
#include <sys/wait.h>
static int all(int f, const char *b, int n) { while (n) { int r = write(f, b, n); if (r <= 0) return -1; b += r; n -= r; } return 0; }

static void out(int a, int b) { static char buf[1 << 14]; int n; while ((n = read(a, buf, sizeof buf)) >= 0) if (n && all(b, buf, n)) break; }
/* every transfer ends in a short packet, so the Mac never waits for more */
static int tx(int f, const char *b, int n) { if (n % 512 == 0) { if (write(f, b, n - 1) != n - 1) return -1; b += n - 1; n = 1; } return write(f, b, n) == n ? 0 : -1; }
static void in(int a, int b) { static char buf[1 << 14]; int n; while ((n = read(a, buf, sizeof buf)) > 0) if (tx(b, buf, n)) break; }
static const struct { struct usb_functionfs_descs_head_v2 h; __le32 fs, hs; struct { struct usb_interface_descriptor i; struct usb_endpoint_descriptor_no_audio o, n; } __attribute__((packed)) d[2]; } __attribute__((packed)) D = {
	{ FUNCTIONFS_DESCRIPTORS_MAGIC_V2, sizeof D, FUNCTIONFS_HAS_FS_DESC | FUNCTIONFS_HAS_HS_DESC }, 3, 3, {
#define DD(p) { { sizeof(struct usb_interface_descriptor), USB_DT_INTERFACE, 0, 0, 2, USB_CLASS_VENDOR_SPEC, 0x51, 0x78, 1 }, \
	{ 7, USB_DT_ENDPOINT, 1 | USB_DIR_OUT, USB_ENDPOINT_XFER_BULK, p, 0 }, { 7, USB_DT_ENDPOINT, 2 | USB_DIR_IN, USB_ENDPOINT_XFER_BULK, p, 0 } }
	DD(64), DD(512) } };
static const struct { struct usb_functionfs_strings_head h; __le16 l; char s[8]; } __attribute__((packed)) S = { { FUNCTIONFS_STRINGS_MAGIC, sizeof S, 1, 1 }, 0x409, "q78disk" };
int main(int c, char **v)
{
	setvbuf(stdout, 0, _IONBF, 0);
	int e0 = open("/ffs/ep0", O_RDWR), eo, ei, sv[2], d, i, got = 0; char m[512];
	if (e0 < 0 || write(e0, &D, sizeof D) != sizeof D || write(e0, &S, sizeof S) != sizeof S) return perror("ep0"), 1;
	eo = open("/ffs/ep1", O_RDWR); ei = open("/ffs/ep2", O_RDWR); if (eo < 0 || ei < 0) return perror("ep"), 1;
	if (system("/usb.sh bind")) return 1;
	{ pid_t p = fork(); if (!p) { struct usb_functionfs_event ev; setsid(); v[0][0] = '@'; for (;;) if (read(e0, &ev, sizeof ev) < 0) sleep(1); } }
	got = read(eo, m, sizeof m);
	if (got == 8 && !memcmp(m, "Q78TEST!", 8)) { /* counters from the Mac: 4000-byte transfers with short ends, then 65535 */
		static uint32_t b[4096]; uint64_t tot = 0; uint32_t want = 0; int bad = 0, n, k; unsigned char *p = (void *)b;
		while ((n = read(eo, b, sizeof b)) >= 0 && tot < (64 << 20)) { for (k = 0; k < n; k++, want++) if (p[k] != (unsigned char)((want >> 2) >> (8 * (want & 3)))) {
			if (bad++ < 12) { uint32_t v; memcpy(&v, p + (k & ~3), 4); printf("bad at %u (read %d of %d): %02x, word %08x\n", want, k, n, p[k], v); } if (bad > 12) return 3; break; } want += (n - k); tot += n; }
		printf("test done %llu MB, %d bad reads\n", (unsigned long long)tot >> 20, bad); return 3; } if (got < 16 || memcmp(m, "Q78DISK!", 8)) return fprintf(stderr, "no disk offered\n"), 2;
	uint64_t size; memcpy(&size, m + 8, 8); size = be64toh(size);
	d = open(v[1], O_RDWR); if (d < 0) return perror("nbd"), 1;
	int s = 1 << 20; socketpair(AF_UNIX, SOCK_STREAM, 0, sv); for (i = 0; i < 2; i++) { setsockopt(sv[i], SOL_SOCKET, SO_SNDBUF, &s, 4); setsockopt(sv[i], SOL_SOCKET, SO_RCVBUF, &s, 4); }
	ioctl(d, NBD_SET_BLKSIZE, 4096UL); ioctl(d, NBD_SET_SIZE_BLOCKS, (unsigned long)(size / 4096)); ioctl(d, NBD_CLEAR_SOCK);
	if (ioctl(d, NBD_SET_SOCK, sv[0]) < 0) return perror("sock"), 1;
	ioctl(d, NBD_SET_TIMEOUT, 120UL); ioctl(d, NBD_SET_FLAGS, (unsigned long)(NBD_FLAG_HAS_FLAGS | NBD_FLAG_SEND_FLUSH));
	printf("disk %llu MB\n", (unsigned long long)size >> 20); fflush(stdout); signal(SIGHUP, SIG_IGN); signal(SIGTERM, SIG_IGN); mlockall(MCL_CURRENT);
	if (fork()) { usleep(300000); return 0; }
	setsid(); v[0][0] = '@';
	if (!fork()) { in(sv[1], ei); _exit(0); }
	if (!fork()) { out(eo, sv[1]); _exit(0); }
	close(sv[1]); ioctl(d, NBD_DO_IT); return 0;
}
