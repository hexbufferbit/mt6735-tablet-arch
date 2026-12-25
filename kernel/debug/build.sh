set -e; python3 /m/k/dbg/patch.py; cd /s/linux; cp /m/k/dbg/earlycon-q78.c drivers/tty/serial/; D=arch/arm64/boot/dts/mediatek
cp /m/k/mt6735m-newos-q78.dts $D/; sed 's/^#include "mt6735m.dtsi"/#define Q78_SMP\n&/' $D/mt6735m-newos-q78.dts > $D/mt6735m-newos-q78-smp.dts
cp /m/k/init /s/initrd/init; cp /m/k/touchpaint /m/k/i2ct /s/initrd/bin/; grep -q i2ct /s/initrd.list || echo 'file /bin/i2ct /s/initrd/bin/i2ct 755 0 0' >> /s/initrd.list; mkdir -p /s/initrd/fw; cp /m/k/q78-gsl1688.fw /s/initrd/fw/
grep -q touchpaint /s/initrd.list || cat >> /s/initrd.list <<X
file /bin/touchpaint /s/initrd/bin/touchpaint 755 0 0
dir /lib 755 0 0
dir /lib/firmware 755 0 0
file /lib/firmware/q78-gsl1688.fw /s/initrd/fw/q78-gsl1688.fw 644 0 0
X
grep -q firmware/silead /s/initrd.list || cat >> /s/initrd.list <<X
dir /lib/firmware/silead 755 0 0
file /lib/firmware/silead/q78-gsl1688.fw /s/initrd/fw/q78-gsl1688.fw 644 0 0
X
# --- battery
cp /m/k/drv/q78-battery.c drivers/power/supply/; grep -q q78-battery drivers/power/supply/Makefile || echo 'obj-y += q78-battery.o' >> drivers/power/supply/Makefile
mkdir -p sound/drivers; cp /m/k/drv/q78-audio.c sound/drivers/; grep -q SND_Q78 sound/drivers/Makefile || { sed -i '/q78-audio/d' sound/drivers/Makefile; echo 'obj-$(CONFIG_SND_Q78) += q78-audio.o' >> sound/drivers/Makefile; }
grep -q SND_Q78 sound/drivers/Kconfig || printf 'config SND_Q78\n\tbool "NewOS Q78 speaker"\n\tdepends on SND=y\n\tselect SND_PCM\n\n' | cat - sound/drivers/Kconfig > /tmp/kc && { [ -s /tmp/kc ] && cp /tmp/kc sound/drivers/Kconfig; }
scripts/config -e SOUND -e SND -e SND_Q78 -e SND_PCM -e SND_TIMER -e SND_HRTIMER -e SND_DRIVERS -m SND_ALOOP -e SND_SEQUENCER -d SND_USB -d SND_SOC
cp /m/k/drv/q78-cpufreq.c drivers/cpufreq/; grep -q q78-cpufreq drivers/cpufreq/Makefile || echo 'obj-y += q78-cpufreq.o' >> drivers/cpufreq/Makefile
scripts/config -e KEYBOARD_MT6779 -d USB_G_SERIAL -d USB_CDC_COMPOSITE -e BLK_DEV_NBD -e POWER_RESET -e POWER_RESET_MT6323 -e CPU_FREQ_GOV_SCHEDUTIL -e CPU_FREQ_DEFAULT_GOV_SCHEDUTIL -e CPU_FREQ_STAT -d ARM_MEDIATEK_CPUFREQ_HW -m TUN -m WIREGUARD -m SQUASHFS -e SQUASHFS_ZSTD -e SQUASHFS_XZ -m VFAT_FS -m EXFAT_FS -e NETFILTER -m NF_CONNTRACK -m NF_NAT -m NF_TABLES -e NF_TABLES_INET -m NFT_CT -m NFT_NAT -m NFT_MASQ -m NFT_REJECT -m NFT_COMPAT -m USB_STORAGE -m UHID -m HIDP -e HID_GENERIC -e ZRAM_BACKEND_ZSTD -e ZRAM_BACKEND_LZ4 -e LRU_GEN -e LRU_GEN_ENABLED -e TMPFS_POSIX_ACL -e EXT4_FS_POSIX_ACL -m F2FS_FS -e CGROUP_PIDS -e CGROUP_FREEZER -e BLK_CGROUP -m MMC_SDHCI
cp /m/k/drv/q78-panel.c drivers/video/backlight/; grep -q q78-panel drivers/video/backlight/Makefile || echo 'obj-y += q78-panel.o' >> drivers/video/backlight/Makefile
mkdir -p drivers/soc/mediatek; cp /m/k/drv/q78-spm.c /m/k/drv/q78-spm-code.h drivers/soc/mediatek/; grep -q q78-spm drivers/soc/mediatek/Makefile || echo 'obj-y += q78-spm.o' >> drivers/soc/mediatek/Makefile
cp /m/k/drv/q78-restart.c drivers/power/reset/; grep -q q78-restart drivers/power/reset/Makefile || echo 'obj-y += q78-restart.o' >> drivers/power/reset/Makefile
scripts/config -e PM_DEBUG -e PM_ADVANCED_DEBUG -e PM_SLEEP_DEBUG -e PM_GENERIC_DOMAINS
# --- Wi-Fi/BT port
mkdir -p drivers/misc/mediatek; rsync -a --delete --include='*/' --exclude='*.o' --exclude='*.ko' --exclude='*.cmd' --exclude='*.a' --exclude='*.mod*' --exclude='modules.order' /c/port/drivers/misc/mediatek/ drivers/misc/mediatek/ 2>/dev/null || { rm -rf drivers/misc/mediatek; cp -r /c/port/drivers/misc/mediatek drivers/misc/; }
mkdir -p /s/initrd/fw/mt6735 /s/initrd/ko; cp /c/fw/ROMv2* /c/fw/WIFI_RAM_CODE_6735 /s/initrd/fw/mt6735/; cp /c/cal/WIFI /s/initrd/fw/mt6735/WIFI_NVRAM
scripts/config -e MMC -e MMC_BLOCK -e MMC_MTK -e REGULATOR_FIXED_VOLTAGE -e CHARGER_DUMMY -e MODULES -e MODULE_UNLOAD -e WIRELESS -e NL80211_TESTMODE -e CFG80211 -e WLAN -e BT -e BT_BREDR -e BT_LE -m BT_RFCOMM -m BT_BNEP -m BT_HIDP -e MTK_BTIF -e MTK_COMBO -e MTK_COMBO_CHIP_CONSYS_6735 -e MTK_COMBO_COMM -m MTK_COMBO_WIFI -m MTK_COMBO_BT -m MTK_COMBO_BT_HCI
scripts/config -d FW_LOADER_USER_HELPER_FALLBACK -d FW_LOADER_USER_HELPER -e DRM_PANFROST -e INPUT_TOUCHSCREEN -e TOUCHSCREEN_SILEAD -e INPUT_EVDEV; scripts/config -d LOGO -m NTFS3_FS -e RFKILL -e RFKILL_INPUT -e BTRFS_FS -e BTRFS_FS_POSIX_ACL -e MSA311 -m NFT_TPROXY -m NFT_SOCKET -m NFT_FIB_INET -m NFT_FIB_IPV4 -m NFT_FIB_IPV6 -m NFT_REDIR -m NFT_REJECT_INET -e IP_ADVANCED_ROUTER -e IP_MULTIPLE_TABLES -e IPV6_MULTIPLE_TABLES; [ -z "$RW" ] || sed -i 's/^static bool q78_rw;/static bool q78_rw = true;/' drivers/mmc/core/block.c; make -s ARCH=arm64 olddefconfig </dev/null; grep -E "SILEAD|CONFIG_MMC[= ]" .config
make -s -j9 ARCH=arm64 Image modules
for k in wlan_gen2 stp_chrdev_bt; do cp $(find drivers/misc/mediatek -name $k.ko) /s/initrd/ko/; aarch64-linux-gnu-strip -g /s/initrd/ko/$k.ko 2>/dev/null || strip -g /s/initrd/ko/$k.ko; done
sed -i '/#x$/d;/ x$/d' /s/initrd.list; sed -i '/^# extra/,$d' /s/initrd.list
cp /m/k/slp.sh /m/k/slp.list /m/k/usb.sh /m/k/drv/usbdisk /m/k/drv/q78-splash /s/initrd/
{ echo '# extra'; echo 'file /usb.sh /s/initrd/usb.sh 755 0 0'; echo 'file /slp.sh /s/initrd/slp.sh 755 0 0'; echo 'file /slp.list /s/initrd/slp.list 644 0 0'; echo 'file /bin/usbdisk /s/initrd/usbdisk 755 0 0'; echo 'file /bin/q78-splash /s/initrd/q78-splash 755 0 0'; } >> /s/initrd.list
make -s -j9 ARCH=arm64 Image mediatek/mt6735m-newos-q78.dtb mediatek/mt6735m-newos-q78-smp.dtb
rm -rf /m/k/out/modules; make -s ARCH=arm64 INSTALL_MOD_PATH=/m/k/out/modules INSTALL_MOD_STRIP=1 modules_install; rm -f /m/k/out/modules/lib/modules/*/build
cp arch/arm64/boot/Image $D/mt6735m-newos-q78*.dtb System.map /m/k/out/; echo BUILD-OK
