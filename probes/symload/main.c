/* FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE. */
/* symload: can code run on the UMS9117 with the MMU and caches off, the way a
 * Symbian bootstrap must be entered?
 *   libc_server -- [phone options] symload
 * Stage S3a of FP_Symbian. A Symbian (EKA2) bootstrap expects the MMU and the
 * caches off and builds its own page tables. FPDoom leaves the MMU on, with a
 * flat section table at 0x80000000. This probe:
 *   1. times a loop with the MMU on;
 *   2. cleans and invalidates every cache level, turns off the MMU, the caches
 *      and branch prediction (one assembly routine: the stack is touched only
 *      while the D-cache is still on, so a stale dirty line cannot overwrite it);
 *   3. with the MMU off: reads SCTLR, draws on the screen and refreshes it, times
 *      the same loop, then overwrites FPDoom's page table area (0x80000000,
 *      16KB) with a copy of a small routine, runs it there and puts the table
 *      back, as a bootstrap that is copied over low RAM would;
 *   4. turns everything back on and reports through libc_server.
 * A data abort while the MMU is off (for example an unaligned access: with the
 * MMU off all memory is Strongly-ordered) is caught: the handler records it,
 * turns the MMU back on and retries, so the phone does not hang. The result
 * line then says what faulted. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include "syscode.h"
#include "gfx.h"
#define C_OK RGB(0x50, 0xD0, 0x70)
#define C_YEL RGB(0xF0, 0xD0, 0x20)
#define C_MAG RGB(0xD0, 0x40, 0xD0)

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

/* MMU on only: prints to the log too */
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

#define MEM4(a) (*(volatile uint32_t*)(a))
#define SYSCNT (0x40230000 + 0x0c)   /* 1 kHz */
#define TTB_ADDR 0x80000000u         /* FPDoom's section table (TTBR0) */
#define TTB_SIZE 0x4000u
#define STUB_ADDR (TTB_ADDR + 0x1000)

/* written by the abort handler, read after the MMU is back on */
volatile uint32_t g_saved_sctlr;
volatile uint32_t g_abort_count, g_abort_dfar, g_abort_dfsr, g_abort_lr;
static uint8_t abt_stack[256] __attribute__((aligned(8)));

