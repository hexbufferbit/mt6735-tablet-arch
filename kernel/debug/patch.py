p='/s/linux/drivers/soc/mediatek/mtk-pmic-wrap.c'; s=open(p).read(); a=s.index('pwrap_mt6735m = {'); b=s.index('};',a); blk=s[a:b]
n=blk.replace('.int_en_all = GENMASK(31, 0)','.int_en_all = ~(u32)(BIT(31) | BIT(1))'); s=s[:a]+n+s[b:]; open(p,'w').write(s); print('pwrap patched' if n!=blk else 'pwrap already patched')
p='/s/linux/drivers/input/touchscreen/silead.c'; s=open(p).read(); old='''	error = i2c_smbus_write_byte_data(client, SILEAD_REG_RESET,
					  SILEAD_CMD_RESET);
	if (error)
'''
new='''	error = i2c_smbus_write_byte_data(client, SILEAD_REG_RESET,
					  SILEAD_CMD_RESET);
	/* Some chips reset at once and do not acknowledge this last byte */
	if (error && error != -ENXIO)
'''
print('silead resets patched:',s.count(old)); open(p,'w').write(s.replace(old,new))

# internal storage stays read-only unless mmc_block.q78_rw=1
p='/s/linux/drivers/mmc/core/block.c'; s=open(p).read()
if 'q78_rw' not in s:
    a='module_param(perdev_minors, int, 0444);\n'; b='md->read_only = mmc_blk_readonly(card);'
    assert a in s and b in s
    s=s.replace(a,a+'static bool q78_rw;\nmodule_param(q78_rw, bool, 0444);\n').replace(b,'md->read_only = !q78_rw || mmc_blk_readonly(card);'); open(p,'w').write(s); print('mmc read-only guard added')

p='/s/linux/drivers/regulator/mt6328-regulator.c'; s=open(p).read(); o='MT6328_VPROC_CON9,\n\t\t    MT6328_VPA_CON11'
if o in s: open(p,'w').write(s.replace(o,'MT6328_VPROC_CON9,\n\t\t    MT6328_VPROC_CON11')); print('vproc register fixed')

# a newly queued OUT request must read the packet already waiting in the FIFO, not flush it
p='/s/linux/drivers/usb/musb/musb_gadget.c'; s=open(p).read()
o='''		csr = musb_readw(epio, MUSB_RXCSR);
		csr |= MUSB_RXCSR_FLUSHFIFO | MUSB_RXCSR_P_WZC_BITS;
		musb_writew(epio, MUSB_RXCSR, csr);
		musb_writew(epio, MUSB_RXCSR, csr);
	}
}
'''
a=s.index('void musb_ep_restart('); 
if o in s[a:a+900]:
    t=s[a:].replace(o,'		rxstate(musb, req);\n	}\n}\n',1).replace('	u16 csr;\n	void __iomem *epio = req->ep->hw_ep->regs;\n\n','',1); open(p,'w').write(s[:a]+t); print('musb restart fixed')

# the panel is the tablet's own screen: desktops rotate it, and turn touches with it, only if it says so
import glob
for p in glob.glob('/s/linux/drivers/gpu/drm/*/simpledrm.c'):
    s=open(p).read()
    if 'DRM_MODE_CONNECTOR_Unknown' in s: open(p,'w').write(s.replace('DRM_MODE_CONNECTOR_Unknown','DRM_MODE_CONNECTOR_DSI')); print('screen marked as built in')
    else: assert 'DRM_MODE_CONNECTOR_DSI' in s

# the clock that keeps running while the tablet is off: same block as in the MT6323, other address
p='/s/linux/drivers/mfd/mt6397-core.c'; s=open(p).read()
if 'mt6328_rtc_resources' not in s:
    a='static const struct resource mt6328_pwrc_resources[] = {'; b='static const struct mfd_cell mt6328_devs[] = {\n\t{\n'
    if a in s and b in s:
        s=s.replace(a,'static const struct resource mt6328_rtc_resources[] = {\n\tDEFINE_RES_MEM(MT6328_PWRC_BASE, 0x40),\n\tDEFINE_RES_IRQ(MT6328_IRQ_STATUS_RTC),\n};\n\n'+a)
        s=s.replace(b,b+'\t\t.name = "mt6328-rtc",\n\t\t.num_resources = ARRAY_SIZE(mt6328_rtc_resources),\n\t\t.resources = mt6328_rtc_resources,\n\t\t.of_compatible = "mediatek,mt6328-rtc",\n\t}, {\n'); open(p,'w').write(s); print('clock added')
    else: print('NOTE: clock not added, mt6397-core.c changed')

