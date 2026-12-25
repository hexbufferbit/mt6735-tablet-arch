#!/bin/bash
# update-tablet.sh : plug the tablet in with the USB cable and run this. It finds the newest public Linux kernel, fits the tablet's
# drivers to it, builds and signs it, sends it over the cable, installs it (with a restore point), restarts and checks the tablet.
#   ./update-tablet.sh            newest stable kernel
#   ./update-tablet.sh 7.4        this version
#   ./update-tablet.sh status     what runs on the tablet     |  check : the full checklist  |  build : build only, no tablet needed
set -o pipefail; cd "$(dirname "$0")" || exit 1; A=10.78.0.1
say(){ printf '\n\033[1;36m%s\033[0m\n' "$*"; }; die(){ printf '\n\033[1;31m%s\033[0m\n' "$*"; exit 1; }
tab(){ ssh -i ssh/cable -o IdentitiesOnly=yes -o StrictHostKeyChecking=accept-new -o UserKnownHostsFile=ssh/known-cable -o ConnectTimeout=5 -o ServerAliveInterval=5 -o ServerAliveCountMax=3 root@$A "$@"; }
wait_tab(){ local e=$((SECONDS+$1)); while [ $SECONDS -lt $e ]; do tab status >/dev/null 2>&1 && return 0; sleep 2; done; return 1; }
case $1 in status|check|log) wait_tab 10 || die "The tablet is not on the cable. Plug it in, unlock it and try again."; tab "$1"; exit ;; build) shift; exec kup/q78-kernel-update "$@" ;; esac
[ -z "$1" ] || [[ $1 =~ ^[0-9]+\.[0-9]+(\.[0-9]+)?$ ]] || { sed -n '2,7p' "$0"; exit 1; }

say "1/5  Looking for the tablet"; wait_tab 15 || die "The tablet is not on the cable. Plug it in, unlock it and try again."
S=$(tab status); echo "$S"; OLD=$(sed -n 's/^kernel //p' <<< "$S")
say "2/5  Building the kernel (about 10 minutes when there is a new one)"
docker info >/dev/null 2>&1 || { echo "starting Docker"; open -a Docker; for i in $(seq 60); do docker info >/dev/null 2>&1 && break; sleep 2; done; docker info >/dev/null 2>&1 || die "Docker did not start."; }
[ "$(df -g . | awk 'NR==2{print $4}')" -ge 5 ] || die "The Mac has less than 5 GB free; free some space first."
kup/q78-kernel-update "$@" || die "The new kernel was not built. Nothing changed on the tablet. Details: kup/auto.log"
P=$(cat kup/out/latest); V=${P#linux-q78-}; V=${V%-1-aarch64*}
if grep -q "^linux-q78 $V-1" <<< "$S"; then say "The tablet already has kernel $V. Nothing to do."; exit 0; fi
say "3/5  Sending and installing $V"; tar c -C kup/out "$P" "$P.sig" | tab "receive $P" || die "Not installed; the tablet keeps its present kernel ($OLD)."
say "4/5  Restarting the tablet"; tab reboot; sleep 12; wait_tab 150 || die "The tablet has not come back on the cable after 2.5 minutes. If its screen stays dark, see docs/RECOVERY.md."
N=$(tab status | sed -n 's/^kernel //p'); [ "$N" != "${N#"${V%.*}"}" ] || die "The tablet runs $N instead of ${V%.*}. On the tablet run: q78-rollback"
say "5/5  Checking"; sleep 20; tab check && cp kup/auto/boot.img boot/good.img; say "Done: $OLD -> $N"
