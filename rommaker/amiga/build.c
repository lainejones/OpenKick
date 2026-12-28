/* SPDX-License-Identifier: MPL-2.0 */
/* build.c - a recipe with its files, the image made from it, and the checks: the class Build of rommaker.py in C */
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include "rm.h"
#include "romtab.h"

const char *const level_name[] = {"note", "warning", "error"};
const char *const half_name[] = {"lower", "upper"};
#define MAXTAGS 100
static struct Tag tag_a[MAXTAGS], tag_b[MAXTAGS];

const struct Ours *ours(const char *name, int machine, int cpu)
{
	const struct Ours *o;

	for (o = ours_table; o->name; o++)
		if (!strcmp(o->name, name) && o->machines >> machine & 1 && o->cpu <= cpu)
			return o;
	return 0;
}

/* ---- the user's ROM */

static const struct KickRom *rom_find(const U8 *d, int size)
{
	static struct Sha s;
	U8 h[32];
	char hex[65], names[300];
	int i, n = 0;

	sha_start(&s);
	sha_add(&s, d, size);
	sha_end(&s, h);
	for (i = 0; i < kick_count; i++)
		if (size == SIZE && !memcmp(kick_roms[i].sha, h, 32))
			return kick_roms + i;
	sha_text(h, hex);
	hex[16] = 0;
	for (i = 0; i < kick_count; i++)
		n += fmt(names + n, sizeof(names) - n, "%s%s", i ? "; " : "", kick_roms[i].title);
	fail("this is not one of the ROMs known here (%d bytes, sha256 %s...). Known: %s", size, hex, names);
	return 0;
}

/* an image as people have it -> 512 KB the way the CPU sees it: byte-swapped, twice in one file, or as it is */
static struct { U8 *d; const struct KickRom *known; char path[PATHLEN]; } kept;        /* looked at a moment ago: not read and checked twice */

static U8 *rom_load(const char *path, const struct KickRom **known)
{
	int n, i;
	U8 *d, t;

	if (kept.d) {
		d = kept.d;
		kept.d = 0;
		*known = kept.known;
		if (!strcmp(path, kept.path))
			return d;
		free(d);
	}

	*known = 0;
	if (!path[0]) {
		const U8 *here = rom_here();

		if (!here) {
			fail("this machine's own ROM cannot be read");
			return 0;
		}
		if (!(d = get_mem(SIZE)))
			return 0;
		memcpy(d, here, n = SIZE);
	} else if (!(d = file_read(path, &n)))
		return 0;
	if (n > 11 && !memcmp(d, "AMIROMTYPE1", 11)) {
		fail("this ROM file is encrypted (Amiga Forever): use the decrypted image");
		free(d);
		return 0;
	}
	if (n > 4 && be32(d) == 0x1411F94E)
		for (i = 0; i + 1 < n; i += 2) {
			t = d[i];
			d[i] = d[i + 1];
			d[i + 1] = t;
		}
	if (n == 2 * SIZE && !memcmp(d, d + SIZE, SIZE)) {
		U8 *half = malloc(SIZE);                        /* the other 512 KB are needed for the image */

		n = SIZE;
		if (half) {
			memcpy(half, d, SIZE);
			free(d);
			d = half;
		}
	}
	if (!(*known = rom_find(d, n))) {
		free(d);
		return 0;
	}
	return d;
}

static int keep(U8 *d, const struct KickRom *k, const char *path)
{
	if (!d)
		return -1;
	kept.d = d;
	kept.known = k;
	strcpy(kept.path, path);
	return k->machine;
}

int rom_machine(const char *path)
{
	const struct KickRom *k;
	U8 *d = rom_load(path, &k);

	return keep(d, k, path);
}

