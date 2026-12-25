#!/bin/bash
# rebuild.sh NAME : build the current tree again and pack NAME for a RAM boot
cd "$(dirname "$0")/.."; docker run --rm ${RW:+-e RW=1} -v q78src:/old:ro -v q78k:/s -v "$PWD/mainline":/m -v "$PWD/conn":/c -v "$PWD/kup":/u q78-kbuild3 bash /m/k/dbg/build.sh > kup/build.log 2>&1; grep -E "[Ee]rror:|screen marked|BUILD-OK" kup/build.log; grep -q BUILD-OK kup/build.log || exit 1
cd mainline/k; python3 -I zdbg.py out/mt6735m-newos-q78-smp.dtb out/$1 out/smp.bin >/dev/null && cd ../../boot && python3 -I mk64.py ../mainline/k/out/$1 k73_$1.img | tail -1
