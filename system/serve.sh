#!/bin/bash
# serve.sh : fresh copy of the system image, served to the tablet in the background (KEEP=1 keeps the last copy)
cd "$(dirname "$0")"; pkill -f "disk.py test.img"; [ -n "$KEEP" ] && [ -s test.img ] || cp -c root.img test.img; nohup ${MTK:-$HOME/mtkclient}/.venv/bin/python disk.py test.img > disk.log 2>&1 &
