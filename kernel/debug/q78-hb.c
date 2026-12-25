// SPDX-License-Identifier: GPL-2.0
/* Debugging only: every core notes its latest register access (before and after) and where its timer tick found it,
 * in memory that survives a watchdog restart. Read with ssh/tmp/hb.py. */
#include <linux/hrtimer.h>
#include <linux/io.h>
#include <asm/irq_regs.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/ptrace.h>
#include <linux/sched.h>
#include <linux/sched/clock.h>
#include <linux/smp.h>
#include <linux/workqueue.h>

#define PA	0x43fa0000
#define RING	128
#define KEEP	0x43f10000	/* 8 places of 64 KB: the notes of starts that locked up */
struct acc { u64 t, phys, ip, val; u32 seq, rw, done, pid; char comm[16]; };	/* 64 */
struct tick { u64 t, pc, lr; u32 pid, irqs; char comm[16]; };			/* 48 */
struct slot { struct acc a[RING]; struct tick k[RING]; u32 an, kn, pad[2]; };
static struct slot __iomem *area;
static DEFINE_PER_CPU(struct hrtimer, hb);

/* not local_clock(): that one reads a register here, and would end up in before() again */
static __always_inline u64 now_ns(void) { isb(); return read_sysreg(cntvct_el0) * 1000 / 13; }

static void put64(u64 v, void __iomem *p) { __raw_writeq(v, p); }

/* a core that does no ordinary work for 8 s is stuck, even if its interrupts still run: restart at once, so that the notes stay */
static DEFINE_PER_CPU(struct delayed_work, alive);
static u64 seen[NR_CPUS];
static void __iomem *wdt;

static void work(struct work_struct *w)
{
	WRITE_ONCE(seen[raw_smp_processor_id()], now_ns());
	schedule_delayed_work_on(raw_smp_processor_id(), to_delayed_work(w), HZ / 2);
}

static uint limit;	/* restart by itself after so many seconds, for unattended rounds */
core_param(q78_limit, limit, uint, 0644);

static void judge(u64 now)
{
	int c;

	if (limit && now > limit * NSEC_PER_SEC && raw_smp_processor_id() == 1) {
		__raw_writel(0xaaaa0000, (void __iomem *)area + 0xffe8); mb();
		__raw_writel(0x22000000 | ((__raw_readl(wdt) & 0xff & ~8) | 4), wdt); mb();
		__raw_writel(0x1209, wdt + 0x14); mb();
	}

	for (c = 0; c < 4; c++) {
		u64 t = READ_ONCE(seen[c]);

		if (!t || now < t || now - t < 8 * NSEC_PER_SEC)
			continue;
		__raw_writel(0xdead0000 | smp_processor_id() << 8 | c, (void __iomem *)area + 0xffe8);
		put64(now, (void __iomem *)area + 0xffe0); mb();
		__raw_writel(0x22000000 | ((__raw_readl(wdt) & 0xff & ~8) | 4), wdt); mb();
		__raw_writel(0x1209, wdt + 0x14); mb();
	}
}

static u64 phys(const volatile void __iomem *p)
{
	u64 par;

	asm volatile("at s1e1r, %1\n isb\n mrs %0, par_el1" : "=r" (par) : "r" (p));
	return par & 1 ? (u64)p : (par & GENMASK_ULL(47, 12)) | ((u64)p & 0xfff);
}

static void notrace before(u64 val, const volatile void __iomem *addr, unsigned long ip, u32 rw)
{
	struct slot __iomem *s; struct acc __iomem *a; unsigned long f; u32 n; u64 c[2];

	raw_local_irq_save(f);
	s = area + raw_smp_processor_id(); n = __raw_readl(&s->an) + 1; a = &s->a[n % RING];
	__raw_writel(0, &a->done);
	put64(now_ns(), &a->t); put64(phys(addr), &a->phys); put64(ip, &a->ip); put64(val, &a->val);
	__raw_writel(rw, &a->rw); __raw_writel(current->pid, &a->pid); __raw_writel(n, &a->seq);
	memcpy(c, current->comm, 16); put64(c[0], a->comm); put64(c[1], a->comm + 8);
	__raw_writel(n, &s->an); mb();
	raw_local_irq_restore(f);
}

