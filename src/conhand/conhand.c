/* SPDX-License-Identifier: MPL-2.0 */
/* CON: and RAW: for OpenKick: a window with a line editor, one process for each window.
 *
 * It answers like 3.1's con-handler 40.2 (tests/hancmp.c asks both the same); docs/conhandler.md lists where it does not.
 * What is typed goes one character at a time through the editor into a chain of finished pieces; reads take from there.
 * No global variables: this runs in the ROM.
 */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/execbase.h>
#include <devices/console.h>
#include <devices/conunit.h>
#include <devices/timer.h>
#include <dos/dosextens.h>
#include <dos/filehandler.h>
#include <intuition/intuition.h>
#include <intuition/screens.h>
#define __NOLIBBASE__
#include <proto/exec.h>
#include <proto/intuition.h>

#define LINE 1022                       /* characters in a line; 3.1: 510 */
#define HIST 2048                       /* bytes of older lines, as in 3.1 */
#define NAMES 256
#define ACTION_FORCE 2001
#define ACTION_STACK 2002
#define ACTION_QUEUE 2003
#define ACTION_DROP 2004

struct Piece {                          /* what can be read; a line may be spread over several */
    struct Piece *next;
    UWORD pos, len, room;
    UBYTE pushed;
    UBYTE data[2];
};
struct Wait {                           /* WaitForChar */
    struct timerequest tr;              /* first: comes back from timer.device */
    struct Wait *next;
    struct DosPacket *pkt;              /* NULL: answered already */
};
struct Con {
    struct ExecBase *sys;
    struct IntuitionBase *ib;
    struct MsgPort *port, *back;        /* packets; what devices send back */
    struct Window *win;
    struct IOStdReq io, rd;
    struct Piece *first;
    struct DosPacket *reads, *writes;   /* waiting ones, chained through dp_Arg7 */
    struct Wait *waits;
    struct Task *user, *owner;          /* Ctrl-C: who read or wrote last, and who asked for the signals */
    struct MsgPort *ownport;
    LONG opens;
    LONG number[8];                     /* left, top, width, height; the same for the zoomed window */
    char *title, *screen;
    ULONG flags, given;                 /* of the window; its address if the program has made it */
    UBYTE raw, israw, reading, parsed, autoopen, stay, closegad, pinned, held, zoom, over, asked, noeof, quiet, changed, greeted;
    UBYTE eof;                          /* Ctrl-\\ was typed: a read that finds nothing gets 0, once */
    UBYTE nesc, esc[64];                /* a control sequence that is coming in: a report of the close gadget has up to 48 characters */
    UBYTE out[80];                      /* here, so that no two offsets together look like a ROM address to the check */
    WORD len, cur;                      /* the line */
    WORD hlen, hpos;                    /* history: entries end with 0; hpos -1: before the oldest, hlen: after the newest */
    WORD ncut, nout;
    UBYTE *hist, *cut;                  /* allocated when needed */
    UBYTE line[LINE + 2];
    UBYTE in[128];
    UBYTE name[NAMES], sname[140];
};
#define SysBase (c->sys)
#define IntuitionBase (c->ib)

static void feed(struct Con *c, UBYTE ch);

/* ---- packets ---- */

static void reply(struct Con *c, struct DosPacket *p, LONG r1, LONG r2)
{
    struct MsgPort *to = p->dp_Port;
    p->dp_Port = c->port; p->dp_Res1 = r1; p->dp_Res2 = r2; p->dp_Link->mn_Node.ln_Name = (char *)p; PutMsg(to, p->dp_Link);
}
static void later(struct DosPacket **list, struct DosPacket *p)
{
    while (*list) list = (struct DosPacket **)&(*list)->dp_Arg7;
    p->dp_Arg7 = 0; *list = p;
}
static struct DosPacket *take(struct DosPacket **list) { struct DosPacket *p = *list; *list = (struct DosPacket *)p->dp_Arg7; return p; }

/* ---- the window ---- */

static UBYTE up(UBYTE ch) { return (ch >= 'a' && ch <= 'z') || (ch >= 0xe0 && ch != 0xf7 && ch != 0xff) ? ch - 32 : ch; }

