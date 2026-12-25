# runs in the container: copy the port into the 7.3 tree and compile only it
set -e; cd /s/linux; rm -rf drivers/misc/mediatek; mkdir -p drivers/misc/mediatek; cp -r /m/port/drivers/misc/mediatek/. drivers/misc/mediatek/
grep -q misc/mediatek/Kconfig drivers/misc/Kconfig || sed -i '/^endmenu/i source "drivers/misc/mediatek/Kconfig"' drivers/misc/Kconfig
grep -q '+= mediatek/' drivers/misc/Makefile || echo 'obj-y += mediatek/' >> drivers/misc/Makefile
sed -i 's/MT6735_TOPRGU_RST_NUM\t\t9/MT6735_TOPRGU_RST_NUM\t\t16/; /TOPRGU_CONN_RST/{/MCU/!{h;s/.*/#define MT6735_TOPRGU_CONN_MCU_RST\t12/;x;G}}' include/dt-bindings/reset/mediatek,mt6735-wdt.h; awk '!(/CONN_MCU_RST/ && seen++)' include/dt-bindings/reset/mediatek,mt6735-wdt.h > /tmp/w && cat /tmp/w > include/dt-bindings/reset/mediatek,mt6735-wdt.h
scripts/config -e WIRELESS -e NL80211_TESTMODE -e CFG80211 -e CFG80211_WEXT -e WLAN -e BT -e BT_BREDR -e BT_RFCOMM -e BT_RFCOMM_TTY -e BT_BNEP -e BT_HIDP -e BT_LE -e MTK_BTIF -e MTK_COMBO -e MTK_COMBO_CHIP_CONSYS_6735 -e MTK_COMBO_COMM -e MODULES -e MODULE_UNLOAD -m MTK_COMBO_WIFI -m MTK_COMBO_BT -m MTK_COMBO_BT_HCI -e CFG80211_CERTIFICATION_ONUS -d CFG80211_REQUIRE_SIGNED_REGDB
make -s ARCH=arm64 olddefconfig </dev/null; grep -E "MTK_COMBO|MTK_BTIF|CFG80211=|CONFIG_BT=" .config | grep -v "is not"
make -k -j12 ARCH=arm64 MTK_PLATFORM=mt6735 drivers/misc/mediatek/ > /m/build.log 2>&1 || true
grep -cE " error: " /m/build.log || true; grep -E "error: |fatal error" /m/build.log | sed 's/^.*mediatek\///' | sort | uniq -c | sort -rn | head -70
