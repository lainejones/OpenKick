/* SPDX-License-Identifier: MPL-2.0 */
/* Install: a whole drive made ready for a system in one go.  Prep_Plan() only reads: it works out what is lost and what comes, in words.
   Prep_Run() writes.  The command line (cli.c, PREPARE) and the window (prepwin.c) both use these two. */
#ifndef PREPARE_H
#define PREPARE_H

#include "rdb.h"

#define PREP_TEXT  12288
#define PREP_REST  (~(UQUAD)0)          /* a size: all there is */

struct Prep {
	/* the wishes; Prep_Defaults() fills them in */
	ULONG dos_type;
	char  file[256];                /* the file system's file; empty: the machine's own, or the built-in pfs3aio */
	UQUAD sys_size, work_size;      /* bytes; 0: choose (system), everything else (work); PREP_REST: as much as there is */
	BOOL  no_work;                  /* one partition only */
	char  sys_name[32], work_name[32];      /* DH0, DH1; empty: the first ones that are free */
	char  sys_vol[32], work_vol[32];
	ULONG block;                    /* bytes of a file system block, 0: choose */
	/* what comes out */
	struct BlockDev *bd;
	struct RDBInfo  *old, *rdb;     /* the table that is there, and the new one */
	ULONG system;                   /* drives that hold the running system or something open: not to be touched */
	ULONG warnings;
	BOOL  live;                     /* this machine can use the new partitions at once */
	BOOL  past4;                    /* a partition reaches beyond 4 GB */
	ULONG err;
	char  why[300];                 /* why not, one or more lines */
	char  drive[160];               /* the drive in one line */
	char *text;                     /* what is lost and what comes: lines of up to 72 characters */
	ULONG len;
	ULONG lost;                     /* where in text the lost ones begin and end */
	ULONG lostend;
	UBYTE formatted;                /* how many partitions are done */
};

typedef void (*PrepSay)(void *ud, const char *line);

void Prep_Defaults(struct Prep *p);
/* bd stays open and belongs to the caller. FALSE: p->why says what is in the way, nothing can be written. */
BOOL Prep_Plan(struct Prep *p, struct BlockDev *bd);
BOOL Prep_Run(struct Prep *p, PrepSay say, void *ud);
void Prep_Free(struct Prep *p);
/* the file systems by the names people use: FFS, OFS, PFS3, SFS ... else 0 */
ULONG Prep_TypeByName(const char *s);

#ifndef AMIPART_HOST
struct Window;
/* the window; TRUE when the drive was written */
BOOL PrepWin_Run(const char *devname, ULONG unit);
#endif
#endif
