// SPDX-License-Identifier: GPL-2.0
/*
 * NewOS Q78 battery: MT6328 fuel gauge + AUXADC, PSC5425E charger.
 *
 * The charger keeps the settings the vendor kernel uses (4.2 V, register values below); we only restore
 * them if the chip lost them, and feed its watchdog. State of charge = coulomb counter, slowly pulled
 * towards the open-circuit-voltage curve of this battery. The curve is nearly flat between 75 and 87 % (18 mV), so
 * there it pulls less, and a start goes on from the level kept in the clock's spare bits unless the voltage rules it out.
 * While charging, the voltage stays above the true one for longer than a resistance can explain: then it is only an upper
 * limit. 100 % is shown when the charging current has run out, not before.
 */
#include <linux/delay.h>
#include <linux/i2c.h>
#include <linux/mfd/mt6397/rtc.h>
#include <linux/mfd/syscon.h>


#include <linux/module.h>
#include <linux/of.h>
#include <linux/of_platform.h>
#include <linux/platform_device.h>
#include <linux/power_supply.h>
#include <linux/regmap.h>
#include <linux/workqueue.h>

#define TOP_CKPDN_CON2	0x0248
#define TOP_CLKSQ	0x028a
#define FGADC_CON0	0x0ca4
#define FGADC_CAR_HI	0x0ca6
#define FGADC_CAR_LO	0x0ca8
#define FGADC_CURRENT	0x0cb2
#define FGADC_CON11	0x0cba
#define AUXADC_BAT	0x0e2e
#define AUXADC_RQST0_SET 0x0e8a
#define AUXADC_CON0	0x0e94
#define AUXADC_CON12	0x0eac
#define CHR_CON0	0x0f48

#define CLOCK_BASE	0x4000	/* the MT6328's clock block */
#define QMAX_UAH	3420000
#define R_INT_MOHM	125	/* measured from -1207 to +265 mA: one open-circuit voltage fits all; the vendor kernel says 98 */
#define FG_GAIN		216	/* percent; matches the vendor kernel's reading on this board */
#define POLL_MS		10000
#define CHARGING_UA	150000	/* from here on the voltage says too much */
#define ALMOST_UAH	(QMAX_UAH / 1000 * 970)	/* shown as 99 % */

/* open-circuit voltage at 0,1,2..100 % depth of discharge (mV) */
static const u16 ocv[101] = {
	4172, 4155, 4137, 4120, 4105, 4093, 4083, 4075, 4069, 4063, 4058, 4054, 4050, 4048, 4045, 4043, 4041,
	4040, 4038, 4037, 4036, 4035, 4034, 4033, 4032, 4031, 4030, 4029, 4027, 4025, 4023, 4020, 4017, 4013,
	4008, 4003, 3996, 3989, 3973, 3964, 3955, 3945, 3934, 3924, 3915, 3907, 3900, 3894, 3889, 3885, 3882,
	3879, 3877, 3875, 3872, 3870, 3867, 3864, 3862, 3859, 3855, 3853, 3849, 3846, 3842, 3839, 3835, 3831,
	3827, 3822, 3817, 3812, 3805, 3799, 3791, 3782, 3772, 3761, 3747, 3732, 3715, 3697, 3672, 3650, 3635,
	3620, 3605, 3592, 3581, 3570, 3560, 3550, 3540, 3530, 3520, 3510, 3497, 3477, 3457, 3430, 3400
};

/* what the vendor kernel leaves in the charger */
static u8 chg_regs[][2] = { { 0x01, 0xf0 }, { 0x02, 0x08 }, { 0x04, 0x51 }, { 0x05, 0x33 } };
static int current_step = 5;		/* 0..7, charger register 4 */
module_param(current_step, int, 0644);
static bool inhibit;			/* run from the battery although the cable is in */
module_param(inhibit, bool, 0644);

struct q78_bat {
	struct i2c_client *chg;
	struct regmap *pmic;
	struct power_supply *bat, *usb;
	struct delayed_work work;
	struct mutex lock;
	int uv, ua, ocv_mv, online, status;
	s64 car_uah;		/* coulomb counter at the last poll */
	s64 q_uah;		/* estimated charge */
	int kept;		/* percent last written to the clock */
	bool started, chg_ok;
};