/* a field of the name: up to the slash, which becomes 0. NULL: there is none left */
static char *field(char **s)
{
    char *t = *s, *e = t;
    if (!t) return 0;
    while (*e && *e != '/') e++;
    if (*e) { *e = 0; *s = e + 1; } else *s = 0;
    return t;
}
/* digits, perhaps a minus before them, and nothing behind: else 0, as in 3.1. A field that is missing is -1: as large as possible */
static WORD number(char *s)
{
    WORD n = 0; BOOL minus = FALSE;
    if (!s) return -1;
    while (*s == ' ') s++;
    if (*s == '-') { minus = TRUE; s++; }
    for (; *s; s++) { if (*s < '0' || *s > '9') return 0; n = n * 10 + *s - '0'; }
    return minus ? -n : n;
}
static char *is(char *s, const char *word)
{
    for (; *word; s++, word++) if (up(*s) != *word) return 0;
    return s;
}
static void parse(struct Con *c, const UBYTE *b)
{
    static const char words[] = "WAIT\0AUTO\0CLOSE\0NOCLOSE\0SMART\0SIMPLE\0INACTIVE\0BACKDROP\0NOBORDER\0NOSIZE\0NODRAG\0NODEPTH\0ALT\0WINDOW\0SCREEN\0";
    WORD i, n = *b; char *s = (char *)c->name, *f;
    c->parsed = 1;
    for (i = 0; i < n && b[i + 1] != ':'; i++) ;
    if (i == n) i = -1;
    for (i++; i < n; i++) *s++ = b[i + 1];
    *s = 0; s = (char *)c->name;
    c->flags = WFLG_DRAGBAR | WFLG_DEPTHGADGET | WFLG_SIZEGADGET | WFLG_SIMPLE_REFRESH | WFLG_ACTIVATE;
    if (!*s) { c->number[2] = 640; c->number[3] = 100; c->title = "AmigaDOS"; return; }
    for (i = 0; i < 4; i++) c->number[i] = number(field(&s));
    c->title = field(&s); if (!c->title) c->title = "";
    while (s && *s) {
        const char *w = words; char *v = 0;
        for (i = 0; *w; i++) { if ((v = is(s, w))) break; while (*w++) ; }
        if (v) while (*v == ' ') v++;
        if (v && i == 14) { WORD k = 0; while (v[k] && k < 139) { c->sname[k] = v[k]; k++; } c->sname[k] = 0; c->screen = (char *)c->sname; }         /* the name is all the rest, but options behind it count too */
        f = field(&s);
        if (!v) continue;
        switch (i) {
        case 0: c->stay = 1; break;
        case 1: c->autoopen = 1;                                /* fall through */
        case 2: c->flags |= WFLG_CLOSEGADGET; c->closegad = 1; break;
        case 3: c->flags &= ~WFLG_CLOSEGADGET; break;
        case 4: c->flags &= ~WFLG_SIMPLE_REFRESH; c->flags |= WFLG_NOCAREREFRESH; break;
        case 5: c->flags &= ~WFLG_NOCAREREFRESH; c->flags |= WFLG_SIMPLE_REFRESH; break;
        case 8: c->flags |= WFLG_BORDERLESS; c->title = ""; break;
        case 9: c->flags &= ~WFLG_SIZEGADGET; break;
        case 10: c->flags &= ~WFLG_DRAGBAR; break;
        case 11: c->flags &= ~WFLG_DEPTHGADGET; break;
        case 7: c->flags &= ~(WFLG_DRAGBAR | WFLG_DEPTHGADGET | WFLG_SIZEGADGET); c->flags |= WFLG_BACKDROP; break;
        case 12: c->number[4] = number(v); for (i = 5; i < 8; i++) { f = field(&s); c->number[i] = f ? number(f) : c->number[i - 4]; } c->zoom = 1; break;
        case 6: c->flags &= ~WFLG_ACTIVATE; break;
        case 13:
            if (v[0] == '0' && up(v[1]) == 'X') v += 2;
            for (c->given = 0; *v; v++) { UBYTE d = up(*v); if (d >= '0' && d <= '9') d -= '0'; else if (d >= 'A' && d <= 'F') d -= 'A' - 10; else break; c->given = c->given << 4 | d; }
            break;
        }
    }
}

