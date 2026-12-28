/* SPDX-License-Identifier: MPL-2.0 */
/* a picture of 640 x 200 in 16 colours on a background that goes from dark to light, made with graphics.library alone. No global variables: everything is in struct pic, on the caller's stack */
#include <exec/types.h>
#include <exec/execbase.h>
#include <exec/memory.h>
#include <exec/io.h>
#include <exec/resident.h>
#include <graphics/gfxbase.h>
#include <graphics/gfxmacros.h>
#include <graphics/copper.h>
#include <graphics/view.h>
#include <graphics/rastport.h>
#include <graphics/text.h>
#include <libraries/expansionbase.h>
#include <libraries/configvars.h>
#include <libraries/configregs.h>
#include <libraries/filehandler.h>
#include <devices/trackdisk.h>
struct pic { struct ExecBase *sys; struct GfxBase *gfx; struct ExpansionBase *ex; struct View v, *old; struct ViewPort vp; struct RasInfo ri; struct BitMap bm; struct RastPort rp; struct UCopList *uc; BOOL on; };
enum { BACK, WORD1, WORD2, WHITE, BRIGHT, QUIET, RING1, RING2, RING3, DISK, DISK2, SHUT, SHUT2, LABEL, DRIVE, DRIVE2 };
#define EXEC_BASE_NAME p->sys
#define GRAPHICS_BASE_NAME p->gfx
#include <inline/exec.h>
#include <inline/graphics.h>
BOOL s_open(struct pic *p);             /* the picture with name and emblem */
struct UCopList *s_sky(struct pic *p, WORD top);        /* the background: 200 lines from line top of the ViewPort */
void s_colours(struct pic *p, struct ViewPort *vp);
void s_font(struct pic *p);             /* topaz 8, whatever the machine is set to */
void s_word(struct pic *p, WORD x, WORD y);
char *s_add(char *o, const char *t);    /* back: where the text ends */
char *s_number(char *o, UWORD n);
struct ConfigDev *s_nextboard(struct Library *ex, struct ConfigDev *cd);
void s_close(struct pic *p);
void s_text(struct pic *p, WORD x, WORD y, WORD pen, const char *t, WORD width);        /* with blanks up to width characters */
void s_box(struct pic *p, WORD x0, WORD y0, WORD x1, WORD y1, WORD pen);
void s_boxes(struct pic *p, const UBYTE *b, WORD n, WORD x, WORD y);
void s_disk(struct pic *p);             /* the drive and the disk below it */
void s_move(struct pic *p, WORD step);  /* step by step into the drive, from 0 on */
void s_init(APTR code, APTR object, ULONG flags);       /* xln_Init of what GfxNew() gives */