static int fg_latch(struct q78_bat *b, bool on)
{
	unsigned int v;

	regmap_update_bits(b->pmic, FGADC_CON0, 0xff00, on ? 0x0200 : 0x0800);
	return regmap_read_poll_timeout(b->pmic, FGADC_CON0, v, !!(v & BIT(10)) == on, 100, 50000);
}

static int fg_read(struct q78_bat *b, int *ua, s64 *car)
{
	unsigned int i, hi, lo;
	int ret = fg_latch(b, true);

	if (!ret) {
		regmap_read(b->pmic, FGADC_CURRENT, &i);
		regmap_read(b->pmic, FGADC_CAR_HI, &hi);
		regmap_read(b->pmic, FGADC_CAR_LO, &lo);
		*ua = div_s64((s64)(s16)i * 158122 * FG_GAIN, 100000);
		/* bits 31:14 count 359.86/8 uAh each */
		*car = div_s64((s64)((s32)(hi << 16 | lo) >> 14) * 35986 * FG_GAIN, 80000);
		ret = fg_latch(b, false);
	}
	regmap_update_bits(b->pmic, FGADC_CON0, 0xff00, 0);
	return ret;
}

static int bat_uv(struct q78_bat *b)
{
	unsigned int v;
	int ret;

	regmap_update_bits(b->pmic, AUXADC_CON0, BIT(15), BIT(15));
	regmap_update_bits(b->pmic, AUXADC_CON12, BIT(7), BIT(7));
	regmap_update_bits(b->pmic, TOP_CLKSQ, BIT(8), BIT(8));
	regmap_write(b->pmic, AUXADC_RQST0_SET, 1);
	usleep_range(1000, 2000);
	ret = regmap_read_poll_timeout(b->pmic, AUXADC_BAT, v, v & BIT(15), 1000, 30000);
	return ret ? ret : (int)div_u64((u64)(v & 0x7fff) * 5400000, 32768);
}

/* charge in per mille for an open-circuit voltage */
static int ocv_to_permille(int mv)
{
	int i;

	if (mv >= ocv[0])
		return 1000;
	for (i = 1; i <= 100; i++)
		if (mv >= ocv[i])
			return 1000 - i * 10 + (mv - ocv[i]) * 10 / max(ocv[i - 1] - ocv[i], 1);
	return 0;
}

/* the level survives a restart in the upper half of an alarm register of the clock, where the vendor kernel keeps it too */
static int level_load(struct q78_bat *b)
{
	unsigned int v;

	if (regmap_read(b->pmic, CLOCK_BASE + RTC_AL_HOU, &v))
		return 0;
	v >>= 8;
	return v <= 100 ? v : 0;	/* 0 = nothing kept */
}

static void level_keep(struct q78_bat *b)
{
	int pct = clamp_t(int, div_s64(b->q_uah * 100 + QMAX_UAH / 2, QMAX_UAH), 1, 100);

	if (pct == b->kept)
		return;
	if (!regmap_update_bits(b->pmic, CLOCK_BASE + RTC_AL_HOU, 0xff00, pct << 8) &&
	    !regmap_write(b->pmic, CLOCK_BASE + RTC_WRTGR_MT6397, 1))
		b->kept = pct;
}

/*
 * A tablet that starts draws or charges 1 A, and the voltage is then up to 0.1 V off for minutes. The kept level is wrong only if
 * the battery was charged or emptied while no kernel ran, so it is given up only for a difference which the current cannot explain.
 */
static void level_start(struct q78_bat *b)
{
	int slack = 40 + abs(b->ua) / 10000, kept = level_load(b) * 10, volt = ocv_to_permille(b->ocv_mv);
	int lo = ocv_to_permille(b->ocv_mv - slack), hi = ocv_to_permille(b->ocv_mv + slack);
	int pm = kept && kept >= lo - 30 && kept <= hi + 30 ? kept : volt;

	dev_info(&b->chg->dev, "kept level %d, voltage says %d (%d..%d; %d mV, %d mA, counter %lld): starting at %d per mille\n",
		 kept, volt, lo, hi, b->ocv_mv, b->ua / 1000, div_s64(b->car_uah, 1000), pm);
	b->q_uah = (s64)QMAX_UAH / 1000 * pm;
	b->started = true;
}

