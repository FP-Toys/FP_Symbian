/* FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE. */
/* fix32.so -- LD_PRELOAD shim: honour MAP_32BIT under translators that ignore it (Rosetta, qemu-user).
 * mmap(..., MAP_32BIT) becomes a search for a free range below 2GB with MAP_FIXED_NOREPLACE.
 * No libc: raw syscalls, so it loads into the old glibc of the qemu-syborg image. */
#define MAP_32BIT_ 0x40
#define MAP_FIXED_NOREPLACE_ 0x100000
static long sys6(long n, long a, long b, long c, long d, long e, long f) {
	long r;
	register long r10 __asm__("r10") = d, r8 __asm__("r8") = e, r9 __asm__("r9") = f;
	__asm__ volatile ("syscall" : "=a"(r) : "a"(n), "D"(a), "S"(b), "d"(c), "r"(r10), "r"(r8), "r"(r9) : "rcx", "r11", "memory");
	return r;
}
extern int *__errno_location(void);
void *mmap(void *addr, unsigned long len, int prot, int flags, int fd, long off) {
	long r;
	if ((flags & MAP_32BIT_) && !addr) {
		unsigned long a;
		for (a = 0x10000000UL; a + len <= 0x80000000UL; a += 0x01000000UL) {
			r = sys6(9, (long)a, (long)len, prot, (flags & ~MAP_32BIT_) | MAP_FIXED_NOREPLACE_, fd, off);
			if (r == (long)a) return (void *)r;
			if (r > -4096 && r < 0) continue;
			sys6(11, r, (long)len, 0, 0, 0, 0);   /* got another address: kernel too old for NOREPLACE */
		}
	}
	r = sys6(9, (long)addr, (long)len, prot, flags, fd, off);
	if (r > -4096 && r < 0) { *__errno_location() = (int)-r; return (void *)-1; }
	return (void *)r;
}
void *mmap64(void *addr, unsigned long len, int prot, int flags, int fd, long off) __attribute__((alias("mmap")));
