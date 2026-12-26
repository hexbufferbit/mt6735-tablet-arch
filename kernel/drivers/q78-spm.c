// SPDX-License-Identifier: GPL-2.0
/* NewOS Q78: real sleep on the MT6735M.
 * The other cores are switched off, the last one hands over to the chip's small power controller (SPM), which stops the
 * memory, clocks and the core's supply and brings them back when a key is pressed. Sequence after MediaTek's GPL kernel. */
#include <linux/arm-smccc.h>
#include <linux/clk.h>
#include <linux/cpu.h>
#include <linux/delay.h>
#include <linux/dma-mapping.h>
#include <linux/interrupt.h>
#include <linux/io.h>
#include <linux/iopoll.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/of_address.h>
#include <linux/of_irq.h>
#include <linux/of_platform.h>
#include <linux/platform_device.h>
#include <linux/regmap.h>
#include <linux/suspend.h>
#include <linux/timekeeping.h>
#include <asm/cpuidle.h>
#include <asm/suspend.h>
#include <asm/sysreg.h>
#include "q78-spm-code.h"

#define KEY		(0xb16u << 16)
#define PSCI_SUSPEND	0x84000001
#define NCPU		4

static void __iomem *spm, *pwrap, *gicd, *biu, *wdt, *mcu, *infra;
static struct regmap *pmic;
static dma_addr_t code_pa;
static unsigned int vcore;
static int irq;

/* 0 = everything off, as the vendor sleeps; the default is changed only after each step was tried on the tablet */
static uint flags = 0x200200;	/* bit 9: the core supply is lowered, not cut; with it cut the tablet did not come back */
module_param(flags, uint, 0644);
MODULE_PARM_DESC(flags, "bit0 core stays on, bit1 bus stays on, bit2 memory interface stays on, bit21 address of the second memory rank");
static uint seconds;
module_param(seconds, uint, 0644);
MODULE_PARM_DESC(seconds, "wake up by itself after this time (0 = never)");
static uint sources = BIT(2) | BIT(5);	/* keypad, outside interrupts (power key) */
module_param(sources, uint, 0644);
static uint guard;
module_param(guard, uint, 0644);
MODULE_PARM_DESC(guard, "tests: restart the tablet if it is not awake again after this many seconds (at most 30)");
static uint backup;
module_param(backup, uint, 0644);
MODULE_PARM_DESC(backup, "tests: the core's own timer wakes it after this many seconds (only while the core stays on)");
static uint stage = 9;
module_param(stage, uint, 0644);
MODULE_PARM_DESC(stage, "tests: 1 wait only, 2 also stop the other interrupts, 3 also load the controller, 4 also run it for a second without waiting, 9 all");
static bool plain;
module_param(plain, bool, 0644);
MODULE_PARM_DESC(plain, "only wait for an interrupt, without the power controller");

static u32 rd(u32 r) { return readl(spm + r); }
static void wr(u32 r, u32 v) { writel(v, spm + r); }
static void set(u32 r, u32 b) { wr(r, rd(r) | b); }
static void clr(u32 r, u32 b) { wr(r, rd(r) & ~b); }

/* ---- cores 1-3: called by arch/arm64/kernel/smp_spin_table.c */
static const u32 cpu_con[NCPU] = { 0x200, 0x218, 0x21c, 0x220 }, cpu_l1[NCPU] = { 0x25c, 0x264, 0x26c, 0x274 };