/* a ROM for this machine in roms/ next to the program, in DEVS:Kickstarts, or the one this Amiga runs with */
static U8 *rom_look(int machine, char *path, const struct KickRom **known)
{
	static const char *const places[] = {"roms", "DEVS:Kickstarts"};
	char dir[PATHLEN], name[PATHLEN], err[sizeof(rm_err)];
	int i, k;
	U8 *d;

	strcpy(err, rm_err);
	for (i = 0; i < 2; i++) {
		if (strchr(places[i], ':'))
			strcpy(dir, places[i]);
		else
			path_program(places[i], dir);
		if (path_exists(dir) != 2)
			continue;
		for (k = 0; dir_file(dir, k, name); k++) {
			strcpy(path, dir);
			path_add(path, name);
			if ((d = rom_load(path, known))) {
				if ((*known)->machine == machine)
					return d;
				free(d);
			}
		}
	}
	path[0] = 0;
	if (rom_here() && (d = rom_load("", known))) {
		if ((*known)->machine == machine)
			return d;
		free(d);
	}
	strcpy(rm_err, err);
	fail("which 3.1 ROM? Choose the file with yours for the %s, or put it into the drawer 'roms' next to this program", machine_title[machine]);
	return 0;
}

static int inside(const U8 *d, int o, U32 at, int n)            /* a long that is an address in its own module, which lies at 'at' */
{
	U32 v = be32(d + o);

	return v >= at && v <= at + n && v != BASE;
}

static int row_split(struct Build *b, struct Row *r)
{
	const struct KickMod *m = r->item;
	int o, k, n = m->end - m->start, round;
	U32 at = BASE + m->start;
	U8 *d = b->rom + m->start;

	r->old.d = d;
	r->old.n = n;
	for (round = 0; round < 2; round++) {
		for (o = k = 0; o < n - 3; o += 2)
			if (inside(d, o, at, n) && (!o || (o != m->no[0] && o != m->no[1]))) {
				if (round)
					r->old.rel[k] = o;
				k++;
			}
		if (!round && !(r->old.rel = get_mem(k * sizeof(int))))
			return 0;
	}
	r->old.nrel = k;
	for (o = 0; o < k; o++)
		put32(d + r->old.rel[o], be32(d + r->old.rel[o]) - at);
	return 1;
}

/* ---- opening */

struct Row *build_row(struct Build *b, const char *name)
{
	int i;

	for (i = 0; i < b->nrows; i++)
		if (!strcmp(b->rows[i].name, name))
			return b->rows + i;
	return 0;
}

static struct Row *row_add(struct Build *b, const char *name)
{
	struct Row *r;

	if (b->nrows == MAXROWS) {
		fail("too many modules");
		return 0;
	}
	r = b->rows + b->nrows++;
	memset(r, 0, sizeof(*r));
	fmt(r->name, sizeof(r->name), "%s", name);
	r->use = USE_OUT;
	return r;
}

static int build_fill(struct Build *b, const struct Recipe *re, const char *rom)
{
	const struct Ours *o;
	struct Row *r, t;
	int i, j, k, order[MAXROWS];

	if (rom || (re->rom[0] && path_exists(re->rom))) {      /* a recipe from another machine: look for the ROM here */
		strcpy(b->rompath, rom ? rom : re->rom);
		if (!(b->rom = rom_load(b->rompath, &b->known)))
			return 0;
	} else if (!(b->rom = rom_look(b->machine, b->rompath, &b->known))) {   /* its modules' names and places are known: enough for ours */
		rm_err[0] = 0;
		for (b->known = kick_roms; b->known->machine != b->machine; b->known++)
			;
	}
	if (b->known->machine != b->machine)
		return fail("%s is for the %s, the recipe for the %s", b->known->title, machine_title[b->known->machine], machine_title[b->machine]);
	if (!(b->image = get_mem(SIZE)))
		return 0;
	for (i = 0; i < b->known->count; i++) {
		char name[NAMELEN];

		fmt(name, sizeof(name), "%s", b->known->mods[i].name);
		*strchr(name, '_') = 0;
		if (!(r = row_add(b, name)))
			return 0;
		r->use = USE_31;
		r->item = b->known->mods + i;
		if (b->rom && !row_split(b, r))
			return 0;
	}
	for (o = ours_table; o->name; o++)
		if (o->is_new && o == ours(o->name, b->machine, b->cpu) && !row_add(b, o->name))
			return 0;
	for (i = 0; i < re->nmods; i++) {
		const struct RMod *m = re->mods + i;

		if (!(r = build_row(b, m->name))) {
			int known = 0;

			for (o = ours_table; o->name; o++)
				known |= o->is_new && !strcmp(o->name, m->name);
			if (m->use != USE_FILE && !known)
				return fail("the %s has no module '%s'; one more needs \"use\": \"file\"", b->known->title, m->name);
			if (!(r = row_add(b, m->name)))
				return 0;
		}
		if (m->use == USE_31 && !r->item)
			return fail("3.1 has no '%s'", m->name);
		r->use = m->use;
		r->packed = m->packed;
		r->place = m->place;
		free(r->file);
		r->file = 0;
		if (m->file && !(r->file = copy_text(m->file)))
			return 0;
	}
	/* new ones go in as the recipe lists them */
	for (i = b->known->count; i < b->nrows; i++) {
		for (j = 0; j < re->nmods && strcmp(re->mods[j].name, b->rows[i].name); j++)
			;
		t = b->rows[i];
		for (k = i; k > b->known->count && order[k - 1] > j; k--) {
			b->rows[k] = b->rows[k - 1];
			order[k] = order[k - 1];
		}
		b->rows[k] = t;
		order[k] = j;
	}
	return 1;
}

