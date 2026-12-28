/* SPDX-License-Identifier: MPL-2.0 */
/* The line editor's other half: the console, names for Tab, the history file, the clipboard. */
#include <exec/memory.h>
#include <exec/execbase.h>
#include <dos/dosextens.h>
#include <dos/stdio.h>
#include <libraries/iffparse.h>
#define __NOLIBBASE__
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/iffparse.h>
#include "edit.h"

#define SysBase ((struct ExecBase *)b->sys)
#define DOSBase ((struct DosLibrary *)b->dos)
#define ME ((struct Process *)b->me)
#define FILE "S:Shell-History"
#define MANY 200

static LONG len(const char *s) { const char *p = s; while (*p) p++; return p - s; }
static UBYTE low(UBYTE c) { return (c >= 'A' && c <= 'Z') || (c >= 0xc0 && c <= 0xde && c != 0xd7) ? c | 32 : c; }

LONG ed_read(struct Ed *b, LONG wait)            /* one at a time: what is typed ahead belongs to the next program */
{
    UBYTE c;
    if (wait && !WaitForChar(b->call->in, 1000000)) return -2;
    return Read(b->call->in, &c, 1) == 1 ? c : -1;
}
void ed_write(struct Ed *b, const char *s, LONG n) { Write(b->call->out, (APTR)s, n); }

/* ------------------------------------------------------------------ names */

struct Names {
    struct FileInfoBlock fib;
    char want[128], same[128];                   /* what is typed; what all the names have in common */
    LONG n, wlen; WORD dirs, info;
    LONG used; char *name[MANY]; char text[6000];                       /* a character to put behind it, the name */
};

static void add(struct Ed *b, struct Names *t, const char *name, char behind)
{
    LONG i, k = len(name), q; char *p;
    if (k > 107) return;
    for (i = 0; i < t->wlen; i++) if (low(name[i]) != low(t->want[i])) return;
    for (p = (char *)name; *p; p++) if (*p == '"' || *p == '*') return;
    if (behind == ' ' && !t->info && k > 5 && name[k - 5] == '.' && low(name[k - 4]) == 'i' && low(name[k - 3]) == 'n' && low(name[k - 2]) == 'f' && low(name[k - 1]) == 'o') return;
    for (i = 0; i < t->n && i < MANY; i++) { for (q = 0; q <= k && low(t->name[i][1 + q]) == low(name[q]); q++) ; if (q > k) return; }
    if (t->n < MANY && t->used + k + 2 <= (LONG)sizeof t->text) {
        for (i = t->n; i > 0; i--) {             /* sorted */
            const char *x = t->name[i - 1] + 1, *y = name;
            while (*x && low(*x) == low(*y)) x++, y++;
            if (low(*x) <= low(*y)) break;
            t->name[i] = t->name[i - 1];
        }
        p = t->name[i] = t->text + t->used; t->used += k + 2; *p++ = behind;
        for (q = 0; q <= k; q++) p[q] = name[q];
    } else if (t->n < MANY) return;
    if (!t->n++) for (q = 0; q <= k; q++) t->same[q] = name[q];
    else { for (q = 0; t->same[q] && low(t->same[q]) == low(name[q]); q++) ; t->same[q] = 0; }
}
static LONG broken(struct Ed *b) { return SetSignal(0, 0) & SIGBREAKF_CTRL_C; }
static void drawer(struct Ed *b, struct Names *t, BPTR l)
{
    if (!l || !Examine(l, &t->fib) || t->fib.fib_DirEntryType < 0) return;
    while (!broken(b) && ExNext(l, &t->fib)) {
        LONG d = t->fib.fib_DirEntryType > 0;
        if (d || !t->dirs) add(b, t, t->fib.fib_FileName, d ? '/' : ' ');
    }
}
static void place(struct Ed *b, struct Names *t, const char *path)          /* also every drawer of an assign with several */
{
    LONG n = len(path); BPTR l, old; struct DevProc *d = NULL; struct MsgPort *port;
    if (!n || path[n - 1] != ':') { if ((l = Lock((STRPTR)path, SHARED_LOCK))) { drawer(b, t, l); UnLock(l); } return; }
    while (!broken(b) && (d = GetDeviceProc((STRPTR)path, d))) {
        port = SetFileSysTask(d->dvp_Port); old = CurrentDir(d->dvp_Lock);
        if ((l = Lock("", SHARED_LOCK))) { drawer(b, t, l); UnLock(l); }
        CurrentDir(old); SetFileSysTask(port);
        if (!(d->dvp_Flags & DVPF_ASSIGN)) break;
        SetIoErr(ERROR_OBJECT_NOT_FOUND);        /* the next one, please */
    }
    if (d) FreeDeviceProc(d);
}
static void bstr(struct Ed *b, struct Names *t, BSTR s, char behind)
{
    UBYTE *p = BADDR(s); LONG n = *p++, i; char *to = t->fib.fib_FileName;
    if (n > 107) return;
    for (i = 0; i < n && p[i]; i++) to[i] = p[i];
    to[i] = 0; add(b, t, to, behind);
}
static void commands(struct Ed *b, struct Names *t)
{
    struct CommandLineInterface *cli = BADDR(ME->pr_CLI); struct Segment *s; struct LocalVar *v; BPTR *p;
    Forbid();
    for (s = BADDR(((struct DosInfo *)BADDR(((struct RootNode *)DOSBase->dl_Root)->rn_Info))->di_NetHand); s; s = BADDR(s->seg_Next))
        if (s->seg_UC != CMD_SYSTEM && s->seg_UC != CMD_DISABLED) bstr(b, t, MKBADDR(s) + 3, ' ');
    Permit();
    for (v = (struct LocalVar *)ME->pr_LocalVars.mlh_Head; v->lv_Node.ln_Succ; v = (struct LocalVar *)v->lv_Node.ln_Succ)
        if ((v->lv_Node.ln_Type & 0x7f) == LV_ALIAS) add(b, t, v->lv_Node.ln_Name, ' ');
    for (p = BADDR(cli->cli_CommandDir); p; p = BADDR(p[0])) drawer(b, t, p[1]);
    place(b, t, "C:");
}
static void volumes(struct Ed *b, struct Names *t)
{
    struct DosList *d = LockDosList(LDF_ALL | LDF_READ);
    while ((d = NextDosEntry(d, LDF_ALL | LDF_READ))) bstr(b, t, d->dol_Name, ':');
    UnLockDosList(LDF_ALL | LDF_READ);
}