static void put(struct Con *c, const void *s, LONG n)
{
    c->io.io_Command = CMD_WRITE; c->io.io_Data = (APTR)s; c->io.io_Length = n; c->io.io_Flags = 0; DoIO((APTR)&c->io);
}
static void startread(struct Con *c)
{
    c->rd.io_Command = CMD_READ; c->rd.io_Data = c->in; c->rd.io_Length = sizeof(c->in); c->rd.io_Flags = 0; SendIO((APTR)&c->rd); c->reading = 1;
}
/* The boot window (AUTO and NOCLOSE together) begins with the text at the start of exec. As in 3.1 it is seen only when something opens the window */
static void banner(struct Con *c)
{
    const UBYTE *s = (UBYTE *)FindResident("exec.library"); WORD i, n;
    if (!s) return;
    for (i = 0; i < 200; i++, s--) if (s[0] == 'A' && s[1] == 'M' && s[2] == 'I' && s[3] == 'G' && s[4] == 'A') break;
    if (i < 200) for (i = 0; i < 4; i++) { for (n = 0; s[n]; n++) ; put(c, s, n); if (i != 1) put(c, "\n", 1); s += n + 1; }
}
static BOOL openwindow(struct Con *c)
{
    ULONG t[34], *q = t; WORD zoom[4]; struct Window *w = (struct Window *)c->given; LONG *n = c->number;
    if (c->win) return TRUE;
    if (!w) {
        struct Screen *s = LockPubScreen((STRPTR)c->screen);
        if (!s && !(s = LockPubScreen(0))) return FALSE;
#define TAG(a, b) (*q++ = (a), *q++ = (ULONG)(b))
        if (n[2] < 10) n[2] = s->Width;
        if (n[3] < 0) n[3] = s->Height;
        if (n[3] < 50) n[3] = 50;
        if (!c->zoom) { n[4] = n[5] = 0; n[6] = s->Width; n[7] = s->Height; }
        zoom[0] = n[4]; zoom[1] = n[5]; zoom[2] = n[6]; zoom[3] = n[7];
        TAG(WA_PubScreen, s); TAG(WA_Left, n[0]); TAG(WA_Top, n[1]); TAG(WA_Width, n[2]); TAG(WA_Height, n[3]); TAG(WA_Flags, c->flags);
        TAG(WA_Title, c->title); TAG(WA_AutoAdjust, TRUE); TAG(WA_MinWidth, n[2] < 80 ? n[2] : 80); TAG(WA_MinHeight, 50); TAG(WA_MaxWidth, -1); TAG(WA_MaxHeight, -1);
        if (c->flags & WFLG_SIZEGADGET) TAG(WA_Zoom, zoom);
        *q = TAG_DONE;
        w = OpenWindowTagList(0, (struct TagItem *)t);
        UnlockPubScreen(0, s);
        if (!w) return FALSE;
    }
    c->io.io_Data = w; c->io.io_Length = sizeof(*w); c->io.io_Message.mn_ReplyPort = c->back;
    if (OpenDevice("console.device", w->Flags & WFLG_SIMPLE_REFRESH ? CONU_SNIPMAP : CONU_STANDARD, (APTR)&c->io, 0)) { CloseWindow(w); return FALSE; }
    c->rd = c->io; c->win = w;
    if (c->closegad && !c->israw) put(c, "\x9b" "11{", 4);
    if (c->autoopen && !(c->flags & WFLG_CLOSEGADGET) && !c->greeted) { c->greeted = 1; banner(c); }
    startread(c);
    return TRUE;
}
static void closewindow(struct Con *c)
{
    if (!c->win) return;
    if (!CheckIO((APTR)&c->rd)) AbortIO((APTR)&c->rd);
    WaitIO((APTR)&c->rd); c->reading = 0;
    CloseDevice((APTR)&c->io); CloseWindow(c->win); c->win = 0; c->given = 0;
}

/* ---- what can be read ---- */

static struct Piece *piece(struct Con *c, const UBYTE *s, LONG n, LONG room)
{
    struct Piece *p = AllocVec(sizeof(*p) + room, MEMF_PUBLIC);
    if (p) { p->next = 0; p->pos = 0; p->len = n; p->room = room; p->pushed = 0; CopyMem((APTR)s, p->data, n); }
    return p;
}
static struct Piece **last(struct Con *c) { struct Piece **p = &c->first; while (*p && (*p)->next) p = &(*p)->next; return p; }
static void append(struct Con *c, struct Piece *p) { struct Piece **l = last(c); if (!p) return; if (*l) (*l)->next = p; else *l = p; }
static void ready(struct Con *c, const UBYTE *s, LONG n)
{
    struct Piece *l = *last(c);
    if (!n) return;
    if (l && !l->pushed && l->len + n <= l->room) { CopyMem((APTR)s, l->data + l->len, n); l->len += n; }
    else append(c, piece(c, s, n, n < 32 ? 32 : n));
}
static LONG lines(struct Con *c)
{
    struct Piece *p; WORD i; LONG n = 0;
    for (p = c->first; p; p = p->next) for (i = p->pos; i < p->len; i++) if (p->data[i] == '\n') n++;
    return n;
}
/* up to n characters, not further than the end of a line */
static LONG fetch(struct Con *c, UBYTE *to, LONG n)
{
    LONG got = 0; struct Piece *p; UBYTE ch = 0;
    while (got < n && ch != '\n' && (p = c->first)) {
        while (got < n && ch != '\n' && p->pos < p->len) to[got++] = ch = p->data[p->pos++];
        if (p->pos == p->len) { c->first = p->next; FreeVec(p); }
    }
    return got;
}
static void serve(struct Con *c, WORD most)
{
    while (most-- && c->reads && (c->first || c->eof)) {
        struct DosPacket *p = take(&c->reads);
        if (!c->first) c->eof = 0;
        reply(c, p, fetch(c, (UBYTE *)p->dp_Arg2, p->dp_Arg3), 0);
    }
}
/* answers whatever can be answered now */
static void pump(struct Con *c)
{
    struct Wait *w; struct DosPacket *p; BOOL wrote = FALSE;
    if (!c->quiet) serve(c, -1);
    c->quiet = 0;
    if (c->first || c->eof) for (w = c->waits; w; w = w->next) if (w->pkt) { reply(c, w->pkt, DOSTRUE, 0); w->pkt = 0; AbortIO((APTR)&w->tr); }
    while (c->writes && !c->len && !c->held) { p = take(&c->writes); put(c, (APTR)p->dp_Arg2, p->dp_Arg3); reply(c, p, p->dp_Arg3, 0); wrote = TRUE; }
    if (wrote) serve(c, -1);
}

