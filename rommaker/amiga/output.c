/* SPDX-License-Identifier: MPL-2.0 */
/* output.c - the files for EPROMs, a KickSmash, SoftKick and emulators. Written in pieces, so that no second image is needed in memory; each
   is read again and turned back into what the CPU sees */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rm.h"

#define PIECE 16384

struct Spec { const struct Format *f; int size, low, twice, swap, split; const char *lowfile; };

static int spec(const struct ROut *o, struct Spec *s)
{
	int custom;

	s->f = formats + o->format;
	custom = !strcmp(s->f->name, "custom");
	s->size = o->size;
	s->low = o->low;
	s->lowfile = o->lowfile;
	s->swap = custom ? !!o->swap : s->f->swap;
	s->split = custom ? !!o->split : s->f->split;
	s->twice = o->twice >= 0 ? o->twice : !strcmp(s->f->name, "eproms");
	if (s->size != 512 && (s->size != 1024 || !s->f->mega))
		return fail("%s: %d KB is not possible, only %s", s->f->name, s->size, s->f->mega ? "512 or 1024" : "512");
	if (s->size == 1024 || !s->split)
		s->twice = 0;
	return 1;
}

/* what the CPU is to see, a piece at a time: with 1 MB the 512 KB for $E00000 come first */
static struct { const U8 *image; const struct Spec *s; FILE *low; int at; } src;

static int src_open(const struct Spec *s, const U8 *image)
{
	long n;

	src.image = image;
	src.s = s;
	src.low = 0;
	src.at = -1;
	if (s->size != 1024 || s->low != LOW_FILE)
		return 1;
	if (!s->lowfile)
		return fail("1 MB with a lower half of your own: which file ('low file')?");
	if (!(src.low = fopen(s->lowfile, "rb")))
		return fail("cannot read %s", s->lowfile);
	fseek(src.low, 0, SEEK_END);
	if ((n = ftell(src.low)) != SIZE) {
		fclose(src.low);
		src.low = 0;
		return fail("%s has %d bytes, the lower half needs %d", s->lowfile, (int)n, SIZE);
	}
	return 1;
}

static void src_close(void)
{
	if (src.low)
		fclose(src.low);
	src.low = 0;
}

static int src_read(int at, U8 *p)                              /* PIECE bytes */
{
	if (src.s->size == 1024) {
		if (at < SIZE) {
			if (src.s->low == LOW_BLANK) {
				memset(p, 0xFF, PIECE);
				return 1;
			}
			if (src.s->low == LOW_FILE) {
				if (src.at != at)
					fseek(src.low, at, SEEK_SET);
				src.at = at + PIECE;
				return fread(p, 1, PIECE, src.low) == PIECE || fail("cannot read %s", src.s->lowfile);
			}
		} else
			at -= SIZE;
	}
	memcpy(p, src.image + at, PIECE);
	return 1;
}

static U8 piece[PIECE], back[2][PIECE];

struct Sum { int size; U32 crc, sum; };

static int chip_write(const char *path, int part, struct Sum *x)
{
	const struct Spec *s = src.s;
	FILE *f = fopen(path, "wb");
	int at, i, n, round, ok = 1;
	U8 t;

	x->size = x->crc = x->sum = 0;
	if (!f)
		return fail("cannot write %s", path);
	for (round = 0; ok && round <= s->twice; round++)
		for (at = 0; ok && at < s->size * 1024; at += PIECE) {
			if (!src_read(at, piece)) {
				fclose(f);
				return 0;
			}
			n = PIECE;
			if (s->split) {                                 /* words 0, 2, 4... or 1, 3, 5... */
				for (i = 0; i < PIECE / 4; i++) {
					piece[2 * i] = piece[4 * i + 2 * part];
					piece[2 * i + 1] = piece[4 * i + 2 * part + 1];
				}
				n /= 2;
			}
			if (s->swap)
				for (i = 0; i < n; i += 2) {
					t = piece[i];
					piece[i] = piece[i + 1];
					piece[i + 1] = t;
				}
			for (i = 0; i < n; i++)
				x->sum += piece[i];
			x->crc = crc32_add(x->crc, piece, n);
			x->size += n;
			ok = fwrite(piece, 1, n, f) == (size_t)n && !stopped();
		}
	if (fclose(f) || !ok)
		return fail("cannot write %s", path);
	return 1;
}

