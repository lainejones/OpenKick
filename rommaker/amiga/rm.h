/* SPDX-License-Identifier: MPL-2.0 */
/* rm.h - RomMaker for the Amiga: the same as rommaker.py, the same recipes, the same files. Everything but sys.c, main.c and gui.c is
   plain C and also runs on a PC, where the tests compare it with the Python program. int has 32 bits. */
#ifndef RM_H
#define RM_H
#include <stdarg.h>
#include <stddef.h>

typedef unsigned char U8;
typedef unsigned short U16;
typedef unsigned int U32;

#define HALF 0x40000
#define SIZE 0x80000
#define FOOTER 24
#define SPLIT_HDR 8
#define BASE 0xF80000u
#define PATHLEN 256
#define NAMELEN 40
#define TEXTLEN 1500                                    /* the longest message */
#define MAXROWS 90
#define MAXOUTS 12
#define PAD4(n) (((n) + 3) & ~3)

struct KickMod { int start, end; const char *name; int no[2]; };
struct KickRom { const char *title; int machine; U8 sha[32]; const struct KickMod *mods; int count; };
struct Ours { const char *name, *file; int machines, cpu; const char *remark; int is_new, packed_inside; };
struct Format { const char *name, *title, *tail; int swap, split, mega; };
extern const char *const machine_key[], *const machine_title[], *const machine_socket[][2], *const cpu_key[], *const cpu_title[];
extern const struct KickRom kick_roms[];
extern const int kick_count, format_count;
struct Preset { const char *name; int machines, out, packed, place; };
extern const struct Ours ours_table[];
extern const struct Preset preset_table[];
struct Seen { const char *name; int count; };
extern const struct Seen seen_table[];
extern const char *const spare_table[][2], *const pack_tried[], *const pack_booted[];
extern const struct Format formats[];
#define MACHINES 4
#define CPUS 2

/* text.c */
int fmt(char *buf, int size, const char *f, ...);       /* %s %d %x %X %c, with - 0 + , and a width; numbers are int */
int vfmt(char *buf, int size, const char *f, va_list ap);
extern char rm_err[600];
int fail(const char *f, ...);                           /* keeps the message, gives 0 */
char *copy_text(const char *s);
int path_root(const char *p);                           /* letters of its root: "DH0:", "/" */
int same_text(const char *a, const char *b);            /* without looking at capitals */
void *get_mem(int n);                                   /* or 0 with a message */

static inline U32 be32(const U8 *p) { return (U32)p[0] << 24 | (U32)p[1] << 16 | p[2] << 8 | p[3]; }
static inline U32 be16(const U8 *p) { return p[0] << 8 | p[1]; }
static inline void put32(U8 *p, U32 v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }
static inline void put16(U8 *p, U32 v) { p[0] = v >> 8; p[1] = v; }

/* hash.c */
struct Sha { U32 h[8]; U8 b[64]; U32 n; };
void sha_start(struct Sha *s);
void sha_add(struct Sha *s, const U8 *p, int n);
void sha_end(struct Sha *s, U8 *out);
void sha_text(const U8 *h, char *out);                  /* 65 bytes */
U32 crc32_add(U32 crc, const U8 *p, int n);             /* begins and ends as 0 / the result */

/* sys.c: what differs between an Amiga and a PC */
int path_full(const char *p, char *out);                /* the whole path of something that may not exist yet; its drawer has to */
int path_same(const char *a, const char *b);            /* both exist and are one file */
int path_exists(const char *p);                         /* 0 no, 1 file, 2 drawer */
int path_make(const char *p);                           /* a drawer, if it is not there */
void path_program(const char *name, char *out);         /* a drawer next to the program */
int dir_file(const char *dir, int index, char *name);   /* the names of the files in a drawer, one after the other; 0 at the end */
void this_amiga(int *machine, int *cpu);                /* the one that runs this, as well as it can be told */
const U8 *rom_here(void);                               /* this machine's own Kickstart, 512 KB at $F80000, or 0 */
int stopped(void);                                      /* Ctrl-C */

