// SPDX-License-Identifier: GPL-2.0
/*
 * NewOS Q78 playback: MT6735M audio front end (DL1 memory interface -> ADDA) -> MT6328 headphone path -> speaker amplifier.
 * Fixed 48 kHz stereo. Register values recorded from the vendor system while it was playing.
 */
#include <linux/clk.h>
#include <linux/delay.h>
#include <linux/dma-mapping.h>
#include <linux/gpio/consumer.h>
#include <linux/interrupt.h>
#include <linux/io.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/of_platform.h>
#include <linux/platform_device.h>
#include <linux/regmap.h>
#include <sound/core.h>
#include <sound/control.h>
#include <sound/pcm.h>
#include <sound/tlv.h>

struct q78a {
	void __iomem *afe;
	struct regmap *pmic;
	struct gpio_descs *amp;	/* left and right speaker amplifier */
	struct snd_pcm_substream *ss;
	struct mutex lock;
	bool on;
	int gain;	/* 0 = +8 dB ... 18 = -10 dB, 1 dB steps */
};

static void set(struct q78a *a, u32 r, u32 mask, u32 v)
{
	writel((readl(a->afe + r) & ~mask) | v, a->afe + r);
}

struct ps { u16 r, v, mask, us; };
/* the vendor's power-up order */
static const struct ps on_seq[] = {
	{ 0x028a, 1, 1 }, { 0x028c, 1, 0xffff }, { 0x0240, 0x7000, 0xffff, 250 }, { 0x0cec, 0, 2 }, { 0x2014, 0x003a, 0xffff },
	{ 0x2020, 0x0006, 0xffff }, { 0x201c, 0xc3a1, 0xffff }, { 0x2020, 0x0003, 0xffff }, { 0x2020, 0x000b, 0xffff },
	{ 0x2008, 0x001e, 0xffff }, { 0x2000, 1, 0xffff }, { 0x2038, 0x8330, 0xffff }, { 0x2002, 0x8300, 0xffff },
	{ 0x2004, 1, 0xffff }, { 0x2012, 0, 0xffff },
	{ 0x0d06, 1, 0xffff }, { 0x0d08, 0x2b, 0xffff }, { 0x0d04, 1, 0xffff }, { 0x0d0c, 0, 0xffff }, { 0x0d0a, 0, 0xffff },
	{ 0x0ce8, 0x0a41, 0xfeeb }, { 0x0ce8, 0x2ac1, 0xfeeb }, { 0x0cea, 0x8000, 0x8000 }, { 0x0800, 0, 0xffff },
	{ 0x0cdc, 0xe080, 0xffff }, { 0x0ce8, 0x2ac0, 0xfeeb }, { 0x0ce4, 0x0700, 0xffff }, { 0x0ce6, 0x5490, 0xffff, 50 },
	{ 0x0804, 0x0f9f, 0xffff }, { 0x0806, 0x001f, 0xffff }, { 0x0cde, 0x0480, 0xffff }, { 0x0cde, 0x1480, 0xffff },
	{ 0x0cdc, 0xe090, 0xffff }, { 0x0cde, 0x14a0, 0xffff, 50 }, { 0x0ce8, 0x2ac2, 0xfeeb }, { 0x0cdc, 0xe09f, 0xffff },
	{ 0x0804, 0x0489, 0xffff, 100 }, { 0x0cdc, 0xf49f, 0xffff }, { 0x0cdc, 0xf4ff, 0xffff, 50 }, { 0x0cde, 0x1480, 0xffff },
	{ 0x0cde, 0x0480, 0xffff }, { 0x0cdc, 0xf46f, 0xffff }, { 0x0ce4, 0x0300, 0xffff },
};
static const struct ps off_seq[] = {
	{ 0x0804, 0x0f9f, 0xffff }, { 0x0cdc, 0xf40f, 0xffff }, { 0x0ce4, 0, 0xffff }, { 0x0cdc, 0, 0xffff }, { 0x0ce8, 0x2ac0, 0xfeeb },
	{ 0x0cea, 0, 0x8000 }, { 0x0ce8, 0x02c1, 0xfeeb }, { 0x2004, 0, 0xffff }, { 0x2000, 0, 0xffff, 250 }, { 0x2014, 0x40, 0x40 },
	{ 0x0d04, 0, 0xffff }, { 0x0d06, 0, 0xffff }, { 0x0d0a, 1, 0xffff }, { 0x0cec, 2, 2 }, { 0x028e, 1, 0xffff }, { 0x028a, 0, 1 },
	{ 0x023e, 0x7000, 0xffff },
};