/* ---- the line on the screen ---- */

static void flush(struct Con *c) { if (c->nout) { put(c, c->out, c->nout); c->nout = 0; } }
static void ch1(struct Con *c, UBYTE ch) { if (c->nout == sizeof(c->out)) flush(c); c->out[c->nout++] = ch; }
static void text(struct Con *c, const char *s) { while (*s) ch1(c, *s++); }
static void show(struct Con *c, const UBYTE *s, WORD n)
{
    while (n-- > 0) {
        UBYTE ch = *s++;
        if (ch < 32 || (ch >= 127 && ch < 160)) { text(c, "\x9b" "7m"); ch1(c, ch == 127 ? '?' : ch < 32 ? ch + 64 : ch + 64); text(c, "\x9b" "27m"); }
        else ch1(c, ch);
    }
}
/* n characters to the left or right: console.device goes on over the ends of its lines */
static void move(struct Con *c, WORD n, UBYTE code)
{
    UBYTE d[6]; WORD k = 0;
    if (n <= 0) return;
    ch1(c, 0x9b);
    do { d[k++] = '0' + (UWORD)n % 10; n = (UWORD)n / 10; } while (n);
    while (k) ch1(c, d[--k]);
    ch1(c, code);
}
static void left(struct Con *c, WORD n) { move(c, n, 'D'); }
static void right(struct Con *c, WORD n) { move(c, n, 'C'); }
/* The cursor is at c->cur, the screen still shows `was` characters of the old line behind it. Writes the new rest, clears what is too much, comes back to `to` */
static void redraw(struct Con *c, WORD was, WORD to)
{
    struct ConUnit *u = (struct ConUnit *)c->io.io_Unit; WORD rest = c->len - c->cur, gone = 0, cols;
    show(c, c->line + c->cur, rest);
    if (was > rest) {
        WORD x;
        flush(c); cols = u->cu_XMax + 1; x = u->cu_XCP; if (cols < 1) cols = 1;
        text(c, "\x9b" "K");
        for (was -= rest; x + was - gone > cols; ) { WORD go = cols - x; right(c, go); gone += go; x = 0; text(c, "\x9b" "K"); }
    }
    left(c, gone + c->len - to);
    c->cur = to;
}
/* the whole line is another one */
static void replace(struct Con *c, const UBYTE *s, WORD n, WORD to)
{
    WORD was = c->len;
    left(c, c->cur); c->cur = 0; c->len = n; CopyMem((APTR)s, c->line, n); redraw(c, was, to);
}
static void delete(struct Con *c, WORD from, WORD n)
{
    WORD was, i;
    if (n <= 0) return;
    if (from < c->cur) { left(c, c->cur - from); c->cur = from; }
    was = c->len - from; c->len -= n;
    for (i = from; i < c->len; i++) c->line[i] = c->line[i + n];
    redraw(c, was, from);
}
static void insert(struct Con *c, const UBYTE *s, WORD n)
{
    WORD was = c->len - c->cur, i;
    if (n > LINE - c->len) n = LINE - c->len;
    if (n <= 0) return;
    for (i = c->len - 1; i >= c->cur; i--) c->line[i + n] = c->line[i];
    for (i = 0; i < n; i++) c->line[c->cur + i] = s[i];
    c->len += n; redraw(c, was, c->cur + n);
}

/* ---- older lines ---- */

