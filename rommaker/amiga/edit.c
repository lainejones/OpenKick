/* SPDX-License-Identifier: MPL-2.0 */
/* edit.c - changing a ROM, writing it, comparing two: the second half of romsplit.py in C. What is not changed stays where it is, to the byte */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rt.h"

static int min(int a, int b) { return a < b ? a : b; }

/* ---- a module's file */

/* an Amiga executable, its hunks one behind the other. Two rounds: count the addresses, then take them */
static int hunks(const char *name, const U8 *d, int len, struct Item *it)
{
	int round, i, k, n, p, t, w, h, count, pos, to, nrel = 0, start;
	int *at, *size;
#define NEED(k) do { if ((k) < 0 || (k) > len - p) goto damaged; } while (0)

	if (len < 24 || be32(d) != 0x3F3)
		return fail("%s is not an Amiga executable", name);
	if (be32(d + 4))
		return fail("%s: resident library names in the header", name);
	count = be32(d + 8);
	if (be32(d + 12) || be32(d + 16) + 1 != (U32)count || count <= 0 || count >= 200 || len < 20 + 4 * count)
		return fail("%s: an overlay file or damaged", name);
	if (!(at = get_mem(2 * count * sizeof(int))))
		return 0;
	size = at + count;
	for (i = pos = 0; i < count; i++) {
		n = be32(d + 20 + 4 * i) & 0x3FFFFFFF;
		if (n > 1 << 18 || pos + 4 * n > 1 << 20) {
			free(at);
			return fail("%s: too large for a ROM", name);
		}
		at[i] = pos;
		size[i] = 4 * n;
		pos += 4 * n;
	}
	it->n = pos;
	if (!(it->mem = get_mem(pos)))
		goto no;
	memset(it->mem, 0, pos);
	for (round = 0; round < 2; round++) {
		if (round && !(it->relmem = get_mem(nrel * sizeof(int))))
			goto no;
		nrel = 0;
		for (p = 20 + 4 * count, h = 0; p < len && h < count;) {
			NEED(4);
			t = be32(d + p) & 0x3FFFFFFF;
			p += 4;
			switch (t) {
			case 0x3E9: case 0x3EA:
				NEED(4);
				n = be32(d + p);
				p += 4;
				if (n < 0 || n > size[h] / 4)
					goto damaged;
				if (4 * n < size[h]) {
					fail("%s: needs %d bytes of memory of its own (BSS), a ROM has none", name, size[h] - 4 * n);
					goto no;
				}
				NEED(4 * n);
				memcpy(it->mem + at[h], d + p, 4 * n);
				p += 4 * n;
				break;
			case 0x3EB:
				NEED(4);
				n = be32(d + p);
				p += 4;
				if (n) {
					fail("%s: needs %d bytes of memory of its own (BSS), a ROM has none", name, 4 * n);
					goto no;
				}
				break;
			case 0x3EC: case 0x3F7: case 0x3FC:
				w = t == 0x3EC ? 4 : 2;
				for (start = p;;) {
					NEED(w);
					n = w == 4 ? be32(d + p) : be16(d + p);
					p += w;
					if (!n)
						break;
					if (n < 0 || n > len / w)
						goto damaged;
					NEED(w * (n + 1));
					to = w == 4 ? be32(d + p) : be16(d + p);
					p += w;
					for (i = 0; i < n; i++, p += w) {
						k = w == 4 ? be32(d + p) : be16(d + p);
						if (to < 0 || to >= count || k < 0 || k > size[h] - 4)
							goto damaged;
						if (round) {
							it->relmem[nrel] = at[h] + k;
							put32(it->mem + at[h] + k, be32(it->mem + at[h] + k) + at[to]);
						}
						nrel++;
					}
				}
				p += (p - start) & 3;
				break;
			case 0x3F0:
				for (;;) {
					NEED(4);
					if (!be32(d + p))
						break;
					n = be32(d + p) & 0xFFFFFF;
					if (n > len / 4)
						goto damaged;
					NEED(4 * n + 8);
					p += 4 * n + 8;
				}
				p += 4;
				break;
			case 0x3F1: case 0x3E8:
				NEED(4);
				n = be32(d + p);
				p += 4;
				if (n < 0 || n > len / 4)
					goto damaged;
				NEED(4 * n);
				p += 4 * n;
				break;
			case 0x3F2:
				h++;
				break;
			default:
				fail("%s: hunk type $%X cannot go into a ROM", name, t);
				goto no;
			}
		}
		if (h < count) {
			fail("%s: the end is missing", name);
			goto no;
		}
	}
	for (k = nrel / 2; k; k = k == 2 ? 1 : k * 5 / 11)      /* sorted, each once */
		for (i = k; i < nrel; i++) {
			int v = it->relmem[i], j;

			for (j = i; j >= k && it->relmem[j - k] > v; j -= k)
				it->relmem[j] = it->relmem[j - k];
			it->relmem[j] = v;
		}
	for (i = k = 0; i < nrel; i++)
		if (!k || it->relmem[k - 1] != it->relmem[i])
			it->relmem[k++] = it->relmem[i];
	it->nrel = k;
	it->rel = it->relmem;
	it->code = it->mem;
	free(at);
	return 1;
damaged:
	fail("%s: damaged, or not an Amiga executable", name);
no:
	free(at);
	return 0;
}