static void list(struct Ed *b, struct Names *t)
{
    LONG i, k, most = 0, n = t->n < MANY ? t->n : MANY, rows, r; UWORD cols;
    for (i = 0; i < n; i++) if ((k = len(t->name[i])) > most) most = k;
    most += 2; cols = b->width / (UWORD)most; if (!cols) cols = 1;
    rows = (UWORD)(n + cols - 1) / cols;
    b->kind = K_NONE;
    ed_out(b, "\n", 1);
    for (r = 0; r < rows && !broken(b); r++) {
        for (i = r; i < n; i += rows) {
            char *p = t->name[i];
            k = len(p) - 1; ed_out(b, p + 1, k); if (*p != ' ') ed_out(b, p, 1), k++;
            if (i + rows < n) while (k++ < most) ed_out(b, " ", 1);
        }
        ed_out(b, "\n", 1);
    }
    if (t->n > MANY) ed_out(b, "...\n", 4);
}

/* Tab: the word before the cursor grows as far as all the names go; the second Tab in a row shows them */
void ed_complete(struct Ed *b, LONG again)
{
    LONG i, start = 0, first = 0, begun = 0, quote = 0, name, k, old; char path[ROOM / 4], *p; struct Names *t; APTR w = ME->pr_WindowPtr; const char *l = b->line;
    for (i = 0; i < b->cur; i++) {               /* the word, and is it the first of a command? */
        if (l[i] == '*' && i + 1 < b->cur) { i++; continue; }
        if (l[i] == '"') { quote = !quote; continue; }
        if (quote) continue;
        if (l[i] == ' ') {
            k = i - start;
            if ((k == 2 && l[start] == l[start + 1] && (l[start] == '&' || l[start] == '|' || l[start] == ';')) || (k == 1 && l[start] == '|')) begun = 0;
            else if (k && l[start] != '<' && l[start] != '>') { if (!begun) first = start; begun = 1; }
            start = i + 1;
        }
    }
    while (start < b->cur && (l[start] == '<' || l[start] == '>')) start++, begun = 2;
    if (!(t = AllocVec(sizeof *t, MEMF_PUBLIC | MEMF_CLEAR))) return;
    name = start + (start < b->cur && l[start] == '"');
    for (i = k = name; i < b->cur; i++) if (l[i] == ':' || l[i] == '/') k = i + 1;
    if (b->cur - k > 107 || k - name >= (LONG)sizeof path) { FreeVec(t); return; }
    for (i = 0; i < k - name; i++) path[i] = l[name + i];
    if (i > 1 && path[i - 1] == '/' && path[i - 2] != '/' && path[i - 2] != ':') i--;
    path[i] = 0;
    for (i = k; i < b->cur; i++) { t->want[i - k] = l[i]; if (l[i] == '.') t->info = 1; }
    t->wlen = b->cur - k;
    t->dirs = begun == 1 && low(l[first]) == 'c' && low(l[first + 1]) == 'd' && l[first + 2] == ' ';
    ME->pr_WindowPtr = (APTR)-1;
    if (!begun && k == name) commands(b, t);
    place(b, t, path);
    if (k == name && (!t->n || (!t->wlen && again))) volumes(b, t);
    ME->pr_WindowPtr = w;
    if (broken(b)) SetSignal(0, SIGBREAKF_CTRL_C);
    else if (!t->n) ed_out(b, "\a", 1);
    else {
        char out[260]; LONG n = 0, one = t->n == 1;
        for (p = t->same; *p && *p != ' ' && *p != ';' && *p != '`'; p++) ;
        old = t->wlen;
        if (*p && !quote && name == start) { out[n++] = '"'; for (i = name; i < k; i++) if (n < 130) out[n++] = l[i]; old += k - start; quote = 1; }
        for (p = t->same; *p; ) out[n++] = *p++;
        if (one) { if (quote && t->name[0][0] == ' ') out[n++] = '"'; out[n++] = t->name[0][0]; }
        if (k - name < 130) {
            for (i = 0; i < old && i < n && out[i] == l[b->cur - old + i]; i++) ;
            if (i < n || n != old) ed_change(b, b->cur - old, old, out, n, K_OTHER), b->tabs = one ? 0 : 1;
            else if (again) { list(b, t); ed_redraw(b); b->tabs = 1; }
            else ed_out(b, "\a", 1);
        }
    }
    FreeVec(t);
}