static WORD before(struct Con *c, WORD at) { if (at <= 0) return -1; for (at--; at > 0 && c->hist[at - 1]; at--) ; return at; }
static WORD length(const UBYTE *s) { WORD n = 0; while (s[n]) n++; return n; }
static void remember(struct Con *c, const UBYTE *s, WORD n)
{
    WORD i;
    if (n && !c->hist) c->hist = AllocVec(HIST, MEMF_PUBLIC);
    if (n && c->hist) {
        i = before(c, c->hlen);
        if (i >= 0 && length(c->hist + i) == n) { WORD k = 0; while (k < n && c->hist[i + k] == s[k]) k++; if (k == n) n = 0; }
        for (i = 0; i < n; i++) if (!s[i]) n = 0;
        if (n) {
            while ((LONG)c->hlen + n >= HIST) { WORD k = length(c->hist) + 1; c->hlen -= k; for (i = 0; i < c->hlen; i++) c->hist[i] = c->hist[i + k]; }
            CopyMem((APTR)s, c->hist + c->hlen, n); c->hlen += n; c->hist[c->hlen++] = 0;
        }
    }
    c->hpos = c->hlen;
}
static void recall(struct Con *c)
{
    c->changed = 0;                             /* once something is typed, down brings the same line back first */
    if (c->hpos < 0 || c->hpos >= c->hlen) replace(c, 0, 0, 0);
    else { WORD n = length(c->hist + c->hpos); replace(c, c->hist + c->hpos, n, n); }
}
static void search(struct Con *c)
{
    WORD at = c->hpos, i;
    if (!c->cur) return;
    while ((at = before(c, at)) >= 0) {
        const UBYTE *h = c->hist + at;
        for (i = 0; i < c->cur && up(h[i]) == up(c->line[i]); i++) ;
        if (i == c->cur) { c->hpos = at; replace(c, h, length(h), i); return; }
    }
}

/* ---- keys ---- */