struct Build *build_open(const struct Recipe *re, const char *rom, const char *parts)
{
	struct Build *b = get_mem(sizeof(*b));

	if (!b)
		return 0;
	memset(b, 0, sizeof(*b));
	b->machine = re->machine;
	b->cpu = re->cpu;
	if (parts || (re->parts[0] && path_exists(re->parts) == 2))
		strcpy(b->parts, parts ? parts : re->parts);
	else
		path_program("modules", b->parts);
	if (!build_fill(b, re, rom)) {
		build_close(b);
		return 0;
	}
	return b;
}

void build_forget(struct Build *b)
{
	struct Msg *m;

	while ((m = b->msgs)) {
		b->msgs = m->next;
		free(m);
	}
	b->lastmsg = 0;
}

void build_close(struct Build *b)
{
	struct File *f;
	int i;

	if (!b)
		return;
	build_forget(b);
	while ((f = b->files)) {
		b->files = f->next;
		code_free(&f->c);
		free(f);
	}
	for (i = 0; i < b->nrows; i++) {
		free(b->rows[i].old.rel);
		free(b->rows[i].file);
		code_free(&b->rows[i].small);
	}
	free(b->rom);
	free(b->image);
	free(b);
}

void build_recipe(struct Build *b, struct Recipe *re)
{
	int i;

	for (i = 0; i < re->nmods; i++)
		free(re->mods[i].file);
	re->nmods = 0;
	re->machine = b->machine;
	re->cpu = b->cpu;
	strcpy(re->rom, b->rompath);
	strcpy(re->parts, b->parts);
	for (i = 0; i < b->nrows; i++) {
		struct Row *r = b->rows + i;
		struct RMod *m = re->mods + re->nmods;

		if (r->use == (r->item ? USE_31 : USE_OUT) && !r->packed && !r->place)
			continue;
		memset(m, 0, sizeof(*m));
		strcpy(m->name, r->name);
		m->use = r->use;
		m->packed = r->packed;
		m->place = r->place;
		if (r->file && r->use == USE_FILE)
			m->file = copy_text(r->file);
		re->nmods++;
	}
}

/* ---- the code of a row */

static struct Code *file_code(struct Build *b, const char *path)
{
	struct File *f;

	for (f = b->files; f; f = f->next)
		if (!strcmp(f->path, path))
			return &f->c;
	if (!(f = get_mem(sizeof(*f) + strlen(path))))
		return 0;
	strcpy(f->path, path);
	if (!hunk_read(path, &f->c)) {
		free(f);
		return 0;
	}
	f->next = b->files;
	b->files = f;
	return &f->c;
}