/* ---- assembly ---- */
__asm__(
	".text\n"
	".arm\n"

	/* Clean + invalidate the D-cache by set/way to the Point of Coherency (all
	 * levels in CLIDR, so L2 too). Uses r0-r8 only and NO stack: it is used
	 * while the D-cache is off. Same loop as FPDoom's clean_invalidate_dcache. */
	".macro FLUSH_ALL\n"
	"	dmb\n"
	"	mrc p15, 1, r0, c0, c0, 1\n"   /* CLIDR */
	"	mov r3, r0, lsr #23\n"
	"	ands r3, #7 << 1\n"            /* LoC * 2 */
	"	beq 9f\n"
	"	mov r8, #0\n"
	"0:	tst r0, #6\n"
	"	beq 8f\n"
	"	lsr r0, #3\n"
	"	mcr p15, 2, r8, c0, c0, 0\n"   /* CSSELR */
	"	isb\n"
	"	mrc p15, 1, r1, c0, c0, 0\n"   /* CCSIDR */
	"	and r2, r1, #7\n"
	"	ubfx r4, r1, #3, #10\n"        /* ways - 1 */
	"	ubfx r7, r1, #13, #15\n"       /* sets - 1 */
	"	clz r5, r4\n"
	"1:	lsl r6, r7, #4\n"
	"2:	orr r1, r8, r4, lsl r5\n"
	"	orr r1, r1, r6, lsl r2\n"
	"	mcr p15, 0, r1, c7, c14, 2\n"  /* DCCISW */
	"	subs r6, #1 << 4\n"
	"	bpl 2b\n"
	"	subs r4, #1\n"
	"	bpl 1b\n"
	"8:	add r8, #2\n"
	"	cmp r8, r3\n"
	"	blo 0b\n"
	"9:	mov r8, #0\n"
	"	mcr p15, 2, r8, c0, c0, 0\n"
	"	dsb\n"
	"	isb\n"
	".endm\n"

	/* uint32_t mmu_off_call(uint32_t (*fn)(void*), void *arg)
	 * IRQ/FIQ masked for the whole call. r9 = CPSR, r10 = fn, r11 = arg, and the
	 * saved SCTLR goes to g_saved_sctlr (for the abort handler) and to the stack
	 * frame; every register used after the push is callee-saved or scratch. */
	".global mmu_off_call\n"
	".type mmu_off_call, %function\n"
	"mmu_off_call:\n"
	"	push {r4-r11, lr}\n"
	"	mov r10, r0\n"
	"	mov r11, r1\n"
	"	mrs r9, cpsr\n"
	"	cpsid if\n"
	"	mrc p15, 0, r0, c1, c0, 0\n"
	"	ldr r1, =g_saved_sctlr\n"
	"	str r0, [r1]\n"
	"	push {r0}\n"                     /* saved SCTLR, popped after */
	"	FLUSH_ALL\n"                     /* D-cache on: writes back the frame */
	"	mrc p15, 0, r0, c1, c0, 0\n"
	"	bic r0, r0, #(1 << 2)\n"         /* C off */
	"	mcr p15, 0, r0, c1, c0, 0\n"
	"	isb\n"
	"	FLUSH_ALL\n"                     /* no stack use here */
	"	mrc p15, 0, r0, c1, c0, 0\n"
	"	bic r0, r0, #(1 << 0)\n"         /* M off */
	"	bic r0, r0, #(1 << 12)\n"        /* I off */
	"	bic r0, r0, #(1 << 11)\n"        /* Z off */
	"	mcr p15, 0, r0, c1, c0, 0\n"
	"	isb\n"
	"	mov r0, #0\n"
	"	mcr p15, 0, r0, c8, c7, 0\n"     /* TLBIALL */
	"	mcr p15, 0, r0, c7, c5, 0\n"     /* ICIALLU */
	"	mcr p15, 0, r0, c7, c5, 6\n"     /* BPIALL */
	"	dsb\n"
	"	isb\n"
	/* MMU off, identity: the PC and the stack keep their addresses */
	"	mov r0, r11\n"
	"	blx r10\n"
	"	mov r11, r0\n"                   /* not r4: FLUSH_ALL clobbers r0-r8 */
	/* back on: the caches hold nothing valid (flushed with C off, and no
	 * allocation while C = 0), but flush again in case the abort handler
	 * already turned them on */
	"	FLUSH_ALL\n"
	"	mov r0, #0\n"
	"	mcr p15, 0, r0, c8, c7, 0\n"
	"	mcr p15, 0, r0, c7, c5, 0\n"
	"	mcr p15, 0, r0, c7, c5, 6\n"
	"	dsb\n"
	"	isb\n"
	"	pop {r0}\n"
	"	mcr p15, 0, r0, c1, c0, 0\n"     /* SCTLR as it was */
	"	isb\n"
	"	msr cpsr_c, r9\n"
	"	mov r0, r11\n"
	"	pop {r4-r11, pc}\n"
	".ltorg\n"

	/* vectors used during the test */
	".balign 32\n"
	".global load_vectors\n"
	"load_vectors:\n"
	"	b .\n"
	"	b .\n"            /* undefined: should not happen, hang visibly */
	"	b .\n"
	"	b .\n"            /* prefetch abort */
	"	b l_dabt\n"
	"	b .\n"
	"	b .\n"            /* IRQ: masked */
	"	b .\n"            /* FIQ: masked */
	/* data abort: record, turn the saved SCTLR (MMU on) back on, retry */
	"l_dabt:\n"
	"	push {r0-r3}\n"   /* abort-mode SP: abt_stack */
	"	ldr r0, =g_abort_count\n"
	"	ldr r1, [r0]\n"
	"	add r1, #1\n"
	"	str r1, [r0]\n"
	"	mrc p15, 0, r1, c6, c0, 0\n"    /* DFAR */
	"	ldr r0, =g_abort_dfar\n"
	"	str r1, [r0]\n"
	"	mrc p15, 0, r1, c5, c0, 0\n"    /* DFSR */
	"	ldr r0, =g_abort_dfsr\n"
	"	str r1, [r0]\n"
	"	sub r1, lr, #8\n"
	"	ldr r0, =g_abort_lr\n"
	"	str r1, [r0]\n"
	"	mov r0, #0\n"
	"	mcr p15, 0, r0, c8, c7, 0\n"
	"	mcr p15, 0, r0, c7, c5, 0\n"
	"	dsb\n"
	"	ldr r0, =g_saved_sctlr\n"
	"	ldr r0, [r0]\n"
	"	mcr p15, 0, r0, c1, c0, 0\n"
	"	isb\n"
	"	pop {r0-r3}\n"
	"	subs pc, lr, #8\n"               /* retry the access with the MMU on */
	".ltorg\n"

	/* sets the banked SP of abort mode, returns the old one */
	".global abt_stack_set\n"
	".type abt_stack_set, %function\n"
	"abt_stack_set:\n"
	"	mrs r1, cpsr\n"
	"	cps #0x17\n"
	"	mov r2, sp\n"
	"	mov sp, r0\n"
	"	msr cpsr_c, r1\n"
	"	mov r0, r2\n"
	"	bx lr\n"

	/* The routine copied to low RAM. Position-independent ARM code:
	 * r0 = address, r1 = word count (> 0), r2 = fill word. Returns its own
	 * address (the PC it ran at), proving it ran from the copy. */
	".balign 4\n"
	".global stub_begin\n"
	"stub_begin:\n"
	"	str r2, [r0], #4\n"
	"	subs r1, r1, #1\n"
	"	bne stub_begin\n"
	"	sub r0, pc, #20\n"               /* pc = this + 8; this = begin + 12 */
	"	bx lr\n"
	".global stub_end\n"
	"stub_end:\n"
	".thumb\n"
);