# screen off = light off and picture engine stopped (drv/q78-panel.c)
for p in glob.glob('/s/linux/drivers/gpu/drm/*/simpledrm.c'):
    s=open(p).read()
    if 'q78_panel_set' in s: continue
    a='static const struct drm_encoder_funcs simpledrm_encoder_funcs = {'; b='	encoder->possible_crtcs = drm_crtc_mask(crtc);\n'
    assert a in s and b in s
    s=s.replace(a,"""void q78_panel_set(bool on);
static void simpledrm_encoder_enable(struct drm_encoder *encoder) { q78_panel_set(true); }
static void simpledrm_encoder_disable(struct drm_encoder *encoder) { q78_panel_set(false); }
static const struct drm_encoder_helper_funcs simpledrm_encoder_helper_funcs = {
	.enable = simpledrm_encoder_enable,
	.disable = simpledrm_encoder_disable,
};

"""+a).replace(b,b+'	drm_encoder_helper_add(encoder, &simpledrm_encoder_helper_funcs);\n')
    if 'drm_modeset_helper_vtables.h' not in s: s=s.replace('#include <drm/drm_drv.h>\n','#include <drm/drm_drv.h>\n#include <drm/drm_modeset_helper_vtables.h>\n')
    open(p,'w').write(s); print('screen off hook added')

# test start (boot/mktest.sh): the system's disk is behind the cable, so practising sleep must not take the cable away
p='/s/linux/drivers/usb/musb/musb_core.c'; s=open(p).read()
if 'q78test' not in s:
    a='static int musb_suspend(struct device *dev)\n{\n'; b='static int musb_resume(struct device *dev)\n{\n'
    assert a in s and b in s
    for f in (a,b):
        i=s.index(f)+len(f); j=s.index('\n\n',i); s=s[:j]+'\n\n\tif (strstr(saved_command_line, "q78test"))\n\t\treturn 0;'+s[j:]
    s=s.replace('#include <linux/module.h>','#include <linux/module.h>\n#include <linux/init.h>\n#include <linux/string.h>',1); open(p,'w').write(s); print('musb stays up in tests')

# the program behind the test system's disk keeps running while everything else is stopped for sleep (not present on the installed system)
p='/s/linux/kernel/freezer.c'; s=open(p).read()
if 'usbdisk' not in s:
    a='bool freezing_slow_path(struct task_struct *p)\n{\n'; assert a in s
    s=s.replace(a,a+'\tif (!strcmp(p->comm, "usbdisk") && strstr(saved_command_line, "q78test"))\n\t\treturn false;\n\n')
    s=s.replace('#include <linux/freezer.h>','#include <linux/freezer.h>\n#include <linux/init.h>\n#include <linux/string.h>',1); open(p,'w').write(s); print('test disk exempt from freezing')

p='/s/linux/drivers/usb/musb/musb_core.c'; s=open(p).read()
if 'disable_irq(musb' not in s:
    t='\tif (strstr(saved_command_line, "q78test"))\n\t\treturn 0;'; assert s.count(t)==2
    i=s.index(t); s=s[:i]+t.replace('return 0;','return disable_irq_wake(dev_to_musb(dev)->nIrq), 0;')+s[i+len(t):]
    s=s.replace(t,t.replace('return 0;','return enable_irq_wake(dev_to_musb(dev)->nIrq), 0;')); s+='/* disable_irq(musb: done */\n'; open(p,'w').write(s); print('cable does not wake the test system')

