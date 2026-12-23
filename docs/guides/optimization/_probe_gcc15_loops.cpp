typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef signed short s16;
typedef signed int s32;

#define NI __attribute__((noinline, used))

NI void copy16(u16* dst, const u16* src, u16 n) {
	for (u16 i = 0; i < n; ++i) dst[i] = src[i];
}

NI void copy8(u8* dst, const u8* src, u16 n) {
	for (u16 i = 0; i < n; ++i) dst[i] = src[i];
}

NI void fill16(u16* dst, u16 n, u16 v) {
	for (u16 i = 0; i < n; ++i) dst[i] = v;
}

NI void add16(u16* dst, const u16* src, u16 n, u16 k) {
	for (u16 i = 0; i < n; ++i) dst[i] = src[i] + k;
}

NI u32 sum16(const u16* p, u16 n) {
	u32 s = 0;
	for (u16 i = 0; i < n; ++i) s += p[i];
	return s;
}

NI void blend16(u16* dst, const u16* a, const u16* b, u16 n) {
	for (u16 i = 0; i < n; ++i) dst[i] = (u16)((a[i] + b[i]) >> 1);
}

NI void revcopy16(u16* dst, const u16* src, u16 n) {
	for (u16 i = 0; i < n; ++i) dst[i] = src[n - 1 - i];
}

NI void copy32_words(u16* dst, const u16* src) {
	for (u16 i = 0; i < 32; ++i) dst[i] = src[i];
}

NI void copy_rows(u16* dst, u16 dst_stride, const u16* src, u16 src_stride,
		  u16 rows, u16 words) {
	for (u16 y = 0; y < rows; ++y) {
		const u16* s = src + y * src_stride;
		u16* d = dst + y * dst_stride;
		for (u16 x = 0; x < words; ++x) d[x] = s[x];
	}
}

NI void scale_rows(u16* dst, u16 stride, u16 rows, u16 words, u16 k) {
	for (u16 y = 0; y < rows; ++y) {
		u16* d = dst + y * stride;
		for (u16 x = 0; x < words; ++x) d[x] = (u16)((d[x] * k) >> 1);
	}
}

struct Pair { u16 a, b; };
NI void scale_pairs(Pair* p, u16 n) {
	for (u16 i = 0; i < n; ++i) {
		p[i].a = (u16)(p[i].a >> 1);
		p[i].b = (u16)(p[i].b >> 1);
	}
}

NI u32 popcount16_loop(const u16* p, u16 n) {
	u32 acc = 0;
	for (u16 i = 0; i < n; ++i) {
		u16 v = p[i];
		u8 c = 0;
		while (v != 0u) { c = (u8)(c + (v & 1u)); v = (u16)(v >> 1); }
		acc += c;
	}
	return acc;
}

NI void xor16(u16* dst, const u16* src, u16 n) {
	u16* d = dst;
	const u16* s = src;
	u16 count = n;
	while (count--) *d++ ^= *s++;
}

NI void copy_span(u16* __restrict dst, const u16* __restrict src, u32 n) {
	for (u32 i = 0; i < n; ++i) dst[i] = src[i];
}

NI void fill_span(u16* __restrict dst, u32 n, u16 v) {
	for (u32 i = 0; i < n; ++i) dst[i] = v;
}

NI void interleave_planes(u16* dst, const u16* p0, const u16* p1, const u16* p2,
			  const u16* p3, u16 words) {
	for (u16 x = 0; x < words; ++x) {
		dst[x] = (u16)((p0[x] & 0xff00u) | ((p1[x] >> 8) & 0x00ffu));
	}
	(void)p2;
	(void)p3;
}