static BOOL alive(struct Con *c, struct Task *t)
{
    struct Node *n;
    if (t == SysBase->ThisTask) return TRUE;
    for (n = SysBase->TaskReady.lh_Head; n->ln_Succ; n = n->ln_Succ) if (n == (struct Node *)t) return TRUE;
    for (n = SysBase->TaskWait.lh_Head; n->ln_Succ; n = n->ln_Succ) if (n == (struct Node *)t) return TRUE;
    return FALSE;
}
static void breaks(struct Con *c, UBYTE ch)
{
    ULONG s = 1L << (ch - 3 + 12);
    Disable();
    if (c->user && alive(c, c->user)) Signal(c->user, s);
    if (c->owner && c->owner != c->user && alive(c, c->owner)) Signal(c->owner, s);
    Enable();
}
/* the line is done: with the end of a line, or with an end of file behind it */
static void done(struct Con *c, BOOL end)
{
    WORD n = c->len;
#ifdef SAME31                                   /* 3.1 leaves the cursor in the middle of the line after Ctrl-\\; the comparison with random keys is built with this */
    if (!end)
#endif
    show(c, c->line + c->cur, n - c->cur);
    if (!end) ch1(c, '\n');
    flush(c);
    if (!end) { remember(c, c->line, n); c->line[n++] = '\n'; }
    c->len = c->cur = 0;
    ready(c, c->line, n);
    if (!end) return;
    if (n) { serve(c, 1); c->quiet = 1; }                            /* the text goes to a read that waits; its end is for who comes back for more */
    c->eof = 1;
}
static void gadget(struct Con *c)
{
    if (!c->autoopen) { done(c, TRUE); return; }
    if (c->reads && !c->len) { done(c, TRUE); return; }         /* the read gets its end of file, what becomes of the window is up to the program */
    if (c->reads || c->waits || c->len) c->noeof = !c->waits, done(c, TRUE);
    if (!c->pinned) c->over = 1;                /* closed when nothing of the window is in use: main loop */
}
/* a control sequence is complete: esc[0] to esc[nesc - 1], without the CSI */
static void sequence(struct Con *c)
{
    UBYTE a = c->esc[0], b = c->esc[1], was = c->changed;
    if (c->nesc == 1) switch (a) {
        case 'A': if (c->hpos >= 0) c->hpos = before(c, c->hpos); recall(c); return;
        case 'B': if (c->hpos < 0) c->hpos = 0; else if (c->changed && c->hpos < c->hlen) ; else if (c->hpos < c->hlen) c->hpos += length(c->hist + c->hpos) + 1; recall(c); return;
        case 'C': if (c->cur < c->len) { right(c, 1); c->cur++; } return;
        case 'D': if (c->cur) { left(c, 1); c->cur--; } return;
        case 'S': c->hpos = c->hlen; recall(c); return;
        case 'T': search(c); return;
    }
    if (c->nesc == 2 && a == ' ' && b == 'A') { feed(c, 1); c->changed = was; }
    else if (c->nesc == 2 && a == ' ' && b == '@') { feed(c, 26); c->changed = was; }
    else if (c->nesc > 3 && a == '1' && b == '1' && c->esc[2] == ';' && c->esc[c->nesc - 1] == '|') gadget(c);
}
static void paste(struct Con *c)
{
    /* ConClip's port: the question is code $19, the answer a list of pieces, each AllocVec()ed: they are ours then */
    struct Clip { struct Message m; ULONG code, zero; struct MinList list; } q;
    struct Text { struct MinNode n; UBYTE *text; ULONG zero; LONG len; } *t;
    struct MsgPort *to, *mine = CreateMsgPort(); LONG i;
    if (!mine) return;
    q.m.mn_Node.ln_Type = NT_MESSAGE; q.m.mn_ReplyPort = mine; q.m.mn_Length = 40; q.code = 0x19; q.zero = 0;
    q.list.mlh_Head = (struct MinNode *)&q.list.mlh_Tail; q.list.mlh_Tail = 0; q.list.mlh_TailPred = (struct MinNode *)&q.list.mlh_Head;
    Forbid();
    if ((to = FindPort("ConClip.rendezvous"))) PutMsg(to, &q.m);
    Permit();
    if (to) {
        WaitPort(mine); GetMsg(mine);
        while ((t = (struct Text *)RemHead((struct List *)&q.list))) {
            for (i = 0; i < t->len; i++) { UBYTE ch = t->text[i]; feed(c, ch == '\n' && !c->raw ? '\r' : ch); pump(c); }
            FreeVec(t);
        }
    }
    DeleteMsgPort(mine);
}
/* one character from the console or from a program */
static void feed(struct Con *c, UBYTE ch)
{
    WORD i;
    if (ch >= 3 && ch <= 6 && !c->nesc && c->esc[0] != 0xff) breaks(c, ch);
    if (c->raw) {
        c->held = 0;
        if (c->len) { ready(c, c->line, c->len); c->len = c->cur = 0; }
        ready(c, &ch, 1); return;
    }
    if (c->esc[0] == 0xff) {                    /* in a sequence */
        if (c->nesc < sizeof(c->esc) - 1) c->nesc++;
        c->esc[c->nesc] = ch;                   /* too long: the last one takes the place of the one before */
        if (ch >= 0x40 && ch < 0x7f) { for (i = 0; i < c->nesc; i++) c->esc[i] = c->esc[i + 1]; sequence(c); c->nesc = 0; c->esc[0] = 0; flush(c); }
        return;
    }
    if (ch == 0x9b) { c->esc[0] = 0xff; c->nesc = 0; return; }
    c->held = ch == 19; c->changed = 1;
    switch (ch) {
    case 1: left(c, c->cur); c->cur = 0; break;
    case 26: right(c, c->len - c->cur); c->cur = c->len; break;
    case 2: case 24: replace(c, 0, 0, 0); break;
    case 3: case 4: case 5: case 6: case 17: case 19: break;
    case 8: if (c->cur) delete(c, c->cur - 1, 1); break;
    case 127: if (c->cur < c->len) delete(c, c->cur, 1); break;
    case 10:                                    /* what is before the cursor is a line, the rest goes on */
        { UBYTE nl = 10; WORD n = c->cur;
          remember(c, c->line, n); ready(c, c->line, n); ready(c, &nl, 1); ch1(c, 10);
          c->len -= n; for (i = 0; i < c->len; i++) c->line[i] = c->line[i + n];
          c->cur = 0; redraw(c, 0, 0); }
        break;
    case 13: done(c, FALSE); break;
    case 28: done(c, TRUE); break;
    case 11:
        if (c->len > c->cur && (c->cut || (c->cut = AllocVec(LINE, MEMF_PUBLIC)))) { c->ncut = c->len - c->cur; CopyMem(c->line + c->cur, c->cut, c->ncut); }
        delete(c, c->cur, c->len - c->cur); break;
    case 25: if (c->ncut) { insert(c, c->cut, c->ncut); right(c, c->len - c->cur); c->cur = c->len; } break;
    case 21: delete(c, 0, c->cur); break;
    case 23: if (c->cur) { i = c->cur - 1; while (i && c->line[i - 1] != ' ') i--; delete(c, i, c->cur - i); } break;
    case 18: search(c); break;
    default: insert(c, &ch, 1);
    }
    flush(c);
}
static void typed(struct Con *c)
{
    LONG n = c->rd.io_Actual, i; UBYTE *b = c->in;
    if (c->rd.io_Error) n = 0;
    for (i = 0; i < n; i++) {
        if (n - i >= 4 && b[i] == 0x9b && b[i + 1] == '0' && b[i + 2] == ' ' && b[i + 3] == 'v') { i += 3; paste(c); }
        else feed(c, b[i]);
        pump(c);
    }
    startread(c);
}

