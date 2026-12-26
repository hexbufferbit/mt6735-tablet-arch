// SPDX-License-Identifier: GPL-2.0
/* NewOS Q78: when the desktop turns the screen off, really turn off its light. simpledrm calls q78_panel_set().
 * The picture engine (DSI/RDMA/OVL) keeps running: stopping it as well would save about 60 mA more, but whether the panel
 * comes back from that has not been checked by eye. The light only switches with the next picture, so stop it later if ever. */
#include <linux/backlight.h>
#include <linux/delay.h>
#include <linux/io.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/power_supply.h>

void q78_panel_set(bool on);
void q78_cpufreq_calm(bool on);

static DEFINE_MUTEX(lock);
static bool off;

void q78_panel_set(bool on)
{
	struct device_node *np;
	struct backlight_device *bl;

	if (!of_machine_is_compatible("newos,q78"))
		return;
	mutex_lock(&lock);
	if (on != off)
		goto out;		/* already so */
	np = of_find_node_by_path("/backlight");
	bl = np ? of_find_backlight_by_node(np) : NULL;
	of_node_put(np);
	if (on)
		q78_cpufreq_calm(false);
	if (bl) {
		if (on)
			backlight_enable(bl);
		else
			backlight_disable(bl);
		put_device(&bl->dev);
	}
	if (!on && !power_supply_is_system_supplied())
		q78_cpufreq_calm(true);
	off = !on;
out:
	mutex_unlock(&lock);
}
EXPORT_SYMBOL_GPL(q78_panel_set);

/* ---- real sleep (q78-spm.c): the panel is put to sleep and the whole picture path loses its supply. Its registers were set up
 * by the boot loader, so they are read before and written back after, each block in the order the hardware wants. */
void q78_display_sleep(void);
void q78_display_wake(void);

enum { MM, OVL, RDMA, COLOR, CCORR, AAL, GAMMA, DITHER, DSI, MUTEX, LARB, COMMON, MIPI, NBLK };
static const struct { u32 pa; u16 from, to; } blk[NBLK] = {	/* what is written back as it was; the rest is counters, tables not in use or done by hand */
	[MM] = { 0x14000000, 0x000, 0x100 }, [OVL] = { 0x14007000, 0x020, 0x240 }, [RDMA] = { 0x14009000, 0x014, 0x0f0 },
	[COLOR] = { 0x1400c000, 0x400, 0xd00 }, [CCORR] = { 0x1400d000, 0x000, 0x100 }, [AAL] = { 0x1400e000, 0x000, 0x440 },
	[GAMMA] = { 0x1400f000, 0x000, 0x100 }, [DITHER] = { 0x14010000, 0x000, 0x150 }, [DSI] = { 0x14012000, 0x018, 0x180 },
	[MUTEX] = { 0x14015000, 0x024, 0x100 }, [LARB] = { 0x14016000, 0x010, 0x400 }, [COMMON] = { 0x14017000, 0x100, 0x400 },
	[MIPI] = { 0x14018000, 0x000, 0x080 },
};
static void __iomem *io[NBLK];
static u32 old[NBLK][0x1000 / 4];
static bool saved, lit;

static u32 rd(int b, u32 r) { return readl(io[b] + r); }
static void wr(int b, u32 r, u32 v) { writel(v, io[b] + r); }
static u32 was(int b, u32 r) { return old[b][r / 4]; }
static void back(int b)
{
	u32 r;

	for (r = blk[b].from; r < blk[b].to; r += 4)
		if (rd(b, r) != was(b, r))
			wr(b, r, was(b, r));
}

