// SPDX-License-Identifier: GPL-2.0
/* Early console into the ramoops console zone, so a hang before pstore still leaves a log. */
#include <linux/console.h>
#include <linux/init.h>
#include <linux/io.h>
#include <linux/serial_core.h>
#include <asm/fixmap.h>
#define ZONE 0x43fbf000UL
#define CAP (0x10000 - 12)
static unsigned long cur;
static void __iomem *at(unsigned long pa)
{
	if ((pa & PAGE_MASK) != cur) {
		cur = pa & PAGE_MASK;
		clear_fixmap(FIX_EARLYCON_MEM_BASE);	/* also flushes the old TLB entry */
		set_fixmap_io(FIX_EARLYCON_MEM_BASE, cur);
	}
	return (void __iomem *)__fix_to_virt(FIX_EARLYCON_MEM_BASE) + (pa & ~PAGE_MASK);
}
static void q78_write(struct console *con, const char *s, unsigned int n)
{
	u32 start = readl(at(ZONE + 4)), size = readl(at(ZONE + 8));

	if (start > CAP || size > CAP)
		start = size = 0;
	while (n--) {
		if (start == CAP)
			start = 0;
		writeb(*s++, at(ZONE + 12 + start++));
		if (size < CAP)
			size++;
	}
	writel(start, at(ZONE + 4));
	writel(size, at(ZONE + 8));
}
static int __init q78_setup(struct earlycon_device *d, const char *opt)
{
	d->con->write = q78_write;
	return 0;
}
EARLYCON_DECLARE(q78ram, q78_setup);
