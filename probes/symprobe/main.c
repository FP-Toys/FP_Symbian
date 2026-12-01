/* FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE. */
/* symprobe: what does a Symbian (EKA2) baseport need to know about the UMS9117?
 *   libc_server -- [phone options] symprobe
 * Stage S2 of FP_Symbian. Read-only, except for one temporary MMU section entry
 * that makes the GIC visible (FPDoom maps nothing below 0x20000000).
 *
 * Reports:
 *   1. CPU features: MIDR, MPIDR, ID_PFR1 (generic timer field), ID_MMFR0
 *      (VMSA / LPAE), CTR, CLIDR, L2CTLR.
 *   2. The ARM generic timer: CNTFRQ and whether CNTPCT moves.
 *   3. The GIC: GICD_TYPER/IIDR/PIDR2 at 0x12001000, GICC_IIDR at 0x12002000,
 *      and whether GICH (0x12004000) and GICV (0x12006000) answer, as on GIC-400.
 *   4. The Spreadtrum timers FPLinux uses: the 1 ms system counter
 *      (0x40230000 + 0x0c) and the pike2 timer (0x40050000).
 *   5. The MMU state FPDoom leaves behind (TTBR0, TTBCR, DACR, SCTLR, ACTLR).
 * Every access is guarded: an UNDEFINED instruction or a data abort is caught
 * by a temporary vector table, with interrupts masked, and reported as "fault".
 * Addresses come from FPLinux (GPL): platforms/ums9117/.../ums9117.dtsi */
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

/* Every line goes to the log (printf -> libc_server). Lines that do not fit on
 * the screen are only logged. */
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

/* ARM-state probes. Each takes r0 = output pointer (and r1 = address for the
 * memory reads) and returns 0 when the access worked, 1 when it faulted.
 * The handlers set r4, which is not banked between modes, and return past the
 * faulting instruction:
 *   UNDEFINED: LR_und = faulting + 4 (ARM state)  -> movs pc, lr
 *   data abort: LR_abt = faulting + 8              -> subs pc, lr, #4 */
__asm__(
	".text\n"
	".arm\n"
	".balign 32\n"
	".global probe_vectors\n"
	"probe_vectors:\n"
	"	b .\n"            /* reset */
	"	b probe_undef\n"  /* undefined instruction */
	"	b .\n"            /* SVC */
	"	b .\n"            /* prefetch abort */
	"	b probe_dabt\n"   /* data abort */
	"	b .\n"            /* (hyp trap) */
	"	b .\n"            /* IRQ: masked during the probes */
	"	b .\n"            /* FIQ: masked during the probes */
	"probe_undef:\n"
	"	mov r4, #1\n"
	"	movs pc, lr\n"
	"probe_dabt:\n"
	"	mov r4, #1\n"
	"	subs pc, lr, #4\n"

#define PROBE(name, insn) \
	".global " #name "\n" \
	".type " #name ", %function\n" \
	#name ":\n" \
	"	push {r4, lr}\n" \
	"	mov r4, #0\n" \
	"	mov r2, #0\n" \
	"	mov r3, #0\n" \
	"	" insn "\n" \
	"	str r2, [r0]\n" \
	"	str r3, [r0, #4]\n" \
	"	mov r0, r4\n" \
	"	pop {r4, pc}\n"

	PROBE(try_cntfrq, "mrc p15, 0, r2, c14, c0, 0")    /* CNTFRQ */
	PROBE(try_cntpct, "mrrc p15, 0, r2, r3, c14")      /* CNTPCT (64-bit) */
	PROBE(try_cntp_ctl, "mrc p15, 0, r2, c14, c2, 1")  /* CNTP_CTL */
	PROBE(try_cntkctl, "mrc p15, 0, r2, c14, c1, 0")   /* CNTKCTL */
	PROBE(try_l2ctlr, "mrc p15, 1, r2, c9, c0, 2")     /* L2CTLR (Cortex-A7) */
	PROBE(try_read32, "ldr r2, [r1]\n dsb")             /* r1 = address */
	".thumb\n"
);

