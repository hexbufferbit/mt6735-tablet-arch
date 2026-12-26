# build-tablet.sh : (container) q78-tablet package from files/ and pkg/ into $1
set -e; D=$(mktemp -d); F=/h/a64/files; P=/h/a64/pkg; i(){ install -Dm$1 $2 $D/$3; }
for x in q78-mkpkg q78-apps q78-snapshot q78-rollback q78-flash-kernel; do i 755 $P/$x usr/bin/$x; done
for x in q78-keys q78-rotate q78-navbar q78-screenshot q78-v2rayn q78-readest q78-usb q78-smbpass q78-uninstall q78-cards; do i 755 $F/$x usr/bin/$x; done
i 644 $F/q78-keys.service usr/lib/systemd/system/q78-keys.service; i 644 $F/q78-rotate.service usr/lib/systemd/user/q78-rotate.service
i 644 $F/q78-navbar.service usr/lib/systemd/user/q78-navbar.service; i 644 $F/q78-clip.service usr/lib/systemd/user/q78-clip.service; mkdir -p $D/usr/lib/systemd/user/graphical-session.target.wants; ln -s ../q78-clip.service $D/usr/lib/systemd/user/graphical-session.target.wants/q78-clip.service; i 644 $F/50-q78-sensor.rules usr/share/polkit-1/rules.d/50-q78-sensor.rules; i 644 $F/60-q78-storage.rules usr/lib/udev/rules.d/60-q78-storage.rules
[ -f $F/61-q78-sensor.rules ] && i 644 $F/61-q78-sensor.rules usr/lib/udev/rules.d/61-q78-sensor.rules
i 644 $F/arch-dark.png usr/share/backgrounds/q78/arch-dark.png; i 644 $P/05-q78-snapshot.hook usr/share/libalpm/hooks/05-q78-snapshot.hook
i 755 $F/brave usr/share/q78/apps/brave; i 644 $F/com.brave.Browser.desktop usr/share/q78/apps/com.brave.Browser.desktop; i 644 $P/kernel.pub usr/share/q78/kernel.pub
i 644 $P/q78-apps.service usr/lib/systemd/system/q78-apps.service; i 644 $P/q78-apps.timer usr/lib/systemd/system/q78-apps.timer; i 755 $P/q78-firstboot usr/bin/q78-firstboot; i 644 $P/q78-firstboot.service usr/lib/systemd/system/q78-firstboot.service
i 644 $F/org.q78.uninstall.policy usr/share/polkit-1/actions/org.q78.uninstall.policy; i 644 $F/q78-splash-stop.service usr/lib/systemd/system/q78-splash-stop.service; i 644 $F/60-q78-upower.conf etc/UPower/UPower.conf.d/60-q78.conf
i 644 $F/q78-usb.service usr/lib/systemd/system/q78-usb.service; i 644 $F/50-usb0.network usr/lib/systemd/network/50-usb0.network; i 644 $F/50-q78-speaker.conf usr/share/pipewire/pipewire.conf.d/50-q78-speaker.conf
i 644 $F/avahi-smb.service usr/share/q78/avahi-smb.service; i 644 $F/smb.conf usr/share/q78/smb.conf; i 644 $F/gtk3.ini usr/share/q78/gtk3.ini; i 755 $P/q78-check usr/bin/q78-check; i 755 $P/q78-cable usr/bin/q78-cable; i 644 $P/cable.pub usr/share/q78/cable.pub
i 755 $F/q78-sleep usr/lib/systemd/system-sleep/q78-sleep
i 644 $F/flow.py usr/lib/q78/flow.py; i 644 $F/mm.py usr/lib/q78/mm.py; i 755 $F/q78-sleeptest usr/bin/q78-sleeptest; i 755 $F/q78-screen usr/bin/q78-screen
# no sound for the cable: switched off in the settings, and the sound theme has none for it either
i 644 $F/sound/index.theme usr/share/sounds/q78/index.theme; for x in power-plug power-unplug power-plug-battery power-unplug-battery device-added device-removed; do install -Dm644 /dev/null $D/usr/share/sounds/q78/stereo/$x.disabled; done
i 644 $F/icons/index.theme usr/share/icons/Q78/index.theme; for x in apps places mimetypes; do ln -s ../Papirus/64x64/$x $D/usr/share/icons/Q78/$x; done; i 644 $P/90-q78-icons.hook usr/share/libalpm/hooks/90-q78-icons.hook
i 644 $F/dconf usr/share/q78/dconf;
i 644 $F/q78-memory.conf usr/lib/tmpfiles.d/q78-memory.conf; i 755 $F/umtprd usr/bin/umtprd; i 644 $F/umtprd.conf etc/umtprd/umtprd.conf; i 644 $F/q78-mtp.service usr/lib/systemd/system/q78-mtp.service; i 644 $F/q78-cards.service usr/lib/systemd/system/q78-cards.service
i 644 $F/61-q78-touch.rules usr/lib/udev/rules.d/61-q78-touch.rules; i 644 $F/62-q78-sound.rules usr/lib/udev/rules.d/62-q78-sound.rules; i 644 $F/50-q78-format.conf usr/share/wireplumber/wireplumber.conf.d/50-q78-format.conf; for x in us ir; do i 644 $F/keyboards/$x.yaml usr/share/q78/keyboards/$x.yaml; done; for x in number pin; do i 644 $F/keyboards/$x/us.yaml usr/share/q78/keyboards/$x.yaml; done; i 644 $F/osk.css usr/share/q78/osk.css
i 755 $F/q78-ready usr/bin/q78-ready; i 755 $F/q78-ready.so usr/lib/q78/ready.so; i 644 $F/ready.default usr/share/q78/ready.default; i 644 $F/ready.wait usr/share/q78/ready.wait; i 644 $F/q78-fast.desktop usr/share/applications/q78-fast.desktop
i 644 $F/q78-tablet.desktop usr/share/applications/q78-tablet.desktop; i 644 $F/91-q78-speed.conf usr/lib/sysctl.d/91-q78-speed.conf; i 644 $F/q78-zram.conf usr/lib/systemd/zram-generator.conf.d/90-q78.conf
q78-mkpkg q78-tablet "$2" $D $1 'NewOS Q78 tablet: keys, rotation, windows, restore points, updates' depend=btrfs-progs depend=gtk-layer-shell depend=python-gobject depend=wlr-randr depend=iio-sensor-proxy depend=grim depend=openssh depend=python-cairo depend=papirus-icon-theme depend=mission-center depend=swh-plugins depend=samba depend=avahi depend=opencode depend=wl-clip-persist install=$P/q78-tablet.install
