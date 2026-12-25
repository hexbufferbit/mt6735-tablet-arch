set -e; apk add -q pacman bash gnupg gpgv >/dev/null
mkdir -p /g /r/var/lib/pacman /r/etc /h/a64/cache; chmod 700 /g; gpg --homedir /g -q --import /h/al.gpg 2>&1 | tail -1
mkdir -p /r/dev /r/proc /r/sys /r/run /r/tmp; mount -t proc p /r/proc; mount --rbind /dev /r/dev; mount -t tmpfs t /r/run; mount -t sysfs s /r/sys
P="pacman --config /h/a64/pacman.conf --root /r --dbpath /r/var/lib/pacman --gpgdir /g --cachedir /c --noconfirm"
$P -Sy >/dev/null; for p in $(cat /h/a64/pkgs.txt); do $P -Sp --print-format %n $p >/dev/null 2>&1 || echo "MISSING $p"; done > /h/a64/missing.txt; cat /h/a64/missing.txt
L=$(for p in $(cat /h/a64/pkgs.txt); do grep -qx "MISSING $p" /h/a64/missing.txt || echo $p; done)
$P -S --needed $L; echo "ROOT DONE $(du -sxm /r | cut -f1) MB"
