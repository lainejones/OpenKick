/* SPDX-License-Identifier: MPL-2.0 */
/* What upstream takes from its own compiler's support file: string and memory calls, a longword at a time */
#include <stddef.h>

size_t strlen(const char *s) { const char *p = s; while (*p) p++; return p - s; }

void *memset(void *dst, int c, size_t n)
{
	unsigned char *d = dst;
	unsigned long v = (unsigned char)c;
	v |= v << 8; v |= v << 16;
	if (n >= 8) {
		while ((unsigned long)d & 3) { *d++ = c; n--; }
		for (; n >= 4; n -= 4) { *(unsigned long *)d = v; d += 4; }
	}
	while (n) { *d++ = c; n--; }
	return dst;
}

void *memmove(void *dst, const void *src, size_t n)
{
	unsigned char *d = dst;
	const unsigned char *s = src;
	if (d == s || !n) return dst;
	if (d < s || d >= s + n) {
		if (n >= 8 && !(((unsigned long)d ^ (unsigned long)s) & 1)) {	/* both even or both odd: the 68000 can do longs */
			if ((unsigned long)d & 1) { *d++ = *s++; n--; }
			for (; n >= 4; n -= 4) { *(unsigned long *)d = *(const unsigned long *)s; d += 4; s += 4; }
		}
		while (n) { *d++ = *s++; n--; }
	} else {
		d += n; s += n;
		while (n) { *--d = *--s; n--; }
	}
	return dst;
}

void *memcpy(void *dst, const void *src, size_t n) { return memmove(dst, src, n); }

/* gcc's signed divisions, on the unsigned ones in math.S */
long __divsi3(long a, long b)
{
	unsigned long q = (a < 0 ? 0UL - a : (unsigned long)a) / (b < 0 ? 0UL - b : (unsigned long)b);
	return (a ^ b) < 0 ? 0UL - q : q;
}
long __modsi3(long a, long b)
{
	unsigned long r = (a < 0 ? 0UL - a : (unsigned long)a) % (b < 0 ? 0UL - b : (unsigned long)b);
	return a < 0 ? 0UL - r : r;
}