# deep sleep takes the power of the USB block: the interrupt switches and the PHY must be set up again, or the cable stays dead after waking
p='/s/linux/drivers/usb/musb/mediatek.c'; s=open(p).read()
if 'mtk_musb_sleep' not in s:
    a='#ifdef CONFIG_OF\nstatic const struct of_device_id mtk_musb_match'; b='\t\t   .name = "musb-mtk",\n'; assert a in s and b in s
    s=s.replace(a,"""static int mtk_musb_sleep(struct device *dev)
{
	struct mtk_glue *glue = dev_get_drvdata(dev);

	if (strstr(saved_command_line, "q78test") || glue->role == USB_ROLE_NONE)
		return 0;
	phy_power_off(glue->phy);
	return phy_exit(glue->phy);
}

static int mtk_musb_wake(struct device *dev)
{
	struct mtk_glue *glue = dev_get_drvdata(dev);
	struct musb *musb = platform_get_drvdata(glue->musb_pdev);
	int ret;

	if (!musb || strstr(saved_command_line, "q78test") || glue->role == USB_ROLE_NONE)
		return 0;
	ret = phy_init(glue->phy) ?: phy_power_on(glue->phy);
	if (ret)
		return ret;
	phy_set_mode(glue->phy, glue->phy_mode);
	musb_writew(musb->mregs, MUSB_TXTOGEN, MTK_TOGGLE_EN);
	musb_writew(musb->mregs, MUSB_RXTOGEN, MTK_TOGGLE_EN);
#if defined(CONFIG_USB_INVENTRA_DMA)
	musb_writel(musb->mregs, MUSB_HSDMA_INTR, DMA_INTR_STATUS_MSK | DMA_INTR_UNMASK_SET_MSK);
#endif
	musb_writel(musb->mregs, USB_L1INTM, TX_INT_STATUS | RX_INT_STATUS | USBCOM_INT_STATUS | DMA_INT_STATUS);
	dev_info(dev, "q78: cable set up again after sleep\\n");
	return 0;
}
static DEFINE_SIMPLE_DEV_PM_OPS(mtk_musb_pm, mtk_musb_sleep, mtk_musb_wake);

"""+a,1).replace(b,b+'\t\t   .pm = pm_sleep_ptr(&mtk_musb_pm),\n',1)
    i=s.index('#include <linux/module.h>'); s=s[:i]+'#include <linux/init.h>\n#include <linux/string.h>\n'+s[i:]; open(p,'w').write(s); print('cable survives deep sleep')

# the clock's alarm is interrupt bit 9 of the MT6328; bit 8 does not exist (checked on the chip)
p='/s/linux/include/linux/mfd/mt6328/core.h'; s=open(p).read()
if '\tMT6328_IRQ_STATUS_RTC,' in s: open(p,'w').write(s.replace('\tMT6328_IRQ_STATUS_RTC,','\tMT6328_IRQ_STATUS_RTC = 9,')); print('alarm bit fixed')

# cores 1-3 can be switched off and on again (sleep needs that): first start by the start code, later ones through the firmware + drv/q78-spm.c
p='/s/linux/arch/arm64/kernel/smp_spin_table.c'; s=open(p).read()
if 'q78_cpu_power' not in s:
    a='static int smp_spin_table_cpu_boot(unsigned int cpu)\n{\n'; b='\t.cpu_boot\t= smp_spin_table_cpu_boot,\n'; assert a in s and b in s
    s=s.replace(a,"""int q78_cpu_power(unsigned int cpu, bool on);
#ifdef CONFIG_HOTPLUG_CPU
static bool q78_was_off[NR_CPUS];
static bool q78_can_disable(unsigned int cpu) { return cpu && of_machine_is_compatible("newos,q78"); }
static int q78_disable(unsigned int cpu) { return 0; }
static void q78_die(unsigned int cpu)
{
	struct arm_smccc_res r;

	arm_smccc_smc(0x84000002, 0x10000, 0, 0, 0, 0, 0, 0, &r);
}
static int q78_kill(unsigned int cpu)
{
	int e = q78_cpu_power(cpu, false);

	if (!e)
		q78_was_off[cpu] = true;
	return e;
}
static int q78_boot_again(unsigned int cpu)
{
	struct arm_smccc_res r;

	arm_smccc_smc(0x84000003, cpu_logical_map(cpu), __pa_symbol(secondary_entry), 0, 0, 0, 0, 0, &r);
	if (r.a0)
		pr_err("q78: firmware does not start core %u: %ld\\n", cpu, (long)r.a0);
	return r.a0 ? -EIO : q78_cpu_power(cpu, true);
}
#endif

"""+a+"""#ifdef CONFIG_HOTPLUG_CPU
	if (q78_was_off[cpu])
		return q78_boot_again(cpu);
#endif
""").replace(b,b+"""#ifdef CONFIG_HOTPLUG_CPU
	.cpu_can_disable = q78_can_disable,
	.cpu_disable	= q78_disable,
	.cpu_die	= q78_die,
	.cpu_kill	= q78_kill,
#endif
""")
    s=s.replace('#include <linux/smp.h>','#include <linux/arm-smccc.h>\n#include <linux/smp.h>',1); assert 'arm-smccc.h' in s; open(p,'w').write(s); print('cores can be switched off')

