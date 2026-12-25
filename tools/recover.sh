#!/bin/bash
# recover.sh : for a tablet that does not start, in its Fastboot menu, on the cable (see docs/RECOVERY.md)
#   try     start the last good kernel once; writes nothing
#   kernel  write that kernel to the tablet
#   android put the saved Android back; ERASES Arch and all its files
cd "$(dirname "$0")" || exit 1; M=${MTK:-$HOME/mtkclient}; PY=$M/.venv/bin/python; A=$M/backup/android-final-2026-12-24; G=boot/good.img
case $1 in try|kernel|android) ;; *) sed -n '2,5p' "$0"; exit 1 ;; esac
$PY mini_fastboot.py getvar product || { echo "The tablet is not in its Fastboot menu, or not on the cable."; exit 1; }
case $1 in
try) $PY -u boot/ramboot.py boot $G ;;
kernel) $PY mini_fastboot.py flash boot $G && $PY mini_fastboot.py reboot ;;
android) read -rp "This erases Arch and every file on the tablet. Type ERASE to go on: " a; [ "$a" = ERASE ] || exit 1
	T=$(mktemp -d) || exit 1; trap 'rm -rf "$T"' EXIT
	for n in vendor system boot; do echo "== $n"; gzip -dc "$A/$n.img.gz" > "$T/i"; [ "$(shasum -a 256 "$T/i" | cut -c1-64)" = "$(cat "$A/$n.sum")" ] || { echo "the saved $n is damaged; stopped"; exit 1; }; $PY mini_fastboot.py flash $n "$T/i" || exit 1; done
	$PY mini_fastboot.py erase cache; $PY mini_fastboot.py erase userdata && $PY mini_fastboot.py reboot ;;
esac