int q78_cpu_power(unsigned int cpu, bool on);
int q78_cpu_power(unsigned int cpu, bool on)
{
	u32 c, l, sta, v;

	if (!spm || !cpu || cpu >= NCPU)
		return -ENODEV;
	c = cpu_con[cpu]; l = cpu_l1[cpu]; sta = BIT(13 - cpu);
	wr(0, KEY | 1);
	if (on) {
		set(c, BIT(2)); udelay(1); set(c, BIT(3));
		if (readl_poll_timeout_atomic(spm + 0x60c, v, v & sta, 1, 20000) || readl_poll_timeout_atomic(spm + 0x610, v, v & sta, 1, 20000))
			return -ETIMEDOUT;
		clr(c, BIT(1)); clr(l, BIT(0));
		if (readl_poll_timeout_atomic(spm + l, v, !(v & BIT(8)), 1, 20000))
			return -ETIMEDOUT;
		udelay(1); set(c, BIT(6)); clr(c, BIT(5)); clr(c, BIT(4)); set(c, BIT(0));
		return 0;
	}
	if (readl_poll_timeout_atomic(spm + 0x720, v, v & BIT(16 + cpu), 10, 200000))	/* it must be waiting in the firmware */
		return -ETIMEDOUT;
	set(c, BIT(1)); set(c, BIT(5)); clr(c, BIT(6)); set(l, BIT(0));
	if (readl_poll_timeout_atomic(spm + l, v, v & BIT(8), 1, 20000))
		return -ETIMEDOUT;
	clr(c, BIT(0)); set(c, BIT(4)); clr(c, BIT(2)); clr(c, BIT(3));
	if (readl_poll_timeout_atomic(spm + 0x60c, v, !(v & sta), 1, 20000) || readl_poll_timeout_atomic(spm + 0x610, v, !(v & sta), 1, 20000))
		return -ETIMEDOUT;
	return 0;
}

/* ---- the supply steps the SPM asks the PMIC wrapper for: [phase][step] = register, value */
#define UV(x) (((x) / 10 - 60000 + 624) / 625)
static const u16 supply[2][10][2] = {
	{ { 0x0618, UV(1212500) }, { 0x0618, UV(1181250) }, { 0x0618, UV(1150000) }, { 0x0618, UV(1112500) }, { 0x0618, UV(1081250) },
	  { 0x0618, UV(1050000) }, { 0x0618, UV(1250000) }, { 0x0a08, 2 }, { 0, 0 }, { 0x0a08, 0 } },
	{ { 0x0486, 1 }, { 0x0486, 0 }, { 0x0618, UV(1150000) }, { 0x0618, UV(1112500) }, { 0x0618, UV(1081250) },
	  { 0x0618, UV(1050000) }, { 0x0a40, 0 }, { 0x0a08, 2 }, { 0x0a40, 2 }, { 0x0a08, 0 } },
};
/* With bit 9 of the flags clear the SPM also cuts the core's supply; a restart of the chip cannot help then.
 * "keep" lets it take every step without really cutting: 1 the core, 2 its cache memory. The cut step then writes a register
 * that has no effect while awake (VPROC_VOSEL_ON), which shows whether the commands arrive. */
static uint keep = 3;
module_param(keep, uint, 0644);
static void supply_phase(int n)
{
	int i;

	for (i = 0; i < 10; i++) {
		writel(supply[n][i][0], pwrap + 0xe8 + 8 * i);
		writel(supply[n][i][1], pwrap + 0xec + 8 * i);
	}
	if (n && keep & 1) {
		writel(0x48c, pwrap + 0xe8 + 8);
		writel(0x33, pwrap + 0xec + 8);
	}
	if (n && keep & 2)
		writel(2, pwrap + 0xec + 8 * 6);
}

static const u32 vectors[8] = {
#define V(e, r, i, pc) ((pc) << 16 | (i) << 6 | (r) << 5 | (e))
	V(23, 1, 0, 0), V(28, 1, 0, 36), V(11, 1, 0, 72), V(12, 1, 0, 106), V(30, 1, 0, 161), V(31, 1, 0, 244), V(11, 1, 0, 432), V(12, 1, 0, 459),
};

