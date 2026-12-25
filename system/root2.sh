# root2.sh : turn the package set in /r into the tablet's system (runs in a privileged arm64 container)
set -e; apk add -q bash unzip binutils tar xz >/dev/null 2>&1; R=/r; H=/h/a64
rm -rf $R/usr/share/doc/* $R/usr/share/gir-1.0 $R/usr/share/gtk-doc
C="chroot $R /usr/bin/env LANG=C.UTF-8 PATH=/usr/bin"
mountpoint -q $R/proc || { mount -t proc p $R/proc; mount --rbind /dev $R/dev; mount -t tmpfs t $R/run; }
# --- basics
echo q78 > $R/etc/hostname; printf '127.0.0.1 localhost q78\n::1 localhost q78\n' > $R/etc/hosts
ln -sf /usr/share/zoneinfo/UTC $R/etc/localtime   # set your own zone
printf 'en_US.UTF-8 UTF-8\nfa_IR UTF-8\n' > $R/etc/locale.gen; $C locale-gen >/dev/null; echo LANG=en_US.UTF-8 > $R/etc/locale.conf; echo KEYMAP=us > $R/etc/vconsole.conf
echo 'LABEL=q78arch / ext4 rw,noatime 0 1' > $R/etc/fstab
[ -s $R/etc/machine-id ] && : > $R/etc/machine-id
cp $H/pacman-tablet.conf $R/etc/pacman.conf; echo 'Server = http://mirror.archlinuxarm.org/$arch/$repo' > $R/etc/pacman.d/mirrorlist
$C id tablet >/dev/null 2>&1 || $C useradd -m -G wheel,video,input,audio,render,network,storage -s /bin/bash tablet 2>/dev/null || $C useradd -m -G wheel,video,input,audio,render -s /bin/bash tablet
echo 'tablet:1234' | $C chpasswd; $C passwd -l root >/dev/null; echo '%wheel ALL=(ALL:ALL) ALL' > $R/etc/sudoers.d/wheel; chmod 440 $R/etc/sudoers.d/wheel
# --- firmware and radio
F=$R/usr/lib/firmware; mkdir -p $F/mediatek/mt6735 $F/silead; cp /h/conn/fw/ROMv2* /h/conn/fw/WIFI_RAM_CODE_6735 $F/mediatek/mt6735/; cp /h/conn/cal/WIFI $F/mediatek/mt6735/WIFI_NVRAM; cp /h/conn/cal/BT_Addr $F/mediatek/mt6735/BT_NVRAM; chmod 600 $F/mediatek/mt6735/*_NVRAM
cp /h/mainline/k/q78-gsl1688.fw $F/silead/; printf 'stp_chrdev_bt\nwlan_gen2\nuhid\n' > $R/etc/modules-load.d/q78.conf
mkdir -p $R/etc/NetworkManager/conf.d; printf '[device]\nwifi.scan-rand-mac-address=no\n[connection]\nwifi.cloned-mac-address=permanent\nethernet.cloned-mac-address=permanent\nwifi.powersave=3\n[keyfile]\nunmanaged-devices=interface-name:usb0;interface-name:p2p*;interface-name:ap*\n' > $R/etc/NetworkManager/conf.d/q78.conf
sed -i 's/^#*AutoEnable=.*/AutoEnable=true/;s/^#*Name = .*/Name = Q78/' $R/etc/bluetooth/main.conf
# --- memory and power
printf '[zram0]\nzram-size = min(ram, 3072)\ncompression-algorithm = zstd\n' > $R/etc/systemd/zram-generator.conf; printf 'vm.swappiness=150\nvm.page-cluster=0\nvm.dirty_ratio=10\n' > $R/etc/sysctl.d/90-q78.conf
mkdir -p $R/etc/systemd/logind.conf.d $R/etc/systemd/journald.conf.d; printf '[Login]\nHandlePowerKey=ignore\nHandlePowerKeyLongPress=ignore\n' > $R/etc/systemd/logind.conf.d/q78.conf; printf '[Journal]\nSystemMaxUse=40M\n' > $R/etc/systemd/journald.conf.d/q78.conf
# --- session
cp $H/files/greetd.toml $R/etc/greetd/config.toml
mkdir -p $R/etc/phosh; cp $H/files/phoc.ini $R/etc/phosh/phoc.ini
mkdir -p $R/etc/dconf/profile $R/etc/dconf/db/local.d; printf 'user-db:user\nsystem-db:local\n' > $R/etc/dconf/profile/user; cp $H/files/dconf $R/etc/dconf/db/local.d/00-q78; mkdir -p $R/etc/dconf/db/local.d/locks; echo /org/gnome/desktop/interface/toolkit-accessibility > $R/etc/dconf/db/local.d/locks/00-q78; $C dconf update
$C systemctl -q enable greetd NetworkManager bluetooth upower earlyoom systemd-timesyncd power-profiles-daemon; $C systemctl -q disable systemd-networkd systemd-resolved sshd 2>/dev/null || true; $C systemctl -q mask systemd-networkd-wait-online NetworkManager-wait-online
$C systemctl -q set-default graphical.target
# --- the repository's Telegram is broken; the official build comes from Flathub
$C pacman -Q telegram-desktop >/dev/null 2>&1 && $C pacman -Rns --noconfirm telegram-desktop >/dev/null
mkdir -p $R/usr/local/share/applications; sed 's/^OnlyShowIn=GNOME;/OnlyShowIn=GNOME;Phosh;/' $R/usr/share/applications/org.gnome.Settings.desktop > $R/usr/local/share/applications/org.gnome.Settings.desktop
# --- fonts
mkdir -p $R/usr/share/fonts/vazirmatn; unzip -qoj $H/dl/vazirmatn.zip 'fonts/ttf/*.ttf' -d $R/usr/share/fonts/vazirmatn; cp $H/files/fonts.conf $R/etc/fonts/local.conf; $C fc-cache -f
rm -rf $R/opt/brave $R/usr/bin/brave $R/usr/lib/koreader
# apps that are only clutter on a tablet
mkdir -p $R/usr/local/share/applications; for a in org.gnome.Evince gcm-picker gcm-import org.gnome.ColorProfileViewer htop lstopo gcr-viewer org.freedesktop.IBus.Setup geoclue-demo-agent org.gnome.Shell.Extensions bluetooth-sendto qv4l2 qvidcap avahi-discover bssh bvnc org.gnome.FileRoller gnome-system-monitor-kde; do [ -f $R/usr/share/applications/$a.desktop ] && sed '/^NoDisplay/d;s/^\[Desktop Entry\]/&\nNoDisplay=true/' $R/usr/share/applications/$a.desktop > $R/usr/local/share/applications/$a.desktop; done
$C update-desktop-database -q; $C gtk-update-icon-cache -qf /usr/share/icons/hicolor
echo "ROOT2 OK $(du -sxm $R | cut -f1) MB"
