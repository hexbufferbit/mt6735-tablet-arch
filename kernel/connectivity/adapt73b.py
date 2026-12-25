import re
D='port/drivers/misc/mediatek/';B=D+'connectivity/';S=B+'common/conn_soc/';L=B+'wlan/gen2/os/linux/'
def rd(p): return open(p,encoding='latin1').read()
def wr(p,s): open(p,'w',encoding='latin1').write(s)
def ed(p,*rs):
    s=rd(p)
    for a,b in rs:
        assert a in s,(p,a[:80]); s=s.replace(a,b)
    wr(p,s)
ed(S+'linux/pub/osal.c',('return strncpy(dst, src, len);','strscpy_pad(dst, src, len);\n	return dst;'))
ed(D+'btif/common/mtk_btif_exp.c',('strncpy(p_new_user->u_name, p_owner, sizeof(p_new_user->u_name) - 1);','strscpy(p_new_user->u_name, p_owner, sizeof(p_new_user->u_name));'))
p=D+'btif/common/mtk_btif.c'
s=rd(p);s=s.replace('static int mtk_btif_remove(','static void mtk_btif_remove(')
s=s.replace('	g_btif[0].private_data = NULL;\n	return 0;','	g_btif[0].private_data = NULL;').replace('GFP_DMA | GFP_DMA32','GFP_KERNEL');wr(p,s)
# the screen-blank notifier no longer exists; it only pre-powered the chip
p=S+'linux/pri/wmt_dev.c';s=rd(p)
a=s.index('static struct notifier_block wmt_fb_notifier;');b=s.index('#endif',a);s=s[:a]+s[b:]
a=s.index('	wmt_fb_notifier.notifier_call');b=s.index('#endif',a);s=s[:a]+s[b:]
s=s.replace('	fb_unregister_client(&wmt_fb_notifier);\n','');wr(p,s)
hw=S+'mt6735/mtk_wcn_consys_hw.c'
ed(hw,('int reserve_memory_consys_fn(struct reserved_mem *rmem)','static int reserve_memory_consys_fn(unsigned long node, struct reserved_mem *rmem)'),
 ('RESERVEDMEM_OF_DECLARE(reserve_memory_test, "mediatek,consys-reserve-memory", reserve_memory_consys_fn);','static const struct reserved_mem_ops consys_mem_ops = {\n	.node_init = reserve_memory_consys_fn,\n};\nRESERVEDMEM_OF_DECLARE(reserve_memory_test, "mediatek,consys-reserve-memory", &consys_mem_ops);'),
 ('CONSYS_REG_READ(conn_reg.topckgen_base + CONSYS_EMI_MAPPING_OFFSET) | addrPhy);','(CONSYS_REG_READ(conn_reg.topckgen_base + CONSYS_EMI_MAPPING_OFFSET) & ~0x1fff) | addrPhy);'))
# board settings (the tablet's own WMT_SOC.cfg): needed before any filesystem is mounted
p=S+'core/wmt_conf.c';s=rd(p)
a=s.index('INT32 wmt_conf_read_file(VOID)');b=s.index('P_WMT_GEN_CONF wmt_conf_get_cfg(VOID)')
s=s[:a]+'''INT32 wmt_conf_read_file(VOID)
{
	static const char cfg[] = "coex_wmt_ant_mode=1\\nwmt_gps_lna_pin=0\\nwmt_gps_lna_enable=0\\nco_clock_flag=3\\n";

	osal_memset(&gDevWmt.rWmtGenConf, 0, osal_sizeof(gDevWmt.rWmtGenConf));
	if (wmt_conf_parse(&gDevWmt, (const PINT8)cfg, sizeof(cfg) - 1))
		return -1;
	gDevWmt.rWmtGenConf.cfgExist = 1;
	return 0;
}

'''+s[b:];wr(p,s)
p=S+'linux/pub/stp_chrdev_bt.c'
ed(p,('	skb_queue_head_init(&mtk_hci.txq);\n	INIT_WORK(&mtk_hci.work, mtk_bt_hci_work);\n',''),
 ('	hci_err = hci_register_dev(','	skb_queue_head_init(&mtk_hci.txq);\n	INIT_WORK(&mtk_hci.work, mtk_bt_hci_work);\n\n	hci_err = hci_register_dev('))
s=rd(L+'hif/ahb/ahb.c')
s=re.sub(r'static int __exit HifAhbPltmRemove','static void HifAhbPltmRemove',s).replace('.remove = __exit_p(HifAhbPltmRemove)','.remove = HifAhbPltmRemove')
a=s.index('static void HifAhbPltmRemove(IN struct platform_device *PDev)\n{');b=s.index('\n}',a)
s=s[:a]+s[a:b].replace('\n	return 0;','')+s[b:];wr(L+'hif/ahb/ahb.c',s)
# calibration: read-only, through the firmware loader
p=L+'platform.c';s=rd(p)
a=s.index('static int nvram_read(char *filename');b=s.index('\n}\n',a)+3
s=s[:a]+'''static int nvram_read(char *filename, char *buf, ssize_t len, int offset)
{
	const struct firmware *fw;
	int ret = -1;

	if (request_firmware(&fw, filename, wmt_plat_get_device()))
		return -1;
	if (offset >= 0 && offset + len <= fw->size) {
		memcpy(buf, fw->data + offset, len);
		ret = len;
	}
	release_firmware(fw);
	return ret;
}
'''+s[b:]
a=s.index('static int nvram_write(char *filename');b=s.index('\n}\n',a)+3
s=s[:a]+'''static int nvram_write(char *filename, char *buf, ssize_t len, int offset)
{
	return -EROFS;	/* never touch the factory calibration */
}
'''+s[b:]
s=s.replace('"/etc/firmware/nvram/WIFI"','"mediatek/mt6735/WIFI_NVRAM"').replace('"/etc/firmware/nvram/WIFI_CUSTOM"','"mediatek/mt6735/WIFI_NVRAM_CUSTOM"').replace('#include <linux/uaccess.h>','#include <linux/uaccess.h>\n#include <linux/firmware.h>\nextern struct device *wmt_plat_get_device(void);',1)
wr(p,s)