struct Code *row_plain(struct Build *b, struct Row *r, int use)
{
	char path[PATHLEN];

	if (use == USE_31) {
		if (b->rom)
			return &r->old;
		fail("%s: 3.1's is in your own 3.1 ROM only, and there is none here", r->name);
		return 0;
	}
	if (use == USE_OURS) {
		const struct Ours *o = ours(r->name, b->machine, b->cpu);

		if (!o) {
			fail("there is no %s of ours for the %s with a %s", r->name, machine_key[b->machine], cpu_key[b->cpu]);
			return 0;
		}
		strcpy(path, b->parts);
		path_add(path, o->file);
	} else if (r->file)
		strcpy(path, r->file);
	else {
		fail("%s: which file?", r->name);
		return 0;
	}
	if (path_exists(path) != 1) {
		fail("%s: %s is not there. Say where the built modules are", r->name, path);
		return 0;
	}
	return file_code(b, path);
}

struct Code *row_code(struct Build *b, struct Row *r)
{
	struct Code *c = row_plain(b, r, r->use), *stub;
	char path[PATHLEN];

	if (!c || !r->packed)
		return c;
	if (r->small_of == c->d && r->small.d)
		return &r->small;
	strcpy(path, b->parts);
	path_add(path, "packed.stub");
	if (path_exists(path) != 1) {
		fail("packing needs %s", path);
		return 0;
	}
	if (!(stub = file_code(b, path)))
		return 0;
	code_free(&r->small);
	r->small_of = 0;
	if (!pack_module(stub, c, r->name, &r->small))
		return 0;
	r->small_of = c->d;
	return &r->small;
}

int row_why_not(struct Build *b, struct Row *r, const char **why)
{
	static struct Tag t[8];
	static char text[80];
	struct Code *c = row_plain(b, r, r->use);
	int n;

	if (!c)
		return 0;
	n = tags(c->d, c->n, 0, t, 8);
	*why = 0;
	if (n != 1) {
		fmt(text, sizeof(text), "it has %d ROMTags, the unpacker starts one", n);
		*why = text;
	} else if (t[0].flags & 2 || !(t[0].flags & 0x85))      /* single task; neither at the start nor when it is opened */
		*why = "it is not started by InitResident() once there is memory";
	return 1;
}

/* ---- the whole */

struct Item { int off, n, up; struct Row *r; struct Code *c; };
static struct Item items[MAXROWS];

/* the modules that go in, with the half each belongs to; -1: a fault */
static int item_list(struct Build *b, int *left)
{
	int i, j, k, n = 0, l[2];

	for (i = 0; i < b->nrows; i++) {
		struct Row *r = b->rows + i;
		struct Item *t = items + n;

		if (r->use == USE_OUT)
			continue;
		if (!(t->c = row_code(b, r)))
			return -1;
		t->r = r;
		t->n = PAD4(t->c->n);
		t->up = r->place == PLACE_UP || (r->item && r->item->start >= HALF && r->place != PLACE_DOWN);
		n++;
	}
	for (i = 0; i < n; i++) {                               /* modules 3.1 does not have: into the half with more room, one after the other */
		if (items[i].r->item)
			continue;
		l[0] = HALF;
		l[1] = SIZE - FOOTER - HALF;
		for (j = 0; j < n; j++)
			if (items[j].r->item || j < i)
				l[items[j].up] -= items[j].n;
		k = l[0] > l[1] ? 0 : 1;
		items[i].up = items[i].r->place == PLACE_UP || (k && items[i].r->place != PLACE_DOWN);
	}
	left[0] = HALF;
	left[1] = SIZE - FOOTER - HALF - SPLIT_HDR;
	for (i = 0; i < n; i++)
		left[items[i].up] -= items[i].n;
	return n;
}

int build_halves(struct Build *b, U8 *half, int *left)
{
	int i, n = item_list(b, left);

	if (n < 0)
		return 0;
	memset(half, 255, b->nrows);
	for (i = 0; i < n; i++)
		half[items[i].r - b->rows] = items[i].up;
	return 1;
}

