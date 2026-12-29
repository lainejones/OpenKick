/* SPDX-License-Identifier: MPL-2.0 */
/* split.c - any Amiga ROM image taken apart: romsplit.py in C. How it works is said there; what is changed here has to be changed there */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rt.h"
#include "modtab.h"

#define KB 1024
#ifdef __amigaos__
#define W(p) (*(const U16 *)(p))                        /* only even places */
#define L(p) (*(const U32 *)(p))
#else
#define L(p) be32(p)
#define W(p) be16(p)
#endif

const char *const sure_text[] = {"known", "worked out", "unsure"};
int rt_one_chip;

int grow(void *list, int n, int size)                   /* 16, 32, 64... */
{
	void **l = list, *p;

	if (n && (n < 16 || n & (n - 1)))
		return 1;
	if (!(p = get_mem((n ? 2 * n : 16) * size)))
		return 0;
	if (n) {
		memcpy(p, *l, n * size);
		free(*l);
	}
	*l = p;
	return 1;
}

static int min(int a, int b) { return a < b ? a : b; }
static int max(int a, int b) { return a > b ? a : b; }

/* ---- the image as the CPU sees it */

static void exchange(U8 *d, int n)
{
	int i;
	U8 t;

	for (i = 0; i + 1 < n; i += 2) {
		t = d[i];
		d[i] = d[i + 1];
		d[i + 1] = t;
	}
}

static int once(const U8 *d, int n)                     /* a file with the same thing twice (or four times) in it */
{
	while (n >= 16 * KB && !(n & 1) && !memcmp(d, d + n / 2, n / 2))
		n /= 2;
	return n;
}

/* the next thing from i on that can be a ROMTag, or -1; the address it says it has. flip: the bytes of each word are exchanged */
static int next_tag(const U8 *d, int i, int end, int flip, U32 *addr)
{
	int match = flip ? 0xFC4A : 0x4AFC;

	for (; i + 26 <= end; i += 2)
		if (W(d + i) == match) {
			U32 a = be32(d + i + 2);

			if (flip)
				a = (a & 0xFF00FF) << 8 | (a >> 8 & 0xFF00FF);
			if (!(a & 1) && a >= (U32)i && a < 0x1000000) {
				*addr = a;
				return i;
			}
		}
	return -1;
}

struct Vote { U32 base; int n; };
#define MAXVOTES 300

static int count_votes(const U8 *d, int start, int end, int flip, struct Vote *v)         /* how many ROMTags say the same about the ROM's address */
{
	int i, k, n = 0;
	U32 a;

	for (i = start; (i = next_tag(d, i, end, flip, &a)) >= 0; i += 2) {
		for (k = 0; k < n && v[k].base != a - i; k++)
			;
		if (k == n) {
			if (n == MAXVOTES)
				continue;
			v[n].base = a - i;
			v[n++].n = 0;
		}
		v[k].n++;
	}
	return n;
}

static struct Vote votes[MAXVOTES];

static int score(const U8 *d, int n, int flip)
{
	int k = count_votes(d, 0, n, flip, votes), good = 0;
	U32 head = be32(d);

	while (k--)
		if (votes[k].n > 1 || !(votes[k].base & 0xFFFF))
			good += votes[k].n;
	return 2 * good + (flip ? head == 0x1111F94E || head == 0x1411F94E || head == 0x1611F94E : head == 0x11114EF9 || head == 0x11144EF9 || head == 0x11164EF9);
}

static void did(struct Rom *r, const char *f, const char *a, int b)
{
	if (r->ndid < 8)
		fmt(r->did[r->ndid++], sizeof(r->did[0]), f, a, b);
}

static U8 *read_rom(struct Rom *r, const char *path, int *n)
{
	static char dir[PATHLEN];
	U8 *d, *key;
	int i, k;

	if (!(d = file_read(path, n)))
		return 0;
	if (*n < 8 * KB || *n > 4096 * KB) {
		fail("%s: %d bytes, that is no ROM image", path_file(path), *n);
		free(d);
		return 0;
	}
	if (memcmp(d, "AMIROMTYPE1", 11))
		return d;
	path_drawer(path, dir);
	path_add(dir, "rom.key");
	if (path_exists(dir) != 1 || !(key = file_read(dir, &k)) || !k) {
		fail("this ROM file is encrypted (Amiga Forever). Put your rom.key into the same drawer");
		free(d);
		return 0;
	}
	*n -= 11;
	for (i = 0; i < *n; i++)
		d[i] = d[i + 11] ^ key[i % k];
	free(key);
	did(r, "decrypted with rom.key", "", 0);
	return d;
}

static void interleave(const U8 *hi, const U8 *lo, int n, int swap, U8 *out)
{
	int i;

	for (i = 0; i < n; i += 2, out += 4) {
		out[0] = hi[i + swap];
		out[1] = hi[i + 1 - swap];
		out[2] = lo[i + swap];
		out[3] = lo[i + 1 - swap];
	}
}

/* two chips' contents into one image, the best way; 0: they do not belong together (or no memory) */
static U8 *chips(struct Rom *r, const U8 *a, int na, const U8 *b, int nb, int *n)
{
	int way, s, best = 1, k = -1;
	U8 *d;

	rm_err[0] = 0;
	na = once(a, na);
	nb = once(b, nb);
	if (na != nb || na & 1 || !(d = get_mem(2 * na)))
		return 0;
	for (way = 0; way < 4; way++) {
		interleave(way & 2 ? b : a, way & 2 ? a : b, na, way & 1, d);
		if ((s = score(d, 2 * na, 0)) > best) {
			best = s;
			k = way;
		}
	}
	if (k < 0) {
		free(d);
		return 0;
	}
	interleave(k & 2 ? b : a, k & 2 ? a : b, na, k & 1, d);
	*n = 2 * na;
	did(r, "two chips put together", "", 0);
	did(r, k & 2 ? "the second file is the high chip" : "the first file is the high chip", "", 0);
	if (k & 1)
		did(r, "bytes exchanged", "", 0);
	return d;
}