/* ---- requests ---- */

static struct Task *sender(struct DosPacket *p) { return p->dp_Port ? p->dp_Port->mp_SigTask : 0; }

static void request(struct Con *c, struct DosPacket *p)
{
    LONG r1 = DOSFALSE, r2 = ERROR_ACTION_NOT_KNOWN; struct Piece *q, **l; struct Wait *w;
    switch (p->dp_Type) {
    case ACTION_FINDINPUT: case ACTION_FINDOUTPUT: case ACTION_FINDUPDATE: {
        struct FileHandle *fh = BADDR(p->dp_Arg1);
        if (!c->parsed) parse(c, BADDR(p->dp_Arg3));
        if (!c->autoopen && !openwindow(c)) { c->parsed = 0; r2 = ERROR_NO_FREE_STORE; break; }
        if (!c->opens++ && !c->owner) { c->owner = sender(p); c->ownport = p->dp_Port; }
        fh->fh_Arg1 = p->dp_Arg1; fh->fh_Port = (struct MsgPort *)DOSTRUE; r1 = DOSTRUE; r2 = 0;
        break; }
    case ACTION_END: if (c->opens) c->opens--; r1 = DOSTRUE; r2 = 0; break;
    case ACTION_READ:
        c->user = sender(p);
        if (!openwindow(c)) { r1 = -1; r2 = ERROR_NO_FREE_STORE; break; }
        later(&c->reads, p); return;
    case ACTION_WRITE:
        c->user = sender(p);
        if (!openwindow(c)) { r1 = -1; r2 = ERROR_NO_FREE_STORE; break; }
        later(&c->writes, p); return;
    case ACTION_WAIT_CHAR:
        openwindow(c);
        if (c->first || c->eof) { r1 = DOSTRUE; r2 = lines(c); break; }
        r2 = 0;
        if (p->dp_Arg1 <= 0 || !(w = AllocMem(sizeof(*w), MEMF_PUBLIC | MEMF_CLEAR))) break;
        w->tr.tr_node.io_Message.mn_ReplyPort = c->back; w->tr.tr_node.io_Message.mn_Length = sizeof(struct timerequest);
        if (OpenDevice("timer.device", UNIT_VBLANK, (APTR)&w->tr, 0)) { FreeMem(w, sizeof(*w)); break; }
        w->tr.tr_node.io_Command = TR_ADDREQUEST; w->tr.tr_time.tv_micro = p->dp_Arg1;
        while (w->tr.tr_time.tv_micro >= 1000000) { w->tr.tr_time.tv_micro -= 1000000; w->tr.tr_time.tv_secs++; }        /* at most 2147 times; a 68000 has no 32-bit division */
        w->pkt = p; w->next = c->waits; c->waits = w; SendIO((APTR)&w->tr); return;
    case ACTION_SCREEN_MODE: c->raw = p->dp_Arg1 != 0; c->nesc = 0; c->esc[0] = 0; r1 = r2 = 1; break;
    case ACTION_CHANGE_SIGNAL:
        r1 = 1; r2 = (LONG)c->ownport;
        if (p->dp_Arg2) { c->ownport = (struct MsgPort *)p->dp_Arg2; c->owner = c->ownport->mp_SigTask; }
        break;
    case ACTION_DISK_INFO: {
        struct InfoData *id = BADDR(p->dp_Arg1); LONG *z = (LONG *)id; WORD i;
        r2 = ERROR_NO_FREE_STORE; if (!openwindow(c)) break;
        for (i = 0; i < sizeof(*id) / 4; i++) z[i] = 0;
        id->id_DiskType = c->raw ? 0x52415700 : 0x434f4e00;             /* RAW, CON */
        id->id_VolumeNode = (BPTR)c->win; id->id_InUse = (LONG)&c->io; c->pinned = 1; r1 = DOSTRUE; r2 = 0;
        break; }
    case ACTION_UNDISK_INFO: c->pinned = 0; r1 = DOSTRUE; r2 = 0; break;
    case ACTION_FORCE:
        if (!openwindow(c)) break;
        { LONG i; for (i = 0; i < p->dp_Arg3; i++) { UBYTE ch = ((UBYTE *)p->dp_Arg2)[i]; feed(c, ch == '\n' && !c->raw ? '\r' : ch); pump(c); } r1 = p->dp_Arg3; r2 = 0; }
        break;
    case ACTION_STACK: case ACTION_QUEUE:
        r2 = ERROR_NO_FREE_STORE; if (p->dp_Arg3 < 0 || p->dp_Arg3 > 32000 || !(q = piece(c, (UBYTE *)p->dp_Arg2, p->dp_Arg3, p->dp_Arg3))) break;
        q->pushed = 1; r1 = p->dp_Arg3; r2 = 0;
        if (!r1) FreeVec(q); else if (p->dp_Type == ACTION_STACK) { q->next = c->first; c->first = q; } else append(c, q);
        break;
    case ACTION_DROP: for (l = &c->first; (q = *l); ) if (q->pushed) { *l = q->next; FreeVec(q); } else l = &q->next; r1 = DOSTRUE; r2 = 0; break;
    }
    reply(c, p, r1, r2);
}
static struct DosPacket *packet(struct Con *c)
{
    struct Message *m = GetMsg(c->port);
    return m ? (struct DosPacket *)m->mn_Node.ln_Name : 0;
}