char *space_text(const int *left, char *out, int size)
{
	int i, n = 0;

	for (i = 0; i < 2; i++)
		n += fmt(out + n, size - n, "%s%s half: %,d bytes %s", i ? ", " : "", half_name[i], left[i] < 0 ? -left[i] : left[i], left[i] < 0 ? "TOO MANY" : "free");
	return out;
}

/* move as few modules as possible (up to three) to the other half so that both halves have room */
int build_fit(struct Build *b, struct Row **moved)
{
	int left[2], n, i, j, k, m = 0, count = 0, best = 0x7FFFFFFF, pick[3], size[MAXROWS], cost;
	struct Row *row[MAXROWS];

	if ((n = item_list(b, left)) < 0)
		return -2;
	if (left[0] >= 0 && left[1] >= 0)
		return 0;
	if (left[0] + left[1] < 0)
		return -1;
	for (i = 0; i < n; i++)
		if (strcmp(items[i].r->name, "exec")) {
			size[m] = items[i].up ? items[i].n : -items[i].n;       /* what moving it does to the upper half */
			row[m++] = items[i].r;
		}
#define GOOD(d) (left[1] + (d) >= 0 && left[0] - (d) >= 0)
#define ABS(x) ((x) < 0 ? -(x) : (x))
#define TRY(d, c, w) if (GOOD(d) && (cost = (c)) < best) { best = cost; count = (w); pick[0] = i; pick[1] = j; pick[2] = k; }
	j = k = 0;
	for (i = 0; i < m; i++)
		TRY(size[i], ABS(size[i]), 1)
	for (i = count == 1 ? m : 0; i < m; i++)
		for (j = 0; j < i; j++)
			TRY(size[i] + size[j], ABS(size[i]) + ABS(size[j]), 2)
	for (i = 0; !count && i < m; i++)
		for (j = 0; j < i; j++)
			for (k = 0; k < j; k++)
				TRY(size[i] + size[j] + size[k], ABS(size[i]) + ABS(size[j]) + ABS(size[k]), 3)
	for (i = 0; i < count; i++) {
		struct Row *r = moved[i] = row[pick[i]];
		int up = size[pick[i]] < 0;

		r->place = r->item && (r->item->start >= HALF) == up ? PLACE_NONE : up ? PLACE_UP : PLACE_DOWN;
	}
	return count ? count : -1;
}

static int problems(const U8 *d, char *out, int size)           /* length of the text, 0 if there are none */
{
	int n = 0, i, k;
	U32 sum = checksum(d);
#define SAY(...) (n += fmt(out + n, size - n, "%s", n ? "; " : ""), n += fmt(out + n, size - n, __VA_ARGS__))

	out[0] = 0;
	if ((be16(d) != 0x1111 && be16(d) != 0x1114) || be16(d + 2) != 0x4EF9)
		SAY("no ROM header");
	if (be32(d + SIZE - 20) != SIZE)
		SAY("size field");
	if (be32(d + SIZE - 24) != sum)
		SAY("checksum is $%08x, should be $%08x", be32(d + SIZE - 24), sum);
	if (be32(d + HALF) != 0x11114EF9)
		SAY("no header at the 256 KB border");
	k = tags(d, SIZE, BASE, tag_a, MAXTAGS);
	for (i = 0; i < k; i++) {
		if (tag_a[i].end <= tag_a[i].at || tag_a[i].end > SIZE)
			SAY("ROMTag $%06x: rt_EndSkip", tag_a[i].at);
		if (!tag_a[i].name[0])
			SAY("ROMTag $%06x: no name", tag_a[i].at);
	}
	return n;
}

