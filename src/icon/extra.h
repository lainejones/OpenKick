/* SPDX-License-Identifier: MPL-2.0 */
/* What icon.library (ROM) and okicon.library (disk) agree on: how colour pictures travel with an icon. docs/icon.md */
#ifndef ICON_EXTRA_H
#define ICON_EXTRA_H
#include <exec/types.h>
#include <intuition/intuition.h>

/* one for every icon that is more than a classic one; its memory is on the icon's list */
struct Extra {
    UBYTE *data; ULONG len;             /* what followed the classic icon in the file (FORM ICON), or a whole PNG file, or none (NewIcons) */
    struct Image *img[2];               /* the classic images; img[0] NULL: there are none, it is a PNG file */
    UWORD w, h, flags, pad;             /* the gadget's, for them */
    STRPTR *hidden;                     /* tool types that are a NewIcon's pictures: Workbench does not see them, the file gets them back. Or NULL */
    const char *name;                   /* of the file, only while it is read */
};

/* The 16 bytes in front of the pixels of GadgetRender: is this picture ours, and from which icon? A program that puts its own picture there loses the
   colours, as it should. An image's data never begins where memory begins, so looking there is safe */
struct Tag { ULONG magic; UWORD *self; struct Extra *extra; ULONG pad; };
#define EXTRAMAGIC 0x4F6B4963

/* -30 d0 = Load(a0 DiskObject, a1 FreeList, a2 Extra, a3 icon.library) */
/* -36 d0 = Save(a0 DiskObject, a1 Extra, a2 ULONG *length): the file, AllocMem */
#endif