LONG c_main(void)
{
    struct ExecBase *sys = *(struct ExecBase **)4; struct Con *c; struct DosPacket *p; struct Message *m;
#undef SysBase
#define SysBase sys
    struct MsgPort *port = &((struct Process *)SysBase->ThisTask)->pr_MsgPort;
    WaitPort(port); m = GetMsg(port); p = (struct DosPacket *)m->mn_Node.ln_Name;
    c = AllocMem(sizeof(*c), MEMF_PUBLIC | MEMF_CLEAR);
    if (c) { c->back = CreateMsgPort(); c->ib = (APTR)OpenLibrary("intuition.library", 37); }
    if (!c || !c->back || !c->ib) {
        struct MsgPort *to = p->dp_Port;
        if (c) { DeleteMsgPort(c->back); if (c->ib) CloseLibrary((APTR)c->ib); FreeMem(c, sizeof(*c)); }
        p->dp_Port = port; p->dp_Res1 = DOSFALSE; p->dp_Res2 = ERROR_NO_FREE_STORE; PutMsg(to, p->dp_Link); return 0;
    }
#undef SysBase
#define SysBase (c->sys)
    c->sys = sys; c->port = port;
    c->raw = c->israw = p->dp_Arg2 == 1;                        /* the startup of RAW:'s node is 1 */
    reply(c, p, DOSTRUE, 0);
    for (;;) {                                                  /* until the last one has closed it, or the first request did not open it */
        Wait(1L << port->mp_SigBit | 1L << c->back->mp_SigBit);
        do {
            while ((m = GetMsg(c->back))) {
                if (m == &c->rd.io_Message) { typed(c); continue; }
                { struct Wait **l = &c->waits, *w = (struct Wait *)m; while (*l != w) l = &(*l)->next; *l = w->next; if (w->pkt) reply(c, w->pkt, DOSFALSE, 0); CloseDevice((APTR)&w->tr); FreeMem(w, sizeof(*w)); }
            }
            if ((p = packet(c))) { c->asked = 1; request(c, p); pump(c); }
            if (c->over) {
                c->over = 0;
                if (c->noeof) c->noeof = c->eof = 0;     /* nobody has waited for it: the next read opens the window again */
                if (c->opens || !c->stay) closewindow(c); else c->stay = 0; }
            /* WAIT: the window stays until an end of file */
            if (!c->opens && c->eof) c->stay = 0;
        } while (p);
        if (c->opens || (c->stay && c->win) || !c->asked) continue;       /* the signal of the start packet may come once more */
        break;
    }
    while (c->reads) reply(c, take(&c->reads), 0, 0);
    while (c->writes) reply(c, take(&c->writes), -1, ERROR_NO_FREE_STORE);
    while (c->waits) { struct Wait *w = c->waits; c->waits = w->next; if (!CheckIO((APTR)&w->tr)) AbortIO((APTR)&w->tr); WaitIO((APTR)&w->tr); if (w->pkt) reply(c, w->pkt, DOSFALSE, 0); CloseDevice((APTR)&w->tr); FreeMem(w, sizeof(*w)); }
    closewindow(c);
    while (c->first) { struct Piece *q = c->first; c->first = q->next; FreeVec(q); }
    FreeVec(c->hist); FreeVec(c->cut); DeleteMsgPort(c->back); CloseLibrary((APTR)c->ib); FreeMem(c, sizeof(*c));
    return 0;
}
