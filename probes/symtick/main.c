/* FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE. */
/* symtick: can the UMS9117 deliver a periodic timer interrupt through the GIC?
 *   libc_server -- [phone options] symtick
 * Stage S2b of FP_Symbian. This is the chain the Symbian nanokernel tick needs
 * (stage S4): Spreadtrum pike2 timer (0x40050000, SPI 28 = GIC ID 60)
 *   -> GIC-400 distributor (0x12001000) -> CPU interface (0x12002000) -> IRQ.
 * symprobe showed that the ARM generic timer does not run (CNTFRQ = 0, CNTPCT
 * stuck at 0), and that reads of 0x40050000 fault: its clock gate is off.
 *
 * Phases:
 *   A. gates: read the AON_APB enables, read the timer (expect a fault), turn on
 *      the gates the way FPLinux does (mach-ums9117/ums9117.c), read again.
 *   B. polling: load the timer, measure its rate against the 1 kHz system
 *      counter (0x40230000 + 0x0c), and wait for the raw interrupt status.
 *   C. interrupts: route ID 60 to this CPU (Group 0, Secure), enable only it,
 *      run the timer at 100 Hz for one second with IRQs on, count the handler.
 * Everything touched in the GIC is saved and restored. The timer gates stay on
 * (harmless). FPDoom itself never enables CPU interrupts (it polls), so the GIC
 * is ours. Register layout of the timer: Linux drivers/clocksource/timer-sprd.c
 * (GPL) and FPLinux mach-ums9117/ums9117.c. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include "syscode.h"
#include "gfx.h"
#define C_OK RGB(0x50, 0xD0, 0x70)

void lcd_appinit(void) {
	struct sys_display *disp = &sys_data.display;
	disp->w2 = disp->w1;
	disp->h2 = disp->h1;
}

void keytrn_init(void) {
	uint8_t keymap[64];
	int i;
	sys_getkeymap(keymap);
	for (i = 0; i < 64; i++) {
		sys_data.keytrn[0][i] = keymap[i];
		sys_data.keytrn[1][i] = keymap[i] | 1 << 15;
	}
}

static int line_y, line_max;

static void out(uint16_t c, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
static void out(uint16_t c, const char *fmt, ...) {
	char buf[96];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(buf, sizeof(buf), fmt, ap);
	va_end(ap);
	printf("%s\n", buf);
	if (line_y + FONT_H > line_max) return;
	sys_wait_refresh();
	gfx_text(2, line_y, buf, c, 1);
	sys_start_refresh();
	line_y += FONT_H + 1;
}

/* ---- addresses ---- */
#define MEM4(a) (*(volatile uint32_t*)(a))

#define AON_APB      0x402e0000
#define AON_EB0      (AON_APB + 0x000)
#define AON_RTC_EB   (AON_APB + 0x010)
#define AON_CLK_EB0  (AON_APB + 0x134)
#define AON_SET      0x1000

#define SYSCNT       (0x40230000 + 0x0c)   /* 1 kHz, always running */

#define TMR          0x40050000            /* sprd,pike2-timer, 32768 Hz */
#define TMR_LOAD_LO  (TMR + 0x00)
#define TMR_VALUE_LO (TMR + 0x08)
#define TMR_CTL      (TMR + 0x10)
#define TMR_INT      (TMR + 0x14)
#define CTL_PERIOD   (1u << 0)
#define CTL_ENABLE   (1u << 1)
#define INT_EN       (1u << 0)
#define INT_RAW      (1u << 1)
#define INT_MASKED   (1u << 2)
#define INT_CLR      (1u << 3)
#define TMR_ID       60                    /* GIC_SPI 28 */