static void item_free(struct Item *it)
{
	if (it) {
		if (!it->mod)
			rtags_free(it->tags, it->ntags);
		free(it->mem);
		free(it->relmem);
		free(it);
	}
}

static void place(U8 *out, const struct Item *it, U32 at)       /* its bytes as they are at the address 'at' */
{
	int i;

	memcpy(out, it->code, it->n);
	if (at != it->org)
		for (i = 0; i < it->nrel; i++)
			put32(out + it->rel[i], be32(out + it->rel[i]) + at - it->org);
}

static struct Item *new_item(struct Edit *e)
{
	struct Item *it;

	if (!grow(&e->all, e->nall, sizeof(*e->all)) || !(it = get_mem(sizeof(*it))))
		return 0;
	memset(it, 0, sizeof(*it));
	return e->all[e->nall++] = it;
}

/* the A3000's Kickstart, by its ROMTags: its own disk port is SCSI. 2.04 to 3.2 have its bonus; before 37 no Amiga had IDE */
static int no_ide(const struct Part *p)
{
	int i;

	for (i = 0; i < p->ntags; i++)
		if (same_text(p->tags[i].name, "A3000 bonus") || (same_text(p->tags[i].name, "scsi.device") && !strncmp(p->tags[i].id, "scsidisk 36.", 12)))
			return 1;
	return 0;
}

struct Item *edit_take(struct Edit *e, const char *path)
{
	const char *name = path_file(path);
	struct Item *it = new_item(e);
	U8 *d, *there;
	int n;

	if (!it)
		return 0;
	if (!(d = file_read(path, &n)))
		goto no;
	n = hunks(name, d, n, it);
	free(d);
	if (!n)
		goto no;
	if (!(there = get_mem(it->n)))                          /* to see its ROMTags: they hold their own address */
		goto no;
	place(there, it, 0x100000);
	it->ntags = rtags(there, it->n, 0x100000, &it->tags);
	free(there);
	if (it->ntags <= 0) {
		if (!it->ntags)
			fail("%s has no ROMTag: Kickstart would never start it", name);
		it->ntags = 0;
		goto no;
	}
	if (same_text(it->tags->name, "scsi.device") && !strncmp(it->tags->id, "IDE", 3) && no_ide(e->p)) {
		fail("%s is a driver for IDE, this ROM is for an Amiga with SCSI (A3000): it would lose its disks", name);
		goto no;
	}
	it->name = it->tags->name;
	if (!*it->name) {
		free(it->tags->name);
		if (!(it->name = it->tags->name = copy_text(name)))
			goto no;
	}
	it->id = it->tags->id;
	it->ver = it->tags->ver;
	it->pri = it->tags->pri;
	mod_version(it->id, it->ver, it->version);
	it->at = it->want = -1;
	it->sure = KNOWN;
	return it;
no:
	item_free(it);
	e->nall--;
	return 0;
}

/* ---- the changes */