static void run(struct q78a *a, const struct ps *p, int n)
{
	for (; n--; p++) {
		if (p->mask == 0xffff)
			regmap_write(a->pmic, p->r, p->v);
		else
			regmap_update_bits(a->pmic, p->r, p->mask, p->v);
		if (p->us)
			usleep_range(p->us, p->us + 50);
	}
}

/* 1 dB at a time, as the vendor does, to avoid clicks */
static void gain(struct q78a *a, int from, int to)
{
	while (from != to) {
		from += from < to ? 1 : -1;
		regmap_write(a->pmic, 0x0804, from << 7 | from);
		usleep_range(100, 150);
	}
}

/* The amplifiers count short low pulses to pick their gain; the vendor kernel sends two. Low for longer turns them off. */
static void amp_level(struct q78a *a, int v)
{
	unsigned int i;

	for (i = 0; a->amp && i < a->amp->ndescs; i++)
		gpiod_set_value(a->amp->desc[i], v);
}
static void amp_set(struct q78a *a, bool on)
{
	unsigned long f;
	int i;

	if (!on)
		return amp_level(a, 0);
	local_irq_save(f);
	for (i = 0; i < 2; i++) {
		amp_level(a, 1);
		udelay(2);
		amp_level(a, 0);
		udelay(2);
	}
	amp_level(a, 1);
	local_irq_restore(f);
	msleep(50);
}
static void power(struct q78a *a, bool on)
{
	mutex_lock(&a->lock);
	if (on && !a->on) {
		run(a, on_seq, ARRAY_SIZE(on_seq));
		gain(a, 9, a->gain);
		amp_set(a, true);
		msleep(25);
	} else if (!on && a->on) {
		amp_set(a, false);
		usleep_range(500, 1000);
		gain(a, a->gain, 9);
		run(a, off_seq, ARRAY_SIZE(off_seq));
	}
	a->on = on;
	mutex_unlock(&a->lock);
}

static const struct snd_pcm_hardware hw = {
	.info = SNDRV_PCM_INFO_MMAP | SNDRV_PCM_INFO_MMAP_VALID | SNDRV_PCM_INFO_INTERLEAVED | SNDRV_PCM_INFO_BLOCK_TRANSFER,
	.formats = SNDRV_PCM_FMTBIT_S16_LE,	/* S32_LE overflows above half scale */
	.rates = SNDRV_PCM_RATE_48000, .rate_min = 48000, .rate_max = 48000,
	.channels_min = 2, .channels_max = 2,
	.buffer_bytes_max = 256 << 10,
	.period_bytes_min = 1024, .period_bytes_max = 64 << 10,
	.periods_min = 2, .periods_max = 64,
};

static int p_open(struct snd_pcm_substream *s)
{
	struct q78a *a = s->private_data;

	s->runtime->hw = hw;
	snd_pcm_hw_constraint_integer(s->runtime, SNDRV_PCM_HW_PARAM_PERIODS);
	snd_pcm_hw_constraint_step(s->runtime, 0, SNDRV_PCM_HW_PARAM_BUFFER_BYTES, 64);
	a->ss = s;
	return 0;
}

static int p_close(struct snd_pcm_substream *s)
{
	struct q78a *a = s->private_data;

	power(a, false);
	set(a, 0x108, 1, 0);	/* down-link filter, ADDA and AFE off */
	set(a, 0x34, 1, 0);
	set(a, 0x124, 1, 0);
	set(a, 0x10, 3, 0);
	a->ss = NULL;
	return 0;
}