#define GICD         0x12001000
#define GICD_CTLR    (GICD + 0x000)
#define GICD_IGROUPR(n)    (GICD + 0x080 + 4 * (n))
#define GICD_ISENABLER(n)  (GICD + 0x100 + 4 * (n))
#define GICD_ICENABLER(n)  (GICD + 0x180 + 4 * (n))
#define GICD_ISPENDR(n)    (GICD + 0x200 + 4 * (n))
#define GICD_ICPENDR(n)    (GICD + 0x280 + 4 * (n))
#define GICD_ISACTIVER(n)  (GICD + 0x300 + 4 * (n))
#define GICD_IPRIORITYR(n) (GICD + 0x400 + 4 * (n))
#define GICD_ITARGETSR(n)  (GICD + 0x800 + 4 * (n))
#define GICD_ICFGR(n)      (GICD + 0xc00 + 4 * (n))
#define GICC         0x12002000
#define GICC_CTLR    (GICC + 0x00)
#define GICC_PMR     (GICC + 0x04)
#define GICC_BPR     (GICC + 0x08)
#define GICC_IAR     (GICC + 0x0c)
#define GICC_EOIR    (GICC + 0x10)
#define GIC_NREG     5                     /* 160 lines (symprobe) */

/* ---- vectors: guarded accesses (as in symprobe) plus an IRQ entry ---- */
__asm__(
	".text\n"
	".arm\n"
	".balign 32\n"
	".global tick_vectors\n"
	"tick_vectors:\n"
	"	b .\n"            /* reset */
	"	b t_undef\n"      /* undefined instruction */
	"	b .\n"            /* SVC */
	"	b .\n"            /* prefetch abort */
	"	b t_dabt\n"       /* data abort */
	"	b .\n"            /* (hyp trap) */
	"	b t_irq\n"        /* IRQ */
	"	b .\n"            /* FIQ: masked */
	"t_undef:\n"
	"	mov r4, #1\n"
	"	movs pc, lr\n"
	"t_dabt:\n"
	"	mov r4, #1\n"
	"	subs pc, lr, #4\n"
	/* IRQ mode has its own SP (set by irq_stack_set). The C handler is Thumb. */
	"t_irq:\n"
	"	sub lr, lr, #4\n"
	"	push {r0-r3, r12, lr}\n"
	"	ldr r12, =irq_c\n"
	"	blx r12\n"
	"	pop {r0-r3, r12, lr}\n"
	"	movs pc, lr\n"
	".ltorg\n"

	/* r0 = output pointer, r1 = address. Returns 1 on a fault. */
	".global try_read32\n"
	".type try_read32, %function\n"
	"try_read32:\n"
	"	push {r4, lr}\n"
	"	mov r4, #0\n"
	"	mov r2, #0\n"
	"	ldr r2, [r1]\n"
	"	dsb\n"
	"	str r2, [r0]\n"
	"	mov r0, r4\n"
	"	pop {r4, pc}\n"
	".thumb\n"
);

extern char tick_vectors[];
int try_read32(uint32_t *v, uint32_t addr);

