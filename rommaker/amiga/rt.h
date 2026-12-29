/* SPDX-License-Identifier: MPL-2.0 */
/* rt.h - RomTool for the Amiga: the same as romsplit.py, the same answers, the same files. split.c and edit.c are plain C and also run on a PC, where
   tests/toolamitest.py compares them with the Python program. int has 32 bits. */
#ifndef RT_H
#define RT_H
#include "rm.h"

enum { KNOWN, WORKED_OUT, UNSURE };
extern const char *const sure_text[];

struct Known { const char *name, *id; int len, tag; U32 crc; const int *no; int nno; const int *yes; int nyes; };
extern const struct Known known_table[];                /* mkmodtab.py makes it of modtable.json */
extern const int known_count;

struct RTag { int at, end, flags, ver, pri, init, text; char *name, *id; };     /* places count from the start of the ROM */
struct Sub { int start, end; const struct Known *k; };  /* a known piece of a module that was put together */
#define MAXPINS 8
struct Mod {
	int start, end, tag, ntags;                     /* tag: the first of its ROMTags in Part.tags; without one it is only bytes */
	int sure, group, joined;
	const struct Known *k;
	struct Sub *sub; int nsub;
	int pins[MAXPINS], npins;                       /* ROMTags of what it was linked with and that lies too far away */
	int *rel, nrel;                                 /* its addresses, from its own start */
	char own[20], file[48], version[12];
	const char *name, *id;
};
struct Part {                                           /* one ROM in the file */
	int start, end, n; U32 base;
	U8 *d;                                          /* points into Rom.image */
	struct RTag *tags; int ntags;
	struct Mod *mods; int nmods;
	char title[110], problem[160];
};
#define MAXPARTS 16
struct Rom {
	char path[PATHLEN];
	U8 *image; int n;
	char did[8][120]; int ndid;                     /* what was done to the file */
	struct Part parts[MAXPARTS]; int nparts;
};
extern int rt_one_chip;                                 /* rom_open failed, but the file looks like one of two chips */
struct Rom *rom_open(const char *path, const char *second, int known);  /* 0 with a message */
struct Rom *rom_take(U8 *d, int n, const char *name, int known);        /* the same with bytes that are there; d belongs to it then */
void rom_close(struct Rom *r);
int rom_split(struct Rom *r, const char *drawer);       /* how many files, 0 with a message */
int rtags(const U8 *d, int n, U32 base, struct RTag **t);       /* how many, -1 no memory */
void rtags_free(struct RTag *t, int n);
U32 rom_sum(const U8 *d, int n);
void mod_version(const char *id, int ver, char *out);     /* 12 bytes: the first 40.1 in the id, else ver */
U32 mod_mark(struct Part *p, struct Mod *m);            /* the same number for the same module wherever it lies */
int grow(void *list, int n, int size);                  /* room for one more */
void file_name(const char *name, const char *version, int module, char *out);
int hunk_write(const char *path, const U8 *d, int n, const int *rel, int nrel, U32 org);        /* org: the address its longs were made for */

/* edit.c */
enum { AS_WAS, REPLACED, ADDED };
struct Item {
	const char *name, *id; char version[12]; int ver, pri;
	struct RTag *tags; int ntags, tagoff;           /* tags[].at - tagoff: from its own start */
	U8 *code; int n, *rel, nrel; U32 org;
	int at, want, state, fixed, sure;               /* at -1: no place yet */
	struct Mod *mod; struct Part *part;             /* where it is from, or 0 */
	U8 *mem; int *relmem;                           /* its own, of a file */
};
struct Edit { struct Part *p; struct Item **items; int n, whole; struct Item **all; int nall; };
struct Spot { int s, e; struct Item *it; };
struct Layout { struct Spot *spots; int n; struct Item **left; int nleft; char warn[1200]; };
int edit_open(struct Edit *e, struct Part *p);
void edit_close(struct Edit *e);
int edit_reset(struct Edit *e);
int edit_changed(const struct Edit *e);
struct Item *edit_take(struct Edit *e, const char *path);               /* a file, not in the ROM yet */
int edit_replace(struct Edit *e, struct Item *old, struct Item *with);
int edit_add(struct Edit *e, struct Item *with);
void edit_remove(struct Edit *e, struct Item *it);
int edit_layout(struct Edit *e, int together, struct Layout *l);        /* 0 with a message; l can be shown all the same */
void layout_free(struct Layout *l);
int edit_image(struct Edit *e, int together, struct Layout *l, U8 *out);        /* part->n bytes */

enum { FOR_PLAIN, FOR_EPROM, FOR_EPROMS, WAYS };
extern const char *const way_key[], *const way_text[];
int save_image(const U8 *d, int n, const char *path, int way, int twice, char *said, int size);
U8 *rom_changed(struct Rom *r, struct Edit *e, int part, int together, int *n, char *warn, int size);   /* the file's new contents; part -1: all */

struct Diff { const char *name; char a[60], b[60]; int how; };
enum { SAME, ONLY_FIRST, ONLY_SECOND, DIFFERENT };
extern const char *const how_text[];
int rom_compare(struct Rom *a, struct Rom *b, struct Diff **out);       /* how many, -1 no memory */
#endif
