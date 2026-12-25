#!/bin/bash
set -e; command -v pkg-config >/dev/null || { apt-get update -qq; apt-get install -y -qq zlib1g-dev pkg-config >/dev/null; }
cd /s/shim; ls -l ext-mt6735-smp-fix/payload.bin
sed -i 's/|| fwrite(zeroes, chunk_size - (size_t)sz, 1, fout) != 1)/|| (chunk_size > (size_t)sz \&\& fwrite(zeroes, chunk_size - (size_t)sz, 1, fout) != 1))/' ext-zimage64/mkzimage64.c; grep -c 'chunk_size > (size_t)sz' ext-zimage64/mkzimage64.c
make -s -C ext-zimage64 2>/dev/null; B=/s/linux/arch/arm64/boot; D=$B/dts/mediatek; O=/m/k/out; mkdir -p $O; Z=ext-zimage64/mkzimage64
$Z $B/Image $O/z1 $D/mt6735m-newos-q78.dtb; $Z $B/Image $O/z4 $D/mt6735m-newos-q78-smp.dtb --payload ext-mt6735-smp-fix/payload.bin
cp /s/linux/System.map $D/mt6735m-newos-q78*.dtb $O/; ls -l $O $B/Image