/* The files the other way round: what the CPU reads at $E00000-$E7FFFF and $F80000-$FFFFFF, word by word through the chips' address and data
   lines. With 512 KB both are the image (that is also how the first of two copies is checked). On purpose without anything chip_write() uses. */
static struct { FILE *f; int words, at; } chip[2];

static U32 chip_word(int c, U32 n)
{
	const U8 *p;

	n &= chip[c].words - 1;                                 /* (a power of two:) address lines the chip does not have */
	if ((int)(n & ~(PIECE / 2 - 1)) != chip[c].at) {
		chip[c].at = n & ~(PIECE / 2 - 1);
		memset(back[c], 0x5A, PIECE);
		fseek(chip[c].f, chip[c].at * 2, SEEK_SET);
		fread(back[c], 1, PIECE, chip[c].f);
	}
	p = back[c] + (n * 2 & (PIECE - 1));
	return src.s->swap ? p[1] << 8 | p[0] : p[0] << 8 | p[1];      /* a programmer puts the first byte on D0-D7 */
}

static int seen(char paths[2][PATHLEN], int parts)
{
	const struct Spec *s = src.s;
	int i, at, k, ok = 1;
	U32 a, start;

	for (i = 0; i < 2; i++)
		chip[i].f = 0;
	for (i = 0; i < parts; i++) {
		if (!(chip[i].f = fopen(paths[i], "rb"))) {
			ok = 0;
			break;
		}
		fseek(chip[i].f, 0, SEEK_END);
		chip[i].words = ftell(chip[i].f) / 2;
		chip[i].at = -1;
		if (chip[i].words != (s->size * 512 >> s->split) << s->twice)
			ok = 0;
	}
	for (k = 0; ok && k < 2; k++) {
		start = k ? 0xF80000 : 0xE00000;
		for (at = 0; ok && at < SIZE; at += PIECE) {
			if (!src_read(s->size == 1024 && k ? SIZE + at : at, piece) || stopped()) {
				ok = 0;
				break;
			}
			for (i = 0; i < PIECE; i += 2) {
				a = start + at + i;                     /* split: 32 bits wide, A2 is the chips' A0; words at 0, 4, 8 on D31-D16 */
				if (be16(piece + i) != (s->split ? chip_word(a >> 1 & 1, (a & 0xFFFFF) >> 2) : chip_word(0, (a & 0xFFFFF) >> 1))) {
					ok = 0;
					break;
				}
			}
		}
	}
	for (i = 0; i < 2; i++)
		if (chip[i].f)
			fclose(chip[i].f);
	return ok;
}

static void file_name(const char *name, const struct Spec *s, int part, char *out, int size)
{
	fmt(out, size, "%s%s%s%s%s", name, !strcmp(s->f->name, "eprom") ? "-eprom" : !strcmp(s->f->name, "custom") ? "-custom" : "",
	    s->size == 1024 ? "-1mb" : "", !s->split ? "" : part ? "-lo" : "-hi", s->f->tail);
}

int name_ok(const char *name)
{
	const char *p;

	for (p = name; *p; p++)
		if (strchr("\\/:*?\"<>|", *p))
			break;
	if (*p || !*name || *name == '.')
		return fail("'%s' cannot be the name of a file", name);
	return 1;
}

