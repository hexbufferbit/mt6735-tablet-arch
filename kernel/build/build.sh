#!/bin/bash
# inside the container: build kernel 7.3 + embedded RAM system, then wrap for a 32-bit bootloader
set -e; cd /s/linux
command -v pkg-config >/dev/null || { apt-get update -qq; apt-get install -y -qq zlib1g-dev pkg-config >/dev/null; }
R=/s/initrd; rm -rf $R; mkdir -p $R/bin $R/dev $R/proc $R/sys; cp /bin/busybox $R/bin/; cp /m/k/init $R/init; chmod 755 $R/init
cat > /s/initrd.list <<X
dir /dev 755 0 0
nod /dev/console 600 0 0 c 5 1
dir /bin 755 0 0
dir /proc 755 0 0
dir /sys 755 0 0
file /bin/busybox /s/initrd/bin/busybox 755 0 0
file /init /s/initrd/init 755 0 0
X
cp /m/k/pmos.config .config
c(){ scripts/config "$@"; }
c --set-str INITRAMFS_SOURCE /s/initrd.list --set-str LOCALVERSION -q78 -d LOCALVERSION_AUTO -d MODULES -d DEBUG_INFO_BTF -e DEBUG_INFO_NONE -d MMC -d EFI -d EFI_STUB \
 -e USB_G_SERIAL -e FONTS -e FONT_8x16 -e FONT_TER16x32 -e WATCHDOG -e PSTORE_CONSOLE -d WLAN -d WIRELESS -d SOUND -d BT -d NFC -d DRM_PANFROST -d DRM_MEDIATEK -d MEDIA_SUPPORT -d INITRAMFS_COMPRESSION_NONE
make -s ARCH=arm64 olddefconfig </dev/null
grep -E "^CONFIG_(MMC|USB_G_SERIAL|DRM_SIMPLEDRM|PSTORE_RAM|RELOCATABLE|MEDIATEK_WATCHDOG|INITRAMFS_SOURCE)[= ]" .config || true
D=arch/arm64/boot/dts/mediatek; cp /m/k/mt6735m-newos-q78.dts $D/; sed 's/^#include "mt6735m.dtsi"/#define Q78_SMP\n&/' $D/mt6735m-newos-q78.dts > $D/mt6735m-newos-q78-smp.dts
grep -q newos-q78 $D/Makefile || printf 'dtb-$(CONFIG_ARCH_MEDIATEK) += mt6735m-newos-q78.dtb\ndtb-$(CONFIG_ARCH_MEDIATEK) += mt6735m-newos-q78-smp.dtb\n' >> $D/Makefile
make -s -j9 ARCH=arm64 Image mediatek/mt6735m-newos-q78.dtb mediatek/mt6735m-newos-q78-smp.dtb
rm -rf /s/shim && mkdir /s/shim && cp -r /m/ext-zimage64 /m/ext-mt6735-smp-fix /s/shim/
make -s -C /s/shim/ext-zimage64; make -s -C /s/shim/ext-mt6735-smp-fix
O=/m/k/out; mkdir -p $O; Z=/s/shim/ext-zimage64/mkzimage64
$Z arch/arm64/boot/Image $O/z1 $D/mt6735m-newos-q78.dtb
$Z arch/arm64/boot/Image $O/z4 $D/mt6735m-newos-q78-smp.dtb --payload /s/shim/ext-mt6735-smp-fix/payload.bin
cp System.map arch/arm64/boot/Image $D/mt6735m-newos-q78*.dtb $O/; ls -l $O; echo BUILD-OK
