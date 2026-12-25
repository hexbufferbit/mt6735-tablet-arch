# keep only what the tablet needs from its kernel tree, as pairs (public original, tablet version)
set -e; cd /k; rm -rf /u/port; mkdir -p /u/port/base /u/port/tablet
grep -vE '^(Documentation|MAINTAINERS)|drivers/gpu/drm/|drivers/misc/(Kconfig|Makefile)|grandpplte|doogee|dts/mediatek/Makefile|power/supply/Makefile|cpufreq/Makefile|sound/drivers|serial/Makefile' /tmp/sel > /tmp/s2; cat /tmp/s2
while read -r f; do [ -e base/$f ] && install -Dm644 base/$f /u/port/base/$f; install -Dm644 cur/$f /u/port/tablet/$f; done < /tmp/s2
for f in drivers/misc/Kconfig drivers/misc/Makefile drivers/tty/serial/Makefile arch/arm64/boot/dts/mediatek/Makefile; do diff -u base/$f cur/$f; done || true
grep -nE "DRM_MEDIATEK|DRM_PANEL_S|SIMPLEDRM|MTK_IOMMU|MTK_SMI|BTRFS|IKCONFIG|LOCALVERSION|CC_OPTIM|DEBUG_INFO|KALLSYMS" cur/.config