int build_image(struct Build *b)
{
	int left[2], n, i, k, h, pos = 0;
	U8 *d = b->image;
	char text[300];

	b->nwhere = 0;
	if ((n = item_list(b, left)) < 0)
		return 0;
	if (!n || !items[0].r->item || items[0].r->item->start)
		return fail("exec has to be the first module: it brings the ROM's start");
	if (left[0] < 0 || left[1] < 0)
		return fail("it does not fit: %s", space_text(left, text, sizeof(text)));
	memset(d, 0xFF, SIZE);
	put32(d + HALF, 0x11114EF9);
	put32(d + HALF + 4, BASE + 2);
	for (h = 0; h < 2; h++) {
		if (h)
			pos = HALF + SPLIT_HDR;
		for (i = 0; i < n; i++) {
			struct Code *c = items[i].c;
			struct Place *w = b->where + b->nwhere;

			if (items[i].up != h)
				continue;
			memcpy(d + pos, c->d, c->n);
			for (k = 0; k < c->nrel; k++)
				put32(d + pos + c->rel[k], be32(d + pos + c->rel[k]) + BASE + pos);
			w->off = pos;
			w->end = pos + c->n;
			w->row = items[i].r;
			b->nwhere++;
			pos += items[i].n;
		}
	}
	put32(d + SIZE - 20, SIZE);
	for (i = 0; i < 8; i++)
		put16(d + SIZE - 16 + 2 * i, 0x18 + i);
	put32(d + SIZE - 24, 0);
	put32(d + SIZE - 24, checksum(d));
	if (problems(d, text, sizeof(text)))
		return fail("the image is not right: %s", text);
	return 1;
}

/* ---- checks */

static int worst;

static void say(struct Build *b, int level, const char *f, ...)
{
	va_list ap;
	static char t[TEXTLEN];
	struct Msg *m;

	va_start(ap, f);
	vfmt(t, sizeof(t), f, ap);
	va_end(ap);
	if (level > worst)
		worst = level;
	if (!(m = malloc(sizeof(*m) + strlen(t))))
		return;
	m->next = 0;
	m->level = level;
	strcpy(m->text, t);
	if (b->lastmsg)
		b->lastmsg->next = m;
	else
		b->msgs = m;
	b->lastmsg = m;
}

static int in_list(const char *const *list, const char *name)
{
	for (; *list; list++)
		if (!strcmp(*list, name))
			return 1;
	return 0;
}

static char *hex(const U8 *d, int n, int from, int to)
{
	static char t[40];
	int i = 0;

	if (from < 0)
		from = 0;
	for (t[0] = 0; from < to && from < n; from++)
		i += fmt(t + i, sizeof(t) - i, "%02x", d[from]);
	return t;
}

/* is the word at o how far a bcc.w jumps? Then the long there is not an address: it is half of one instruction and the start of the next */
static int distance(const U8 *d, int n, int o)
{
	int i, found = 0, to = o + (short)be16(d + o);

	if (o < 2 || (be16(d + o - 2) & 0xF0FF) != 0x6000)
		return 0;
	for (i = 0; i < n - 1; i += 2 * m68k_len(d, n, i))
		found |= (i == o - 2) | (i == o + 2) << 1 | (i == to) << 2;
	return found == 7;
}

/* half of one instruction and the start of the next? In our modules that is no address: the linker said where all of them are */
static int between(const U8 *d, int n, int o)
{
	int i;

	for (i = 0; i < o; i += 2 * m68k_len(d, n, i))
		;
	return i == o + 2;
}

/* longs that look like an address in their own module but have no relocation, jumps that leave it, and what a 68060 lacks */
/* places that look like an address or a jump out of the module; how many */
static int leaving(struct Build *b, struct Row *r, struct Code *c, int tell)
{
	const U8 *d = c->d;
	int o, k, t, n = c->n, hits = 0;
	U32 at = 0x1000000 - HALF, v, w;                        /* anywhere: only the jumps that leave it count here */

	for (o = k = 0; o < n - 3; o += 2) {
		while (k < c->nrel && c->rel[k] < o - 3)
			k++;
		if (k < c->nrel && c->rel[k] <= o + 3)
			continue;
		v = be32(d + o);
		if (v >= at && v <= at + n && !distance(d, n, o) && !(r->use == USE_OURS && between(d, n, o)) && (hits++, tell))
			say(b, WARNING, "address leaves its module: %-30s +%05x  $%08x  %s", r->name, o, v, hex(d, n, o - 6, o + 8));
	}
	for (o = 0; o < n - 3; o += 2 * m68k_len(d, n, o)) {
		w = be16(d + o);
		if (w == 0x6100 || w == 0x6000 || w == 0x4EBA || w == 0x4EFA || w == 0x487A || (w & 0xF1FF) == 0x41FA) {
			t = o + 2 + (short)be16(d + o + 2);
			if ((t < 0 || t > n) && (hits++, tell))
				say(b, WARNING, "address leaves its module: %-30s +%05x  %04x to %+06x, module is %05x long  %s", r->name, o, w, t, n, hex(d, n, o - 6, o + 6));
		}
	}
	return hits;
}