static int p_prepare(struct snd_pcm_substream *s)
{
	struct q78a *a = s->private_data;
	struct snd_pcm_runtime *rt = s->runtime;
	bool w = rt->format == SNDRV_PCM_FORMAT_S32_LE;

	writel(0x090c4340, a->afe + 0x00);	/* AFE, DAC and predistortion clocks on */
	set(a, 0x10, 2, 0);
	set(a, 0x3a0, 1, 0);
	writel(0x3f0000, a->afe + 0xcc);
	writel(0x11111115, a->afe + 0x3d4);
	set(a, 0x3d8, 0x30fff, 0x3ff | (w ? 0x10000 : 0));
	set(a, 0x6c, 0x1b, w ? 0x1b : 0);
	set(a, 0x14, 0x20000f, 0xa);		/* DL1: 48 kHz stereo */
	set(a, 0x24, BIT(21), BIT(21));		/* DL1 left -> O03, right -> O04 */
	set(a, 0x28, BIT(6), BIT(6));
	writel(0, a->afe + 0x260);
	writel(0, a->afe + 0x264);
	writel(0x03f87200, a->afe + 0x138);
	writel(0x03117180, a->afe + 0x13c);
	writel(0x83001802, a->afe + 0x108);
	writel(0xf74f0000, a->afe + 0x10c);
	writel(w ? 0xa0a : 0xa08, a->afe + 0x34);
	set(a, 0x108, 1, 1);
	set(a, 0x34, 1, 1);
	set(a, 0x124, 1, 1);
	set(a, 0x4c4, 0x10, 0);
	set(a, 0x10, 1, 1);
	writel(rt->dma_addr, a->afe + 0x40);
	writel(rt->dma_addr + frames_to_bytes(rt, rt->buffer_size) - 1, a->afe + 0x48);
	writel(rt->period_size, a->afe + 0x3ac);
	power(a, true);
	return 0;
}

static int p_trigger(struct snd_pcm_substream *s, int cmd)
{
	struct q78a *a = s->private_data;

	switch (cmd) {
	case SNDRV_PCM_TRIGGER_START:
		set(a, 0x3b4, 1, 1);
		writel(1, a->afe + 0x3a8);
		set(a, 0x3a0, 0xf1, 0xa1);
		set(a, 0x10, 2, 2);
		return 0;
	case SNDRV_PCM_TRIGGER_STOP:
		set(a, 0x10, 2, 0);
		set(a, 0x3a0, 1, 0);
		writel(1, a->afe + 0x3a8);
		return 0;
	}
	return -EINVAL;
}

static snd_pcm_uframes_t p_pointer(struct snd_pcm_substream *s)
{
	struct q78a *a = s->private_data;
	u32 off = readl(a->afe + 0x44) - (u32)s->runtime->dma_addr;

	if (off >= frames_to_bytes(s->runtime, s->runtime->buffer_size))
		off = 0;
	return bytes_to_frames(s->runtime, off);
}

static const struct snd_pcm_ops ops = {
	.open = p_open, .close = p_close, .prepare = p_prepare, .trigger = p_trigger, .pointer = p_pointer,
};

static irqreturn_t q78a_irq(int irq, void *d)
{
	struct q78a *a = d;
	u32 st = readl(a->afe + 0x3a4) & 0xff;

	writel(st ? st : 0xff, a->afe + 0x3a8);
	if ((st & 1) && a->ss)
		snd_pcm_period_elapsed(a->ss);
	return IRQ_HANDLED;
}

static int g_info(struct snd_kcontrol *k, struct snd_ctl_elem_info *i)
{
	i->type = SNDRV_CTL_ELEM_TYPE_INTEGER;
	i->count = 1;
	i->value.integer.min = 0;
	i->value.integer.max = 18;
	return 0;
}

static int g_get(struct snd_kcontrol *k, struct snd_ctl_elem_value *v)
{
	struct q78a *a = snd_kcontrol_chip(k);

	v->value.integer.value[0] = 18 - a->gain;
	return 0;
}

static int g_put(struct snd_kcontrol *k, struct snd_ctl_elem_value *v)
{
	struct q78a *a = snd_kcontrol_chip(k);
	long n = 18 - v->value.integer.value[0];
	int o;

	if (n < 0 || n > 18)
		return -EINVAL;
	mutex_lock(&a->lock);
	o = a->gain;
	if (a->on)
		gain(a, o, n);
	a->gain = n;
	mutex_unlock(&a->lock);
	return o != n;
}