int write_all(struct Build *b, const struct Recipe *r, const char *dir, int anyway, Say say, void *user)
{
	static char paths[2][PATHLEN], names[2 * MAXOUTS][PATHLEN], t[TEXTLEN + 20], lines[2 * MAXOUTS][200];
	static struct Spec specs[MAXOUTS];
	static struct Sha sha;
	const char *name = r->name[0] ? r->name : "openkick";
	int i, k, n = 0, level, parts;
	struct Sum sum[2];
	struct Msg *m;
	U8 h[32];
	FILE *f;

	if (!r->nouts)
		return fail("nothing to write: choose an output");
	if (!name_ok(name) || !build_image(b) || (level = build_check(b, 1)) < 0)
		return 0;
	for (m = b->msgs; m; m = m->next)
		say(user, m->level, m->text);
	if (level == ERROR)
		return fail("nothing written: the checks found errors");
	if (level == WARNING && !anyway)
		return fail("nothing written because of the warnings");
	for (i = 0; i < r->nouts; i++) {
		if (!spec(r->outs + i, specs + i) || !src_open(specs + i, b->image))
			return 0;
		src_close();
		for (k = 0; k <= specs[i].split; k++, n++) {
			file_name(name, specs + i, k, names[n], PATHLEN);
			if (strlen(names[n]) > 30)                      /* a disk may cut it, and high and low would become one file */
				return fail("%s: more than 30 letters, choose a shorter name", names[n]);
			for (level = 0; level < n; level++)
				if (same_text(names[level], names[n]))
					return fail("two outputs would have the same file name");
			strcpy(t, dir);
			path_add(t, names[n]);
			for (level = -1; level < r->nouts; level++) {
				const char *keep = level < 0 ? b->rompath : r->outs[level].lowfile;

				if (keep && keep[0] && path_same(t, keep))
					return fail("%s would be overwritten: choose another name or drawer", t);
			}
		}
	}
	if (!path_make(dir))
		return fail("cannot make the drawer %s", dir);
	for (i = n = 0; i < r->nouts; i++) {
		struct Spec *s = specs + i;
		int ok = 1;

		if (!src_open(s, b->image))
			return 0;
		parts = 1 + s->split;
		for (k = 0; ok && k < parts; k++) {
			strcpy(paths[k], dir);
			path_add(paths[k], names[n + k]);
			ok = chip_write(paths[k], k, sum + k);
		}
		if (ok && !seen(paths, parts))
			ok = fail("%s: reading it back gave something else, file deleted", paths[0]);
		src_close();
		if (!ok) {
			while (k--)
				remove(paths[k]);
			return 0;
		}
		for (k = 0; k < parts; k++, n++) {
			int o = fmt(lines[n], sizeof(lines[n]), "%s: %d KB", names[n], sum[k].size / 1024);

			if (s->split) {
				o += fmt(lines[n] + o, sizeof(lines[n]) - o, ", %s chip", k ? "LOW" : "HIGH");
				if (machine_socket[b->machine][k])
					o += fmt(lines[n] + o, sizeof(lines[n]) - o, " (%s)", machine_socket[b->machine][k]);
			}
			fmt(lines[n] + o, sizeof(lines[n]) - o, "%s, CRC32 %08X, sum of bytes %08X", s->twice ? ", written twice" : "", sum[k].crc, sum[k].sum);
			fmt(t, sizeof(t), "written  %s", lines[n]);
			say(user, NOTE, t);
		}
	}
	strcpy(t, dir);
	fmt(paths[1], PATHLEN, "%s.txt", name);
	path_add(t, paths[1]);
	if (!(f = fopen(t, "wb")))
		return fail("cannot write %s", t);
#define LINE(...) do { fmt(t, sizeof(t), __VA_ARGS__); fputs(t, f); fputc('\n', f); } while (0)
	sha_start(&sha);
	sha_add(&sha, b->image, SIZE);
	sha_end(&sha, h);
	sha_text(h, paths[0]);
	LINE("%s: %s, made by RomMaker", name, machine_title[b->machine]);
	for (i = 0; i < b->nrows && b->rows[i].use != USE_31; i++)
		;
	LINE("%s", i < b->nrows ? "Contains modules of your own Kickstart ROM: not to be handed on." : "No module of 3.1 is in it.");
	LINE("%s", "");
	LINE("image: checksum $%08x, sha256 %s", be32(b->image + SIZE - 24), paths[0]);
	LINE("%s", "");
	for (i = 0; i < n; i++)
		LINE("%s", lines[i]);
	LINE("%s", "");
	LINE("modules (offset, end, name, whose):");
	for (i = 0; i < b->nwhere; i++) {
		struct Place *w = b->where + i;

		LINE("%06x %06x %-32s %s%s", w->off, w->end, w->row->item ? w->row->item->name : w->row->name, use_key[w->row->use], w->row->packed ? ", packed" : "");
	}
	LINE("%s", "");
	for (m = b->msgs; m; m = m->next)
		LINE("%s: %s", level_name[m->level], m->text);
	k = ferror(f);
	if (fclose(f) || k)
		return fail("cannot write %s", paths[1]);
	say(user, NOTE, "read back: every file gives the same image");
	return 1;
}