/* how slowly the voltage may pull: 20 min where 1 % is 10 mV or more, up to 200 min on the flat part, twice that under load */
static int pull(struct q78_bat *b)
{
	int i = clamp(100 - ocv_to_permille(b->ocv_mv) / 10, 5, 95), mv10 = ocv[i - 5] - ocv[i + 5];

	return 120 * clamp(100 / max(mv10, 1), 1, 10) * (abs(b->ua) > 600000 ? 2 : 1);
}

static void level_correct(struct q78_bat *b)
{
	s64 diff = (s64)QMAX_UAH / 1000 * ocv_to_permille(b->ocv_mv) - b->q_uah;

	if (b->status == POWER_SUPPLY_STATUS_FULL) {
		b->q_uah += QMAX_UAH / 300;		/* the current has run out: 2 % a minute up to full */
	} else {
		if (diff < 0 || b->ua < CHARGING_UA)
			b->q_uah += div_s64(diff, pull(b));
		if (b->ua >= CHARGING_UA)
			b->q_uah = min_t(s64, b->q_uah, ALMOST_UAH);
	}
	b->q_uah = clamp_t(s64, b->q_uah, 0, QMAX_UAH);
}

static void charger_keep(struct q78_bat *b)
{
	int i, v;

	if (!b->chg_ok)
		return;
	chg_regs[0][1] = 0xf0 | (inhibit ? BIT(2) : 0);
	chg_regs[2][1] = clamp(current_step, 0, 7) << 4 | 1;
	for (i = 0; i < ARRAY_SIZE(chg_regs); i++) {
		v = i2c_smbus_read_byte_data(b->chg, chg_regs[i][0]);
		if (v < 0 || v == chg_regs[i][1])
			continue;
		dev_dbg(&b->chg->dev, "charger reg %d was %#x, restoring %#x\n", chg_regs[i][0], v, chg_regs[i][1]);
		i2c_smbus_write_byte_data(b->chg, chg_regs[i][0], chg_regs[i][1]);
	}
	v = i2c_smbus_read_byte_data(b->chg, 0);
	if (v >= 0)
		i2c_smbus_write_byte_data(b->chg, 0, v | BIT(7));	/* watchdog */
}

static void q78_poll(struct work_struct *w)
{
	struct q78_bat *b = container_of(w, struct q78_bat, work.work);
	int uv, ua = 0, old_online, old_status, old_pct;
	unsigned int chr = 0;
	s64 car = 0;

	mutex_lock(&b->lock);
	uv = bat_uv(b);
	if (uv < 0 || fg_read(b, &ua, &car)) {
		dev_warn_ratelimited(&b->chg->dev, "gauge read failed (%d)\n", uv);
		goto out;
	}
	old_online = b->online; old_status = b->status; old_pct = div_s64(b->q_uah * 100, QMAX_UAH);
	b->uv = uv;
	b->ua = ua;
	b->ocv_mv = uv / 1000 - ua / 1000 * R_INT_MOHM / 1000;
	if (b->started)
		b->q_uah += car - b->car_uah;
	b->car_uah = car;
	if (b->started)
		level_correct(b);
	else
		level_start(b);
	level_keep(b);
	regmap_read(b->pmic, CHR_CON0, &chr);
	b->online = !!(chr & BIT(5));
	if (b->online)
		charger_keep(b);
	if (!b->online)
		b->status = POWER_SUPPLY_STATUS_DISCHARGING;
	else if (b->ocv_mv >= 4130 && ua > -20000 && ua < 200000)
		b->status = POWER_SUPPLY_STATUS_FULL;
	else if (ua > 0 || (!inhibit && div_s64(b->q_uah * 100, QMAX_UAH) >= 10))
		/* The top bar shows the cable by this. A bright screen can use more than the port gives; the current tells the truth.
		 * Nearly empty it must be honest, or the desktop would not switch off in time. */
		b->status = POWER_SUPPLY_STATUS_CHARGING;
	else
		b->status = POWER_SUPPLY_STATUS_NOT_CHARGING;
	mutex_unlock(&b->lock);
	if (old_online != b->online)
		power_supply_changed(b->usb);
	if (old_online != b->online || old_status != b->status || old_pct != div_s64(b->q_uah * 100, QMAX_UAH))
		power_supply_changed(b->bat);
	schedule_delayed_work(&b->work, msecs_to_jiffies(POLL_MS));
	return;
out:
	mutex_unlock(&b->lock);
	schedule_delayed_work(&b->work, msecs_to_jiffies(POLL_MS));
}

