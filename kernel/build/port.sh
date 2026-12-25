# port.sh VERSION : (container) public kernel + tablet drivers -> /m/k/out ; /s keeps one tree per run
set -e; V=$1; rm -rf /s/linux; mkdir -p /s/linux; tar xf /u/linux-$V.tar.xz -C /s/linux --strip-components=1
[ -d /s/initrd ] || { cp -r /old/initrd /s/; cp /old/initrd.list /s/; }
cp /u/q78.config /s/linux/.config; python3 -I /u/merge.py /u/port /s/linux
cd /s/linux; grep -q misc/mediatek drivers/misc/Kconfig || sed -i '$i source "drivers/misc/mediatek/Kconfig"' drivers/misc/Kconfig
grep -q '+= mediatek/' drivers/misc/Makefile || echo 'obj-y += mediatek/' >> drivers/misc/Makefile
grep -q earlycon-q78 drivers/tty/serial/Makefile || echo 'obj-y += earlycon-q78.o' >> drivers/tty/serial/Makefile
grep -q newos-q78 arch/arm64/boot/dts/mediatek/Makefile || printf 'dtb-$(CONFIG_ARCH_MEDIATEK) += mt6735m-newos-q78.dtb\ndtb-$(CONFIG_ARCH_MEDIATEK) += mt6735m-newos-q78-smp.dtb\n' >> arch/arm64/boot/dts/mediatek/Makefile
bash /m/k/dbg/build.sh; cp .config /u/built.config
for o in RFKILL SND_Q78 KEYBOARD_MT6779 DRM_PANFROST DRM_SIMPLEDRM MTK_COMBO MSA311 BTRFS_FS TOUCHSCREEN_SILEAD MMC_MTK TUN; do grep -qE "^CONFIG_$o=[ym]" .config || { echo "MISSING OPTION $o"; exit 1; }; done; echo PORT-OK $(make -s kernelrelease)