int edit_reset(struct Edit *e)
{
	struct Part *p = e->p;
	int i;

	for (i = 0; i < e->nall; i++)
		item_free(e->all[i]);
	e->nall = e->n = 0;
	for (i = 0; i < p->nmods; i++) {
		struct Mod *m = p->mods + i;
		struct Item *it;

		if (!m->ntags && !strcmp(m->name, "filling") && p->d[m->start])
			continue;
		if (!grow(&e->items, e->n, sizeof(*e->items)) || !(it = new_item(e)))
			return 0;
		it->name = m->name;
		it->id = m->id;
		strcpy(it->version, m->version);
		it->tags = p->tags + m->tag;
		it->ntags = m->ntags;
		it->tagoff = m->start;
		if (m->ntags) {
			it->ver = it->tags->ver;
			it->pri = it->tags->pri;
		}
		it->code = p->d + m->start;
		it->n = m->end - m->start;
		it->rel = m->rel;
		it->nrel = m->nrel;
		it->org = p->base + m->start;
		it->at = m->start;
		it->want = -1;
		it->fixed = !m->ntags || m->npins;
		it->sure = m->sure;
		it->mod = m;
		it->part = p;
		e->items[e->n++] = it;
	}
	e->whole = e->n;
	return 1;
}

int edit_open(struct Edit *e, struct Part *p)
{
	memset(e, 0, sizeof(*e));
	e->p = p;
	return edit_reset(e);
}

void edit_close(struct Edit *e)
{
	int i;

	for (i = 0; i < e->nall; i++)
		item_free(e->all[i]);
	free(e->all);
	free(e->items);
	memset(e, 0, sizeof(*e));
}

int edit_changed(const struct Edit *e)
{
	int i;

	for (i = 0; i < e->n; i++)
		if (e->items[i]->state)
			return 1;
	return e->n != e->whole;
}

int edit_replace(struct Edit *e, struct Item *old, struct Item *with)
{
	int i;

	with->state = REPLACED;
	with->want = old->at;
	for (i = 0; i < e->n; i++)
		if (e->items[i] == old)
			e->items[i] = with;
	return 1;
}

int edit_add(struct Edit *e, struct Item *with)
{
	if (!grow(&e->items, e->n, sizeof(*e->items)))
		return 0;
	with->state = ADDED;
	e->items[e->n++] = with;
	return 1;
}

void edit_remove(struct Edit *e, struct Item *it)
{
	int i, k;

	for (i = k = 0; i < e->n; i++)
		if (e->items[i] != it)
			e->items[k++] = e->items[i];
	e->n = k;
}

/* ---- where everything lies */

static int is(const struct Item *it, const char *name) { return !it->ntags && !strcmp(it->name, name); }

static void sort_spots(struct Spot *s, int n)
{
	int i, j;
	struct Spot t;

	for (i = 1; i < n; i++) {
		t = s[i];
		for (j = i; j && s[j - 1].s > t.s; j--)
			s[j] = s[j - 1];
		s[j] = t;
	}
}

static void warn(struct Layout *l, const char *f, const char *a, const char *b)
{
	int n = strlen(l->warn);

	if (n < (int)sizeof(l->warn) - 2)
		fmt(l->warn + n + !!n, sizeof(l->warn) - n - 1, f, a, b);
	if (n)
		l->warn[n] = '\n';
}

static int has_tag(struct Edit *e, const char *name)
{
	int i, k;

	for (i = 0; i < e->n; i++)
		for (k = 0; k < e->items[i]->ntags; k++)
			if (!strcmp(e->items[i]->tags[k].name, name))
				return 1;
	return 0;
}

void layout_free(struct Layout *l)
{
	free(l->spots);
	free(l->left);
	memset(l, 0, sizeof(*l));
}