static void notrace after(void)
{
	struct slot __iomem *s; unsigned long f;

	raw_local_irq_save(f);
	s = area + raw_smp_processor_id();
	__raw_writel(1, &s->a[__raw_readl(&s->an) % RING].done);
	raw_local_irq_restore(f);
}

/* these stand in for lib/trace_readwrite.c */
bool q78_hb_on;
EXPORT_SYMBOL_GPL(q78_hb_on);
void log_write_mmio(u64 v, u8 w, volatile void __iomem *a, unsigned long c, unsigned long c0) { before(v, a, c, 0x100 | w); }
void log_post_write_mmio(u64 v, u8 w, volatile void __iomem *a, unsigned long c, unsigned long c0) { after(); }
void log_read_mmio(u8 w, const volatile void __iomem *a, unsigned long c, unsigned long c0) { before(0, a, c, w); }
void log_post_read_mmio(u64 v, u8 w, const volatile void __iomem *a, unsigned long c, unsigned long c0) { after(); }
EXPORT_SYMBOL_GPL(log_write_mmio); EXPORT_SYMBOL_GPL(log_post_write_mmio); EXPORT_SYMBOL_GPL(log_read_mmio); EXPORT_SYMBOL_GPL(log_post_read_mmio);

static enum hrtimer_restart beat(struct hrtimer *t)
{
	struct slot __iomem *s = area + smp_processor_id(); struct pt_regs *r = get_irq_regs();
	u32 n = __raw_readl(&s->kn) + 1; struct tick __iomem *k = &s->k[n % RING]; u64 c[2];

	put64(now_ns(), &k->t); put64(r ? instruction_pointer(r) : 0, &k->pc); put64(r ? r->regs[30] : 0, &k->lr);
	__raw_writel(current->pid, &k->pid); memcpy(c, current->comm, 16); put64(c[0], k->comm); put64(c[1], k->comm + 8);
	__raw_writel(n, &s->kn);
	judge(now_ns());
	hrtimer_forward_now(t, ms_to_ktime(20));
	return HRTIMER_RESTART;
}

static void go(void *x)
{
	hrtimer_setup(this_cpu_ptr(&hb), beat, CLOCK_MONOTONIC, HRTIMER_MODE_REL_PINNED_HARD);
	hrtimer_start(this_cpu_ptr(&hb), ms_to_ktime(20), HRTIMER_MODE_REL_PINNED_HARD);
}

static int __init hb_init(void)
{
	int c;

	if (!of_machine_is_compatible("newos,q78"))
		return 0;
	area = ioremap(PA, 0x10000);
	wdt = ioremap(0x10212000, 0x100);
	if (!area || !wdt)
		return -ENOMEM;
	BUILD_BUG_ON(sizeof(struct slot) * 4 > 0xffe0);
	/* the start before this one ended without our own planned restart: keep its notes in the next free place */
	if (__raw_readq((void __iomem *)area + 0xfff8) == 0x51373848422d3031ull && __raw_readl((void __iomem *)area + 0xffe8) != 0xaaaa0000) {
		void __iomem *k = ioremap(KEEP, 0x80000);
		int i, j;

		for (i = 0; k && i < 8; i++) {
			if (__raw_readq(k + i * 0x10000 + 0xfff8) == 0x51373848422d3031ull)
				continue;
			for (j = 0; j < 0x10000; j += 8)
				__raw_writeq(__raw_readq((void __iomem *)area + j), k + i * 0x10000 + j);
			pr_info("q78 hb: kept the last start's notes in place %d\n", i);
			break;
		}
	}
	memset_io(area, 0, 0x10000);
	put64((u64)_stext, (void __iomem *)area + 0xfff0); put64(0x51373848422d3031ull, (void __iomem *)area + 0xfff8);
	put64(now_ns(), (void __iomem *)area + 0xffd8);	/* the counter when the kernel started */
	q78_hb_on = true;
	for_each_online_cpu(c) {
		INIT_DELAYED_WORK(per_cpu_ptr(&alive, c), work);
		schedule_delayed_work_on(c, per_cpu_ptr(&alive, c), 1);
	}
	on_each_cpu(go, NULL, 1);
	pr_info("q78 hb: every core notes its register accesses\n");
	return 0;
}
late_initcall(hb_init);
