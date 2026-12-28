/* SPDX-License-Identifier: MPL-2.0 */
/* pack.c - packs a module for src/packed/entry.S, whose Unpack this has to suit.
   The data are runs of literal bytes and copies of what is there already. Numbers >= 1 are written with the bits below the highest one, each with
   a 0 in front, and a 1 at the end; bits come from bytes that are fetched when the last one is used up. After literals: bit 0 = copy again from the
   last distance, 1 = from a new one. After a copy: 0 = literals, 1 = new distance. New distance: number (d-1)/256 + 1, a byte (d-1)&255, number length - 1.
   The number 256 at that place is the end, so distances over 65280 cannot be used. */
#include <stdlib.h>
#include <string.h>
#include "rm.h"

#define FAR 65280
#define NEVER 0x3FFFFFFF
#define HASH 16384
#define PAIRS 65536
#define DEPTH 2048

struct Node {                                           /* the cheapest ways to have the first i bytes done */
	U32 lit, copy;                                  /* bits, if the last thing was a run of literals / a copy */
	U32 run;                                        /* length of that run */
	U32 from;                                       /* where that copy began: position * 4 + 2 (after literals) + 1 (last distance again) */
	U16 ldist, cdist;                               /* the last distance, in both cases */
	int next;                                       /* on the way back: where the next piece ends */
};

static int bits(U32 v)                                  /* a number costs so many */
{
	int n = 1;

	while (v >>= 1)
		n += 2;
	return n;
}

static struct { U8 *p; int size, at, left; } w;

static void bit(int b)
{
	if (!w.left) {
		w.at = w.size++;
		w.p[w.at] = 0;
		w.left = 8;
	}
	w.left--;
	if (b)
		w.p[w.at] |= 1 << w.left;
}

static void number(U32 v)
{
	U32 m = 1;

	while (m * 2 <= v)
		m *= 2;
	while (m >>= 1) {
		bit(0);
		bit(!!(v & m));
	}
	bit(1);
}

static void reach(struct Node *x, U32 cost, U32 dist, U32 from)
{
	if (cost < x->copy) {
		x->copy = cost;
		x->cdist = dist;
		x->from = from;
	}
}