static int spm_start(void)
{
	static const u16 vec[8] = { 0x340, 0x344, 0x348, 0x34c, 0x3d0, 0x3d4, 0x3d8, 0x3dc };
	u32 v; int i;

	set(0x400, BIT(4)); wr(0x100, 0); v = rd(0x100); wr(0x100, 99 - v);	/* time the 26 MHz clock needs */
	wr(0x310, KEY | BIT(15)); wr(0x310, KEY);
	if ((rd(0x3c4) & 0x3fffff) != 0x48490)
		return -EIO;
	wr(0x310, KEY | BIT(3));
	wr(0x314, KEY | BIT(12) | BIT(11) | BIT(10) | BIT(6) | BIT(3) | BIT(14));
	wr(0x318, code_pa); wr(0x31c, ARRAY_SIZE(q78_pcm) - 1);
	v = rd(0x310) & 0xffff & ~3; wr(0x310, v | KEY | BIT(1)); wr(0x310, v | KEY);
	wr(0x320, rd(0x10)); wr(0x358, BIT(16)); wr(0x358, 0);
	wr(0x320, rd(0x14)); wr(0x358, BIT(23)); wr(0x358, 0);
	for (i = 0; i < 8; i++)
		wr(vec[i], vectors[i]);
	/* who may keep the clocks: modem, radio, picture and 3D parts; all cores must be waiting */
	wr(0x608, (rd(0x608) & BIT(25)) | BIT(29) | BIT(23) | BIT(20) | BIT(19) | BIT(17) | BIT(16) | BIT(6) | BIT(4));
	wr(0xb0c, 0x1bc); wr(0xb68, 0x1f);
	for (i = 0; i < 8; i++)
		wr(0xf00 + 4 * i, i < 4);
	wr(0x35c, seconds ? seconds * 32768 : 0xffffffff - 30 * 32768);
	set(0x314, KEY | BIT(5));
	if (guard) {	/* the tablet's usual watchdog stands still when the bus is off: the controller has its own, which asks for a restart */
		wr(0x824, (seconds ? seconds + 10 : guard) * 32768);
		if (wdt) {
			writel((readl(wdt + 0x30) & 0xffffff) | 0x33000000 | BIT(1), wdt + 0x30);
			writel((readl(wdt + 0x34) & 0xffffff & ~BIT(1)) | 0x44000000, wdt + 0x34);
		}
		wr(0x314, KEY | (rd(0x314) & 0xffff & ~BIT(9)) | BIT(8));
	}
	wr(0x810, ~sources);
	wr(0x900, (rd(0x900) & BIT(2)) | 0xfe00);
	supply_phase(1);
	wr(0xb6c, (u32)supply[1][3][1] << 16 | supply[1][2][1]);
	wr(0xb60, 0);
	wr(0x354, ~0u); wr(0x320, 0);
	/* a core that stays on must keep its supply (bit 9), and the bus with it (bit 1) */
	wr(0xb08, flags & BIT(0) ? flags | BIT(1) | BIT(9) : flags); wr(0xb00, 0);
	set(0x400, BIT(5)); wr(0x358, BIT(0) | BIT(7));
	if (stage < 4)
		return 0;
	v = rd(0x310) & 0xffff & ~3; wr(0x310, v | KEY | BIT(0)); wr(0x310, v | KEY);
	return 0;
}

static void spm_stop(void)
{
	wr(0x358, 0); wr(0x814, 0);
	wr(0x310, KEY | BIT(15)); wr(0x310, KEY);	/* nothing may go on running behind our back */
	wr(0x314, KEY | (rd(0x314) & 0xffff & ~(BIT(5) | BIT(8))));
	wr(0x810, ~0u);
	wr(0x900, rd(0x900) | 0xff08); wr(0x904, BIT(3)); wr(0x3e4, 0xff);
}

static void watch(bool on)
{
	static u32 mode, len, r30, r34;
	static bool changed;

	if (on && guard && wdt) {
		mode = readl(wdt); len = readl(wdt + 4); r30 = readl(wdt + 0x30); r34 = readl(wdt + 0x34);
		changed = true;
		on = seconds <= 20;	/* it counts at most 30 s and goes on counting in sleep; the controller's own guards longer ones */
		if (on) {
			writel(min(guard, 30u) << 6 << 5 | 0x08, wdt + 4);
			writel(0x1971, wdt + 8);
		}
		writel((mode & 0xff & ~(BIT(0) | BIT(3) | BIT(6))) | 0x22000000 | BIT(2) | on, wdt);	/* restart at once; bit 2 restarts the PMIC too: the SPM may have cut the core's supply */
	} else if (!on && changed) {
		/* all as it was: with bit 2 left on, the next ordinary restart hangs, and with bit 0 off nothing ends the hang */
		changed = false;
		writel((r30 & 0xffffff) | 0x33000000, wdt + 0x30);
		writel((r34 & 0xffffff) | 0x44000000, wdt + 0x34);
		writel((len & ~0x1f) | 0x08, wdt + 4);
		writel(0x1971, wdt + 8);
		writel((mode & 0xff) | 0x22000000, wdt);
	}
}