static enum power_supply_property bat_props[] = {
	POWER_SUPPLY_PROP_STATUS, POWER_SUPPLY_PROP_PRESENT, POWER_SUPPLY_PROP_TECHNOLOGY,
	POWER_SUPPLY_PROP_CAPACITY, POWER_SUPPLY_PROP_VOLTAGE_NOW, POWER_SUPPLY_PROP_VOLTAGE_OCV,
	POWER_SUPPLY_PROP_VOLTAGE_MAX_DESIGN, POWER_SUPPLY_PROP_VOLTAGE_MIN_DESIGN,
	POWER_SUPPLY_PROP_CURRENT_NOW, POWER_SUPPLY_PROP_CHARGE_COUNTER, POWER_SUPPLY_PROP_CHARGE_NOW, POWER_SUPPLY_PROP_CHARGE_FULL,
	POWER_SUPPLY_PROP_CHARGE_FULL_DESIGN, POWER_SUPPLY_PROP_SCOPE,
};

static int bat_get(struct power_supply *psy, enum power_supply_property p, union power_supply_propval *v)
{
	struct q78_bat *b = power_supply_get_drvdata(psy);
	s64 car;
	int uv, ua;

	if (!b->started)
		return -ENODATA;
	switch (p) {
	case POWER_SUPPLY_PROP_STATUS: v->intval = b->status; break;
	case POWER_SUPPLY_PROP_PRESENT: v->intval = 1; break;
	case POWER_SUPPLY_PROP_TECHNOLOGY: v->intval = POWER_SUPPLY_TECHNOLOGY_LION; break;
	case POWER_SUPPLY_PROP_CAPACITY:
		/* the charger stops a little short of the curve's top */
		v->intval = min_t(int, 100, div_s64(b->q_uah * 100 + QMAX_UAH / 2, QMAX_UAH / 100 * 98));
		break;
	case POWER_SUPPLY_PROP_VOLTAGE_NOW:
		mutex_lock(&b->lock);
		uv = bat_uv(b);
		mutex_unlock(&b->lock);
		v->intval = uv > 0 ? uv : b->uv;
		break;
	case POWER_SUPPLY_PROP_VOLTAGE_OCV: v->intval = b->ocv_mv * 1000; break;
	case POWER_SUPPLY_PROP_VOLTAGE_MAX_DESIGN: v->intval = 4200000; break;
	case POWER_SUPPLY_PROP_VOLTAGE_MIN_DESIGN: v->intval = 3400000; break;
	case POWER_SUPPLY_PROP_CURRENT_NOW:
		mutex_lock(&b->lock);
		v->intval = fg_read(b, &ua, &car) ? b->ua : ua;
		mutex_unlock(&b->lock);
		break;
	case POWER_SUPPLY_PROP_CHARGE_COUNTER:	/* the chip's own count, right now; it goes on counting in sleep */
		mutex_lock(&b->lock);
		v->intval = fg_read(b, &ua, &car) ? b->car_uah : car;
		mutex_unlock(&b->lock);
		break;
	case POWER_SUPPLY_PROP_CHARGE_NOW: v->intval = b->q_uah; break;
	case POWER_SUPPLY_PROP_CHARGE_FULL:
	case POWER_SUPPLY_PROP_CHARGE_FULL_DESIGN: v->intval = QMAX_UAH; break;
	case POWER_SUPPLY_PROP_SCOPE: v->intval = POWER_SUPPLY_SCOPE_SYSTEM; break;
	default: return -EINVAL;
	}
	return 0;
}

