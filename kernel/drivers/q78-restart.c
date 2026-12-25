// SPDX-License-Identifier: GPL-2.0
/* NewOS Q78: "reboot bootloader" starts the boot loader's Fastboot menu, as the vendor kernel does it: a flag in the clock chip. */
#include <linux/module.h>
#include <linux/of.h>
#include <linux/of_platform.h>
#include <linux/platform_device.h>
#include <linux/reboot.h>
#include <linux/regmap.h>

#define RTC		0x4000
#define RTC_BBPU	(RTC + 0x00)
#define RTC_PDN1	(RTC + 0x2c)
#define RTC_WRTGR	(RTC + 0x3c)
#define FAST_BOOT	BIT(13)

static struct regmap *pmic;

static int q78_restart(struct notifier_block *nb, unsigned long what, void *cmd)
{
	unsigned int v;

	if (what != SYS_RESTART || !cmd || strcmp(cmd, "bootloader"))
		return NOTIFY_DONE;
	regmap_update_bits(pmic, RTC_PDN1, FAST_BOOT, FAST_BOOT);
	regmap_write(pmic, RTC_WRTGR, 1);
	regmap_read_poll_timeout(pmic, RTC_BBPU, v, !(v & BIT(6)), 100, 100000);
	regmap_read(pmic, RTC_PDN1, &v);
	pr_info("q78: next start in fastboot (%#x)\n", v);
	return NOTIFY_DONE;
}
static struct notifier_block nb = { .notifier_call = q78_restart };

static int __init q78_restart_init(void)
{
	struct device_node *np;
	struct platform_device *pw;

	if (!of_machine_is_compatible("newos,q78"))
		return 0;
	np = of_find_compatible_node(NULL, NULL, "mediatek,mt6328");
	np = np ? of_get_next_parent(np) : NULL;
	pw = np ? of_find_device_by_node(np) : NULL;
	pmic = pw ? dev_get_regmap(&pw->dev, NULL) : NULL;
	return pmic ? register_reboot_notifier(&nb) : -ENODEV;
}
late_initcall(q78_restart_init);
MODULE_LICENSE("GPL");
