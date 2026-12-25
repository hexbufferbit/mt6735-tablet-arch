#!/bin/bash
# make.sh VERSION : build and sign the q78-tablet package into kup/out; "make.sh VERSION send" also installs it over the cable
cd "$(dirname "$0")/../.."; P=q78-tablet-$1-1-aarch64.pkg.tar.zst
docker run --rm -v "$PWD":/h q78-kbuild3 bash -c "gcc -Wall -shared -fPIC -O2 -o /h/a64/files/q78-ready.so /h/a64/files/q78-ready.c -ldl && install -m755 /h/a64/pkg/q78-mkpkg /usr/bin/; which zstd >/dev/null || apt-get install -y -qq zstd >/dev/null 2>&1; mkdir -p /o; bash /h/a64/pkg/build-tablet.sh /o $1 >/dev/null && cp /o/$P /h/kup/out/" || exit 1
rm -f kup/out/$P.sig; ssh-keygen -q -Y sign -f kup/kernel.key -n q78 kup/out/$P 2>/dev/null; [ "$2" = send ] || exit 0; tar c -C kup/out $P $P.sig | ssh/c "receive $P" 2>&1 | tail -2
