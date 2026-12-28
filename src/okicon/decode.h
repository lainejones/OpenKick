/* SPDX-License-Identifier: MPL-2.0 */
/* okicon.library: colour icons to pixels. Portable C, so that tests/icondec.c can try it on the PC. */
#ifndef DECODE_H
#define DECODE_H
#ifdef __amigaos__
#include <exec/types.h>
#else
#include <stdint.h>
typedef uint8_t UBYTE; typedef uint16_t UWORD; typedef uint32_t ULONG; typedef int32_t LONG; typedef int16_t WORD;
#endif

struct Pic {                    /* one state of an icon */
    UWORD w, h;                 /* 0 = not there */
    UBYTE *pix;                 /* w * h colour numbers for pal, or w * h * 4 bytes A R G B */
    UBYTE *pal;                 /* 256 * 4 bytes A R G B, or NULL */
};
#define MAXSIDE 256             /* no icon is bigger than that */

/* memory comes from here; the caller gives it all back afterwards */
void *d_alloc(void *ctx, ULONG size);

/* data = what follows the old icon, or a whole PNG file; tt = tool types or NULL. Gives the number of pictures, 0 to 2 */
int d_decode(void *ctx, const UBYTE *data, ULONG len, char **tt, struct Pic *pic);
ULONG d_crc(const UBYTE *p, ULONG n);
#define GET32(p) ((ULONG)(p)[0] << 24 | (ULONG)(p)[1] << 16 | (ULONG)(p)[2] << 8 | (p)[3])
#define GET16(p) ((UWORD)((p)[0] << 8 | (p)[1]))
#endif
