#!/bin/bash
# all.sh BUILDNO : system packages and test image, with the newest kernel package from kup/out
cd "$(dirname "$0")/.."; [ -s "kup/out/$(cat kup/out/latest)" ] || { echo "no kernel package: run kup/q78-kernel-update"; exit 1; }
docker rm -f q78r3 >/dev/null 2>&1; docker run --rm --name q78r3 --privileged --platform linux/arm64 -v q78root:/r -v "$PWD":/h alpine:3.22 sh -c "apk add -q bash; bash /h/a64/root3.sh $1" > a64/root3.log 2>&1; tail -1 a64/root3.log; grep -q "ROOT3 OK" a64/root3.log || { tail -15 a64/root3.log; exit 1; }
docker run --rm --privileged --platform linux/arm64 -v q78root:/r:ro -v "$PWD":/h alpine:3.22 sh /h/a64/image.sh