#define CP15_READ(op1, crn, crm, op2) ({ uint32_t v_; \
	__asm__ volatile("mrc p15, " #op1 ", %0, " #crn ", " #crm ", " #op2 : "=r"(v_)); v_; })
#define CP15_WRITE(op1, crn, crm, op2, v) \
	__asm__ volatile("mcr p15, " #op1 ", %0, " #crn ", " #crm ", " #op2 "\n isb" :: "r"(v) : "memory")

static uint32_t g_flags, g_vbar, g_sctlr, g_tmp;

/* swap in our vectors, IRQ/FIQ masked */
static void guard_on(void) {
	g_vbar = CP15_READ(0, c12, c0, 0);
	g_sctlr = CP15_READ(0, c1, c0, 0);
	g_tmp = g_sctlr & ~(1u << 13 | 1u << 30);
	__asm__ volatile("mrs %0, cpsr\n cpsid if" : "=r"(g_flags) :: "memory");
	CP15_WRITE(0, c12, c0, 0, (uint32_t)tick_vectors);
	if (g_tmp != g_sctlr) CP15_WRITE(0, c1, c0, 0, g_tmp);
}

static void guard_off(void) {
	if (g_tmp != g_sctlr) CP15_WRITE(0, c1, c0, 0, g_sctlr);
	CP15_WRITE(0, c12, c0, 0, g_vbar);
	__asm__ volatile("msr cpsr_c, %0" :: "r"(g_flags & 0xff) : "memory");
}

static int rd(uint32_t addr, uint32_t *v) { return try_read32(v, addr); }

/* FPDoom maps nothing below 0x20000000: map the GIC section for the test */
static volatile uint32_t *ttb(void) {
	return (volatile uint32_t*)(CP15_READ(0, c2, c0, 0) & ~0x3fffu);
}

static void set_section(unsigned i, uint32_t val) {
	volatile uint32_t *tab = ttb();
	tab[i] = val;
	__asm__ volatile("dsb\n mcr p15, 0, %0, c7, c10, 1\n dsb\n mcr p15, 0, %1, c8, c7, 0\n dsb\n isb"
			:: "r"(&tab[i]), "r"(0) : "memory");
}

/* ---- IRQ ---- */
static uint8_t irq_stack[1024] __attribute__((aligned(8)));
static volatile uint32_t irq_count, irq_other, irq_last_iar;

void irq_c(void) __attribute__((used));
void irq_c(void) {
	uint32_t iar = MEM4(GICC_IAR), id = iar & 0x3ff;
	irq_last_iar = iar;
	if (id == TMR_ID) {
		MEM4(TMR_INT) = INT_EN | INT_CLR;
		irq_count++;
	} else if (id < 1020) {
		irq_other++;
	}
	if (id < 1020) MEM4(GICC_EOIR) = iar;
}

/* Sets the banked SP of IRQ mode, returns the old one. Written in assembly with
 * fixed registers: in inline asm the compiler may pick LR or SP for an operand,
 * and those are banked, so they change meaning after "cps #0x12". */
__asm__(
	".text\n"
	".arm\n"
	".global irq_stack_set\n"
	".type irq_stack_set, %function\n"
	"irq_stack_set:\n"
	"	mrs r1, cpsr\n"
	"	cps #0x12\n"
	"	mov r2, sp\n"
	"	mov sp, r0\n"
	"	msr cpsr_c, r1\n"
	"	mov r0, r2\n"
	"	bx lr\n"
	".thumb\n"
);
uint32_t irq_stack_set(uint32_t sp);

static uint32_t syscnt(void) { return MEM4(SYSCNT); }
static void wait_ticks(uint32_t ms) { uint32_t t = syscnt(); while (syscnt() - t < ms); }

/* ---- phases ---- */
static int phase_gates(void) {
	uint32_t eb0, rtc, clk, ctl = 0, ctl2 = 0;
	int f1, f2;

	out(C_ACCENT, "-- A: gates --");
	eb0 = MEM4(AON_EB0); rtc = MEM4(AON_RTC_EB); clk = MEM4(AON_CLK_EB0);
	out(C_TEXT, "EB0 %08x RTC %08x", (unsigned)eb0, (unsigned)rtc);
	out(C_TEXT, "CLK_EB0 %08x", (unsigned)clk);
	guard_on();
	f1 = rd(TMR_CTL, &ctl);
	guard_off();
	out(C_TEXT, "TMR_CTL before: %s %x", f1 ? "fault" : "ok", (unsigned)ctl);

	MEM4(AON_EB0 + AON_SET) = 3u << 10;
	MEM4(AON_RTC_EB + AON_SET) = 3u << 3;
	MEM4(AON_CLK_EB0 + AON_SET) = 1u << 11;
	__asm__ volatile("dsb" ::: "memory");
	eb0 = MEM4(AON_EB0); rtc = MEM4(AON_RTC_EB); clk = MEM4(AON_CLK_EB0);
	out((eb0 >> 10 & 3) == 3 && (rtc >> 3 & 3) == 3 && (clk >> 11 & 1) ? C_OK : C_ERR,
			"gates on: %08x %08x %08x", (unsigned)eb0, (unsigned)rtc, (unsigned)clk);

	guard_on();
	f2 = rd(TMR_CTL, &ctl2);
	guard_off();
	out(f2 ? C_ERR : C_OK, "TMR_CTL after: %s %x", f2 ? "fault" : "ok", (unsigned)ctl2);
	return f2;
}

static void timer_stop(void) {
	MEM4(TMR_CTL) &= ~(CTL_ENABLE | CTL_PERIOD);
	MEM4(TMR_INT) = INT_CLR;
	MEM4(TMR_INT) = 0;
}

static void phase_poll(void) {
	uint32_t v1, v2, t1, t2, i, st;

	out(C_ACCENT, "-- B: polling --");
	timer_stop();
	MEM4(TMR_LOAD_LO) = 0xffffffff;
	MEM4(TMR_CTL) |= CTL_ENABLE;          /* one-shot, counts down */
	t1 = syscnt(); while (syscnt() == t1);  /* align to a 1 ms edge */
	t1 = syscnt(); v1 = MEM4(TMR_VALUE_LO);
	wait_ticks(100);
	t2 = syscnt(); v2 = MEM4(TMR_VALUE_LO);
	timer_stop();
	out(v1 != v2 ? C_OK : C_ERR, "VALUE %08x->%08x", (unsigned)v1, (unsigned)v2);
	out(C_TEXT, "rate %u Hz (%u in %u ms)",
			(unsigned)((uint64_t)(v1 - v2) * 1000 / (t2 - t1 ? t2 - t1 : 1)),
			(unsigned)(v1 - v2), (unsigned)(t2 - t1));

	/* 100 ms one-shot with the interrupt enabled: does the raw status rise? */
	MEM4(TMR_LOAD_LO) = 3277;
	MEM4(TMR_INT) = INT_EN;
	t1 = syscnt();
	MEM4(TMR_CTL) |= CTL_ENABLE;
	for (i = 0; i < 1000; i++) { st = MEM4(TMR_INT); if (st & INT_RAW) break; wait_ticks(1); }
	t2 = syscnt();
	st = MEM4(TMR_INT);
	timer_stop();
	out(st & INT_RAW ? C_OK : C_ERR, "INT %x after %u ms (want ~100)", (unsigned)st, (unsigned)(t2 - t1));
}

static void phase_irq(void) {
	uint32_t old_sec, old_sp, t1, t2, n;
	uint32_t s_dctlr, s_cctlr, s_pmr, s_bpr, s_en[GIC_NREG], s_grp, s_pri, s_tgt, s_cfg;
	unsigned r = TMR_ID / 32, b = TMR_ID % 32;
	unsigned pr = TMR_ID / 4, ps = TMR_ID % 4 * 8;
	unsigned cr = TMR_ID / 16, cs = TMR_ID % 16 * 2;
	uint32_t pend, act, iar_hpp;
	int i;

	out(C_ACCENT, "-- C: IRQ via GIC --");
	old_sec = ttb()[0x120];
	set_section(0x120, 0x120u << 20 | 3 << 10 | 2);

	/* save */
	s_dctlr = MEM4(GICD_CTLR); s_cctlr = MEM4(GICC_CTLR);
	s_pmr = MEM4(GICC_PMR); s_bpr = MEM4(GICC_BPR);
	for (i = 0; i < GIC_NREG; i++) s_en[i] = MEM4(GICD_ISENABLER(i));
	s_grp = MEM4(GICD_IGROUPR(r)); s_pri = MEM4(GICD_IPRIORITYR(pr));
	s_tgt = MEM4(GICD_ITARGETSR(pr)); s_cfg = MEM4(GICD_ICFGR(cr));
	out(C_DIM, "en %08x %08x %08x", (unsigned)s_en[0], (unsigned)s_en[1], (unsigned)s_en[2]);

	/* configure: only ID 60, Group 0 (Secure -> IRQ while FIQEn = 0) */
	guard_on();
	old_sp = irq_stack_set((uint32_t)irq_stack + sizeof(irq_stack));
	MEM4(GICD_CTLR) = 0;
	for (i = 0; i < GIC_NREG; i++) MEM4(GICD_ICENABLER(i)) = 0xffffffff;
	MEM4(GICD_ICPENDR(r)) = 1u << b;
	MEM4(GICD_IGROUPR(r)) = s_grp & ~(1u << b);
	MEM4(GICD_IPRIORITYR(pr)) = (s_pri & ~(0xffu << ps)) | 0xa0u << ps;
	MEM4(GICD_ITARGETSR(pr)) = (s_tgt & ~(0xffu << ps)) | 0x01u << ps;
	MEM4(GICD_ICFGR(cr)) = s_cfg & ~(3u << cs);   /* level */
	MEM4(GICD_ISENABLER(r)) = 1u << b;
	MEM4(GICC_PMR) = 0xf0;
	MEM4(GICC_BPR) = 0;
	MEM4(GICC_CTLR) = 1;    /* EnableGrp0, FIQEn = 0 */
	MEM4(GICD_CTLR) = 1;    /* EnableGrp0 */

	irq_count = irq_other = 0; irq_last_iar = 0x3ff;
	timer_stop();
	MEM4(TMR_LOAD_LO) = 328;                  /* 32768 / 100 */
	MEM4(TMR_INT) = INT_EN;
	MEM4(TMR_CTL) |= CTL_PERIOD | CTL_ENABLE;
	t1 = syscnt();
	__asm__ volatile("cpsie i" ::: "memory");
	while (syscnt() - t1 < 1000);
	__asm__ volatile("cpsid i" ::: "memory");
	t2 = syscnt();
	n = irq_count;
	pend = MEM4(GICD_ISPENDR(r)); act = MEM4(GICD_ISACTIVER(r));
	iar_hpp = MEM4(GICC + 0x18);   /* GICC_HPPIR */
	timer_stop();

	/* restore */
	MEM4(GICD_CTLR) = 0;
	MEM4(GICD_ICENABLER(r)) = 1u << b;
	MEM4(GICD_ICPENDR(r)) = 1u << b;
	MEM4(GICD_IGROUPR(r)) = s_grp; MEM4(GICD_IPRIORITYR(pr)) = s_pri;
	MEM4(GICD_ITARGETSR(pr)) = s_tgt; MEM4(GICD_ICFGR(cr)) = s_cfg;
	for (i = 0; i < GIC_NREG; i++) MEM4(GICD_ISENABLER(i)) = s_en[i];
	MEM4(GICC_PMR) = s_pmr; MEM4(GICC_BPR) = s_bpr;
	MEM4(GICC_CTLR) = s_cctlr; MEM4(GICD_CTLR) = s_dctlr;
	irq_stack_set(old_sp);
	guard_off();
	set_section(0x120, old_sec);

	out(n >= 90 && n <= 110 ? C_OK : C_ERR, "ticks %u in %u ms (want ~100)", (unsigned)n, (unsigned)(t2 - t1));
	out(C_TEXT, "other %u last IAR %x", (unsigned)irq_other, (unsigned)irq_last_iar);
	out(C_DIM, "pend %08x act %08x hppir %x", (unsigned)pend, (unsigned)act, (unsigned)iar_hpp);
	if (n >= 90 && n <= 110)
		out(C_ACCENT, "RESULT: tick IRQ works");
	else
		out(C_ERR, "RESULT: no tick IRQ");
}

int main(int argc, char **argv) {
	struct sys_display *disp = &sys_data.display;
	int w = disp->w2, h = disp->h2;
	uint8_t *mem = malloc(w * h * 2 + 31);
	uint16_t *fb = (uint16_t*)(((intptr_t)mem + 31) & ~31);
	(void)argc; (void)argv;

	gfx_init(fb, w, h);
	gfx_fill(0, 0, w, h, C_BG);
	gfx_title("symtick (S2b)");
	line_y = GFX_TITLE_H + 2;
	line_max = h;
	sys_framebuffer(fb);
	sys_start();
	sys_start_refresh();

	printf("symtick: FP_Symbian stage S2b\n");
	if (phase_gates()) {
		out(C_ERR, "RESULT: timer still faults, stop");
	} else {
		phase_poll();
		phase_irq();
	}

	out(C_ACCENT, "Finished. Unplug USB.");
	printf("symtick: done\n");
	for (;;) {
		int key, type = sys_event(&key);
		if (type == EVENT_QUIT) break;
		if (type == EVENT_END) sys_wait_ms(20);
	}
	return 0;
}
