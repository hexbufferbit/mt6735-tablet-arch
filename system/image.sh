# image.sh : (privileged container; q78root on /r) test disk image; the test access is added to the image only, never to the system itself
set -e; apk add -q e2fsprogs e2fsprogs-extra; I=/h/a64/new.img; rm -f $I; truncate -s 11500M $I; mkfs.ext4 -q -F -L q78arch -m 0 -E lazy_itable_init=1,lazy_journal_init=1,root_owner=0:0 -d /r $I
printf '[Service]\nExecStart=\nExecStart=-/usr/bin/agetty -a root -L 115200 %%I linux\n' > /tmp/a.conf
printf 'PermitRootLogin prohibit-password\n' > /tmp/s.conf
debugfs -w -f - $I >/dev/null 2>/tmp/dbg <<X
mkdir /root/.ssh
write /h/ssh/id.pub /root/.ssh/authorized_keys
sif /root/.ssh mode 040700
sif /root/.ssh/authorized_keys mode 0100600
symlink /etc/systemd/system/multi-user.target.wants/sshd.service /usr/lib/systemd/system/sshd.service
mkdir /etc/systemd/system/serial-getty@ttyGS0.service.d
write /tmp/a.conf /etc/systemd/system/serial-getty@ttyGS0.service.d/a.conf
symlink /etc/systemd/system/getty.target.wants/serial-getty@ttyGS0.service /usr/lib/systemd/system/serial-getty@.service
X
grep -vE "^debugfs [0-9]|^$" /tmp/dbg || true; e2fsck -fn $I | tail -2; echo IMAGE-OK