/* ------------------------------------------------------------------ the clipboard */

#define IFFParseBase iff
void ed_paste(struct Ed *b)
{
    struct Library *iff; struct IFFHandle *h; struct ContextNode *c;
    if (b->pleft > 0) return;
    FreeVec(b->paste); b->paste = NULL;
    if (!(iff = OpenLibrary("iffparse.library", 36))) return;
    if ((h = AllocIFF())) {
        if ((h->iff_Stream = (ULONG)OpenClipboard(0))) {
            InitIFFasClip(h);
            if (!OpenIFF(h, IFFF_READ)) {
                if (!StopChunk(h, MAKE_ID('F','T','X','T'), MAKE_ID('C','H','R','S')) && !ParseIFF(h, IFFPARSE_SCAN) && (c = CurrentChunk(h))
                    && c->cn_Size > 0 && c->cn_Size < 65536 && (b->paste = AllocVec(c->cn_Size, MEMF_PUBLIC))) {
                    b->pleft = ReadChunkBytes(h, b->paste, c->cn_Size); b->pasted = b->paste;
                }
                CloseIFF(h);
            }
            CloseClipboard((struct ClipboardHandle *)h->iff_Stream);
        }
        FreeIFF(h);
    }
    CloseLibrary(iff);
}

/* ------------------------------------------------------------------ the history file */

static LONG load(struct Ed *b, char *to)         /* the last HIST bytes, whole lines */
{
    BPTR f = Open(FILE, MODE_OLDFILE); LONG n = 0, i;
    if (!f) return 0;
    if (Seek(f, 0, OFFSET_END) >= 0 && (n = Seek(f, 0, OFFSET_BEGINNING)) > HIST) Seek(f, n - HIST, OFFSET_BEGINNING);
    i = n > HIST; n = Read(f, to, HIST);
    Close(f);
    while (n > 0 && to[n - 1] != '\n') n--;
    if (n < 0) n = 0;
    if (i) { while (i <= n && to[i - 1] != '\n') i++; n -= i; for (f = 0; f < n; f++) to[f] = to[f + i]; }
    return n;
}
static void save(struct Ed *b)                   /* other Shells may have written meanwhile: ours go behind theirs */
{
    LONG n, more = b->hlen - b->hold, skip = 0; BPTR f; char *old;
    if (more <= 0 || !(old = AllocVec(HIST, MEMF_PUBLIC))) return;
    n = load(b, old);
    if (n + more > HIST) for (skip = n + more - HIST; skip < n && old[skip - 1] != '\n'; ) skip++;
    if ((f = Open(FILE, MODE_NEWFILE))) { if (n > skip) Write(f, old + skip, n - skip); Write(f, b->hist + b->hold, more); Close(f); }
    FreeVec(old);
}

LONG ed_call(struct EditCall *call)
{
    struct Ed *b = call->mem, x; LONG r; APTR w;
    if (call->version != 1) return -3;
    if (!b) {
        x.sys = *(void **)4; b = &x;
        if (call->end || !(b = AllocVec(sizeof *b, MEMF_PUBLIC | MEMF_CLEAR))) return -3;
        b->sys = *(void **)4; b->me = FindTask(NULL); b->dos = OpenLibrary("dos.library", 36); b->call = call;
        call->mem = b;
        w = ME->pr_WindowPtr; ME->pr_WindowPtr = (APTR)-1; b->hlen = b->hold = load(b, b->hist); ME->pr_WindowPtr = w;
    }
    if (call->end) {
        w = ME->pr_WindowPtr; ME->pr_WindowPtr = (APTR)-1; save(b); ME->pr_WindowPtr = w;
        FreeVec(b->paste); CloseLibrary((struct Library *)b->dos); call->mem = NULL; FreeVec(b);
        return 0;
    }
    b->line = call->line; b->room = call->room;
    if (!SetMode(call->in, 1)) return -3;
    r = ed_line(b);
    SetMode(call->in, 0);
    return r;
}