static int go_down(unsigned long x)
{
	struct arm_smccc_res r;

	arm_smccc_smc(PSCI_SUSPEND, 0x1010000, __pa_symbol(cpu_resume), 0, 0, 0, 0, 0, &r);
	return r.a0 ? (int)r.a0 : -EAGAIN;	/* back here = an interrupt was already waiting */
}

static int q78_enter(suspend_state_t state)
{
	u32 on[32], w = (165 + 32) / 32, b = BIT((165 + 32) % 32), st[10]; int i, n, ret = 0; u64 t;

	watch(true);
	n = (readl(gicd + 4) & 31) + 1;
	for (i = 0; i < n; i++)
		on[i] = readl(gicd + 0x100 + 4 * i);
	pr_info("q78 sleep: stage %u\n", stage);
	if (!plain && stage > 1) {
		for (i = 0; i < n; i++)
			writel(i == w ? ~b : ~0u, gicd + 0x180 + 4 * i);
		pr_info("q78 sleep: going down, flags %#x, %u s, sources %#x\n", flags, seconds, sources);
		pr_info("q78 sleep: islands %#x, requests %#x, modem %#x\n", rd(0x60c), rd(0x3b4), infra ? readl(infra + 0x338) : 0);
		if (stage > 2)
			ret = spm_start();
		pr_info("q78 sleep: controller started %d, pc state %#x, waiting %#x\n", ret, rd(0x3c4), rd(0x720));
	}
	if (!ret && !plain && !(flags & BIT(0))) {
		ret = cpu_suspend(0, go_down);
		pr_info("q78 sleep: core is back, %d, L2 setting %#x\n", ret, readl(mcu));
		writel(readl(biu) | 0x103, biu);
	} else if (!ret) {
		if (backup) {
			write_sysreg(read_sysreg(cntfrq_el0) * backup, cntv_tval_el0); write_sysreg(1, cntv_ctl_el0); isb();
			writel(BIT(27), gicd + 0x100);
		}
		t = ktime_get_raw_fast_ns();
		if (stage == 4)
			mdelay(1000);
		else
			{ dsb(sy); wfi(); }
		pr_info("q78 sleep: waited %llu ms, waiting interrupts %#x %#x %#x %#x %#x %#x\n", (ktime_get_raw_fast_ns() - t) / 1000000,
			readl(gicd + 0x200), readl(gicd + 0x204), readl(gicd + 0x208), readl(gicd + 0x20c), readl(gicd + 0x210), readl(gicd + 0x214));
		if (backup)
			write_sysreg(0, cntv_ctl_el0);
	}
	if (!plain && stage > 1) {
		supply_phase(0);
		st[0] = rd(0x320); st[1] = rd(0xb14); st[2] = rd(0x910); st[3] = rd(0x918); st[4] = rd(0x360);
		st[5] = rd(0x3b4); st[6] = rd(0x920); st[7] = rd(0xb18); st[8] = rd(0xb68); st[9] = rd(0x904);
		spm_stop();
		for (i = 0; i < n; i++)
			writel(on[i], gicd + 0x100 + 4 * i);
		pr_info("q78 sleep: ret %d, %u ms, assert %u, r12 %#x raw %#x misc %#x r13 %#x idle %#x debug %#x event %#x isr %#x\n",
			ret, st[4] / 33, st[0], st[1], st[2], st[3], st[5], st[6], st[7], st[8], st[9]);
	}
	watch(false);
	return ret == -EAGAIN ? 0 : ret;
}

/* The PMIC (MT6328) as the vendor kernel sets it up, only while asleep: afterwards every register gets its old value back,
 * because the regulator driver picks its voltage registers by what it found at the start.
 * Group 1: the "power good" guard switches the whole tablet off when the core's supply goes away, so it must not look at it.
 * Group 2: the supplies go to their low sleep voltage by the SRCLKENA line. Group 4: the 26 MHz crystal's supply too. */