uint32_t mmu_off_call(uint32_t (*fn)(void*), void *arg);
uint32_t abt_stack_set(uint32_t sp);
extern char load_vectors[], stub_begin[], stub_end[];

#define CP15_READ(op1, crn, crm, op2) ({ uint32_t v_; \
	__asm__ volatile("mrc p15, " #op1 ", %0, " #crn ", " #crm ", " #op2 : "=r"(v_)); v_; })
#define CP15_WRITE(op1, crn, crm, op2, v) \
	__asm__ volatile("mcr p15, " #op1 ", %0, " #crn ", " #crm ", " #op2 "\n isb" :: "r"(v) : "memory")

static uint32_t ttb_backup[TTB_SIZE / 4];

struct res {
	uint32_t sctlr_off;        /* SCTLR read with the MMU off */
	uint32_t loop_ms;          /* the timing loop with the MMU off */
	uint32_t stub_ret;         /* the PC the copied routine ran at */
	uint32_t ttb_ok;           /* the table came back intact */
	uint32_t fill_ok;          /* the routine wrote what it should */
	uint32_t refresh_ok;       /* LCDC refresh finished */
};

static uint32_t syscnt(void) { return MEM4(SYSCNT); }

static uint32_t timing_loop(void) {
	volatile uint32_t i, acc = 0;
	uint32_t t = syscnt();
	for (i = 0; i < 200000; i++) acc += i;
	return syscnt() - t;
}

static void hold_ms(uint32_t ms) { uint32_t t = syscnt(); while (syscnt() - t < ms); }

/* LCDC refresh without the irq-wait helper hanging forever: bounded wait */
static int refresh(void) {
	uint32_t t;
	sys_start_refresh();
	t = syscnt();
	while (!(MEM4(0x20800000 + 0x11c) & 1)) /* irq.raw */
		if (syscnt() - t > 500) return 0;
	MEM4(0x20800000 + 0x114) |= 1;          /* irq.clr */
	return 1;
}

/* runs with the MMU, the caches and branch prediction off */
static uint32_t off_main(void *arg) {
	struct res *r = (struct res*)arg;
	volatile uint32_t *ttb = (volatile uint32_t*)TTB_ADDR;
	volatile uint32_t *stub = (volatile uint32_t*)STUB_ADDR;
	const volatile uint32_t *src = (const volatile uint32_t*)stub_begin;
	unsigned n_stub = (unsigned)(stub_end - stub_begin) / 4, i;
	uint32_t (*fn)(uint32_t*, uint32_t, uint32_t);
	uint32_t ok;

	r->sctlr_off = CP15_READ(0, c1, c0, 0);

	/* 1. draw with the MMU off */
	gfx_fill(0, 40, gfx_w, 60, C_YEL);
	gfx_text(8, 48, "MMU OFF", C_BG, 2);
	gfx_text(8, 80, "caches off", C_BG, 1);
	r->refresh_ok = refresh();
	r->loop_ms = timing_loop();
	hold_ms(1500);

	/* 2. overwrite FPDoom's page table area with a routine and run it there */
	for (i = 0; i < TTB_SIZE / 4; i++) ttb_backup[i] = ttb[i];
	for (i = 0; i < TTB_SIZE / 4; i++) ttb[i] = 0xe7f000f0;   /* UDF pattern */
	for (i = 0; i < n_stub; i++) stub[i] = src[i];
	__asm__ volatile("dsb\n mcr p15, 0, %0, c7, c5, 0\n dsb\n isb" :: "r"(0) : "memory");
	fn = (uint32_t (*)(uint32_t*, uint32_t, uint32_t))(uintptr_t)STUB_ADDR; /* ARM */
	r->stub_ret = fn((uint32_t*)(gfx_fb + 110 * gfx_w), gfx_w * 30 / 2,
			(uint32_t)C_MAG << 16 | C_MAG);
	ok = 1;
	for (i = 0; i < (unsigned)gfx_w * 30; i++)
		if (gfx_fb[110 * gfx_w + i] != C_MAG) { ok = 0; break; }
	r->fill_ok = ok;
	for (i = 0; i < TTB_SIZE / 4; i++) ttb[i] = ttb_backup[i];
	ok = 1;
	for (i = 0; i < TTB_SIZE / 4; i++) if (ttb[i] != ttb_backup[i]) { ok = 0; break; }
	r->ttb_ok = ok;
	gfx_text(8, 117, "ran from 80001000", C_TEXT, 1);
	refresh();
	hold_ms(1500);
	return 0x600d;
}

int main(int argc, char **argv) {
	struct sys_display *disp = &sys_data.display;
	int w = disp->w2, h = disp->h2;
	uint8_t *mem = malloc(w * h * 2 + 31);
	uint16_t *fb = (uint16_t*)(((intptr_t)mem + 31) & ~31);
	struct res r;
	uint32_t on_ms, ret, vbar, old_abt, sp;
	int good;
	(void)argc; (void)argv;

	gfx_init(fb, w, h);
	gfx_fill(0, 0, w, h, C_BG);
	gfx_title("symload (S3a)");
	line_y = GFX_TITLE_H + 2;
	line_max = h;
	sys_framebuffer(fb);
	sys_start();
	sys_start_refresh();

	printf("symload: FP_Symbian stage S3a\n");
	__asm__ volatile("mov %0, sp" : "=r"(sp));
	out(C_DIM, "main %08x fb %08x", (unsigned)(uintptr_t)main, (unsigned)(uintptr_t)fb);
	out(C_DIM, "sp %08x bss %08x", (unsigned)sp, (unsigned)(uintptr_t)ttb_backup);
	out(C_TEXT, "SCTLR on  %08x", (unsigned)CP15_READ(0, c1, c0, 0));
	on_ms = timing_loop();
	sys_wait_refresh();
	memset(&r, 0, sizeof(r));
	line_y = 140;   /* leave room for what off_main draws */

	vbar = CP15_READ(0, c12, c0, 0);
	old_abt = abt_stack_set((uint32_t)abt_stack + sizeof(abt_stack));
	CP15_WRITE(0, c12, c0, 0, (uint32_t)load_vectors);
	ret = mmu_off_call(off_main, &r);
	CP15_WRITE(0, c12, c0, 0, vbar);
	abt_stack_set(old_abt);
	/* refresh() consumed the LCDC "done" flag; out() starts with
	 * sys_wait_refresh(), which would wait forever without a refresh pending */
	sys_start_refresh();

	out(C_TEXT, "SCTLR off %08x M=%u C=%u", (unsigned)r.sctlr_off,
			(unsigned)(r.sctlr_off & 1), (unsigned)(r.sctlr_off >> 2 & 1));
	out(C_TEXT, "SCTLR back %08x", (unsigned)CP15_READ(0, c1, c0, 0));
	out(C_TEXT, "loop: on %u ms, off %u ms", (unsigned)on_ms, (unsigned)r.loop_ms);
	out(r.refresh_ok ? C_OK : C_ERR, "LCD refresh (MMU off): %s", r.refresh_ok ? "ok" : "timeout");
	out(r.stub_ret == STUB_ADDR ? C_OK : C_ERR, "stub ran at %08x", (unsigned)r.stub_ret);
	out(r.fill_ok ? C_OK : C_ERR, "stub fill %s, TTB %s", r.fill_ok ? "ok" : "BAD",
			r.ttb_ok ? "restored" : "BAD");
	if (g_abort_count)
		out(C_ERR, "aborts %u DFAR %08x DFSR %x PC %08x", (unsigned)g_abort_count,
				(unsigned)g_abort_dfar, (unsigned)g_abort_dfsr, (unsigned)g_abort_lr);
	else
		out(C_OK, "aborts 0");

	good = ret == 0x600d && !(r.sctlr_off & 1) && !(r.sctlr_off >> 2 & 1) &&
			r.stub_ret == STUB_ADDR && r.fill_ok && r.ttb_ok && r.refresh_ok &&
			!g_abort_count;
	out(good ? C_ACCENT : C_ERR, good ? "RESULT: MMU-off handoff works" :
			"RESULT: MMU-off handoff FAILED");

	out(C_ACCENT, "Finished. Unplug USB.");
	printf("symload: done\n");
	for (;;) {
		int key, type = sys_event(&key);
		if (type == EVENT_QUIT) break;
		if (type == EVENT_END) sys_wait_ms(20);
	}
	return 0;
}
