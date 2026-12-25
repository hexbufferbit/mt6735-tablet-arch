// SPDX-License-Identifier: GPL-2.0
/* NewOS Q78 (MT6735M, 988 MHz part): CPU frequency scaling. Voltages are the vendor's untrimmed (safe) ones. */
#include <linux/cpufreq.h>
#include <linux/delay.h>
#include <linux/io.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/of_platform.h>
#include <linux/platform_device.h>
#include <linux/pm_qos.h>
#include <linux/regmap.h>

#define VPROC_VOSEL	0x048a
#define VPROC_VOSEL_ON	0x048c

static void __iomem *infra, *apmixed;
static struct regmap *pmic;
#define CKMUXSEL	(infra + 0x0)
#define CKDIV1		(infra + 0x8)
#define AP_PLL_CON2	(apmixed + 0x8)
#define ARMPLL_CON1	(apmixed + 0x204)

static struct cpufreq_frequency_table table[] = {
	{ .frequency = 364000 }, { .frequency = 494000 }, { .frequency = 637000 }, { .frequency = 793000 },
	{ .frequency = 858000 }, { .frequency = 923000 }, { .frequency = 988000 }, { .frequency = CPUFREQ_TABLE_END },
};
static const int uv[] = { 1050000, 1050000, 1100000, 1150000, 1187500, 1218750, 1250000 };
static int cur_uv;

static unsigned int q78_get(unsigned int cpu)
{
	u32 c = readl(ARMPLL_CON1), d = readl(CKDIV1) & 0x1f;
	u32 khz = (u32)(((u64)(c & 0x1fffff) * 26000) >> 14) >> ((c >> 24) & 7);

	return d == 10 ? khz / 2 : d == 11 ? khz / 4 : khz;
}

static void set_uv(int v)
{
	int up = max(v - cur_uv, 0), sel = DIV_ROUND_UP(v - 600000, 6250);

	regmap_write(pmic, VPROC_VOSEL, sel);
	regmap_write(pmic, VPROC_VOSEL_ON, sel);
	usleep_range(up / 6250 + 40, up / 6250 + 120);
	cur_uv = v;
}

static int q78_target(struct cpufreq_policy *p, unsigned int i)
{
	unsigned int khz = table[i].frequency, post = khz >= 1001000 ? 0 : khz >= 520000 ? 1 : 2;
	u32 dds = div_u64(((u64)khz << post) << 14, 26000), con1 = readl(ARMPLL_CON1), div = readl(CKDIV1) & ~0x1f;
	unsigned long flags;

	con1 = (con1 & ~(0x071fffff)) | (post << 24) | dds | BIT(31);
	if (uv[i] > cur_uv)
		set_uv(uv[i]);
	local_irq_save(flags);
	writel(div | 10, CKDIV1);			/* halve, so the 1092 MHz parking clock is safe at any voltage */
	writel(readl(AP_PLL_CON2) | BIT(5), AP_PLL_CON2);
	udelay(3);
	writel((readl(CKMUXSEL) & ~0xc) | 2 << 2, CKMUXSEL);
	writel(con1, ARMPLL_CON1);
	udelay(25);
	writel((readl(CKMUXSEL) & ~0xc) | 1 << 2, CKMUXSEL);
	writel(readl(AP_PLL_CON2) & ~BIT(5), AP_PLL_CON2);
	writel(div | 8, CKDIV1);
	readl(CKDIV1);
	local_irq_restore(flags);
	if (uv[i] < cur_uv)
		set_uv(uv[i]);
	return 0;
}

static int q78_init(struct cpufreq_policy *p)
{
	cpumask_setall(p->cpus);
	p->freq_table = table;
	p->cpuinfo.transition_latency = 200000;
	p->cur = q78_get(0);
	return 0;
}

static struct cpufreq_driver drv = {
	.name = "q78", .flags = CPUFREQ_NEED_INITIAL_FREQ_CHECK,
	.init = q78_init, .verify = cpufreq_generic_frequency_table_verify, .target_index = q78_target, .get = q78_get,
};

/* screen off, on battery: stay at the lowest voltage, an idle core otherwise keeps the last (often highest) one */
void q78_cpufreq_calm(bool on);
static struct freq_qos_request calm;
void q78_cpufreq_calm(bool on)
{
	if (freq_qos_request_active(&calm))
		freq_qos_update_request(&calm, on ? 494000 : 988000);
}
EXPORT_SYMBOL_GPL(q78_cpufreq_calm);

static int __init q78_cpufreq_init(void)
{
	struct device_node *np;
	struct platform_device *pw;
	unsigned int v = 0, on = 0;
	struct cpufreq_policy *p;
	int ret;

	if (!of_machine_is_compatible("newos,q78"))
		return 0;
	np = of_find_compatible_node(NULL, NULL, "mediatek,mt6328");
	np = np ? of_get_next_parent(np) : NULL;
	pw = np ? of_find_device_by_node(np) : NULL;
	pmic = pw ? dev_get_regmap(&pw->dev, NULL) : NULL;
	infra = ioremap(0x10000000, 0x100);
	apmixed = ioremap(0x10209000, 0x300);
	if (!pmic || !infra || !apmixed)
		return -ENODEV;
	regmap_read(pmic, VPROC_VOSEL, &v);
	regmap_read(pmic, VPROC_VOSEL_ON, &on);
	cur_uv = 600000 + min(v, on) * 6250;
	pr_info("q78-cpufreq: boot clock %u kHz, mux %#x div %#x pll %#x, vproc %u/%u -> %d uV\n", q78_get(0),
		readl(CKMUXSEL), readl(CKDIV1), readl(ARMPLL_CON1), v, on, cur_uv);
	if (((readl(CKMUXSEL) >> 2) & 3) != 1)
		return -ENODEV;
	ret = cpufreq_register_driver(&drv);
	p = ret ? NULL : cpufreq_cpu_get(0);
	if (p) {
		freq_qos_add_request(&p->constraints, &calm, FREQ_QOS_MAX, 988000);
		cpufreq_cpu_put(p);
	}
	return ret;
}
late_initcall_sync(q78_cpufreq_init);
MODULE_LICENSE("GPL");
