typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef signed short s16;

#define NI __attribute__((noinline, used))

extern void work();

NI u16 sum_while_postinc(const u16* p, u16 n) {
	u16 sum = 0;
	while (n--) sum = (u16)(sum + *p++);
	return sum;
}

NI void strcopy_like(u8* dst, const u8* src) {
	while ((*dst++ = *src++) != 0u) {}
}

NI s16 strcmp_like(const u8* a, const u8* b) {
	for (;;) {
		if (*a != *b) return (s16)((s16)*a - (s16)*b);
		if (*a == 0u) return 0;
		++a;
		++b;
	}
}

NI void dbra_count(u16 count) {
	do { work(); } while (--count);
}

NI void clear_quad(volatile u16* p) {
	p[3] = 0; p[1] = 0; p[2] = 0; p[0] = 0;
}

NI u16 indexed_loop(const u16* src, u16* dst, u16 n) {
	u16 acc = 0;
	for (u16 i = 0; i < n; ++i) {
		u16 v = src[i];
		dst[i] = (u16)(v + 1u);
		acc = (u16)(acc + v);
	}
	return acc;
}

NI void unrolled_copy4(u16* __restrict dst, const u16* __restrict src) {
#pragma GCC unroll 4
	for (u16 i = 0; i < 16; ++i) dst[i] = src[i];
}

NI u16 rotr16_loop(const u16* p, u16 n) {
	u16 x = 0;
	for (u16 i = 0; i < n; ++i) x = (u16)((x >> 1) | (u16)((x & 1u) << 15));
	return x;
}
