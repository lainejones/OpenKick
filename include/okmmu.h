/* SPDX-License-Identifier: MPL-2.0 */
/* okmmu.library - OpenKick's MMU library. See docs/mmu.md */
#ifndef OKMMU_H
#define OKMMU_H
#include <exec/types.h>

#define OKMMU_NAME "okmmu.library"

struct OkMMUInfo {
    UWORD cpu;                  /* 20, 30, 40, 60 (thousands left out) */
    UBYTE fpu;                  /* 0 none, 1 = 68881, 2 = 68882, 40, 60 */
    UBYTE mmu;                  /* TRUE: there is one and it translates */
    UWORD state;                /* OKS_... now */
    UWORD revision;             /* 68060: revision number, else 0 */
    ULONG pageSize;             /* of our own tables: 4096 */
    ULONG tableMem;             /* bytes in our tables */
    UWORD speed;                /* OKF_... that are on (1.2) */
};
enum { OKF_SUPER = 1, OKF_STORE = 2, OKF_BRANCH = 4, OKF_COPYBACK = 8 };    /* the first three: 68060, with MMUEnable */
enum { OKS_NONE, OKS_OFF, OKS_OURS, OKS_FOREIGN };      /* no MMU, not in use, our tables, somebody else's */

/* modes of a page */
#define OKM_CACHE      3        /* mask: */
#define OKM_NOCACHE    0        /*   not cached, accesses in order (chip RAM, hardware) */
#define OKM_THROUGH    1        /*   cached, writes go straight to memory */
#define OKM_COPYBACK   2        /*   cached, writes stay in the cache (68040, 68060; a 68030 writes through) */
#define OKM_NOCACHE_NS 3        /*   not cached, reads may pass writes (graphics boards) */
#define OKM_PROTECT    4        /* writes fault */
#define OKM_INVALID    8        /* every access faults */
#define OKM_BLANK      16       /* nothing there: reads give rubbish, writes vanish. The physical address does not matter */

enum { OKE_OK, OKE_NOMMU, OKE_FOREIGN, OKE_NOMEM, OKE_BADARGS, OKE_OFF, OKE_UNSAFE };

/* Bases: a6. All ranges in whole pages.
 * -30 const struct OkMMUInfo *MMUInfo(void)
 * -36 ULONG MMUGetMap(APTR va a0, ULONG *phys a1)        OKM_ flags; works on foreign tables too
 * -42 LONG  MMUSetMap(APTR va a0, APTR phys a1, ULONG len d0, ULONG mode d1)
 * -48 LONG  MMUEnable(void)
 * -54 LONG  MMUDisable(void)
 * -60 LONG  MMURomToFast(LONG on d0)
 * -66 LONG  MMUCopyback(void)                           fast RAM is written back later (68040, 68060; until the reset) (1.2) */
#endif
