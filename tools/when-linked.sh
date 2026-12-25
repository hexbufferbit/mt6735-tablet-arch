#!/bin/bash
# when-linked.sh IMAGE COMMAND : wait for the tablet on the cable (up to 25 min), start IMAGE, run COMMAND there
cd "$(dirname "$0")/.." || exit 1; s=$SECONDS
until fastboot devices | grep -q fastboot || ifconfig en8 2>/dev/null | grep -q "status: active"; do [ $((SECONDS-s)) -gt ${LIMIT:-1500} ] && { echo "no link"; exit 1; }; sleep 1; done; echo "link after $((SECONDS-s)) s"
for n in 1 2 3; do perl -e 'alarm 150; exec @ARGV' boot/start-test-system.sh "$1" | tail -1 | tee /dev/stderr | grep -q "TEST SYSTEM UP" && break; perl -e 'alarm 8; exec @ARGV' ssh/t 'grep -q q78test /proc/cmdline' 2>/dev/null && break; done
for n in 1 2 3 4 5; do ssh/tools 2>/dev/null; perl -e 'alarm 70; exec @ARGV' ssh/t "$2" && exit 0; sleep 3; done; exit 1