/* recipe.c */
enum { USE_31, USE_OURS, USE_FILE, USE_OUT };
extern const char *const use_key[];
enum { PLACE_NONE, PLACE_UP, PLACE_DOWN };
enum { LOW_COPY, LOW_BLANK, LOW_FILE };
extern const char *const low_key[];
struct RMod { char name[NAMELEN]; int use, packed, place; char *file; };
struct ROut { int format, size, low, twice, swap, split; char *lowfile; };      /* twice -1: not said */
struct Recipe {
	char name[64], rom[PATHLEN], parts[PATHLEN];
	int machine, cpu, nmods, nouts;
	struct RMod mods[MAXROWS];
	struct ROut outs[MAXOUTS];
};
void recipe_free(struct Recipe *r);
int recipe_read(const char *path, struct Recipe *r);
int recipe_write(const char *path, const struct Recipe *r);
void recipe_new(struct Recipe *r, int machine, int cpu);
void path_join(const char *dir, const char *rel, char *out);
void path_drawer(const char *path, char *out);          /* the drawer part of a whole path */
const char *path_file(const char *path);
void path_add(char *path, const char *name);

/* code.c: modules */
struct Code { U8 *d; int n; int *rel; int nrel; };      /* one hunk; its addresses count from its own start */
void code_free(struct Code *c);
int hunk_read(const char *path, struct Code *c);
U8 *file_read(const char *path, int *n);
struct Tag { int at, end, flags, ver, type, pri; char name[NAMELEN]; };
int tags(const U8 *d, int n, U32 base, struct Tag *t, int max);
U32 checksum(const U8 *d);

/* m68klen.c */
int m68k_len(const U8 *code, int n, int at);            /* words of the instruction at 'at' */
const char *m68k_bad(const U8 *code, int n, int at, int words);         /* what a 68060 lacks, or 0 */

/* pack.c */
U8 *pack(const U8 *d, int n, int *size);                /* 0 with a message */
int unpack_same(const U8 *p, int size, const U8 *d, int n);
int pack_module(const struct Code *stub, const struct Code *m, const char *name, struct Code *out);

/* build.c: one image */
struct Row {
	char name[NAMELEN];
	int use, packed, place;
	char *file;
	const struct KickMod *item;                     /* 0: 3.1 does not have it */
	struct Code old;                                /* 3.1's (points into Build.rom) */
	struct Code small; const U8 *small_of;          /* packed, and what it was made from */
};
struct File { struct File *next; struct Code c; char path[1]; };
struct Place { int off, end; struct Row *row; };
struct Msg { struct Msg *next; int level; char text[1]; };
enum { NOTE, WARNING, ERROR };
extern const char *const level_name[];
struct Build {
	int machine, cpu;
	char rompath[PATHLEN], parts[PATHLEN];          /* rompath "": this machine's own */
	const struct KickRom *known;
	U8 *rom, *image;                                /* rom: the modules with addresses from their own start; 0: no 3.1 ROM here */
	struct Row rows[MAXROWS]; int nrows;
	struct File *files;
	struct Place where[MAXROWS]; int nwhere;        /* of the image */
	struct Msg *msgs, *lastmsg;
};
struct Build *build_open(const struct Recipe *r, const char *rom, const char *parts);
void build_close(struct Build *b);
void build_recipe(struct Build *b, struct Recipe *r);   /* machine, paths and modules into r; name and outputs stay */
struct Row *build_row(struct Build *b, const char *name);
const struct Ours *ours(const char *name, int machine, int cpu);
struct Code *row_plain(struct Build *b, struct Row *r, int use);
struct Code *row_code(struct Build *b, struct Row *r);
int row_why_not(struct Build *b, struct Row *r, const char **why);      /* 0: its file has a fault; else *why is 0 if it can be packed */
int build_halves(struct Build *b, U8 *half, int *left); /* half[row]: 0, 1, 255 */
int build_fit(struct Build *b, struct Row **moved);     /* how many were moved; -1 impossible, -2 a fault */
int build_image(struct Build *b);
int build_check(struct Build *b, int with_image);       /* worst level; -1 a fault */
void build_forget(struct Build *b);                     /* the messages */
char *space_text(const int *left, char *out, int size);
extern const char *const half_name[];
int rom_machine(const char *path);                      /* which machine this ROM is for, -1 with a message */


/* output.c */
typedef void (*Say)(void *user, int level, const char *text);
int write_all(struct Build *b, const struct Recipe *r, const char *dir, int anyway, Say say, void *user);
int name_ok(const char *name);
#endif