U8 *pack(const U8 *d, int n, int *size)
{
	struct Node *x = malloc((n + 1) * sizeof(*x));
	int *head = malloc((HASH + PAIRS) * sizeof(int)), *pair = head + HASH, *prev = malloc((n + 1) * sizeof(int)), i, j, k, m, best, depth, first, lits;
	U8 *out = 0;

	if (!x || !head || !prev) {
		free(x);
		free(head);
		free(prev);
		fail("not enough memory to pack (%,d bytes)", (int)((n + 1) * (sizeof(*x) + sizeof(int)) + (HASH + PAIRS) * sizeof(int)));
		return 0;
	}
	for (i = 0; i < HASH + PAIRS; i++)
		head[i] = -1;
	for (i = 0; i <= n; i++) {
		x[i].lit = x[i].copy = NEVER;
		x[i].ldist = x[i].cdist = 1;
		x[i].run = x[i].from = 0;
	}
	x[0].copy = 0;                                  /* it begins with literals, without a bit in front */
	for (i = 0; i <= n; i++) {
		struct Node *a = x + i;
		U32 cost, h, h2;

		if (i) {
			struct Node *b = a - 1;
			U32 longer = b->lit < NEVER ? b->lit + 8 + (((b->run + 1) & b->run) == 0 ? 2 : 0) : NEVER;
			U32 fresh = b->copy < NEVER ? b->copy + 9 + (i > 1) : NEVER;

			if (longer <= fresh) {
				a->lit = longer;
				a->run = b->run + 1;
				a->ldist = b->ldist;
			} else {
				a->lit = fresh;
				a->run = 1;
				a->ldist = b->cdist;
			}
		}
		if (i >= n - 1)
			continue;                       /* (one byte is never worth a copy at the end: at most as good) */
		if (i && a->lit < NEVER && a->ldist <= i)
			for (k = 0, j = i - a->ldist; i + k < n && d[i + k] == d[j + k];) {
				k++;
				reach(a + k, a->lit + 1 + bits(k), a->ldist, i * 4 + 3);
			}
		/* a distance costs more the longer it is, so for two equal bytes only the nearest place matters, for more those with the same three */
		h2 = d[i] << 8 | d[i + 1];
		h = (d[i] << 10 ^ d[i + 1] << 5 ^ (i + 2 < n ? d[i + 2] : 0)) & (HASH - 1);
		if (i) {
			int after = a->lit <= a->copy ? 2 : 0;
			const U8 *p = d + i;

			cost = after ? a->lit : a->copy;
			best = 1;
			for (depth = DEPTH, j = pair[h2], first = 1; j >= 0 && i - j <= FAR && depth--; j = first ? head[h] : prev[j], first = 0) {
				const U8 *q = d + j;
				U32 all;

				if (q[best] != p[best] || q[0] != p[0] || q[1] != p[1])
					continue;
				for (k = 2; i + k < n && p[k] == q[k];)
					k++;
				if (k <= best)
					continue;
				all = cost + 1 + bits(((i - j - 1) >> 8) + 1) + 8;
				for (m = best + 1; m <= k; m++)
					reach(a + m, all + bits(m - 1), i - j, i * 4 + after);
				best = k;
				if (i + k == n)
					break;
			}
		}
		prev[i] = head[h];
		head[h] = pair[h2] = i;
	}
	free(prev);
	free(head);

	/* the way back, turned round: x[].next says where the next piece ends */
	lits = x[n].lit <= x[n].copy;
	for (i = n, k = -1; i > 0; i = j) {
		int was = lits;

		if (lits) {
			j = i - x[i].run;
			x[i].from = 0;
			lits = 0;
		} else {
			j = x[i].from >> 2;
			lits = x[i].from >> 1 & 1;
			x[i].from = x[i].from & 1 ? 1 : 2;
		}
		x[i].run = was;                         /* (literals or a copy end here) */
		x[i].next = k;
		k = i;
	}
	w.p = get_mem(n + n / 4 + 64);
	w.size = w.left = 0;
	for (i = 0; w.p && k >= 0; i = k, k = x[k].next) {
		struct Node *a = x + k;

		if (a->run) {
			if (i)
				bit(0);
			number(k - i);
			memcpy(w.p + w.size, d + i, k - i);
			w.size += k - i;
		} else if (a->from == 1) {
			bit(0);
			number(k - i);
		} else {
			bit(1);
			number(((a->cdist - 1) >> 8) + 1);
			w.p[w.size++] = a->cdist - 1;
			number(k - i - 1);
		}
	}
	free(x);
	if (!w.p)
		return 0;
	bit(1);
	number(256);
	out = w.p;
	*size = w.size;
	if (!unpack_same(out, *size, d, n)) {
		free(out);
		fail("the packer made a mistake");
		return 0;
	}
	return out;
}

/* unpacks and compares with what it should be */
static struct { const U8 *p, *end; U32 queue; int bad; } r;

static int take(void)
{
	if (r.p < r.end)
		return *r.p++;
	r.bad = 1;
	return 0xFF;
}

static int next(void)
{
	r.queue <<= 1;
	if (!(r.queue & 0xFF))
		r.queue = take() << 1 | 1;
	return r.queue >> 8 & 1;
}

static U32 value(void)
{
	U32 v = 1;

	while (!next() && !r.bad && v < 0x1000000)
		v = v * 2 + next();
	return v;
}