static uint pmicset = 7;
module_param(pmicset, uint, 0644);
MODULE_PARM_DESC(pmicset, "PMIC settings used for sleep: 1 power-good guard off, 2 supplies to sleep voltage, 4 crystal off");
#define COPY 0x8000	/* take the value from this register: the running voltage, before the switch to the other register */
static struct { u16 set, reg, mask, val, old; } ps[] = {
	{ 1, 0x00a, 0x0801, 0x0801 }, { 1, 0x00e, 0x0801, 0x0801 }, { 1, 0x010, 0x0020, 0x0020 },
	{ 2, 0x226, 0x000d, 0x000d },
	{ 2, 0x48c, 0x007f, COPY | 0x48a }, { 2, 0x488, 0x7f7f, 0x0411 }, { 2, 0x48e, 0x007f, 0x0028 }, { 2, 0x494, 0x0003, 0 }, { 2, 0x496, 0x0003, 0 },
	{ 2, 0x498, 0x0133, 0x0113 }, { 2, 0x49a, 0xc330, 0 }, { 2, 0x482, 0x0002, 0x0002 },
	{ 2, 0x4dc, 0x007f, COPY | 0x4da }, { 2, 0x4d8, 0x7f7f, 0x0411 }, { 2, 0x4de, 0x007f, 0x0028 }, { 2, 0x4e4, 0x0003, 0 }, { 2, 0x4e6, 0x0003, 0 },
	{ 2, 0x4e8, 0x0103, 0x0103 }, { 2, 0x4ea, 0xc330, 0 }, { 2, 0x4d2, 0x0002, 0x0002 },
	{ 2, 0x618, 0x007f, COPY | 0x616 }, { 2, 0x614, 0x7f7f, 0x0411 }, { 2, 0x61a, 0x007f, 0x0028 }, { 2, 0x620, 0x0003, 0 }, { 2, 0x622, 0x0003, 0 },
	{ 2, 0x624, 0x0103, 0x0103 }, { 2, 0x626, 0xc330, 0 }, { 2, 0x60e, 0x0002, 0x0002 },
	{ 2, 0x204, 0x0070, 0x0030 },
	{ 4, 0x242, 0x000c, 0x000c }, { 4, 0xa00, 0x0008, 0x0008 }, { 4, 0xa02, 0x0008, 0x0008 },
};
static uint pmic_used, mark0;

/* the PMIC is read and written here and not in enter: its driver sleeps, and time stands still there */
static u32 request;
static int q78_prepare(void)
{
	unsigned int v = 0; int i, ret = 0;

	ret = regmap_read(pmic, 0x618, &vcore) ?: regmap_read(pmic, 0x48c, &mark0);
	pmic_used = plain || stage < 9 ? 0 : pmicset;
	for (i = 0; i < ARRAY_SIZE(ps) && !ret; i++) {
		if (!(ps[i].set & pmic_used))
			continue;
		ret = regmap_read(pmic, ps[i].reg, &v);
		ps[i].old = v;
	}
	if (ret)
		return ret;
	for (i = 0; i < ARRAY_SIZE(ps); i++) {
		if (!(ps[i].set & pmic_used))
			continue;
		v = ps[i].val;
		if (v & COPY)
			regmap_read(pmic, v & ~COPY, &v);
		regmap_update_bits(pmic, ps[i].reg, ps[i].mask, v & ps[i].mask);
	}
	/* the modem is never started here, but the boot loader leaves its clock request on, which would keep the 26 MHz crystal and
	 * the memory awake. Withdrawn only for sleep: the radio does not start without it. */
	if (infra) {
		request = readl(infra + 0x338); writel(request & ~(3 << 2), infra + 0x338);
	}
	regmap_read(pmic, 0x00e, &v);
	pr_info("q78 sleep: PMIC groups %u set, power-good guard %#x\n", pmic_used, v);
	return 0;
}
static void q78_wake(void)
{
	unsigned int now = 0, vproc = 0, mark = 0; int i;

	regmap_read(pmic, 0x618, &now);
	regmap_read(pmic, 0x490, &vproc);
	regmap_read(pmic, 0x48c, &mark);
	for (i = ARRAY_SIZE(ps) - 1; i >= 0; i--)
		if (ps[i].set & pmic_used && ps[i].reg != 0x618)
			regmap_update_bits(pmic, ps[i].reg, ps[i].mask, ps[i].old & ps[i].mask);
	pmic_used = 0;
	if (infra)
		writel(request, infra + 0x338);
	if (now != vcore)
		regmap_write(pmic, 0x618, vcore);
	pr_info("q78 sleep: core supply %#x before, %#x after, processor %#x, mark %#x\n", vcore, now, vproc, mark);
	regmap_write(pmic, 0x48c, mark0);
}
/* the screen: while every device still works, before anything else goes down and after everything is back */
void q78_display_sleep(void);
void q78_display_wake(void);
static bool screen = true;
module_param(screen, bool, 0644);
MODULE_PARM_DESC(screen, "put the panel to sleep too");
static int q78_begin(suspend_state_t state)
{
	if (screen)
		q78_display_sleep();
	return 0;
}
static void q78_end(void) { q78_display_wake(); }
static const struct platform_suspend_ops ops = { .begin = q78_begin, .end = q78_end, .valid = suspend_valid_only_mem, .prepare_late = q78_prepare, .enter = q78_enter, .wake = q78_wake };
static irqreturn_t woke(int i, void *d) { wr(0x900, rd(0x900) | 0xff08); wr(0x904, BIT(3)); wr(0x3e4, 0xff); return IRQ_HANDLED; }

