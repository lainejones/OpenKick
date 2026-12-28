/* SPDX-License-Identifier: MPL-2.0 */
/* what the parts of dos.library share */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/execbase.h>
#include <dos/dosextens.h>
#include <dos/dosasl.h>
#include <dos/exall.h>
#include <dos/rdargs.h>
#include <dos/datetime.h>
#include <utility/tagitem.h>

/* from the machine: sys.c in the library, tests/dostext.c in the tests */
UBYTE up(UBYTE c);                                  /* Latin 1, as utility.library's ToUpper() */
APTR getmem(ULONG size);                            /* not cleared; knows its size */
void freemem(APTR p);
void seterr(LONG code);
LONG inget(struct DosLibrary *dos);                 /* FGetC(Input()), UnGetC(Input(), -1) */
void inunget(struct DosLibrary *dos);
void prompt(struct DosLibrary *dos, STRPTR text);   /* text and ": " to Output() */
void o_now(struct DateStamp *d, struct DosLibrary *dos);
UBYTE *stacklow(void);                              /* how far down the functions that call themselves may go on this stack */
void newhandle(struct FileHandle *f, struct DosLibrary *dos);       /* the functions that fill and empty its buffer */
LONG o_CompareDates(struct DateStamp *a, struct DateStamp *b);
BOOL starflag(struct DosLibrary *dos);              /* RNF_WILDSTAR */

/* the functions 3.1 has in a file handle, for a handle with a buffer. Nobody calls them; the third one tells what the buffer is used for. tests/dospatch.c takes 3.1's own,
 * so that handles can be passed on between its calls and ours. fast: fewer and larger packets than 3.1 sends */
#ifdef PATCH
#define ROMCONST
#else
#define ROMCONST const
#endif
extern ROMCONST struct bufset { LONG func1, func2, reading, writing, fast; } bufset;

#define SEGS_SEG 3                                  /* in pr_SegList, see run.c: the program */
#define SEGS_PACKET 8                               /* wait for the first packet */
#define KERNEL_LOW 34                               /* the global vector of BCPL: entries below 0 that we fill, and the last one, see kernel.c */
#define KERNEL_HIGH 150
void bcplfill(ULONG *gv, struct DosLibrary *dos);
void bcplglobals(BPTR seg, ULONG *gv, ULONG max, struct DosLibrary *dos);
LONG o_noglobal(struct DosLibrary *dos);
LONG o_DoPkt(struct MsgPort *to, LONG type, LONG *arg);
APTR o_AllocDosObject(LONG type, struct TagItem *tags, struct DosLibrary *dos);
void o_FreeDosObject(LONG type, APTR p);
struct AnchorPath;
LONG o_ParsePattern(STRPTR s, STRPTR d, LONG size, BOOL fold, struct DosLibrary *dos);
LONG o_MatchNext(struct AnchorPath *a, struct DosLibrary *dos);
LONG o_MatchPattern(STRPTR p, STRPTR s, BOOL fold);
LONG o_Fault(LONG code, STRPTR header, STRPTR buf, LONG size, struct DosLibrary *dos);
const char *systext(LONG code, struct DosLibrary *dos);          /* the texts of errors, and those of the Shell and its commands, which have codes below 0; 0 if there is none */
const char *o_GetText(LONG code);
LONG o_ErrorReport(LONG code, LONG type, ULONG arg, struct MsgPort *port, struct DosLibrary *dos);
LONG o_Read(struct FileHandle *h, APTR buf, LONG n, struct DosLibrary *dos);
LONG o_Write(struct FileHandle *h, APTR buf, LONG n, struct DosLibrary *dos);
LONG o_SeekFile(struct FileHandle *h, LONG pos, LONG mode, struct DosLibrary *dos);
LONG o_EndFile(struct FileHandle *h, struct DosLibrary *dos);

static inline ULONG len(const UBYTE *s) { const UBYTE *p = s; while (*p) p++; return p - s; }
/* v / n in place, gives the remainder; without a 32 bit division, which the 68000 does not have */
static inline UWORD udiv(ULONG *v, UWORD n)
{
    ULONG h = *v >> 16, l;
    __asm("divu.w %1,%0" : "+d"(h) : "d"(n) : "cc"); l = (h & 0xffff0000) | (UWORD)*v;
    __asm("divu.w %1,%0" : "+d"(l) : "d"(n) : "cc"); *v = h << 16 | (UWORD)l; return l >> 16;
}
