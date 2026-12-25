#!/bin/bash
# install.sh erase-android : (on the tablet, Arch running from the USB disk) put this system on the internal storage
#   install.sh boot SHA256      : first step, reversible: write only the kernel, so that a start without the Mac's help can be tried
#   install.sh erase-android    : second step, final
set -e; [ "$(findmnt -no SOURCE /)" = /dev/nbd0 ] || { echo "not running from the USB disk"; exit 1; }
if [ "$1" = boot ]; then
	I=/usr/lib/q78/boot.img; P=/dev/mmcblk0p7; [ "$(lsblk -dno PARTLABEL $P)" = boot ] || { echo "p7 is not boot"; exit 1; }
	[ "$(sha256sum $P | cut -c1-64)" = "$2" ] || { echo "the boot partition is not what the Mac has saved; nothing written"; exit 1; }
	s=$(stat -c %s $I); [ "$s" -le 16777216 ] && [ "$(head -c 8 $I)" = 'ANDROID!' ] || { echo "unusable image"; exit 1; }
	dd if=$I of=$P bs=1M conv=fsync status=none; echo 3 > /proc/sys/vm/drop_caches
	[ "$(head -c "$s" $P | sha256sum)" = "$(sha256sum < $I)" ] && echo "BOOT-OK" || { echo "BOOT PARTITION IS WRONG: write the Mac's copy back before restarting"; exit 1; }; exit
fi
[ "$1" = erase-android ] || { echo "say: install.sh boot SHA256 | erase-android"; exit 1; }
s=$(stat -c %s /usr/lib/q78/boot.img); [ "$(head -c "$s" /dev/mmcblk0p7 | sha256sum)" = "$(sha256sum < /usr/lib/q78/boot.img)" ] || { echo "the kernel is not on the boot partition yet: run install.sh boot first"; exit 1; }
B=/dev/mmcblk0; for x in 22:vendor 23:system 24:cache 25:userdata; do [ "$(lsblk -dno PARTLABEL ${B}p${x%:*})" = ${x#*:} ] || { echo "partition ${x%:*} is not ${x#*:}"; exit 1; }; [ "$(blockdev --getro ${B}p${x%:*})" = 0 ] || { echo "storage is read-only"; exit 1; }; done
for x in 22 23 24 25; do umount ${B}p$x 2>/dev/null || true; ! grep -q "^${B}p$x " /proc/mounts || { echo "p$x is in use"; exit 1; }; done
T=/mnt/new; S=/mnt/src; mkdir -p $T $S; t0=$(date +%s)
mkfs.btrfs -q -f -L q78arch -d single -m dup ${B}p25 ${B}p23 ${B}p22 ${B}p24; btrfs device scan >/dev/null
O=noatime,compress=zstd:3; mount -o $O ${B}p25 $T; for v in @ @home @snapshots @log; do btrfs -q subvolume create $T/$v; done; umount $T
mount -o $O,subvol=@ ${B}p25 $T; mkdir -p $T/{home,.snapshots,var/log}; mount -o $O,subvol=@home ${B}p25 $T/home; mount -o $O,subvol=@snapshots ${B}p25 $T/.snapshots; mount -o $O,subvol=@log ${B}p25 $T/var/log
mount --bind / $S; mount -o remount,bind,ro $S
rsync -aHAXx --numeric-ids --exclude=/mnt/\* --exclude=/tmp/\* --exclude=/var/tmp/\* --exclude=/var/log/journal/\* --exclude=/var/cache/pacman/pkg/\* --exclude=/swapfile $S/ $T/; echo "copied in $(( $(date +%s)-t0 )) s"
# test access stays behind
rm -rf $T/root/.ssh $T/root/*.py $T/root/g.sh $T/etc/systemd/system/multi-user.target.wants/sshd.service $T/etc/systemd/system/serial-getty@ttyGS0.service.d $T/etc/systemd/system/getty.target.wants/serial-getty@ttyGS0.service $T/etc/ssh/ssh_host_*
# the Mac may only run q78-cable, and only over the cable
install -d -m700 $T/root/.ssh; printf 'restrict,from="10.78.0.0/24",command="/usr/bin/q78-cable" %s\n' "$(cat /usr/share/q78/cable.pub)" > $T/root/.ssh/authorized_keys; chmod 600 $T/root/.ssh/authorized_keys
rm -f $T/etc/ssh/sshd_config.d/*q78*; printf 'ListenAddress 10.78.0.1\nPermitRootLogin forced-commands-only\nPasswordAuthentication no\nKbdInteractiveAuthentication no\nAllowUsers root@10.78.0.*\n' > $T/etc/ssh/sshd_config.d/10-q78-cable.conf
echo net.ipv4.ip_nonlocal_bind=1 > $T/etc/sysctl.d/60-q78-cable.conf; ln -sf /usr/lib/systemd/system/sshd.service $T/etc/systemd/system/multi-user.target.wants/sshd.service
printf 'LABEL=q78arch / btrfs %s,subvol=@ 0 0\nLABEL=q78arch /home btrfs %s,subvol=@home 0 0\nLABEL=q78arch /.snapshots btrfs %s,subvol=@snapshots 0 0\nLABEL=q78arch /var/log btrfs %s,subvol=@log 0 0\n' $O $O $O $O | sed 's/zstd:3/zstd:1/g' > $T/etc/fstab
sync; rsync -aHAXxnc --numeric-ids --out-format='%n' $S/usr/ $T/usr/ | grep -v '/$' > /tmp/differs || true; echo "files that differ under /usr: $(wc -l < /tmp/differs)"
btrfs filesystem usage -b $T | grep -E "Device size|Used:|Free \(est"; umount -R $T; umount $S; btrfs check --readonly ${B}p25 2>&1 | tail -4; echo INSTALL-OK