static bool dsi_idle(void)
{
	int i;

	for (i = 0; i < 1000 && rd(DSI, 0x0c) & BIT(31); i++)
		udelay(100);
	return i < 1000;
}
static bool dsi_go(u32 cmd)
{
	int i;

	wr(DSI, 0x0c, 0); wr(DSI, 0x200, cmd); wr(DSI, 0x60, 1); wr(DSI, 0, 0); wr(DSI, 0, 1);
	for (i = 0; i < 1000 && !(rd(DSI, 0x0c) & 3); i++)
		udelay(100);
	return i < 1000;
}
static void dcs(u8 c) { if (!dsi_go(c << 16 | 0x05 << 8)) pr_warn("q78 panel: no answer to %#x\n", c); msleep(5); dsi_idle(); }
static int panel_state(void)	/* 0x18 = awake (also while it shows a picture), 0x08 = asleep */
{
	int v;

	dsi_go(1 << 16 | 0x37 << 8); msleep(2); dsi_idle();
	if (!dsi_go(0x0a << 16 | 0x06 << 8 | 4) || !(rd(DSI, 0x0c) & 1))
		return -1;
	v = rd(DSI, 0x74) >> 8 & 0xff; wr(DSI, 0x84, 1); msleep(2); dsi_idle();
	return v;
}
static void video_stop(void)
{
	wr(DSI, 0x08, 0x3f); wr(DSI, 0x0c, 0); wr(DSI, 0, 0); wr(DSI, 0x14, 0);
	if (!dsi_idle())
		pr_warn("q78 panel: the picture did not stop\n");
	msleep(20); wr(DSI, 0x10, 1); wr(DSI, 0x10, 0);
}
static void video_start(void)
{
	wr(MUTEX, 0x20, 0); wr(OVL, 0x0c, 0); wr(OVL, 0x14, 1); wr(RDMA, 0x10, was(RDMA, 0x10) & ~1); msleep(2); wr(OVL, 0x14, 0);
	wr(RDMA, 0x04, 0); wr(DSI, 0, 0); wr(DSI, 0x10, 1); wr(DSI, 0x10, 0); wr(DSI, 0x104, 1); wr(DSI, 0x14, 3);
	wr(OVL, 0x0c, 1); wr(RDMA, 0x10, was(RDMA, 0x10) | 1); wr(DSI, 0, 1); wr(MUTEX, 0x20, 1);
}

static struct backlight_device *light(void)
{
	struct device_node *np = of_find_node_by_path("/backlight");
	struct backlight_device *bl = np ? of_find_backlight_by_node(np) : NULL;

	of_node_put(np);
	return bl;
}

void q78_display_sleep(void)
{
	struct backlight_device *bl; int i; u32 r;

	for (i = 0; i < NBLK; i++)
		if (!io[i] && !(io[i] = ioremap(blk[i].pa, 0x1000)))
			return;
	mutex_lock(&lock);
	bl = light(); lit = bl && !backlight_is_blank(bl);
	if (lit) {
		backlight_disable(bl); msleep(40);	/* the light only follows with the next picture */
	}
	if (bl)
		put_device(&bl->dev);
	for (i = 0; i < NBLK; i++)
		for (r = 0; r < 0x1000; r += 4)
			if (!(i == DSI && r >= 0x200))
				old[i][r / 4] = rd(i, r);
	video_stop(); dcs(0x28); msleep(50); dcs(0x10); msleep(125);
	pr_info("q78 panel: asleep, state %#x\n", panel_state());
	saved = true;
	mutex_unlock(&lock);
}