static void look(struct Build *b, struct Row *r, struct Code *c)
{
	const struct Seen *s = seen_table;
	const U8 *d = c->d;
	const char *what;
	int o, k, n = c->n;

	while (s->name && strcmp(s->name, r->name))
		s++;
	if (r->use != USE_OURS || leaving(b, r, c, 0) > s->count)
		leaving(b, r, c, 1);
	for (o = 0; o < n - 1; o += 2 * k) {
		k = m68k_len(d, n, o);
		if ((what = m68k_bad(d, n, o, k)))
			say(b, WARNING, "%s +$%05x: %s, which a 68060 lacks", r->name, o, what);
	}
}

static int same_module(const U8 *d, const struct Code *c, U32 at)
{
	int i = 0, k, o;

	for (k = 0; k <= c->nrel; k++) {
		o = k < c->nrel ? c->rel[k] : c->n;
		if (o > i && memcmp(d + i, c->d + i, o - i))
			return 0;
		if (k < c->nrel && be32(d + o) - at != be32(c->d + o))
			return 0;
		i = o + 4;
	}
	return 1;
}

/* the order in which exec starts them: priority, then place. Only those that are in both lists */
static int by_priority(struct Tag *t, int n, const struct Tag *other, int m, U8 *out)
{
	int i, j, k = 0;

	for (i = 0; i < n; i++) {
		if (!(t[i].flags & 5))
			continue;
		for (j = 0; j < m && strcmp(other[j].name, t[i].name); j++)
			;
		if (j == m)
			continue;
		for (j = k++; j > 0 && t[out[j - 1]].pri < t[i].pri; j--)
			out[j] = out[j - 1];
		out[j] = i;
	}
	return k;
}

static int uses(struct Build *b, const char *name, int use)
{
	int i;

	for (i = 0; i < b->nrows; i++)
		if (!strcmp(b->rows[i].name, name))
			return b->rows[i].use == use;
	return 0;
}