int unpack_same(const U8 *p, int size, const U8 *d, int n)
{
	int at = 0, dist = 1, new;
	U32 k, h;

	r.p = p;
	r.end = p + size;
	r.queue = 0x80;
	r.bad = 0;
	for (;;) {
		for (k = value(); k--; at++)
			if (r.bad || at >= n || take() != d[at])
				return 0;
		new = next();
		for (;;) {
			if (new) {
				if ((h = value()) == 256)
					return !r.bad && at == n && r.p == r.end;
				dist = (h - 1) * 256 + take() + 1;
				k = value() + 1;
			} else
				k = value();
			if (dist > at || r.bad)
				return 0;
			for (; k--; at++)
				if (at >= n || d[at] != d[at - dist])
					return 0;
			if (!next())
				break;
			new = 1;
		}
	}
}

/* a module that unpacks itself: src/packed/entry.S in front, as tools/packrom.py does it */
int pack_module(const struct Code *stub, const struct Code *m, const char *name, struct Code *out)
{
	static struct Tag t[4];
	int count = tags(m->d, m->n, 0, t, 4), i, last = 0, k, len = 0, size, text[2], n[2];
	U8 *plain, *small, *p;

	memset(out, 0, sizeof(*out));
	if (count != 1)
		return fail("%s has %d ROMTags", name, count);
	if (t[0].flags & 2)
		return fail("%s is started before there is memory", name);
	for (i = 0; i < 2; i++) {
		text[i] = be32(m->d + t[0].at + (i ? 18 : 14));
		if (text[i] < 0 || text[i] >= m->n)
			return fail("%s: its ROMTag has no name or no version text", name);
		for (n[i] = 0; text[i] + n[i] < m->n && m->d[text[i] + n[i]]; n[i]++)
			;
	}
	if (!(plain = get_mem(m->n + 3 * m->nrel + 3)))
		return 0;
	memcpy(plain, m->d, m->n);
	p = plain + m->n;
	for (i = 0; i < m->nrel; i++) {
		k = m->rel[i] - last;
		last = m->rel[i];
		if (k & 1 || k > 0x1FFFE || k <= 0) {
			free(plain);
			return fail("%s: relocation at $%x", name, last);
		}
		if (k < 512)
			*p++ = k / 2;
		else {
			*p++ = 0;
			put16(p, k / 2);
			p += 2;
		}
	}
	*p++ = 0;
	*p++ = 0;
	*p++ = 0;
	len = p - plain;
	small = pack(plain, len, &size);
	free(plain);
	if (!small)
		return 0;
	out->n = PAD4(stub->n + 10 + size + n[0] + 1 + n[1] + 1);
	out->d = get_mem(out->n);
	out->rel = get_mem((stub->nrel + 3) * sizeof(int));
	if (!out->d || !out->rel) {
		free(small);
		code_free(out);
		return 0;
	}
	memset(out->d, 0, out->n);
	memcpy(out->d, stub->d, stub->n);
	p = out->d + stub->n;
	put32(p, len);
	put32(p + 4, m->n);
	put16(p + 8, t[0].at);
	memcpy(p + 10, small, size);
	free(small);
	p += 10 + size;
	put32(out->d + 14, p - out->d);
	memcpy(p, m->d + text[0], n[0]);
	p += n[0] + 1;
	put32(out->d + 18, p - out->d);
	memcpy(p, m->d + text[1], n[1]);
	put32(out->d + 6, out->n);
	out->d[10] = t[0].flags & 0x7F;                 /* not RTF_AUTOINIT: the module's own tag has that */
	out->d[11] = t[0].ver;
	out->d[12] = t[0].type;
	out->d[13] = t[0].pri;
	memcpy(out->rel, stub->rel, stub->nrel * sizeof(int));
	out->nrel = stub->nrel;
	for (i = 6; i <= 18; i += i == 6 ? 8 : 4) {     /* 6, 14, 18; the stub may have them already */
		for (k = out->nrel; k > 0 && out->rel[k - 1] >= i; k--)
			;
		if (k < out->nrel && out->rel[k] == i)
			continue;
		memmove(out->rel + k + 1, out->rel + k, (out->nrel - k) * sizeof(int));
		out->rel[k] = i;
		out->nrel++;
	}
	return 1;
}