int edit_layout(struct Edit *e, int together, struct Layout *l)
{
	static const char *const needed[] = {"exec.library", "expansion.library", "dos.library", "graphics.library", "intuition.library"};
	struct Part *p = e->p;
	int top = p->n, half = -1, lim[2][2], nlim = 1, i, k, j, a, b, pos, n = 0, last;
	struct Spot *s;

	memset(l, 0, sizeof(*l));
	if (!(s = l->spots = get_mem((e->n + 1) * sizeof(*s))) || !(l->left = get_mem((e->n + 1) * sizeof(*l->left))))
		return 0;
	for (i = 0; i < e->n; i++) {                            /* new ones: replacements first, then the largest */
		struct Item *it = e->items[i];

		if (is(it, "footer"))
			top = p->n - 24;
		if (half < 0 && is(it, "header"))
			half = it->at;
		if (it->at >= 0) {
			s[n].s = it->at;
			s[n].e = it->at + it->n;
			s[n++].it = it;
			continue;
		}
		for (k = l->nleft++; k && ((it->want >= 0 && l->left[k - 1]->want < 0) || ((it->want >= 0) == (l->left[k - 1]->want >= 0) && it->n > l->left[k - 1]->n)); k--)
			l->left[k] = l->left[k - 1];
		l->left[k] = it;
	}
	l->n = n;
	sort_spots(s, n);
	lim[0][0] = 0;                                          /* up to the end of the image, not across its middle if there is a jump */
	lim[0][1] = half >= 0 ? half : top;
	if (half >= 0) {
		lim[1][0] = half + 8;
		lim[1][1] = top;
		nlim = 2;
	}
	if (together) {
		if (!p->base)
			return fail("this ROM has no fixed address: its modules cannot be moved");
		for (k = 0; k < nlim; k++) {                    /* first look, then move: if it fails the list shows the old places */
			for (j = 0; j < 2; j++) {
				pos = lim[k][0];
				for (i = 0; i < n; i++) {
					struct Item *it = s[i].it;
					int at = it->at, len = it->n;

					if (at < lim[k][0] || at >= lim[k][1])
						continue;
					if (it->fixed) {
						if (at < pos)
							return fail("no room in front of the data at $%06X", p->base + at);
						pos = at;
					}
					if (j) {
						if (pos != at && it->sure == UNSURE)
							warn(l, "%s was moved, and where it begins or ends is not sure", it->name, "");
						s[i].s = pos;
						s[i].e = pos + len;
					}
					pos += PAD4(len);
				}
			}
		}
		sort_spots(s, n);
	}
	while (l->nleft) {
		struct Item *it = l->left[0];
		int want = it->want, best = -1, room = 0, len = it->n;

		for (k = 0; k < nlim; k++) {
			pos = a = lim[k][0];
			b = lim[k][1];
			for (i = 0; i <= n; i++) {
				int start = i < n ? s[i].s : b;

				if (i < n && (start < a || start >= b))
					continue;
				if (start - pos >= len) {
					if (want >= 0 && pos <= want && want + len <= start) {
						best = want;
						room = -1;              /* where the old one was */
					} else if (best < 0 || start - pos < room) {
						best = pos;
						room = start - pos;
					}
				}
				if (i < n && PAD4(s[i].e) > pos)
					pos = PAD4(s[i].e);
			}
		}
		if (best < 0)
			return fail("no room for %s, %d bytes in one piece. Take another module out%s", it->name, len, together ? "" : ", or let the others move together");
		s[n].s = best;
		s[n].e = best + len;
		s[n++].it = it;
		l->n = n;
		sort_spots(s, n);
		memmove(l->left, l->left + 1, --l->nleft * sizeof(*l->left));
	}
	if (!edit_changed(e) && !together)
		return 1;
	if (n && s->it->ntags && p->mods->ntags && strcmp(s->it->name, p->mods->name))
		return fail("%s must stay the first module: the ROM's start is in it", p->mods->name);
	for (i = 0; i < e->n; i++) {
		struct Mod *m = e->items[i]->mod;

		for (k = 0; m && k < m->npins; k++) {
			const char *other = p->tags[m->pins[k]].name;

			for (j = 0; j < e->n; j++) {
				struct Item *u = e->items[j];

				if (u->mod && u->ntags && u->mod->npins && !strcmp(u->tags->name, other))
					break;
			}
			if (j == e->n)
				warn(l, "%s jumps straight into the old %s, which is not there any more", e->items[i]->name, other);
		}
	}
	for (i = 0; i < 5; i++) {
		for (k = last = 0; k < p->ntags; k++)
			last |= !strcmp(p->tags[k].name, needed[i]);
		if (last && !has_tag(e, needed[i]))
			warn(l, "without %s this Kickstart will hardly start", needed[i], "");
	}
	return 1;
}

