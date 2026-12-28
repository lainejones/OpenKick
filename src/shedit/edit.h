/* SPDX-License-Identifier: MPL-2.0 */
/* L:Shell-Edit, the line editor of the Shell. edit.c: keys and drawing, also built on the PC (tests/shell/edhost.c). disk.c: names and the history file. */
#ifdef HOST
#include <string.h>
typedef int LONG; typedef unsigned char UBYTE; typedef unsigned short UWORD; typedef short WORD;
#else
#include <exec/types.h>
#endif

#define HIST 4096
#define ROOM 1024

#include "call.h"

struct Ed {
    void *sys, *dos; struct EditCall *call;
    char *line; LONG len, cur, room;
    LONG at, shown;                              /* where the cursor stands, how much is on the screen */
    UWORD width, col;                            /* of the window, where the line starts */
    WORD kind, tabs;                             /* the last change, for undo; Tabs in a row */
    UBYTE queue[64]; WORD qin, qout;             /* typed before the console had answered */
    WORD nout; char outbuf[128];
    LONG hlen, hold, hpos;                       /* history: used, of which was in the file, the line on show (hlen: none) */
    char hist[HIST], cut[256], undo[ROOM], was[ROOM], tmp[ROOM + 64];
    LONG ulen, ucur, wlen;
    char *paste, *pasted; LONG pleft;            /* from the clipboard: the memory, where we are, how much is left */
    void *me;
};
enum { K_NONE, K_TYPE, K_DEL, K_OTHER };

LONG ed_line(struct Ed *b);
void ed_change(struct Ed *b, LONG pos, LONG gone, const char *text, LONG n, WORD kind);
void ed_redraw(struct Ed *b);
void ed_out(struct Ed *b, const char *s, LONG n);
void ed_flush(struct Ed *b);
/* elsewhere: */
LONG ed_read(struct Ed *b, LONG wait);           /* a character, -1 end, -2 nothing came. wait: a second at most */
void ed_write(struct Ed *b, const char *s, LONG n);
void ed_paste(struct Ed *b);
void ed_complete(struct Ed *b, LONG list);