# pictures without copying: the screen reads the desktop's own buffer, changed between two frames (simpledrm copied each one: 25 pictures/s)
for p in glob.glob('/s/linux/drivers/gpu/drm/*/simpledrm.c'):
    s=open(p).read()
    if 'q78_flip' in s: continue
    def sub(a,b):
        global s
        assert s.count(a)==1,a; s=s.replace(a,b)
    a=s.index('static const struct drm_plane_helper_funcs simpledrm_primary_plane_helper_funcs'); e=s.index('void q78_panel_set(bool on);')
    s=s[:a]+r"""/* NewOS Q78: MT6735M overlay engine, layer 0, as the boot loader left it; only the address of the picture changes */
#define Q78_INTEN	0x04
#define Q78_INTSTA	0x08	/* write 0 to clear; bit 1: the whole picture has been read */
#define Q78_L0_CON	0x30
#define Q78_L0_ADDR	0xf40
static struct {
	void __iomem *ovl;
	struct drm_crtc *crtc;
	struct drm_pending_vblank_event *event;
	dma_addr_t boot;
	u32 next;
	spinlock_t lock;
} q78_flip;

static irqreturn_t q78_flip_irq(int irq, void *data)
{
	u32 st = readl(q78_flip.ovl + Q78_INTSTA);

	if (!st)
		return IRQ_NONE;
	writel(0, q78_flip.ovl + Q78_INTSTA);
	if (!(st & 2) || !q78_flip.crtc)
		return IRQ_HANDLED;
	spin_lock(&q78_flip.lock);
	if (q78_flip.next)
		writel(q78_flip.next, q78_flip.ovl + Q78_L0_ADDR);
	q78_flip.next = 0;
	spin_unlock(&q78_flip.lock);
	drm_crtc_handle_vblank(q78_flip.crtc);
	spin_lock(&q78_flip.crtc->dev->event_lock);
	if (q78_flip.event) {
		drm_crtc_send_vblank_event(q78_flip.crtc, q78_flip.event);
		q78_flip.event = NULL;
		drm_crtc_vblank_put(q78_flip.crtc);
	}
	spin_unlock(&q78_flip.crtc->dev->event_lock);
	return IRQ_HANDLED;
}

static int q78_plane_check(struct drm_plane *plane, struct drm_atomic_commit *state)
{
	struct drm_plane_state *ps = drm_atomic_get_new_plane_state(state, plane);
	struct drm_crtc_state *cs = ps->crtc ? drm_atomic_get_new_crtc_state(state, ps->crtc) : NULL;
	struct drm_sysfb_device *sysfb = to_drm_sysfb_device(plane->dev);
	int ret = drm_atomic_helper_check_plane_state(ps, cs, DRM_PLANE_NO_SCALING, DRM_PLANE_NO_SCALING, false, false);

	if (ret || !ps->visible)
		return ret;
	return ps->fb->pitches[0] == sysfb->fb_pitch ? 0 : -EINVAL;
}

static void q78_plane_update(struct drm_plane *plane, struct drm_atomic_commit *state)
{
	struct drm_plane_state *ps = drm_atomic_get_new_plane_state(state, plane);
	unsigned long flags;

	if (!ps->fb || !ps->visible)
		return;
	spin_lock_irqsave(&q78_flip.lock, flags);
	q78_flip.next = drm_fb_dma_get_gem_addr(ps->fb, ps, 0);
	spin_unlock_irqrestore(&q78_flip.lock, flags);
}

static void q78_now(u32 addr)
{
	unsigned long flags;

	spin_lock_irqsave(&q78_flip.lock, flags);
	if (addr || q78_flip.next)
		writel(addr ?: q78_flip.next, q78_flip.ovl + Q78_L0_ADDR);
	q78_flip.next = 0;
	spin_unlock_irqrestore(&q78_flip.lock, flags);
}

static void q78_crtc_flush(struct drm_crtc *crtc, struct drm_atomic_commit *state)
{
	struct drm_pending_vblank_event *event = crtc->state->event;
	unsigned long flags;

	if (drm_crtc_vblank_get(crtc)) {	/* being switched on: no frames counted yet */
		q78_now(0);
		return;				/* the event goes out from enable */
	}
	crtc->state->event = NULL;
	spin_lock_irqsave(&crtc->dev->event_lock, flags);
	if (event && !q78_flip.event) {
		q78_flip.event = event;		/* keeps the count held until it is sent */
		event = NULL;
		spin_unlock_irqrestore(&crtc->dev->event_lock, flags);
		return;
	}
	if (event)
		drm_crtc_send_vblank_event(crtc, event);
	spin_unlock_irqrestore(&crtc->dev->event_lock, flags);
	drm_crtc_vblank_put(crtc);
}

static void q78_send(struct drm_crtc *crtc)
{
	unsigned long flags;

	spin_lock_irqsave(&crtc->dev->event_lock, flags);
	if (crtc->state->event)
		drm_crtc_send_vblank_event(crtc, crtc->state->event);
	crtc->state->event = NULL;
	spin_unlock_irqrestore(&crtc->dev->event_lock, flags);
}

static void q78_crtc_enable(struct drm_crtc *crtc, struct drm_atomic_commit *state)
{
	writel(readl(q78_flip.ovl + Q78_L0_CON) & ~BIT(8), q78_flip.ovl + Q78_L0_CON);	/* the desktop leaves the alpha byte undefined */
	drm_crtc_vblank_on(crtc);
	q78_send(crtc);
}

static void q78_crtc_disable(struct drm_crtc *crtc, struct drm_atomic_commit *state)
{
	drm_crtc_vblank_off(crtc);
	q78_now(q78_flip.boot);		/* the engine keeps reading: give it memory that stays */
	q78_send(crtc);
}

static int q78_vblank_on(struct drm_crtc *crtc) { writel(0, q78_flip.ovl + Q78_INTSTA); writel(2, q78_flip.ovl + Q78_INTEN); return 0; }
static void q78_vblank_off(struct drm_crtc *crtc) { writel(0, q78_flip.ovl + Q78_INTEN); }

static const struct drm_plane_helper_funcs simpledrm_primary_plane_helper_funcs = {
	.prepare_fb = drm_gem_plane_helper_prepare_fb,	/* waits for the graphics chip to finish the picture */
	.atomic_check = q78_plane_check,
	.atomic_update = q78_plane_update,
};

static const struct drm_plane_funcs simpledrm_primary_plane_funcs = {
	.update_plane = drm_atomic_helper_update_plane,
	.disable_plane = drm_atomic_helper_disable_plane,
	.atomic_create_state = drm_atomic_helper_plane_create_state,
	.atomic_duplicate_state = drm_atomic_helper_plane_duplicate_state,
	.atomic_destroy_state = drm_atomic_helper_plane_destroy_state,
	.destroy = drm_plane_cleanup,
};

static const struct drm_crtc_helper_funcs simpledrm_crtc_helper_funcs = {
	DRM_SYSFB_CRTC_HELPER_FUNCS,
	.atomic_flush = q78_crtc_flush,
	.atomic_enable = q78_crtc_enable,
	.atomic_disable = q78_crtc_disable,
};

static const struct drm_crtc_funcs simpledrm_crtc_funcs = {
	DRM_SYSFB_CRTC_FUNCS,
	.enable_vblank = q78_vblank_on,
	.disable_vblank = q78_vblank_off,
	.destroy = drm_crtc_cleanup,
};

"""+s[e:]
    sub('	drm_mode_config_reset(dev);\n\n	return sdev;',r"""	q78_flip.ovl = devm_ioremap(&pdev->dev, 0x14007000, 0x1000);
	if (!q78_flip.ovl || !mem)
		return ERR_PTR(-ENOMEM);
	q78_flip.boot = mem->start;
	spin_lock_init(&q78_flip.lock);
	writel(0, q78_flip.ovl + Q78_INTEN);
	q78_flip.crtc = crtc;
	ret = platform_get_irq(pdev, 0);
	if (ret > 0)
		ret = devm_request_irq(&pdev->dev, ret, q78_flip_irq, 0, "q78-screen", dev);
	if (!ret)
		ret = drm_vblank_init(dev, 1);
	if (ret)
		return ERR_PTR(ret);

	drm_mode_config_reset(dev);

	return sdev;""")
    sub('DRM_GEM_SHMEM_DRIVER_OPS','DRM_GEM_DMA_DRIVER_OPS_VMAP'); sub('DRM_FBDEV_SHMEM_DRIVER_OPS','DRM_FBDEV_DMA_DRIVER_OPS')
    sub('	struct drm_device *dev;\n	int ret;\n\n	sdev = simpledrm_device_create(','	struct drm_device *dev;\n	int ret;\n\n	if (!q78_go)		/* tests: simpledrm.go=0, then switch it on by hand */\n		return -ENODEV;\n	sdev = simpledrm_device_create(')
    sub('static int simpledrm_probe(','static bool q78_go = true;\nmodule_param_named(go, q78_go, bool, 0644);\n\nstatic int simpledrm_probe(')
    s=s.replace('#include <drm/drm_drv.h>\n','#include <drm/drm_drv.h>\n#include <linux/interrupt.h>\n#include <drm/drm_fb_dma_helper.h>\n#include <drm/drm_fbdev_dma.h>\n#include <drm/drm_gem_dma_helper.h>\n#include <drm/drm_vblank.h>\n',1)
    open(p,'w').write(s); k=p.rsplit('/',1)[0]+'/Kconfig'; t=open(k).read(); i=t.index('config DRM_SIMPLEDRM'); j=t.index('select DRM_GEM_SHMEM_HELPER',i)
    open(k,'w').write(t[:j]+'select DRM_GEM_DMA_HELPER\n	'+t[j:]); print('screen without copying')