int build_check(struct Build *b, int with_image)
{
	static U8 oa[MAXTAGS], ob[MAXTAGS];
	static char text[TEXTLEN - 100];
	struct Code *c;
	const char *why;
	int i, j, k, n, m, left[2];

	build_forget(b);
	worst = NOTE;
	if (uses(b, "cia.resource", USE_OURS) && uses(b, "timer.device", USE_31))
		say(b, ERROR, "our cia.resource needs our timer.device: 3.1's does not start with it");
	if (uses(b, "disk.resource", USE_OURS) && uses(b, "cia.resource", USE_31))
		say(b, ERROR, "our disk.resource needs our cia.resource: with 3.1's no floppy can be read");
	for (i = 0; i < b->nrows; i++) {
		struct Row *r = b->rows + i;

		if (r->use == USE_OUT && r->item) {
			for (j = 0; spare_table[j][0] && strcmp(spare_table[j][0], r->name); j++)
				;
			if (spare_table[j][0])
				say(b, NOTE, "%s is left out%s%s", r->name, spare_table[j][1][0] ? ": " : "", spare_table[j][1]);
			else
				say(b, strcmp(r->name, "exec") ? WARNING : ERROR, "%s is left out: 3.1 is not known to start without it", r->name);
		}
		if (r->packed && r->use != USE_OUT) {
			if (!row_why_not(b, r, &why))
				return -1;
			if (why)
				say(b, ERROR, "%s cannot lie packed in the ROM: %s", r->name, why);
			else if (in_list(pack_booted, r->name))
				say(b, NOTE, "%s packed: started in an emulator so far, never on a real machine", r->name);
			else if (!in_list(pack_tried, r->name))
				say(b, WARNING, "%s packed: nobody has tried that yet. Boot it in an emulator first", r->name);
		}
	}
	for (i = 0; i < b->nrows; i++) {
		struct Row *r = b->rows + i;

		if (r->use != USE_OURS && r->use != USE_FILE)
			continue;
		if (!(c = row_plain(b, r, r->use)))
			return -1;
		n = tags(c->d, c->n, 0, tag_a, MAXTAGS);
		if (!n)
			say(b, ERROR, "%s: no ROMTag, exec would not find it", r->name);
		m = r->item ? tags(r->old.d, r->old.n, 0, tag_b, MAXTAGS) : 0;
		for (j = 0; j < n && j < m; j++) {
			struct Tag *t = tag_a + j, *u = tag_b + j;

			if (r->use == USE_OURS) {               /* its name and time are meant */
				if (t->ver < u->ver)
					say(b, WARNING, "%s: version %d, 3.1's is %d", r->name, t->ver, u->ver);
				continue;
			}
			if (strcmp(t->name, u->name))
				say(b, ERROR, "%s: calls itself %s, 3.1's is %s", r->name, t->name, u->name);
			else if (t->ver < u->ver)
				say(b, WARNING, "%s: version %d, 3.1's is %d", r->name, t->ver, u->ver);
			if (t->pri != u->pri || (t->flags & 7) != (u->flags & 7))
				say(b, WARNING, "%s: started at another time than 3.1's (priority %d, 3.1's %d)", r->name, t->pri, u->pri);
		}
		if (r->use == USE_OURS && ours(r->name, b->machine, b->cpu)->packed_inside)
			say(b, NOTE, "%s: the driver inside is packed, so its instructions are not checked here", r->name);
		else
			look(b, r, c);
	}
	if (!with_image)
		return worst;
	if (problems(b->image, text, sizeof(text)))
		say(b, ERROR, "%s", text);
	/* the same modules in the image as in the recipe, every byte, with its addresses right; and what exec will find */
	n = tags(b->image, SIZE, BASE, tag_a, MAXTAGS);
	for (i = 0; i < b->nwhere; i++) {
		struct Place *w = b->where + i;

		if (!(c = row_code(b, w->row)))
			return -1;
		if (w->end - w->off != c->n || !same_module(b->image + w->off, c, BASE + w->off))
			say(b, ERROR, "%s is not in the image as it should be", w->row->name);
		k = tags(c->d, c->n, 0, tag_b, MAXTAGS);
		for (j = m = 0; j < n; j++)
			m += tag_a[j].at >= w->off && tag_a[j].at < w->end;
		if (k != m)
			say(b, ERROR, "%s: %d ROMTags, in the image %d", w->row->name, k, m);
	}
	for (i = m = 0; i < b->nrows; i++)                      /* what the ROM had, in its order */
		if (b->rows[i].item)
			m += tags(b->rows[i].old.d, b->rows[i].old.n, 0, tag_b + m, MAXTAGS - m);
	j = by_priority(tag_b, m, tag_a, n, oa);
	k = by_priority(tag_a, n, tag_b, m, ob);
	for (i = 0, n = 0; i < j && i < k; i++)
		if (strcmp(tag_b[oa[i]].name, tag_a[ob[i]].name))
			n += fmt(text + n, sizeof(text) - n, "%s%s", n ? ", " : "", tag_a[ob[i]].name);
	if (n)
		say(b, NOTE, "modules with the same priority start in another order than in 3.1: %s", text);
	if (item_list(b, left) < 0)
		return -1;
	say(b, NOTE, "%s", space_text(left, text, sizeof(text)));
	return worst;
}