int edit_image(struct Edit *e, int together, struct Layout *l, U8 *out)
{
	struct Part *p = e->p;
	int i, k, j, n, ok = 1;
	struct RTag *t;

	if (!edit_layout(e, together, l))
		return 0;
	memset(out, 0xFF, p->n);
	for (i = 0; i < l->n; i++) {
		if (l->spots[i].e > p->n)
			return fail("%s reaches behind the end, nothing written", l->spots[i].it->name);
		place(out + l->spots[i].s, l->spots[i].it, p->base ? p->base + l->spots[i].s : l->spots[i].it->org);
	}
	if (!edit_changed(e) && !together)
		return 1;
	if (be32(p->d + p->n - 20) == (U32)p->n)
		put32(out + p->n - 24, rom_sum(out, p->n));
	if ((n = rtags(out, p->n, p->base, &t)) < 0)
		return 0;
	for (i = 0; ok && i < l->n; i++)
		for (k = 0; k < l->spots[i].it->ntags; k++) {
			struct Item *it = l->spots[i].it;
			int at = l->spots[i].s + it->tags[k].at - it->tagoff;

			for (j = 0; j < n && t[j].at != at; j++)
				;
			if (j == n) {
				ok = fail("%s: its ROMTag got lost, nothing written", it->name);
				break;
			}
		}
	rtags_free(t, n);
	return ok;
}

U8 *rom_changed(struct Rom *r, struct Edit *e, int part, int together, int *n, char *said, int size)
{
	int i, k;
	U8 *d;
	struct Layout l;

	*n = part < 0 ? r->n : r->parts[part].n;
	said[0] = 0;
	if (!(d = get_mem(*n)))
		return 0;
	if (part < 0)
		memcpy(d, r->image, r->n);
	for (i = 0; i < r->nparts; i++)
		if (part < 0 || part == i) {
			int ok = edit_image(e + i, together && edit_changed(e + i), &l, d + (part < 0 ? r->parts[i].start : 0));

			k = strlen(said);
			if (l.warn[0])
				fmt(said + k, size - k, "%s%s", k ? "\n" : "", l.warn);
			layout_free(&l);
			if (!ok) {
				free(d);
				return 0;
			}
		}
	return d;
}

/* ---- the files */

const char *const way_key[] = {"plain", "eprom", "eproms"};
const char *const way_text[] = {"Emulator, KickSmash, SoftKick", "One EPROM: A500, A600, A2000", "Two EPROMs: A1200, A3000, A4000"};

#define PIECE 4096

/* piece i of file k as it has to be in the file */
static int piece(const U8 *d, int n, int way, int k, int i, U8 *b)
{
	int j, len = min(PIECE, (way == FOR_EPROMS ? n / 2 : n) - i);

	if (way == FOR_PLAIN)
		memcpy(b, d + i, len);
	else if (way == FOR_EPROM)
		for (j = 0; j < len; j += 2) {
			b[j] = d[i + j + 1];
			b[j + 1] = d[i + j];
		}
	else
		for (j = 0; j < len; j += 2) {
			b[j] = d[2 * (i + j) + 2 * k + 1];
			b[j + 1] = d[2 * (i + j) + 2 * k];
		}
	return len;
}