static const char *const pairs[][2] = {{"hi", "lo"}, {"high", "low"}, {"u6a", "u6b"}, {"u175", "u176"}, {"u181", "u180"}, {"rom0", "rom1"}, {"even", "odd"},
	{"391773", "391774"}};

static int lower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
static int letter(int c) { c = lower(c); return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'); }

static int partner(const char *path, char *out)         /* the other chip's file next to this one */
{
	const char *name = path_file(path);
	int i, k, n, len = strlen(name), at;

	for (i = 0; i < (int)(sizeof(pairs) / sizeof(pairs[0])); i++)
		for (k = 0; k < 2; k++) {
			const char *from = pairs[i][k], *to = pairs[i][!k];

			n = strlen(from);
			for (at = 0; at + n <= len; at++) {
				int j = 0;

				while (j < n && lower(name[at + j]) == from[j])
					j++;
				if (j < n || (at && letter(name[at - 1])) || letter(name[at + n]) || strlen(path) + 4 > PATHLEN)
					continue;
				strcpy(out, path);
				strcpy(out + (name - path) + at, to);
				strcat(out, name + at + n);
				if (path_exists(out) == 1)
					return 1;
			}
		}
	return 0;
}

static int prepare(struct Rom *r, const char *path)     /* r->image: as in the file -> as the CPU sees it, once */
{
	static char other[PATHLEN];
	int s = score(r->image, r->n, 0), t = r->n & 1 ? 0 : score(r->image, r->n, 1), n, k, one;
	U8 *d, *e;

	if (t > s) {
		exchange(r->image, r->n);
		did(r, "bytes exchanged", "", 0);
		s = t;
	}
	if (s < 2) {
		d = r->image;
		if (path && partner(path, other) && (e = read_rom(r, other, &n))) {
			U8 *x;

			did(r, "with %s", path_file(other), 0);
			x = chips(r, d, r->n, e, n, &n);
			free(e);
			if (x) {
				free(d);
				r->image = x;
				r->n = n;
				return 1;
			}
			if (rm_err[0])
				return 0;
		}
		k = be32(d);
		rt_one_chip = k == 0x111400F8 || k == 0x1411F800 || k == 0x111100FC || k == 0x1111FC00
			|| ((W(d) == 0x4EF9 || W(d) == 0xF94E) && (W(d + 2) == 0x00D2 || W(d + 2) == 0xD200));
		return fail("no Amiga ROM modules in this file.%s", rt_one_chip ? " It looks like one of two chips: open both files together" : "");
	}
	n = count_votes(r->image, 0, r->n, 0, votes);
	for (k = 0, one = 0; k < n; k++)
		if (votes[k].n > votes[one].n)
			one = k;
	if (n && (votes[one].base & 0xFFFF) == 0xFFF8) {        /* a file for KickIt and the like */
		r->n -= 8;
		memmove(r->image, r->image + 8, r->n);
		did(r, "8 bytes in front of the image left out", "", 0);
	}
	one = once(r->image, r->n);
	if (one < r->n)
		did(r, "%s%d times the same in the file, one taken", "", r->n / one);
	r->n = one;
	return 1;
}

static void find_parts(struct Rom *r)                   /* a file can hold more than one ROM (Kickstart and extended ROM) */
{
	int step = r->n > 256 * KB ? 256 * KB : r->n, s, e, k, n, best, has[MAXPARTS], i, o;
	struct Part *p;
	U32 base;

	for (s = 0; s < r->n; s += step) {
		e = min(s + step, r->n);
		n = count_votes(r->image, s, e, 0, votes);
		for (k = 1, best = 0; k < n; k++)
			if (votes[k].n > votes[best].n || (votes[k].n == votes[best].n && !(votes[k].base & 0xFFFF) && votes[best].base & 0xFFFF))
				best = k;
		base = n ? votes[best].base + s : 0;
		p = r->nparts ? r->parts + r->nparts - 1 : 0;
		if (p && (!n || (has[r->nparts - 1] && base - s == p->base - p->start)))
			p->end = e;
		else if (p && !has[r->nparts - 1]) {
			p->end = e;
			p->base = base - (s - p->start);
			has[r->nparts - 1] = 1;
		} else {
			p = r->parts + r->nparts;
			p->start = s;
			p->end = e;
			p->base = base;
			has[r->nparts++] = n > 0;
		}
	}
	for (i = o = 0; i < r->nparts; i++)
		if (has[i])
			r->parts[o++] = r->parts[i];
	r->nparts = o;
}

/* ---- ROMTags */

static int blank(int c) { return (c >= 9 && c <= 13) || (c >= 28 && c <= 32) || c == 0x85 || c == 0xA0; }

static char *text_at(const U8 *d, int n, int p)         /* one line, no odd letters */
{
	int e, i, k = 0;
	static char t[124];

	t[0] = 0;
	if (p >= 0 && p < n) {
		for (e = p; e < n && d[e]; e++)
			;
		if (e < n) {
			while (p < e && blank(d[p]))
				p++;
			while (e > p && blank(d[e - 1]))
				e--;
			e = min(e, p + 120);
			for (i = p; i < e; i++)
				if ((d[i] > 32 && d[i] < 127) || d[i] > 160)
					t[k++] = d[i];
				else if (k && t[k - 1] != ' ')
					t[k++] = ' ';
			if (k && t[k - 1] == ' ')
				k--;
			t[k] = 0;
		}
	}
	return copy_text(t);
}

static int from(U32 v, U32 base) { return (int)(v > 0x7FFFFFFF ? 0x7FFFFFFF : v) - (int)base; }

void rtags_free(struct RTag *t, int n)
{
	int i;

	for (i = 0; i < n; i++) {
		free(t[i].name);
		free(t[i].id);
	}
	free(t);
}

int rtags(const U8 *d, int size, U32 base, struct RTag **out)
{
	struct RTag *l = 0, *t;
	int i, n = 0;
	U32 a;

	*out = 0;
	for (i = 0; (i = next_tag(d, i, size, 0, &a)) >= 0; i += 2) {
		if (a != base + i || (n && i < l[n - 1].at + 26))
			continue;
		if (!grow(&l, n, sizeof(*l)))
			goto no;
		t = l + n++;
		t->at = i;
		t->end = from(be32(d + i + 6), base);
		t->flags = d[i + 10];
		t->ver = d[i + 11];
		t->pri = d[i + 13] - (d[i + 13] & 0x80 ? 256 : 0);
		t->text = from(be32(d + i + 14), base);
		t->init = from(be32(d + i + 22), base);
		t->name = text_at(d, size, t->text);
		t->id = text_at(d, size, from(be32(d + i + 18), base));
		if (!t->name || !t->id)
			goto no;
	}
	*out = l;
	return n;
no:
	rtags_free(l, n);
	return -1;
}

/* ---- addresses in a module */

static int in_list(const int *l, int n, int v)
{
	while (n--)
		if (l[n] == v)
			return 1;
	return 0;
}

static int is_address(const U8 *p, U32 at, int n)
{
	U32 v = be32(p);

	return v - at <= (U32)n && v != 0xF80000;
}

/* is the long at o, that looks like an address in this module, the middle of an instruction and what follows it? */
static int number(const U8 *d, int n, int o, U32 at)
{
	int w, top, ea, to;

	if (o < 2 || (o >= 4 && be32(d + o - 4) - at <= (U32)n))        /* in a table of addresses */
		return 0;
	w = W(d + o - 2);
	top = w >> 12;
	ea = w & 0x3F;
	to = w >> 6 & 7;
	return (top == 6 && !(w & 0xFF))                                /* bcc.w */
		|| (top == 1 && ea == 0x3C && (to == 0 || (to >= 2 && to <= 4)))        /* move.b #x */
		|| (top == 1 && to == 5)                                /* move.b x,d(An) */
		|| (top >= 1 && top <= 3 && ea >= 0x28 && ea <= 0x2F && to < 5)         /* move d(An),x */
		|| ((top == 2 || top == 3) && to == 5 && ea < 0x28)     /* move Rn,d(An) */
		|| (w & 0xF1F8) == 0x41E8 || (w & 0xF1FF) == 0x41FA;    /* lea */
}

/* the places of the addresses in a module, into m->rel */
static int find_rel(const U8 *d, struct Mod *m, U32 base)
{
	const U8 *p = d + m->start;
	U32 at = base + m->start, v;
	int n = m->end - m->start, o, i, last = -4, no, yes, inside, simple = !m->nsub && !(m->k && m->k->nyes);

	m->nrel = 0;
	m->rel = 0;

	for (o = 0; o < n - 3; o += 2) {
		const struct Known *t;
		int q = o;

		v = L(p + o) - at;
		if (v > (U32)n && simple)                       /* nearly always */
			continue;
		t = m->k;
		inside = 0;
		for (i = 0; i < m->nsub; i++)                   /* what is known in it stays as the table says */
			if (o >= m->sub[i].start - m->start && o < m->sub[i].end - m->start) {
				t = m->sub[i].k;
				q = o - (m->sub[i].start - m->start);
				inside = 1;
				break;
			}
		no = t && in_list(t->no, t->nno, q);
		yes = t && in_list(t->yes, t->nyes, q);
		if (!yes && (no || at < 0x10000 || !is_address(p + o, at, n)))  /* a card's ROM without an address of its own: any small number would look like one */
			continue;
		if (m->sure != KNOWN) {
			if (!yes && !inside && number(p, n, o, at))
				continue;
			if (o < last + 4) {                     /* two cannot overlap */
				if (!yes)
					continue;
			} else
				last = o;
		}
		if (!grow(&m->rel, m->nrel, sizeof(int)))
			return 0;
		m->rel[m->nrel++] = o;
	}
	return 1;
}

static void shift(U8 *p, const int *rel, int n, U32 by, int back)       /* back: undoes it, also where two overlap */
{
	int i;

	for (i = 0; i < n; i++) {
		U8 *q = p + rel[back ? n - 1 - i : i];

		put32(q, be32(q) + by);
	}
}

/* is this module what the table says? 1 yes, 0 no, -1 no memory */
static int is_known(U8 *d, int start, const struct Known *k, U32 base)
{
	struct Mod m;
	U32 crc;

	memset(&m, 0, sizeof(m));
	m.start = start;
	m.end = start + k->len;
	m.k = k;
	if (!find_rel(d, &m, base)) {
		free(m.rel);
		return -1;
	}
	shift(d + start, m.rel, m.nrel, -(base + start), 0);
	crc = crc32_add(0, d + start, k->len);
	shift(d + start, m.rel, m.nrel, base + start, 1);
	free(m.rel);
	return crc == k->crc;
}

U32 mod_mark(struct Part *p, struct Mod *m)
{
	U32 c;

	shift(p->d + m->start, m->rel, m->nrel, -(p->base + m->start), 0);
	c = crc32_add(0, p->d + m->start, m->end - m->start);
	shift(p->d + m->start, m->rel, m->nrel, p->base + m->start, 1);
	return c;
}

/* ---- where one module ends and the next begins */

struct Ref { int a; U32 t; };                           /* t: the target, in the upper byte the weight */
#define TO(r) ((int)((r)->t & 0xFFFFFF))
#define WEIGHT(r) ((int)((r)->t >> 24))

/* all that looks like an address or a jump, in the order of the places. How many, -1 no memory */
static int references(const U8 *d, int size, U32 base, struct Ref **refs)
{
	struct Ref *out = get_mem((size / 16 + 1) * sizeof(*out)), *p;
	int n = size & ~3, words = n / 2, i, k = 0, room = size / 16 + 1, t, weight, first = base >> 16, tops = (int)((base + n - 1) >> 16) - first;

	*refs = out;
	if (!out)
		return -1;
	for (i = 0; i < words - 1; i++) {
		int w = W(d + 2 * i);

		if ((U32)(w - first) <= (U32)tops) {
			int b = i ? W(d + 2 * i - 2) : 0;       /* move.b #x,d(An) and the like: the $00xx is a number */
			int c = b & 0xF1C0, e = b >> 8;

			t = (int)((U32)w << 16 | W(d + 2 * i + 2)) - (int)base;
			if (t <= 0 || t >= n || (b & 0xF03F) == 0x103C || c == 0x1140 || c == 0x1080 || c == 0x10C0
			    || (!(b & 0xC0) && (e == 2 || e == 4 || e == 6 || e == 10 || e == 12)))
				continue;
			weight = 6;
		} else {
			int lea, jump, v;

			if (w >> 12 != 4 && w >> 12 != 6)
				continue;
			lea = w == 0x487A || (w & 0xF1FF) == 0x41FA;
			jump = (w & 0xF0FF) == 0x6000;
			if (!lea && !jump && w != 0x4EBA && w != 0x4EFA)
				continue;
			v = W(d + 2 * i + 2);
			t = 2 * i + 2 + (v & 0x8000 ? v - 0x10000 : v);
			if (t < 0 || t >= n || !v || (v & 1 && !lea))
				continue;
			weight = jump && w != 0x6100 ? 1 : 2;
		}
		if (k == room) {
			if (!(p = get_mem(2 * room * sizeof(*out))))
				return -1;
			memcpy(p, out, k * sizeof(*out));
			free(out);
			*refs = out = p;
			room *= 2;
		}
		out[k].a = 2 * i;
		out[k++].t = t | (U32)weight << 24;
	}
	return k;
}

static int first_ref(const struct Ref *r, int n, int a) /* bisect: the first one at a or behind it */
{
	int lo = 0, hi = n, m;

	while (lo < hi) {
		m = (lo + hi) / 2;
		if (r[m].a < a)
			lo = m + 1;
		else
			hi = m;
	}
	return lo;
}

/* for every multiple of 4 from first to last: the weight of the references that cross it, only those from lo..hi to lo..hi */
static int *crossings(const struct Ref *refs, int nrefs, int lo, int hi, int first, int last)
{
	int n = (last - first) / 4 + 1, i, a, t, x, y, c = 0, end = first_ref(refs, nrefs, hi);
	int *out = get_mem((n + 1) * sizeof(int));

	if (!out)
		return 0;
	memset(out, 0, (n + 1) * sizeof(int));
	for (i = first_ref(refs, nrefs, lo); i < end; i++) {
		a = refs[i].a;
		t = TO(refs + i);
		if (t < lo || t >= hi)
			continue;
		if (t < a) {
			x = t;
			t = a + 2;
			a = x;
		}
		x = max(((a - first) >> 2) + 1, 0);
		y = min((t - first - 1) >> 2, n - 1);
		if (x <= y) {
			out[x] += WEIGHT(refs + i);
			out[y + 1] -= WEIGHT(refs + i);
		}
	}
	for (i = 0; i < n; i++)
		out[i] = c += out[i];
	return out;
}

static int least_of(const int *c, int n)
{
	int m = *c;

	while (n--)
		if (c[n] < m)
			m = c[n];
	return m;
}

static int nth(int *c, int n, int k)                    /* the k-th smallest; mixes c */
{
	int lo = 0, hi = n - 1, i, j, v, t;

	while (lo < hi) {
		v = c[(lo + hi) / 2];
		for (i = lo, j = hi; i <= j;) {
			while (c[i] < v) i++;
			while (c[j] > v) j--;
			if (i <= j) {
				t = c[i];
				c[i++] = c[j];
				c[j--] = t;
			}
		}
		if (k <= j) hi = j;
		else if (k >= i) lo = i;
		else break;
	}
	return c[k];
}

/* the border between ROMTags t and u: 1, *where and *sure; 0: they are one module; -1 no memory. See border() in romsplit.py */
static int border(const U8 *d, int size, const struct Ref *refs, int nrefs, const struct RTag *t, const struct RTag *u, int far, int *where, int *sure)
{
	int top = u->at & ~3, end = t->at + 26 <= t->end && t->end <= u->at + 2 ? t->end : t->at + 26, lo = min((end + 3) & ~3, top);
	int *c, *v, n, least, i, j, p, limit, quiet, named, first;

	if (u->at - t->at <= 28)
		return 0;
	if (!(c = crossings(refs, nrefs, t->at, far, lo, top)))
		return -1;
	n = (top - lo) / 4 + 1;
	least = least_of(c, n);
	if ((t->end == u->at || t->end == u->at - 1 || t->end == u->at - 2) && ((max(t->init, t->text) > u->at && t->init < size)
	    || (t->at <= u->init && u->init < u->at) || (t->at <= u->text && u->text < u->at))) {
		free(c);
		return 0;
	}
	if (c[0] <= least + 1 && t->end == end) {
		named = 0x7FFFFFFF;                             /* what the next module has an address of is its own */
		for (i = first_ref(refs, nrefs, lo); i < nrefs && refs[i].a < far; i++) {
			int b = TO(refs + i);

			if (WEIGHT(refs + i) == 6 && b >= lo && b <= top && refs[i].a >= b && !(b & 3) && b < named)
				named = b;
		}
		for (p = lo; p < top && p != named && !be32(d + p) && c[(p + 4 - lo) / 4] <= least + 1; p += 4)
			;
		if (top - p <= 16 || c[n - 1] > least + 1) {
			i = (p + 16 - lo) / 4;
			*where = p;
			*sure = top - p <= 16 || least_of(c + i, n - i) > least + 5;
			free(c);
			return 1;
		}
	}
	first = (t->at + 29) & ~3;
	if (!(v = crossings(refs, nrefs, t->at, far, first, top))) {
		free(c);
		return -1;
	}
	i = (top - first) / 4 + 1;
	limit = least + max(1, nth(v, i, i / 2) / 16);
	free(v);
	for (j = n - 1; c[j] > limit; j--)                      /* the last quiet stretch */
		;
	for (i = j; i && c[i - 1] <= limit; i--)
		;
	quiet = least_of(c + i, j - i + 1);
	while (c[j] > quiet + 1)
		j--;
	free(c);
	p = lo + 4 * j;
	*sure = quiet <= 2 && p == top;
	if (p == top && p - 4 >= lo && be32(d + p - 4) == 0x70FF4E75)
		p -= 4;                                         /* "return -1" for who starts the file from a shell: the next one's */
	*where = p;
	return 1;
}

/* ---- modules that were linked as one piece */

static int ended(const U8 *d, int p)
{
	int a, b, c;

	if (p < 8)
		return 0;
	a = W(d + p - 6);
	b = W(d + p - 4);
	c = W(d + p - 2);
	return c == 0x4E75 || c == 0x4E73 || c == 0x4E77 || c == 0x4ED0 || c == 0x4ED1 || (c >= 0x4ED4 && c <= 0x4ED6)
		|| b == 0x6000 || b == 0x4EFA || b == 0x4EED || b == 0x4EEE || a == 0x4EF9
		|| (c >> 8 == 0x60 && (c & 255) != 0 && (c & 255) != 255) || (b == 0x4E75 && !c);
}

struct Link { int i, j, n; };

static int linked(const U8 *d, int size, const struct Mod *mods, int nmods, struct Link **out)
{
	struct Link *l = 0, t;
	int n = 0, i, j, k, o, a, b, w, x, to;

	*out = 0;
	for (i = 0; i < nmods; i++) {
		const struct Mod *m = mods + i;

		if (!m->ntags)
			continue;
		for (o = m->start; o < m->end - 3; o += 2) {
			w = W(d + o);
			if (w != 0x4EFA && w != 0x4EBA && w != 0x6000 && w != 0x6100)
				continue;
			x = W(d + o + 2);
			if (x & 1)
				continue;
			to = o + 2 + (x & 0x8000 ? x - 0x10000 : x);
			if ((to >= m->start && to < m->end) || to <= 0 || to >= size || !ended(d, to))
				continue;
			for (j = nmods - 1; mods[j].start > to; j--)
				;
			if (!mods[j].ntags)
				continue;
			a = min(i, j);
			b = max(i, j);
			for (k = 0; k < n && (l[k].i != a || l[k].j != b); k++)
				;
			if (k == n) {
				if (!grow(&l, n, sizeof(*l))) {
					free(l);
					return -1;
				}
				l[n].i = a;
				l[n].j = b;
				l[n++].n = 0;
			}
			l[k].n += w >> 8 == 0x4E ? 2 : 1;
		}
	}
	for (i = k = 0; i < n; i++)                             /* one JMP or JSR is enough, of BRA and BSR it takes two */
		if (l[i].n >= 2)
			l[k++] = l[i];
	for (i = 1; i < k; i++)
		for (t = l[i], j = i; j && (l[j - 1].i > t.i || (l[j - 1].i == t.i && l[j - 1].j > t.j)); j--) {
			l[j] = l[j - 1];
			l[j - 1] = t;
		}
	*out = l;
	return k;
}

static int add_sub(struct Mod *a, const struct Mod *m)
{
	if (!grow(&a->sub, a->nsub, sizeof(*a->sub)))
		return 0;
	a->sub[a->nsub].start = m->start;
	a->sub[a->nsub].end = m->end;
	a->sub[a->nsub++].k = m->k;
	return 1;
}

static void pin(struct Mod *a, const struct Mod *b)
{
	if (a->npins < MAXPINS)
		a->pins[a->npins++] = b->tag;
}

static int join(struct Mod *mods, int *nmods, const struct Link *l, int nl)
{
	int i, k, far, bytes, group, o = 0;

	for (; nl--; l++) {
		if (mods[l->i].sure == KNOWN && mods[l->j].sure == KNOWN)
			continue;
		for (k = l->i + 1, far = bytes = 0; k < l->j; k++) {
			far |= !mods[k].ntags && mods[k].group < 0;
			bytes += mods[k].end - mods[k].start;
		}
		if (far || bytes > 4 * KB) {
			pin(mods + l->i, mods + l->j);
			pin(mods + l->j, mods + l->i);
			continue;
		}
		for (k = l->i, group = 0x7FFFFFFF; k <= l->j; k++)
			group = min(group, mods[k].group < 0 ? k : mods[k].group);
		for (k = l->i; k <= l->j; k++)
			mods[k].group = group;
	}
	for (i = 0; i < *nmods; i++) {
		struct Mod *m = mods + i, *a = o ? mods + o - 1 : 0;

		if (!a || m->group < 0 || a->group != m->group) {
			mods[o++] = *m;
			continue;
		}
		if (!a->joined && a->sure == KNOWN && !add_sub(a, a))
			return 0;
		a->joined = 1;
		if (m->sure == KNOWN && !add_sub(a, m))
			return 0;
		if (!a->ntags)
			a->tag = m->tag;
		a->ntags += m->ntags;
		a->end = m->end;
		a->sure = a->sure == UNSURE || m->sure == UNSURE ? UNSURE : WORKED_OUT;
		a->k = 0;
	}
	*nmods = o;
	return 1;
}

/* ---- one ROM */

void mod_version(const char *id, int ver, char *out)    /* the first 40.1 in it */
{
	const char *p, *q, *r;

	for (p = id; *p; p++) {
		if (*p < '0' || *p > '9' || (p > id && (letter((U8)p[-1]) || p[-1] == '_')))
			continue;
		for (q = p; *q >= '0' && *q <= '9'; q++)
			;
		if (q - p > 3 || *q != '.')
			continue;
		for (r = q + 1; *r >= '0' && *r <= '9'; r++)
			;
		if (r == q + 1 || r - q - 1 > 4 || letter((U8)*r) || *r == '_')
			continue;
		fmt(out, min(12, r - p + 1), "%s", p);
		return;
	}
	fmt(out, 12, "%d", ver);
}

void file_name(const char *name, const char *version, int module, char *out)    /* 28 letters at most: an Amiga's disk may cut what is longer than 30 */
{
	int n = 28 - (module ? 1 + (int)strlen(version) : 0), i;

	for (i = 0; name[i] && i < n; i++)
		out[i] = letter((U8)name[i]) || strchr("._+-", name[i]) ? name[i] : '_';
	out[i] = 0;
	if (module)
		fmt(out + i, 20, "_%s", version);
}

static int only(const U8 *d, int n)                     /* nothing but one byte repeated, $00 or $FF */
{
	int c = *d;

	if (n <= 0 || (c != 0 && c != 0xFF))
		return 0;
	while (n--)
		if (d[n] != c)
			return 0;
	return 1;
}

static int find_modules(struct Part *p, int known)
{
	U8 *d = p->d;
	int size = p->n, half, foot, i, n = 0, k, s, e, pos, end, last, nrefs = 0, nfound = 0, ok = 0;
	struct RTag *tg;
	struct Mod *out, *done = 0, *m, *prev;
	struct Ref *refs = 0;
	struct Sub *found = 0;
	struct Link *links = 0;

	if ((p->ntags = rtags(d, size, p->base, &p->tags)) < 0) {
		p->ntags = 0;
		return 0;
	}
	tg = p->tags;
	if (!(out = get_mem((p->ntags + 1) * sizeof(*out))))
		return 0;
	memset(out, 0, (p->ntags + 1) * sizeof(*out));
	if (!(found = get_mem((p->ntags + 1) * sizeof(*found))))
		goto no;
	for (i = end = 0; i < p->ntags; i++) {                  /* the known ones first */
		if (tg[i].at < end)
			continue;
		for (k = 0; known && k < known_count; k++) {
			const struct Known *t = known_table + k;

			s = tg[i].at - t->tag;
			if (strcmp(t->name, tg[i].name) || strcmp(t->id, tg[i].id) || s < end || s + t->len > size)
				continue;
			e = is_known(d, s, t, p->base);
			if (e < 0)
				goto no;
			if (e) {
				found[nfound].start = s;
				found[nfound].end = end = s + t->len;
				found[nfound++].k = t;
				break;
			}
		}
	}
	for (i = k = 0; i < p->ntags; i++) {
		int at = tg[i].at;

		while (k < nfound && found[k].end <= at)
			k++;
		m = n ? out + n - 1 : 0;
		if (k < nfound && found[k].start <= at) {
			if (m && m->start == found[k].start) {
				m->ntags++;
				continue;
			}
		} else if (m && m->sure != KNOWN && tg[i - 1].end > at && tg[i - 1].end <= size) {
			m->ntags++;                             /* inside the one before: exec does not see it either */
			tg[i].end = tg[i - 1].end;
			continue;
		}
		m = out + n++;
		m->tag = i;
		m->ntags = 1;
		m->start = m->end = -1;
		m->sure = WORKED_OUT;
		if (k < nfound && found[k].start <= at) {
			m->start = found[k].start;
			m->end = found[k].end;
			m->sure = KNOWN;
			m->k = found[k].k;
		}
	}
	half = size == SIZE && be32(d + HALF) == 0x11114EF9 ? HALF : 0;
	foot = be32(d + size - 20) == (U32)size ? size - 24 : size;
	for (i = 0; i < n;) {                                   /* the borders of the others */
		m = out + i;
		prev = i ? m - 1 : 0;
		if (m->start < 0) {
			int first = tg[m->tag].at, sure = 1, where = half;

			if (!prev)
				m->start = 0;
			else if (prev->sure == KNOWN)
				m->start = half && prev->end <= half && half <= first ? half : prev->end;
			else {
				const struct RTag *t = tg + prev->tag + prev->ntags - 1;

				if (!(half && t->at < half && half <= first)) {
					if (!refs && (nrefs = references(d, size, p->base, &refs)) < 0)
						goto no;
					k = border(d, size, refs, nrefs, t, tg + m->tag, i + 1 < n ? tg[m[1].tag].at : foot, &where, &sure);
					if (k < 0)
						goto no;
					if (!k) {
						prev->ntags++;
						memmove(m, m + 1, (n - i - 1) * sizeof(*m));
						n--;
						continue;
					}
				}
				prev->end = m->start = where;
				if (!sure)
					prev->sure = m->sure = UNSURE;
			}
		} else if (prev && prev->end < 0)
			prev->end = m->start;
		i++;
	}
	if (n && out[n - 1].end < 0)
		out[n - 1].end = foot;
	free(refs);
	refs = 0;
	if (!(done = get_mem((2 * n + 3) * sizeof(*done))))
		goto no;
	memset(done, 0, (2 * n + 3) * sizeof(*done));
	for (i = k = pos = 0; i < n; i++) {
		m = out + i;
		s = m->start;
		e = m->end > 0 ? min(m->end, foot) : foot;
		if (half && s < half && half < e)
			e = half;
		if (half && s == half && tg[m->tag].at >= half + 8)
			s = half + 8;                           /* the jump at the middle of the ROM belongs to no module */
		if (m->sure != KNOWN && (e == foot || (half && e == half))) {   /* the filling at the end of the ROM is not the module's */
			for (last = e; last - 4 > tg[m->tag + m->ntags - 1].at + 26 && be32(d + last - 4) == 0xFFFFFFFF; last -= 4)
				;
			if (e - last >= 16)
				e = last;
		}
		if (s > pos) {
			done[k].start = pos;
			done[k++].end = s;
		}
		done[k] = *m;
		done[k].start = s;
		done[k++].end = pos = e;
	}
	if (pos < foot && foot < size) {
		done[k].start = pos;
		done[k++].end = pos = foot;
	}
	if (pos < size) {
		done[k].start = pos;
		done[k++].end = size;
	}
	n = k;
	for (i = 0; i < n; i++)
		done[i].group = -1;
	if ((k = linked(d, size, done, n, &links)) < 0 || !join(done, &n, links, k))
		goto no;
	p->mods = done;
	p->nmods = n;
	for (i = 0; i < n; i++) {
		m = done + i;
		if (m->ntags) {
			m->id = tg[m->tag].id;
			m->name = tg[m->tag].name;
			if (!*m->name) {
				fmt(m->own, sizeof(m->own), "module_%06x", m->start);
				m->name = m->own;
			}
			mod_version(m->id, tg[m->tag].ver, m->version);
			if (!find_rel(d, m, p->base))
				goto no;
		} else {
			m->name = only(d + m->start, m->end - m->start) ? "filling" : m->start >= foot ? "footer" : half && m->start == half ? "header" : "data";
			m->id = "";
		}
		for (k = 0, e = 1; k < i; k++)
			e += !strcmp(done[k].name, m->name);
		file_name(m->name, m->version, m->ntags, m->file);
		if (e > 1 && !(m->ntags && *m->id))
			fmt(m->file + strlen(m->file), 10, "_%d", e);
	}
	for (i = n - 1; i > 0; i--) {                           /* from the end: the names in front are still as they were */
		for (k = 0, e = 1; k < i; k++)
			e += same_text(done[k].file, done[i].file);
		if (e > 1)
			fmt(done[i].file + strlen(done[i].file), 10, "_%d", e);
	}
	done = 0;
	ok = 1;
no:
	free(done == p->mods ? 0 : done);
	free(out);
	free(found);
	free(refs);
	free(links);
	return ok;
}

/* ---- what kind of ROM */

U32 rom_sum(const U8 *d, int n)                         /* the long at n - 24 that makes the whole add up to $FFFFFFFF, carries added again */
{
	U32 total = 0, v;
	int i;

	for (i = 0; i + 4 <= n; i += 4)
		if (i != n - 24) {
			v = L(d + i);
			total += v;
			if (total < v)
				total++;
		}
	return ~total;
}

static void about(struct Part *p)
{
	static const struct { int ver; const char *name; } os[] = {{30, "1.0"}, {31, "1.1"}, {32, "1.1"}, {33, "1.2"}, {34, "1.3"}, {36, "2.0"}, {37, "2.04 / 2.05"},
		{39, "3.0"}, {40, "3.1"}, {45, "3.X"}, {46, "3.1.4"}, {47, "3.2"}, {0, 0}};
	const U8 *d = p->d;
	int i, exec = 0, aros = 0, ver = be16(d + 12), other = p->base == 0xE00000 || p->base == 0xF00000, n = 0;
	char *t = p->title;

	for (i = 0; i < p->ntags; i++)
		exec |= !strcmp(p->tags[i].name, "exec.library");
	for (i = 0; exec && i < p->n - 3; i++)
		if (d[i] == 'A' && d[i + 1] == 'R' && d[i + 2] == 'O' && d[i + 3] == 'S') {
			aros = 1;
			break;
		}
	if (aros)
		n = fmt(t, 60, "AROS");
	else if (exec && !other) {
		n = ver >= 27 && ver < 100 ? fmt(t, 60, "Kickstart %d.%d", ver, be16(d + 14)) : fmt(t, 60, "Kickstart, no version in it");
		for (i = 0; os[i].name; i++)
			if (os[i].ver == ver)
				n += fmt(t + n, 60, " (AmigaOS %s)", os[i].name);
	} else
		n = fmt(t, 60, other && p->n >= 256 * KB ? "Extended ROM" : "A card's ROM");
	n += fmt(t + n, 40, ", %d KB ", p->n / KB);
	fmt(t + n, 40, p->base ? "at $%06X" : "without a fixed address", p->base);
	if ((p->n == 256 * KB || p->n == 512 * KB) && be16(d + 2) == 0x4EF9) {
		if (be32(d + p->n - 20) != (U32)p->n)
			fmt(p->problem, sizeof(p->problem), "no size at the end of the image");
		else if (be32(d + p->n - 24) != rom_sum(d, p->n))
			fmt(p->problem, sizeof(p->problem), "the check sum is wrong ($%08X, it should be $%08X): damaged or changed", be32(d + p->n - 24), rom_sum(d, p->n));
	}
}

/* ---- open and close */

void rom_close(struct Rom *r)
{
	int i, k;

	if (!r)
		return;
	for (i = 0; i < r->nparts; i++) {
		struct Part *p = r->parts + i;

		for (k = 0; k < p->nmods; k++) {
			free(p->mods[k].rel);
			free(p->mods[k].sub);
		}
		free(p->mods);
		rtags_free(p->tags, p->ntags);
	}
	free(r->image);
	free(r);
}

static struct Rom *apart(struct Rom *r, int known)
{
	int i;

	find_parts(r);
	for (i = 0; i < r->nparts; i++) {
		struct Part *p = r->parts + i;

		p->d = r->image + p->start;
		p->n = p->end - p->start;
		if (!find_modules(p, known)) {
			rom_close(r);
			return 0;
		}
		about(p);
	}
	if (!r->nparts) {
		fail("no Amiga ROM modules in this file");
		rom_close(r);
		return 0;
	}
	return r;
}

struct Rom *rom_open(const char *path, const char *second, int known)
{
	struct Rom *r = get_mem(sizeof(*r));
	U8 *e, *x;
	int n;

	rt_one_chip = 0;
	if (!r)
		return 0;
	memset(r, 0, sizeof(*r));
	fmt(r->path, sizeof(r->path), "%s", path);
	if (!(r->image = read_rom(r, path, &r->n)))
		goto no;
	if (second) {
		if (!(e = read_rom(r, second, &n)))
			goto no;
		x = chips(r, r->image, r->n, e, n, &n);
		free(e);
		if (!x) {
			if (!rm_err[0])
				fail("these two files do not make a ROM together");
			goto no;
		}
		free(r->image);
		r->image = x;
		r->n = n;
	} else if (!prepare(r, path))
		goto no;
	return apart(r, known);
no:
	rom_close(r);
	return 0;
}

struct Rom *rom_take(U8 *d, int n, const char *name, int known)
{
	struct Rom *r = get_mem(sizeof(*r));

	rt_one_chip = 0;
	if (!r) {
		free(d);
		return 0;
	}
	memset(r, 0, sizeof(*r));
	fmt(r->path, sizeof(r->path), "%s", name);
	r->image = d;
	r->n = n;
	if (!prepare(r, 0)) {
		rom_close(r);
		return 0;
	}
	return apart(r, known);
}

/* ---- modules as files */

int hunk_write(const char *path, const U8 *d, int n, const int *rel, int nrel, U32 org)
{
	static U8 b[2048];
	FILE *f = fopen(path, "wb");
	int i, k, r = 0, pad = PAD4(n), ok;

	if (!f)
		return fail("cannot write %s", path);
	memset(b, 0, 32);
	put32(b, 0x3F3);
	put32(b + 8, 1);
	put32(b + 20, pad / 4);
	put32(b + 24, 0x3E9);
	put32(b + 28, pad / 4);
	ok = fwrite(b, 1, 32, f) == 32;
	for (i = 0; ok && i < pad; i += k) {                    /* each piece ends before an address that would be cut */
		int j;

		k = min(pad - i, 2048);
		memset(b, 0, k);
		if (i < n)
			memcpy(b, d + i, min(k, n - i));
		for (j = r; j < nrel && rel[j] < i + k; j++)
			if (rel[j] + 4 > i + k) {
				k = rel[j] - i;
				break;
			}
		for (; r < nrel && rel[r] < i + k; r++)
			put32(b + rel[r] - i, be32(b + rel[r] - i) - org);
		ok = fwrite(b, 1, k, f) == (size_t)k;
	}
	if (ok && nrel) {
		put32(b, 0x3EC);
		put32(b + 4, nrel);
		put32(b + 8, 0);
		ok = fwrite(b, 1, 12, f) == 12;
		for (i = 0; ok && i < nrel; i += k) {
			k = min(nrel - i, 512);
			for (r = 0; r < k; r++)
				put32(b + 4 * r, rel[i + r]);
			ok = fwrite(b, 4, k, f) == (size_t)k;
		}
		put32(b, 0);
		ok = ok && fwrite(b, 1, 4, f) == 4;
	}
	put32(b, 0x3F2);
	ok = ok && fwrite(b, 1, 4, f) == 4;
	if (fclose(f) || !ok) {
		remove(path);
		return fail("cannot write %s: is the disk full?", path);
	}
	return 1;
}

int rom_split(struct Rom *r, const char *drawer)
{
	static char dir[PATHLEN], file[PATHLEN], line[200];
	int i, k, n = 0, ok;
	FILE *f;

	if (strlen(drawer) + 40 > PATHLEN)
		return fail("this path is too long");
	if (!path_make(drawer))
		return fail("cannot make the drawer %s", drawer);
	for (i = 0; i < r->nparts; i++) {
		struct Part *p = r->parts + i;

		strcpy(dir, drawer);
		if (r->nparts > 1) {
			fmt(line, sizeof(line), "%06X", p->base);
			path_add(dir, line);
		}
		if (!path_make(dir))
			return fail("cannot make the drawer %s", dir);
		strcpy(file, dir);
		path_add(file, "layout.txt");
		if (!(f = fopen(file, "wb")))
			return fail("cannot write %s", file);
		ok = fprintf(f, "# %s\n", p->title) > 0;
		fmt(line, sizeof(line), "rom %06x %06x\n", p->base, p->n);
		ok = ok && fputs(line, f) >= 0;
		for (k = 0; ok && k < p->nmods; k++) {
			struct Mod *m = p->mods + k;

			if (!m->ntags && strcmp(m->name, "data") && !(!strcmp(m->name, "filling") && !p->d[m->start]))
				continue;
			strcpy(file, dir);
			path_add(file, m->file);
			if (!hunk_write(file, p->d + m->start, m->end - m->start, m->rel, m->nrel, p->base + m->start)) {
				fclose(f);
				return 0;
			}
			fmt(line, sizeof(line), "mod %06x %s\n", m->start, m->file);
			ok = fputs(line, f) >= 0;
			n++;
		}
		if (fclose(f) || !ok)
			return fail("cannot write %s: is the disk full?", "layout.txt");
	}
	return n;
}