void q78_display_wake(void)
{
	struct backlight_device *bl; int i, st, bad = 0; u32 r, a, b;

	if (!saved)
		return;
	mutex_lock(&lock);
	saved = false;
	/* clock gates have set and clear registers */
	wr(MM, 0x108, ~was(MM, 0x100)); wr(MM, 0x104, was(MM, 0x100)); wr(MM, 0x118, ~was(MM, 0x110)); wr(MM, 0x114, was(MM, 0x110));
	back(MM); wr(MM, 0x150, was(MM, 0x150));
	back(COMMON); back(LARB);
	/* which ports read through the M4U: it comes back as "all of them", but the boot loader and we use none, so the picture would be
	 * read through an address unit that was never set up: a lit, black screen */
	if (rd(LARB, 0xfc0) != was(LARB, 0xfc0))
		pr_info("q78 panel: address unit switch is %#x, was %#x\n", rd(LARB, 0xfc0), was(LARB, 0xfc0));
	wr(LARB, 0xfc0, was(LARB, 0xfc0));
	/* the link's own clock: reference, supply, isolation off, frequency, on; then the lanes */
	if (rd(MIPI, 0x50) != was(MIPI, 0x50) || rd(MIPI, 0x0) != was(MIPI, 0x0)) {
		wr(MIPI, 0x44, was(MIPI, 0x44)); wr(MIPI, 0x40, was(MIPI, 0x40)); usleep_range(100, 200);
		wr(MIPI, 0x00, was(MIPI, 0x00));
		wr(MIPI, 0x68, 3); usleep_range(100, 200); wr(MIPI, 0x68, 1); usleep_range(100, 200);
		wr(MIPI, 0x50, was(MIPI, 0x50) & ~1); wr(MIPI, 0x54, was(MIPI, 0x54)); wr(MIPI, 0x58, was(MIPI, 0x58)); wr(MIPI, 0x5c, was(MIPI, 0x5c));
		wr(MIPI, 0x64, was(MIPI, 0x64)); wr(MIPI, 0x70, was(MIPI, 0x70)); wr(MIPI, 0x7c, was(MIPI, 0x7c));
		wr(MIPI, 0x50, was(MIPI, 0x50)); usleep_range(100, 200); wr(MIPI, 0x60, 0); wr(MIPI, 0x60, was(MIPI, 0x60)); usleep_range(1000, 1500);
		for (r = 0x04; r < 0x18; r += 4)
			wr(MIPI, r, was(MIPI, r));
		usleep_range(100, 200);
	}
	wr(DSI, 0, 0); wr(DSI, 0x10, 1); wr(DSI, 0x10, 0); back(DSI); wr(DSI, 0x14, 0); wr(DSI, 0x08, 0x3f); wr(DSI, 0x0c, 0);
	wr(MUTEX, 0x20, 0); back(MUTEX); wr(MUTEX, 0x04, was(MUTEX, 0x04)); wr(MUTEX, 0x08, was(MUTEX, 0x08));
	back(OVL); wr(OVL, 0x04, was(OVL, 0x04)); wr(OVL, 0xf40, was(OVL, 0xf40)); wr(OVL, 0xf60, was(OVL, 0xf60)); wr(OVL, 0xf80, was(OVL, 0xf80)); wr(OVL, 0xfa0, was(OVL, 0xfa0));
	back(RDMA); back(COLOR); back(CCORR); back(AAL); back(GAMMA); back(DITHER);
	msleep(5); st = panel_state();
	dcs(0x11); msleep(130); dcs(0x29); msleep(30);
	pr_info("q78 panel: state %#x, awake %#x\n", st, panel_state());
	video_start(); wr(DSI, 0x08, was(DSI, 0x08)); msleep(40);
	wr(RDMA, 0x04, 0); a = rd(RDMA, 0xf4); msleep(7); b = rd(RDMA, 0xf4); msleep(60);
	for (i = 0; i < NBLK; i++)
		for (r = blk[i].from; r < blk[i].to; r += 4)
			if (i != MIPI && rd(i, r) != was(i, r) && bad++ < 24)
				pr_info("q78 panel: %#x is %#x, was %#x\n", blk[i].pa + r, rd(i, r), was(i, r));
	pr_info("q78 panel: picture line %u then %u, rdma events %#x, %d registers differ\n", a, b, rd(RDMA, 0x04), bad);
	bl = lit ? light() : NULL;
	if (bl) {
		backlight_enable(bl); put_device(&bl->dev);
	}
	mutex_unlock(&lock);
}