int save_image(const U8 *d, int n, const char *path, int way, int twice, char *said, int size)
{
	static char names[2][PATHLEN];
	static U8 b[PIECE], c[PIECE];
	int files = way == FOR_EPROMS ? 2 : 1, k, i, round, back, len, dot, made = 0, ok = 1, each = n / files;
	FILE *f;

	if (n % (way == FOR_EPROMS ? 4 : way == FOR_EPROM ? 2 : 1))
		return fail("this image cannot be divided for a chip");
	if (strlen(path) + 8 > PATHLEN)
		return fail("this path is too long");
	for (dot = strlen(path); dot > 0 && path[dot] != '.' && path[dot] != '/' && path[dot] != ':'; dot--)
		;
	if (path[dot] != '.' || path + dot == path_file(path))
		dot = strlen(path);
	for (k = 0; k < files; k++) {
		strcpy(names[k], path);
		if (files == 2)
			fmt(names[k] + dot, PATHLEN - dot, "%s%s", k ? "-lo" : "-hi", path[dot] ? path + dot : ".bin");
		if (strlen(path_file(names[k])) > 30)
			return fail("%s: a name on an Amiga has 30 letters at most", path_file(names[k]));
	}
	for (back = 0; ok && back < 2; back++)                  /* write, then read it back */
		for (k = 0; ok && k < files; k++) {
			if (!(f = fopen(names[k], back ? "rb" : "wb"))) {
				ok = fail(back ? "cannot read %s" : "cannot write %s", names[k]);
				break;
			}
			made += !back;
			for (round = 0; ok && round <= !!twice; round++)
				for (i = 0; ok && i < each; i += len) {
					len = piece(d, n, way, k, i, b);
					if (!back && fwrite(b, 1, len, f) != (size_t)len)
						ok = fail("cannot write %s: is the disk full?", names[k]);
					if (back && (fread(c, 1, len, f) != (size_t)len || memcmp(b, c, len)))
						ok = fail("reading it back gave something else, files deleted");
				}
			if (ok && back && fread(c, 1, 1, f) == 1)
				ok = fail("reading it back gave something else, files deleted");
			if (fclose(f) && ok)
				ok = fail("cannot write %s: is the disk full?", names[k]);
		}
	if (!ok) {
		while (made--)
			remove(names[made]);
		return 0;
	}
	fmt(said, size, files == 2 ? "%s, %s" : "%s", path_file(names[0]), path_file(names[1]));
	return 1;
}

/* ---- two ROMs */

const char *const how_text[] = {"the same", "only in the first", "only in the second", "different"};

struct Mark { const char *name; const char *version; U32 mark; int n, used; };

static int marks(struct Rom *r, struct Mark **out)
{
	struct Mark *l = 0;
	int i, k, n = 0;

	*out = 0;
	for (i = 0; i < r->nparts; i++)
		for (k = 0; k < r->parts[i].nmods; k++) {
			struct Mod *m = r->parts[i].mods + k;

			if (!m->ntags)
				continue;
			if (!grow(&l, n, sizeof(*l))) {
				free(l);
				return -1;
			}
			l[n].name = m->name;
			l[n].version = m->version;
			l[n].mark = mod_mark(r->parts + i, m);
			l[n].used = 0;
			l[n++].n = m->end - m->start;
		}
	*out = l;
	return n;
}

static int versions(const struct Mark *l, int n, const char *name, char *out)
{
	int i, k = 0, count = 0;

	out[0] = 0;
	for (i = 0; i < n; i++)
		if (!strcmp(l[i].name, name)) {
			k += fmt(out + k, 60 - k, "%s%s", count ? ", " : "", l[i].version);
			count++;
		}
	return count;
}

int rom_compare(struct Rom *ra, struct Rom *rb, struct Diff **out)
{
	struct Mark *a, *b = 0;
	struct Diff *l = 0;
	int na = marks(ra, &a), nb = na < 0 ? -1 : marks(rb, &b), i, j, k, n = 0, x, y, same;

	*out = 0;
	if (nb < 0)
		goto no;
	for (i = 0; i < na + nb; i++) {
		const char *name = i < na ? a[i].name : b[i - na].name;

		for (k = 0; k < n && strcmp(l[k].name, name); k++)
			;
		if (k < n)
			continue;
		if (!grow(&l, n, sizeof(*l)))
			goto no;
		l[n].name = name;
		x = versions(a, na, name, l[n].a);
		y = versions(b, nb, name, l[n].b);
		for (j = same = 0; j < na; j++)                 /* each of the first has one of its own in the second */
			for (k = 0; k < nb && !strcmp(a[j].name, name); k++)
				if (!b[k].used && !strcmp(b[k].name, name) && b[k].mark == a[j].mark && b[k].n == a[j].n) {
					b[k].used = 1;
					same++;
					break;
				}
		l[n++].how = x == y && same == x ? SAME : !y ? ONLY_FIRST : !x ? ONLY_SECOND : DIFFERENT;
	}
	free(a);
	free(b);
	*out = l;
	return n;
no:
	free(a);
	free(b);
	free(l);
	return -1;
}