static const DECLARE_TLV_DB_SCALE(tlv, -1000, 100, 0);
static const struct snd_kcontrol_new amp_gain = {
	.iface = SNDRV_CTL_ELEM_IFACE_MIXER, .name = "Amplifier Gain Volume",
	.access = SNDRV_CTL_ELEM_ACCESS_READWRITE | SNDRV_CTL_ELEM_ACCESS_TLV_READ, .tlv.p = tlv,
	.info = g_info, .get = g_get, .put = g_put,
};

static int q78a_probe(struct platform_device *pd)
{
	struct device *dev = &pd->dev;
	struct device_node *np = of_parse_phandle(dev->of_node, "mediatek,pwrap-regmap", 0);
	struct platform_device *pw = np ? of_find_device_by_node(np) : NULL;
	struct clk_bulk_data *clks;
	struct snd_card *card;
	struct regmap *pmic;
	struct snd_pcm *pcm;
	struct q78a *a;
	int ret, irq;

	of_node_put(np);
	if (!pw)
		return -EPROBE_DEFER;
	pmic = dev_get_regmap(&pw->dev, NULL);
	put_device(&pw->dev);
	if (!pmic)
		return -EPROBE_DEFER;
	ret = snd_devm_card_new(dev, -1, "Q78", THIS_MODULE, sizeof(*a), &card);
	if (ret)
		return ret;
	a = card->private_data;
	a->gain = 9;	/* the vendor's speaker setting */
	a->pmic = pmic;
	mutex_init(&a->lock);
	a->afe = devm_platform_ioremap_resource(pd, 0);
	if (IS_ERR(a->afe))
		return PTR_ERR(a->afe);
	a->amp = devm_gpiod_get_array_optional(dev, "amp", GPIOD_OUT_LOW);
	if (IS_ERR(a->amp))
		return dev_err_probe(dev, PTR_ERR(a->amp), "amplifier pin\n");
	ret = devm_clk_bulk_get_all_enabled(dev, &clks);
	if (ret < 0)
		return dev_err_probe(dev, ret, "clocks\n");
	ret = dma_set_mask_and_coherent(dev, DMA_BIT_MASK(32));
	if (ret)
		return ret;
	writel(0x090c4340, a->afe);
	set(a, 0x3a0, 0xf, 0);
	irq = platform_get_irq(pd, 0);
	if (irq < 0)
		return irq;
	ret = devm_request_irq(dev, irq, q78a_irq, 0, "q78-audio", a);
	if (ret)
		return ret;
	strscpy(card->driver, "q78-audio");
	strscpy(card->shortname, "Q78 speaker");
	strscpy(card->longname, "NewOS Q78 speaker (MT6735M + MT6328)");
	ret = snd_pcm_new(card, "Speaker", 0, 1, 0, &pcm);
	if (ret)
		return ret;
	pcm->private_data = a;
	strscpy(pcm->name, "Speaker");
	snd_pcm_set_ops(pcm, SNDRV_PCM_STREAM_PLAYBACK, &ops);
	snd_pcm_set_managed_buffer_all(pcm, SNDRV_DMA_TYPE_DEV, dev, 64 << 10, 256 << 10);
	ret = snd_ctl_add(card, snd_ctl_new1(&amp_gain, a));
	if (ret)
		return ret;
	ret = snd_card_register(card);
	if (!ret)
		dev_info(dev, "sound ready\n");
	return ret;
}

static const struct of_device_id q78a_of[] = { { .compatible = "newos,q78-audio" }, { } };
MODULE_DEVICE_TABLE(of, q78a_of);

static struct platform_driver q78a_driver = {
	.driver = { .name = "q78-audio", .of_match_table = q78a_of },
	.probe = q78a_probe,
};
module_platform_driver(q78a_driver);
MODULE_DESCRIPTION("NewOS Q78 speaker output");
MODULE_LICENSE("GPL");
