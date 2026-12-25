#!/bin/bash
# start-test-system.sh [IMAGE] : tablet on and on the cable -> restart it into Fastboot by itself -> run IMAGE from RAM with the Mac's disk. Nothing is written to the tablet.
cd "$(dirname "$0")/.." || exit 1; IMG=${1:-test.img}; PY=${MTK:-$HOME/mtkclient}/.venv/bin/python; s=$SECONDS
fb(){ fastboot devices | grep -q fastboot; }
KEEP=1 a64/serve.sh
for i in $(seq 25); do fb && break
  # the test system answers our test key, the installed one only its own command
  ssh/t 'grep -q q78test /proc/cmdline && { umount /run/media/tablet/*; sync; (sleep 1; echo b > /proc/sysrq-trigger) > /dev/null 2>&1 & }' 2>/dev/null; ssh/c reboot bootloader 2>/dev/null
  for j in $(seq 12); do fb && break 2; sleep 1; done; done
fb || { echo "NOT IN FASTBOOT"; exit 1; }
echo "fastboot after $((SECONDS-s)) s"; ssh -O exit -o ControlPath=/tmp/q78ssh-%h root@"$(cat ssh/ip)" 2>/dev/null; : > a64/disk.log
(cd boot; perl -e 'alarm 40; exec @ARGV' $PY -u ramboot.py boot "$IMG" | tail -1); ssh-keygen -R 10.78.0.1 -f ssh/known > /dev/null 2>&1
for i in $(seq 45); do ssh/t 'grep -q q78test /proc/cmdline' 2>/dev/null && { echo "TEST SYSTEM UP after $((SECONDS-s)) s"; ssh/tools > /dev/null; exit 0; }; sleep 1; done; echo "NO ANSWER"; tail -2 a64/disk.log; exit 1
