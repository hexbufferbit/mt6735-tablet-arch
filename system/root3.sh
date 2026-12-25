# root3.sh BUILDNO : (privileged arm64 container, q78root on /r, project on /h) finished system, everything owned by pacman
set -e; N=$1; R=/r; mkdir -p $R/h $R/var/lib/q78/repo $R/.snapshots; mountpoint -q $R/h || mount --bind /h $R/h
cp /etc/resolv.conf /tmp/rc; sh /h/a64/root2.sh; C="chroot $R /usr/bin/env LANG=C.UTF-8 PATH=/usr/bin"
rm -f $R/etc/resolv.conf; cp /tmp/rc $R/etc/resolv.conf; chmod 1777 $R/tmp $R/var/tmp
rm -f $R/usr/local/bin/q78-* $R/etc/systemd/system/q78-keys.service $R/etc/systemd/system/multi-user.target.wants/q78-keys.service; rm -rf $R/etc/pacman.d/gnupg $R/var/lib/q78/repo/*; mkdir -p -m700 $R/etc/pacman.d/gnupg
mountpoint -q $R/tmp || mount -t tmpfs t $R/tmp
sed 's/^SigLevel = Required.*/SigLevel = Never/;/^\[q78\]/,/^$/d' $R/etc/pacman.conf > $R/tmp/boot.conf
$C pacman --config /tmp/boot.conf -U --noconfirm --overwrite '*' /h/a64/dl/archlinuxarm-keyring-20240419-2-any.pkg.tar.xz | tail -1
$C pacman-key --init >/dev/null 2>&1; $C pacman-key --populate archlinuxarm >/dev/null 2>&1
P=/var/lib/q78/repo; for x in $R/h/a64/pkg/q78-*; do case $x in *.service|*.timer|*.hook) ;; *) install -m755 $x $R/usr/bin/;; esac; done
$C bash /h/a64/pkg/build-tablet.sh $P 1.$N; cp /h/kup/out/$(cat /h/kup/out/latest) $R$P/
mkdir -p $R/usr/share/q78/apps; cp /h/a64/files/brave /h/a64/files/com.brave.Browser.desktop $R/usr/share/q78/apps/
$C bash -c "repo-add -q $P/q78.db.tar.gz $P/q78-tablet-*.zst $P/linux-q78-*.zst"
$C q78-apps build brave-official "$(ls /h/a64/dl | sed -n 's/brave-browser-\([0-9.]*\)-linux-arm64.zip$/\1/p')" $(ls $R/h/a64/dl/brave-browser-*-linux-arm64.zip | sed "s|^$R||")
$C q78-apps build koreader-official 2026.07.1 $(ls $R/h/a64/dl/koreader_*_arm64.deb | sed "s|^$R||")
$C q78-apps build v2rayn-official 7.25.6 /h/a64/dl/v2rayN-linux-arm64.deb
$C q78-apps build readest-official 0.12.26 /h/a64/dl/Readest_0.12.26_arm64.deb
rm -f $R/usr/share/applications/{koreader,com.brave.Browser}.desktop
$C pacman -Syu --noconfirm --overwrite '*' q78-tablet linux-q78 brave-official koreader-official v2rayn-official readest-official iotas mission-center btrfs-progs alsa-utils rsync rtkit 2>&1 | grep -vE "^(\(|downloading| )" | tail -25
for x in foliate gnome-system-monitor marknote; do $C pacman -Q $x >/dev/null 2>&1 && $C pacman -Rs --noconfirm $x | tail -1; done; true
install -Dm644 /h/a64/files/mimeapps.list $R/etc/xdg/mimeapps.list; install -Dm644 /h/a64/files/gtk3.ini $R/etc/gtk-3.0/settings.ini; install -Dm644 /h/a64/files/smb.conf $R/etc/samba/smb.conf; install -Dm644 /h/a64/files/avahi-smb.service $R/etc/avahi/services/smb.service
sed -i 's/^#*allow-interfaces=.*/allow-interfaces=usb0/' $R/etc/avahi/avahi-daemon.conf
grep -q q78-smbpass $R/etc/pam.d/passwd || echo 'password optional pam_exec.so expose_authtok quiet /usr/bin/q78-smbpass' >> $R/etc/pam.d/passwd
$C sh -c 'printf "1234\n1234\n" | smbpasswd -s -a tablet' | tail -1
K=$R/home/tablet/.local/share/keyrings; mkdir -p $K; printf '[keyring]\ndisplay-name=Default keyring\nctime=0\nmtime=0\nlock-on-idle=false\nlock-after=false\n' > $K/Default_keyring.keyring; printf Default_keyring > $K/default; chmod 700 $K; chmod 600 $K/*; $C chown -R tablet:tablet /home/tablet
$C systemctl -q enable systemd-networkd smb avahi-daemon q78-usb q78-splash-stop; $C systemctl -q mask nmb
$C systemctl -q enable q78-keys q78-apps.timer q78-firstboot; $C systemctl -q --global enable q78-rotate q78-navbar
$C systemctl -q mask man-db.timer; $C dconf update; $C pacman -Qk 2>/dev/null | grep -v " 0 missing" | head -20 || true
rm -rf $R/etc/pacman.d/gnupg $R/var/cache/pacman/pkg/* $R/var/lib/q78/ready; umount $R/tmp $R/h; rmdir $R/h; ln -sf /run/NetworkManager/resolv.conf $R/etc/resolv.conf
$C pacman -Q linux-q78 q78-tablet brave-official koreader-official v2rayn-official readest-official; echo "ROOT3 OK $(du -sxm $R | cut -f1) MB"
