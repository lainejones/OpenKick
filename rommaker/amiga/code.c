/* SPDX-License-Identifier: MPL-2.0 */
/* code.c - module files, ROMTags, the ROM's checksum: tools/okrom.py in C */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rm.h"

U8 *file_read(const char *path, int *n)
{
	FILE *f = fopen(path, "rb");
	U8 *d = 0;
	long size;

	if (!f) {
		fail(path_exists(path) == 1 ? "not enough memory to read %s" : "cannot read %s", path);
		return 0;
	}
	if (fseek(f, 0, SEEK_END) || (size = ftell(f)) < 0 || size > 0x400000 || fseek(f, 0, SEEK_SET))
		fail("cannot read %s", path);
	else if ((d = get_mem(size))) {
		if (fread(d, 1, size, f) != (size_t)size) {
			free(d);
			d = 0;
			fail("cannot read %s", path);
		}
		*n = size;
	}
	fclose(f);
	return d;
}

void code_free(struct Code *c)
{
	free(c->d);
	free(c->rel);
	memset(c, 0, sizeof(*c));
}

static void sort(int *a, int n)
{
	int gap, i, j;

	for (gap = n / 2; gap; gap = gap == 2 ? 1 : gap * 5 / 11)
		for (i = gap; i < n; i++) {
			int v = a[i];

			for (j = i; j >= gap && a[j - gap] > v; j -= gap)
				a[j] = a[j - gap];
			a[j] = v;
		}
}

/* a linked file with exactly one hunk. Two rounds over the relocations: count, then take */
static int hunks(const char *path, const U8 *d, int len, struct Code *c)
{
	int round, p, size, t, n, i, at = -1, count, start;
#define NEED(k) do { if ((k) < 0 || (k) > len - p) return fail("%s: the file ends too early", path); } while (0)
#define L(o) ((int)be32(d + (o)))

	if (len < 24 || L(0) != 0x3F3)
		return fail("%s: not an Amiga executable", path);
	if (L(4))
		return fail("%s: resident library names in the header", path);
	if (L(8) != 1)
		return fail("%s: %d hunks - a ROM module must be one CODE hunk without BSS", path, L(8));
	size = L(20) & 0x3FFFFFFF;
	if (size > SIZE / 4)
		return fail("%s: too long", path);
	size *= 4;
	for (round = 0; round < 2; round++) {
		count = 0;
		for (p = 24; p < len;) {
			NEED(4);
			t = L(p) & 0x3FFFFFFF;
			p += 4;
			if (t == 0x3F2)
				break;
			if (t == 0x3E9 || t == 0x3EA) {
				NEED(4);
				n = L(p);
				p += 4;
				if (n < 0 || n > len / 4)
					return fail("%s: the file ends too early", path);
				NEED(4 * n);
				at = p;
				c->n = 4 * n;
				p += 4 * n;
			} else if (t == 0x3EC || t == 0x3F7 || t == 0x3FC) {
				int w = t == 0x3EC ? 4 : 2;

				for (start = p;;) {
					NEED(w);
					n = w == 4 ? L(p) : (int)be16(d + p);
					p += w;
					if (!n)
						break;
					if (n < 0 || n > len / w)
						return fail("%s: the file ends too early", path);
					NEED(w * (n + 1));
					if (w == 4 ? L(p) : (int)be16(d + p))
						return fail("%s: relocation to another hunk", path);
					p += w;
					for (i = 0; i < n; i++, p += w)
						if (round)
							c->rel[count + i] = w == 4 ? L(p) : (int)be16(d + p);
					count += n;
				}
				p += (p - start) & 3;
			} else if (t == 0x3F0) {
				for (;;) {
					NEED(4);
					n = L(p) & 0xFFFFFF;
					if (!L(p))
						break;
					if (n > len / 4)
						return fail("%s: the file ends too early", path);
					NEED(4 * n + 8);
					p += 4 * n + 8;
				}
				p += 4;
			} else if (t == 0x3F1) {
				NEED(4);
				n = L(p);
				p += 4;
				if (n < 0 || n > len / 4)
					return fail("%s: the file ends too early", path);
				NEED(4 * n);
				p += 4 * n;
			} else
				return fail("%s: hunk type $%x is not supported", path, t);
		}
		if (!round && !(c->rel = get_mem(count * sizeof(int))))
			return 0;
	}
	if (at < 0)
		return fail("%s: no code", path);
	if (size > c->n)
		return fail("%s: has %d bytes of BSS - a ROM module cannot have any", path, size - c->n);
	if (!(c->d = get_mem(c->n)))
		return 0;
	memcpy(c->d, d + at, c->n);
	c->nrel = count;
	sort(c->rel, count);
	for (i = 0; i < count; i++)
		if (c->rel[i] < 0 || c->rel[i] > c->n - 4 || be32(c->d + c->rel[i]) > (U32)c->n)
			return fail("%s: bad relocation at $%x", path, c->rel[i]);
	return 1;
}

int hunk_read(const char *path, struct Code *c)
{
	int n, ok;
	U8 *d = file_read(path, &n);

	memset(c, 0, sizeof(*c));
	if (!d)
		return 0;
	ok = hunks(path, d, n, c);
	free(d);
	if (!ok)
		code_free(c);
	return ok;
}

/* found the way exec does it: match word, own address, on behind rt_EndSkip */
int tags(const U8 *d, int n, U32 base, struct Tag *t, int max)
{
	int o = 0, k = 0;

	while (o < n - 26 && k < max) {
		if (d[o] == 0x4A && d[o + 1] == 0xFC && be32(d + o + 2) == base + o) {
			int name = be32(d + o + 14) - base, i = 0;

			t[k].at = o;
			t[k].end = be32(d + o + 6) - base;
			t[k].flags = d[o + 10];
			t[k].ver = d[o + 11];
			t[k].type = d[o + 12];
			t[k].pri = (signed char)d[o + 13];
			if (name >= 0 && name < n) {
				while (name < n && d[name] && d[name] <= ' ')
					name++;
				while (name < n && d[name] && i < NAMELEN - 1)
					t[k].name[i++] = d[name++];
				while (i && (U8)t[k].name[i - 1] <= ' ')
					i--;
			}
			t[k].name[i] = 0;
			if (t[k].end > o && t[k].end <= n) {
				o = t[k++].end & ~1;
				continue;
			}
			k++;
		}
		o += 2;
	}
	return k;
}

/* the long at SIZE - 24 that makes the whole image add up to $FFFFFFFF, carries added again */
U32 checksum(const U8 *d)
{
	U32 total = 0, v;
	int i;

	for (i = 0; i < SIZE; i += 4)
		if (i != SIZE - FOOTER) {
			v = be32(d + i);
			total += v;
			if (total < v)
				total++;
		}
	return ~total;
}