typedef struct { uint32_t lo, hi; } pair_t;
int try_cntfrq(pair_t *v);
int try_cntpct(pair_t *v);
int try_cntp_ctl(pair_t *v);
int try_cntkctl(pair_t *v);
int try_l2ctlr(pair_t *v);
int try_read32(pair_t *v, uint32_t addr);
extern char probe_vectors[];

#define CP15_READ(op1, crn, crm, op2) ({ uint32_t v_; \
	__asm__ volatile("mrc p15, " #op1 ", %0, " #crn ", " #crm ", " #op2 : "=r"(v_)); v_; })
#define CP15_WRITE(op1, crn, crm, op2, v) \
	__asm__ volatile("mcr p15, " #op1 ", %0, " #crn ", " #crm ", " #op2 "\n isb" :: "r"(v) : "memory")

/* Guard state: vectors swapped, IRQ/FIQ masked, alignment and Thumb exceptions
 * off (as in cpuprobe). */
static uint32_t g_flags, g_vbar, g_sctlr, g_tmp;

static void guard_on(void) {
	g_vbar = CP15_READ(0, c12, c0, 0);
	g_sctlr = CP15_READ(0, c1, c0, 0);
	g_tmp = g_sctlr & ~(1u << 13 | 1u << 30);
	__asm__ volatile("mrs %0, cpsr\n cpsid if" : "=r"(g_flags) :: "memory");
	CP15_WRITE(0, c12, c0, 0, (uint32_t)probe_vectors);
	if (g_tmp != g_sctlr) CP15_WRITE(0, c1, c0, 0, g_tmp);
}

static void guard_off(void) {
	if (g_tmp != g_sctlr) CP15_WRITE(0, c1, c0, 0, g_sctlr);
	CP15_WRITE(0, c12, c0, 0, g_vbar);
	__asm__ volatile("msr cpsr_c, %0" :: "r"(g_flags & 0xff) : "memory");
}

/* FPDoom builds a flat section table at TTBR0 (identity map, nothing below
 * 0x20000000). Map one 1MB section as strongly ordered, read/write. Returns the
 * old entry so it can be restored. */
static volatile uint32_t *ttb(void) {
	return (volatile uint32_t*)(CP15_READ(0, c2, c0, 0) & ~0x3fffu);
}

static uint32_t map_section(uint32_t addr) {
	volatile uint32_t *tab = ttb();
	unsigned i = addr >> 20;
	uint32_t old = tab[i];
	tab[i] = i << 20 | 3 << 10 | 2; /* AP=11, TEX=0 C=0 B=0: strongly ordered */
	__asm__ volatile("dsb\n mcr p15, 0, %0, c8, c7, 0\n dsb\n isb" :: "r"(0) : "memory");
	/* the table is in cacheable RAM; the walker on the A7 snoops L1, but clean
	 * the line anyway */
	__asm__ volatile("mcr p15, 0, %0, c7, c10, 1\n dsb\n mcr p15, 0, %1, c8, c7, 0\n dsb\n isb"
			:: "r"(&tab[i]), "r"(0) : "memory");
	return old;
}

static void unmap_section(uint32_t addr, uint32_t old) {
	volatile uint32_t *tab = ttb();
	tab[addr >> 20] = old;
	__asm__ volatile("mcr p15, 0, %0, c7, c10, 1\n dsb\n mcr p15, 0, %1, c8, c7, 0\n dsb\n isb"
			:: "r"(&tab[addr >> 20]), "r"(0) : "memory");
}

/* guarded 32-bit read; returns 1 on fault */
static int rd(uint32_t addr, uint32_t *v) {
	pair_t p;
	int f = try_read32(&p, addr);
	*v = p.lo;
	return f;
}

static void show_reg(const char *name, uint32_t addr) {
	uint32_t v;
	int f;
	guard_on();
	f = rd(addr, &v);
	guard_off();
	if (f) out(C_ERR, "%s @%08x fault", name, (unsigned)addr);
	else out(C_TEXT, "%s %08x", name, (unsigned)v);
}

static void probe_cpu(void) {
	uint32_t midr, mpidr, pfr1, mmfr0, ctr, clidr, actlr, sctlr, ttbcr, dacr, ttbr0;
	pair_t l2;
	int f_l2;

	midr = CP15_READ(0, c0, c0, 0);
	mpidr = CP15_READ(0, c0, c0, 5);
	pfr1 = CP15_READ(0, c0, c1, 1);
	mmfr0 = CP15_READ(0, c0, c1, 4);
	ctr = CP15_READ(0, c0, c0, 1);
	clidr = CP15_READ(1, c0, c0, 1);
	sctlr = CP15_READ(0, c1, c0, 0);
	actlr = CP15_READ(0, c1, c0, 1);
	ttbr0 = CP15_READ(0, c2, c0, 0);
	ttbcr = CP15_READ(0, c2, c0, 2);
	dacr = CP15_READ(0, c3, c0, 0);
	guard_on();
	f_l2 = try_l2ctlr(&l2);
	guard_off();

	out(C_ACCENT, "-- CPU --");
	out(C_TEXT, "MIDR %08x MPIDR %08x", (unsigned)midr, (unsigned)mpidr);
	out(C_TEXT, "PFR1 %08x GT=%u", (unsigned)pfr1, (unsigned)(pfr1 >> 16 & 15));
	out(C_TEXT, "MMFR0 %08x VMSA=%u", (unsigned)mmfr0, (unsigned)(mmfr0 & 15));
	out(C_TEXT, "CTR %08x CLIDR %08x", (unsigned)ctr, (unsigned)clidr);
	if (f_l2) out(C_TEXT, "L2CTLR fault");
	else out(C_TEXT, "L2CTLR %08x cores=%u", (unsigned)l2.lo, (unsigned)(l2.lo >> 24 & 3) + 1);
	out(C_TEXT, "SCTLR %08x ACTLR %08x", (unsigned)sctlr, (unsigned)actlr);
	out(C_TEXT, "TTBR0 %08x TTBCR %x DACR %08x", (unsigned)ttbr0, (unsigned)ttbcr, (unsigned)dacr);
}

static void probe_gtimer(void) {
	pair_t frq, c1, c2, ctl, kctl;
	int f_frq, f_c1, f_c2, f_ctl, f_kctl;
	uint32_t s1 = 0, s2 = 0;
	int f_s1, f_s2;

	out(C_ACCENT, "-- generic timer --");
	guard_on();
	f_frq = try_cntfrq(&frq);
	f_ctl = try_cntp_ctl(&ctl);
	f_kctl = try_cntkctl(&kctl);
	f_c1 = try_cntpct(&c1);
	f_s1 = rd(0x4023000c, &s1);
	guard_off();
	sys_wait_ms(100);
	guard_on();
	f_c2 = try_cntpct(&c2);
	f_s2 = rd(0x4023000c, &s2);
	guard_off();

	if (f_frq) out(C_ERR, "CNTFRQ fault");
	else out(frq.lo ? C_OK : C_ERR, "CNTFRQ %u Hz", (unsigned)frq.lo);
	if (f_ctl) out(C_TEXT, "CNTP_CTL fault");
	else out(C_TEXT, "CNTP_CTL %x CNTKCTL %x", (unsigned)ctl.lo, f_kctl ? 0xdeadu : (unsigned)kctl.lo);
	if (f_c1 || f_c2) out(C_ERR, "CNTPCT fault");
	else {
		uint64_t a = (uint64_t)c1.hi << 32 | c1.lo, b = (uint64_t)c2.hi << 32 | c2.lo;
		out(b != a ? C_OK : C_ERR, "CNTPCT %08x%08x +%u/100ms",
				(unsigned)c2.hi, (unsigned)c2.lo, (unsigned)(b - a));
	}
	out(C_ACCENT, "-- sprd timers --");
	if (f_s1 || f_s2) out(C_ERR, "SYSCNT fault");
	else out(s2 != s1 ? C_OK : C_ERR, "SYSCNT %u +%u/100ms", (unsigned)s2, (unsigned)(s2 - s1));
	show_reg("T40050000", 0x40050000);
	show_reg("T40050010", 0x40050010);
}

static void probe_gic(void) {
	uint32_t old, typer = 0, iidr = 0, pidr2 = 0, ctlr = 0, cciidr = 0, cctlr = 0, vtr = 0, v0 = 0;
	int f_typer, f_iidr, f_pidr2, f_ctlr, f_cciidr, f_cctlr, f_vtr, f_v0;

	out(C_ACCENT, "-- GIC @12001000 --");
	old = map_section(0x12000000);
	guard_on();
	f_ctlr = rd(0x12001000, &ctlr);
	f_typer = rd(0x12001004, &typer);
	f_iidr = rd(0x12001008, &iidr);
	f_pidr2 = rd(0x12001fe8, &pidr2);
	f_cctlr = rd(0x12002000, &cctlr);
	f_cciidr = rd(0x120020fc, &cciidr);
	f_vtr = rd(0x12004004, &vtr);   /* GICH_VTR */
	f_v0 = rd(0x120060fc, &v0);     /* GICV_IIDR */
	guard_off();
	unmap_section(0x12000000, old);
	out(C_DIM, "old TTB[120] = %08x", (unsigned)old);

	if (f_typer) out(C_ERR, "GICD fault");
	else {
		out(C_TEXT, "GICD_CTLR %x TYPER %08x", f_ctlr ? 0xdeadu : (unsigned)ctlr, (unsigned)typer);
		out(C_TEXT, " lines=%u cpus=%u SecExt=%u",
				(unsigned)((typer & 31) + 1) * 32, (unsigned)(typer >> 5 & 7) + 1,
				(unsigned)(typer >> 10 & 1));
		out(C_TEXT, "GICD_IIDR %08x", f_iidr ? 0xdeadu : (unsigned)iidr);
		out(C_OK, "PIDR2 %08x -> GICv%u", f_pidr2 ? 0xdeadu : (unsigned)pidr2,
				f_pidr2 ? 0u : (unsigned)(pidr2 >> 4 & 15));
	}
	if (f_cciidr) out(C_ERR, "GICC fault");
	else out(C_TEXT, "GICC_CTLR %x IIDR %08x", f_cctlr ? 0xdeadu : (unsigned)cctlr, (unsigned)cciidr);
	if (f_vtr) out(C_TEXT, "GICH_VTR fault");
	else out(C_OK, "GICH_VTR %08x LRs=%u", (unsigned)vtr, (unsigned)(vtr & 63) + 1);
	if (f_v0) out(C_TEXT, "GICV_IIDR fault");
	else out(C_TEXT, "GICV_IIDR %08x", (unsigned)v0);
}

int main(int argc, char **argv) {
	struct sys_display *disp = &sys_data.display;
	int w = disp->w2, h = disp->h2;
	uint8_t *mem = malloc(w * h * 2 + 31);
	uint16_t *fb = (uint16_t*)(((intptr_t)mem + 31) & ~31);
	(void)argc; (void)argv;

	gfx_init(fb, w, h);
	gfx_fill(0, 0, w, h, C_BG);
	gfx_title("symprobe (S2)");
	line_y = GFX_TITLE_H + 2;
	line_max = h;
	sys_framebuffer(fb);
	sys_start();
	sys_start_refresh();

	printf("symprobe: FP_Symbian stage S2\n");
	/* most important first: the screen shows about 17 lines, the log all */
	probe_gic();
	probe_gtimer();
	probe_cpu();

	out(C_ACCENT, "Finished. Unplug USB.");
	printf("symprobe: done\n");
	for (;;) {
		int key, type = sys_event(&key);
		if (type == EVENT_QUIT) break;
		if (type == EVENT_END) sys_wait_ms(20);
	}
	return 0;
}