# touch after sleep: the quick wake-up of the touch chip sometimes fails, and then the tablet had no touch at all until a restart.
# Then do what start-up does (power off and on, whole firmware), several times if need be.
p='/s/linux/drivers/input/touchscreen/silead.c'; s=open(p).read()
if 'q78_wake_again' not in s:
    a='''		dev_err(dev, "Resume error, status: 0x%02x\\n", status);
		return -ENODEV;
	}

	enable_irq(client->irq);
'''; assert s.count(a)==1
    i=s.index('static int silead_ts_resume(struct device *dev)'); j=s.index(' retry:\n',i); k=s.index(a,i); body=s[j:k]
    s=s[:j]+body.replace('		return error;','		goto q78_wake_again;').replace('			return error;','			goto q78_wake_again;')+'''		goto q78_wake_again;
	}

	enable_irq(client->irq);
	return 0;

q78_wake_again:
	for (status = 1; status <= 5; status++) {
		silead_ts_set_power(client, SILEAD_POWER_OFF);
		msleep(50 * status);
		error = silead_ts_setup(client);
		dev_info(dev, "whole start after sleep, try %d: %d\\n", status, error);
		if (!error)
			break;
	}
	enable_irq(client->irq);
	return error;
}
'''+s[s.index('\nstatic DEFINE_SIMPLE_DEV_PM_OPS(silead_ts_pm'):]
    open(p,'w').write(s); print('touch wakes up reliably')