/* the cores are stopped through the SPM too, so its registers are needed before drivers start */
static int __init q78_spm_early(void)
{
	if (!of_machine_is_compatible("newos,q78"))
		return 0;
	spm = ioremap(0x10006000, 0x1000);
	return 0;
}
early_initcall(q78_spm_early);

static int __init q78_spm_init(void)
{
	struct device_node *np = of_find_compatible_node(NULL, NULL, "mediatek,mt6328"), *g;
	struct platform_device *pw, *me;
	struct of_phandle_args a = { .args_count = 3, .args = { 0, 165, IRQ_TYPE_LEVEL_LOW } };
	void *code; int ret; unsigned int v;

	if (!spm)
		return 0;
	np = np ? of_get_next_parent(np) : NULL;
	pw = np ? of_find_device_by_node(np) : NULL;
	pmic = pw ? dev_get_regmap(&pw->dev, NULL) : NULL;
	g = of_find_compatible_node(NULL, NULL, "arm,gic-400");
	a.np = of_find_compatible_node(NULL, NULL, "mediatek,mt6577-sysirq");
	pwrap = ioremap(0x10001000, 0x250); gicd = g ? of_iomap(g, 0) : NULL; biu = ioremap(0x10300000, 4); wdt = ioremap(0x10212000, 0x100); mcu = ioremap(0x10200000, 0x10);
	me = platform_device_register_simple("q78-spm", -1, NULL, 0);
	if (!pmic || !a.np || !pwrap || !gicd || !biu || IS_ERR(me))
		return -ENODEV;
	dma_coerce_mask_and_coherent(&me->dev, DMA_BIT_MASK(32));
	code = dma_alloc_coherent(&me->dev, sizeof(q78_pcm), &code_pa, GFP_KERNEL);
	if (!code)
		return -ENOMEM;
	memcpy(code, q78_pcm, sizeof(q78_pcm)); wmb();
	/* as the vendor kernel starts the controller */
	wr(0, KEY | 1); wr(0x10, 0); wr(0x14, 0x60015830); wr(0x358, 0);
	set(0x400, BIT(6) | BIT(2) | BIT(3) | BIT(12) | BIT(10) | BIT(9) | BIT(18)); set(0x608, BIT(25));
	wr(0x900, 0xff0c); wr(0x904, 0xc); wr(0x3e4, 0xff);
	if (!regmap_read(pmic, 0x2a0, &v))	/* bit 1 would make a restart switch the tablet off: as the factory has it */
		pr_info("q78 sleep: PMIC restart settings %#x\n", v);
	regmap_write(pmic, 0x2a4, BIT(1));
	infra = ioremap(0x10000000, 0x1000);
	irq = irq_create_of_mapping(&a);
	ret = irq ? request_irq(irq, woke, IRQF_NO_SUSPEND | IRQF_TRIGGER_LOW, "q78-spm", me) : -EINVAL;
	if (ret)
		return ret;
	suspend_set_ops(&ops);
	pr_info("q78 sleep: ready, code at %pad, interrupt %d\n", &code_pa, irq);
	return 0;
}
late_initcall(q78_spm_init);