static enum power_supply_property usb_props[] = { POWER_SUPPLY_PROP_ONLINE };

static int usb_get(struct power_supply *psy, enum power_supply_property p, union power_supply_propval *v)
{
	struct q78_bat *b = power_supply_get_drvdata(psy);
	unsigned int chr = 0;

	if (p != POWER_SUPPLY_PROP_ONLINE)
		return -EINVAL;
	regmap_read(b->pmic, CHR_CON0, &chr);
	v->intval = !!(chr & BIT(5));
	return 0;
}

static const struct power_supply_desc bat_desc = {
	.name = "battery", .type = POWER_SUPPLY_TYPE_BATTERY,
	.properties = bat_props, .num_properties = ARRAY_SIZE(bat_props), .get_property = bat_get,
};

static const struct power_supply_desc usb_desc = {
	.name = "usb", .type = POWER_SUPPLY_TYPE_USB,
	.properties = usb_props, .num_properties = ARRAY_SIZE(usb_props), .get_property = usb_get,
};

static char *supplied_to[] = { "battery" };

static void q78_stop(void *data)
{
	cancel_delayed_work_sync(&((struct q78_bat *)data)->work);
}

static int q78_probe(struct i2c_client *c)
{
	struct power_supply_config cfg = {};
	struct device *dev = &c->dev;
	struct platform_device *pw;
	struct device_node *np;
	struct q78_bat *b;
	int id, i;

	b = devm_kzalloc(dev, sizeof(*b), GFP_KERNEL);
	if (!b)
		return -ENOMEM;
	np = of_parse_phandle(dev->of_node, "mediatek,pwrap-regmap", 0);
	pw = np ? of_find_device_by_node(np) : NULL;
	of_node_put(np);
	if (!pw)
		return -EPROBE_DEFER;
	b->pmic = dev_get_regmap(&pw->dev, NULL);
	put_device(&pw->dev);
	if (!b->pmic)
		return -EPROBE_DEFER;
	b->chg = c;
	mutex_init(&b->lock);
	id = i2c_smbus_read_byte_data(c, 3);
	b->chg_ok = id == 0xf0;
	dev_info(dev, "charger id %#x%s\n", id, b->chg_ok ? "" : ": unknown, leaving it alone");
	for (i = 0; b->chg_ok && i < 6; i++)
		dev_info(dev, "charger reg %d = %#x\n", i, i2c_smbus_read_byte_data(c, i));

	/* start the gauge if the bootloader did not */
	regmap_update_bits(b->pmic, TOP_CKPDN_CON2, BIT(2) | BIT(3), 0);
	regmap_update_bits(b->pmic, FGADC_CON0, 0xff, 0x28);
	regmap_update_bits(b->pmic, FGADC_CON0, 0xff, 0x29);
	regmap_update_bits(b->pmic, FGADC_CON11, 0xf, 0x8);
	msleep(200);

	cfg.drv_data = b;
	cfg.fwnode = dev_fwnode(dev);
	b->bat = devm_power_supply_register(dev, &bat_desc, &cfg);
	if (IS_ERR(b->bat))
		return PTR_ERR(b->bat);
	cfg.supplied_to = supplied_to;
	cfg.num_supplicants = 1;
	b->usb = devm_power_supply_register(dev, &usb_desc, &cfg);
	if (IS_ERR(b->usb))
		return PTR_ERR(b->usb);
	i2c_set_clientdata(c, b);
	INIT_DELAYED_WORK(&b->work, q78_poll);
	i = devm_add_action_or_reset(dev, q78_stop, b);
	if (i)
		return i;
	schedule_delayed_work(&b->work, 0);
	return 0;
}

static const struct of_device_id q78_of[] = { { .compatible = "newos,q78-battery" }, { } };
MODULE_DEVICE_TABLE(of, q78_of);

static struct i2c_driver q78_driver = {
	.driver = { .name = "q78-battery", .of_match_table = q78_of },
	.probe = q78_probe,
};
module_i2c_driver(q78_driver);
MODULE_DESCRIPTION("NewOS Q78 battery and charger");
MODULE_LICENSE("GPL");
