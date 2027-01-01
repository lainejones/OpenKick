/* SPDX-License-Identifier: MPL-2.0 */
/* The Shell: reads lines, replaces what is to be replaced, finds and runs commands. What each rule was taken from: docs/shell.md, tests/shell/. */
#include "shell.h"
#include "../shedit/call.h"

#define LINE 1024                                /* a line, also after everything in it was replaced */
#define NAME 256
#define SYSTEM ((b->fn & 0x80000004) == 0x80000004)
#define NOTSCRIPT (b->cli->cli_CurrentInput == b->cli->cli_StandardInput)

enum { NEW, APPEND, BOTH };
struct Shell {
    struct ExecBase *sys; struct DosLibrary *dos; struct Process *me; struct CommandLineInterface *cli;     /* struct Base */
    struct FileInfoBlock fib;
    LONG fn;                                     /* what CliInitRun() said */
    struct DosPacket *owed;                      /* the start packet, if Run still waits for it */
    struct Segment *res;                         /* the resident entry in use */
    BPTR in, out;                                /* < and > */
    WORD isdir;                                  /* the name is a directory */
    char name[NAME], file[NAME];                 /* the command; the file it was found as */
    char from[NAME], to[NAME];                   /* < and >, empty: none */
    WORD how;                                    /* '>' NEW, '>>' APPEND, '<>' BOTH */
    char line[LINE], work[LINE];
    /* the extras (docs/shell.md) */
    LONG env;                                    /* what the global variable says, -1: not looked at yet */
    char raw[80];                                /* the start of the line as it was read, for messages */
    WORD part, hold, started, any;               /* not the last of a chain or in a pipe; its failure is not the script's yet; a program was started; a command was there */
    char *pin, *pout;                            /* the files of a pipe */
    struct EditCall ed; ULONG *editor; WORD noedit;                     /* the line editor: its file; it is of no use here */
};
enum { CHAIN = 1, PIPE = 2, ERRORS = 4, EDIT = 8 };

/* ------------------------------------------------------------------ small things */

LONG k_len(const char *s) { const char *p = s; while (*p) p++; return p - s; }
char *k_copy(char *to, const char *from, LONG room) { while (--room > 0 && *from) *to++ = *from++; *to = 0; return to; }
LONG k_same(const char *a, const char *b)
{
    for (;; a++, b++) {
        UBYTE x = *a, y = *b;
        if (x >= 'A' && x <= 'Z') x |= 32;
        if (y >= 'A' && y <= 'Z') y |= 32;
        if (x != y) return 0;
        if (!x) return 1;
    }
}
STACK void k_say(struct Base *b, const char *format, ...) { __builtin_va_list a; __builtin_va_start(a, format); VPrintf(format, (LONG *)a); __builtin_va_end(a); }
#define say(...) k_say((struct Base *)b, __VA_ARGS__)
const char *k_text(struct Base *b, LONG code)
{
    register LONG d1 __asm("d1") = code; register struct DosLibrary *a6 __asm("a6") = b->dos; register const char *d0 __asm("d0");
    __asm volatile("jsr a6@(-978:W)" : "=r"(d0), "+r"(d1) : "r"(a6) : "a0", "a1", "cc", "memory");
    return d0 ? d0 : "";
}
#define text(code) k_text((struct Base *)b, code)
void k_line(struct Base *b, LONG code) { k_say(b, "%s\n", k_text(b, code)); }
/* a text with places to fill in: %N is a number, %TH a name in 17 columns */
STACK void k_told(struct Base *b, LONG code, ...)
{
    char t[120], *q = t; const char *p = k_text(b, code), *w; __builtin_va_list a;
    while (*p && q < t + 114) {
        w = p[0] != '%' ? 0 : p[1] == 'N' ? "%ld" : p[1] == 'T' && p[2] == 'H' ? "%-17s" : 0;
        if (w) { p += p[1] == 'N' ? 2 : 3; while (*w) *q++ = *w++; } else *q++ = *p++;
    }
    *q = 0;
    __builtin_va_start(a, code); VPrintf(t, (LONG *)a); __builtin_va_end(a);
}

static char *digits(char *to, LONG n)
{
    ULONG u = n; char t[12], *p = t;
    if (n < 0) { *to++ = '-'; u = -n; }
    do *p++ = '0' + k_digit(&u); while (u);
    while (p > t) *to++ = *--p;
    *to = 0;
    return to;
}
static void number(struct Shell *b, const char *name, LONG n)
{
    char t[12]; WORD i;
    for (i = 0; i < 12; i++) t[i] = 0;
    digits(t, n);
    SetVar(name, t, 11, LV_VAR | GVF_LOCAL_ONLY);
}
static void result(struct Shell *b, LONG rc, LONG err)
{
    b->cli->cli_ReturnCode = rc; b->cli->cli_Result2 = err;
    number(b, "RC", rc); number(b, "Result2", err);
}

/* ------------------------------------------------------------------ what a line is made of */

/* the end of the first word, as ReadItem() sees it; quoted: no end if the quote is not closed */
static char *word(char *p)
{
    while (*p == ' ' || *p == '\t') p++;
    if (*p == '"') { for (p++; *p && *p != '"'; p++) if (*p == '*' && p[1]) p++; return p; }
    while (*p && *p != ' ' && *p != '\t' && *p != '=' && *p != ';' && *p != '\n') p++;
    return p;
}

/* reads a line, with the ones a '+' at its end joins. FALSE: too long. Its length, -1: end of file and nothing there */
static LONG readline(struct Shell *b)
{
    LONG n = 0, c, over = 0; char *l = b->line;
    for (;;) {
        c = FGetC(Input());
        if (c == ENDSTREAMCH) { if (!n) return -1; break; }
        if (c == '\n') {
            l[n] = 0;
            if (n && !over && l[n - 1] == '+' && word(l) < l + n - 1) { l[n - 1] = '\n'; continue; }
            break;
        }
        if (n < LINE - 2) l[n++] = c; else over = 1;
    }
    l[n] = 0;
    return over ? -2 : n;
}

/* ReadItem() from a string. It wants a line end, or it counts the last character wrong. from: goes behind the word */
static LONG item(struct Shell *b, char *to, char **from)
{
    struct CSource cs; LONG n = k_len(*from), kind;
    cs.CS_Buffer = *from; cs.CS_Length = n + 1; cs.CS_CurChr = 0;
    (*from)[n] = '\n';
    kind = ReadItem(to, NAME - 1, &cs);
    (*from)[n] = 0;
    *from += cs.CS_CurChr < n ? cs.CS_CurChr : n;
    return kind;
}

static LONG insert(char *at, LONG gone, const char *text, LONG len, char *end)
{   /* text in place of 'gone' characters; FALSE: no room up to 'end' */
    LONG rest = k_len(at + gone) + 1, i;
    if (at + len + rest > end) return 0;
    if (len < gone) for (i = 0; i < rest; i++) at[len + i] = at[gone + i];
    else for (i = rest; --i >= 0; ) at[len + i] = at[gone + i];
    for (i = 0; i < len; i++) at[i] = text[i];
    return 1;
}

/* $name and ${name}, in place. FALSE: too long */
static LONG expand(struct Shell *b, char *p, char *end)
{
    char name[NAME];
    for (; *p; p++) {
        LONG n = 0, len; char *q;
        if (*p == '*') {
            if (p[1] == '*') { p++; continue; }
            if (p[1] != '$') continue;
            insert(p, 1, "", 0, end); continue;
        }
        if (*p != '$') continue;
        if (p[1] == '$') { insert(p, 2, "", 0, end); p--; continue; }
        q = p + 1;
        if (*q == '{') {
            for (q++; *q && *q != '}' && n < NAME - 1; ) name[n++] = *q++;
            if (*q != '}') continue;
            q++;
        } else while ((ISNAME(*q) || ISNUM(*q)) && n < NAME - 1) name[n++] = *q++;
        name[n] = 0;
        if (!n) continue;
        {
            struct LocalVar *v = FindVar(name, LV_VAR); LONG room = end - p - k_len(q) - 1; char *t;
            if (v) {
                for (t = v->lv_Value, len = 0; len < v->lv_Len && t[len] && t[len] != '\n'; len++) ;
                if (!insert(p, q - p, t, len, end)) return 0;
            } else {                             /* ENV: is read behind the line, where there is room */
                if (!(t = AllocVec(LINE, MEMF_PUBLIC))) return 0;
                { APTR w = b->me->pr_WindowPtr; b->me->pr_WindowPtr = (APTR)-1; len = GetVar(name, t, LINE, GVF_GLOBAL_ONLY); b->me->pr_WindowPtr = w; }  /* early in a start-up there is no ENV: yet: no "insert volume", as since 3.1.4 */
                if (len < 0) len = -1;
                else if (len > room || !insert(p, q - p, t, len, end)) len = -2;
                FreeVec(t);
                if (len == -1) { p = q - 1; continue; }
                if (len == -2) return 0;
            }
            p += len - 1;
        }
    }
    return 1;
}

/* the first pair of `, in place. 0: fine, 1: the command in it failed (its text was shown, the result set), 2: too long */
static LONG ticks(struct Shell *b, char *p, char *end)
{
    char *q, *start = p, tmp[20]; LONG rc, err, n, c; BPTR in, f;
    for (; *p && *p != '`'; p++) if (*p == '*' && (p[1] == '`' || p[1] == '*')) p++;
    for (q = p; *p && *++q && *q != '`'; ) if (*q == '*' && (q[1] == '`' || q[1] == '*')) q++;
    if (*p && *q) {
        *q = 0;
        digits(k_copy(tmp, "T:tick$", 12), b->me->pr_TaskNum);
        rc = -1;
        if ((f = Open(tmp, MODE_NEWFILE))) {
            struct TagItem tags[4];
            in = Open("NIL:", MODE_OLDFILE);
            tags[0].ti_Tag = SYS_Input; tags[0].ti_Data = in; tags[1].ti_Tag = SYS_Output; tags[1].ti_Data = f;
            tags[2].ti_Tag = SYS_UserShell; tags[2].ti_Data = TRUE; tags[3].ti_Tag = TAG_END;
            rc = SystemTagList(p + 1, tags); err = IoErr();
            Close(in); Close(f);
        } else err = IoErr();
        *q++ = '`';
        f = rc == -1 ? 0 : Open(tmp, MODE_OLDFILE);
        if (rc == -1 || rc >= b->cli->cli_FailLevel) {
            if (rc == -1) { PrintFault(err, "`"); rc = 10; }
            else { LONG nl = 0, any = 0; while (f && (c = FGetC(f)) != ENDSTREAMCH) { any = 1; if (nl) FPutC(Output(), ' '); if (!(nl = c == '\n')) FPutC(Output(), c); } if (any) FPutC(Output(), '\n'); }
            n = 1; result(b, rc, err);
        } else {
            LONG rest = k_len(q) + 1, i; char *to = p;
            for (i = 1; i <= rest; i++) end[-i] = q[rest - i];          /* out of the way */
            for (n = 0, c = 0, rc = 0; f && (c = FGetC(f)) != ENDSTREAMCH; ) {
                if (rc) { if (to < end - rest) *to++ = ' '; else n = 2; }
                if (!(rc = c == '\n')) { if (to < end - rest) *to++ = c; else n = 2; }
            }
            p = to;
            for (i = 0; i < rest; i++) to[i] = end[i - rest];
        }
        if (f) Close(f);
        DeleteFile(tmp);
        if (n) return n;
    } else p = start;
    for (; *p; p++) if (*p == '*') { if (p[1] == '`') insert(p, 1, "", 0, end); else if (p[1] == '*') p++; }
    return 0;
}

/* The arguments as they were typed: cuts the comment off, takes the redirections out. first: only those at the start (Run). FALSE: too long */
static LONG redirect(struct Shell *b, char *from, LONG first, LONG blank)
{
    char *to = from, *p = from; LONG quote = 0;
    for (; *p; ) {
        if (*p == ';' && !quote) break;
        if (*p == '*' && quote && p[1]) { *to++ = *p++; *to++ = *p++; blank = 0; continue; }
        if (*p == '*' && p[1] == '"') { *to++ = *p++; *to++ = *p++; blank = 0; if (first) first = -1; continue; }
        if (*p == '"') quote ^= 1;
        if ((*p == '<' || *p == '>') && blank && !quote && first >= 0) {
            LONG two = p[1] == '>'; char *h = *p == '>' ? b->to : b->from;
            if (!*h && !(*p == '<' && two && *b->to)) {
                char *next = p + 1 + two; LONG kind = item(b, h, &next);
                if (kind == ITEM_UNQUOTED || kind == ITEM_QUOTED) {
                    if (!expand(b, h, h + NAME)) return 0;
                    if (!*h) { h[0] = ':'; h[1] = ':'; h[2] = 0; }      /* "": there is none */
                    if (*p == '>') b->how = two ? APPEND : NEW;
                    else if (two) { k_copy(b->to, h, NAME); b->how = BOTH; }
                    p = next;
                    blank = kind == ITEM_UNQUOTED || *p == ' ';
                    if (first && kind == ITEM_UNQUOTED) while (*p == ' ') p++;
                    continue;
                }
                *h = 0;
                *to++ = *p; if (two && *p == '>') *to++ = '>';
                p = kind == ITEM_ERROR ? "" : next; blank = 0;
                continue;
            }
        }
        if (first > 0 && *p != ' ') first = -1;
        blank = *p == ' ';
        *to++ = *p++;
    }
    *to = 0;
    return 1;
}
static LONG openfiles(struct Shell *b)           /* FALSE: one of them cannot be opened */
{
    b->in = b->out = 0;
    if (*b->from && !(b->in = Open(b->from, MODE_OLDFILE))) return 0;
    if (!*b->to) return 1;
    if (b->how == BOTH) { b->out = IsInteractive(b->in) ? Open(b->to, MODE_OLDFILE) : b->in; return b->out != 0; }
    if (b->how == APPEND && (b->out = Open(b->to, MODE_OLDFILE))) Seek(b->out, 0, OFFSET_END);
    else b->out = Open(b->to, MODE_NEWFILE);
    return b->out != 0;
}

/* ------------------------------------------------------------------ finding and running */

static BPTR resident(struct Shell *b, const char *name)
{
    struct Segment *s; BPTR seg = 0;
    Forbid();
    if ((s = FindSegment(name, NULL, FALSE)) || ((s = FindSegment(name, NULL, TRUE)) && s->seg_UC == CMD_INTERNAL)) {
        seg = s->seg_Seg;
        if (s->seg_UC > 0) { s->seg_UC++; b->res = s; }
    }
    Permit();
    return seg;
}

enum { NOWHERE, PROGRAM, SCRIPT, REXX, BAD };
/* name from the current directory, or from one with a ':' in front */
static LONG disk(struct Shell *b, const char *name)
{
    BPTR l = Lock(name, SHARED_LOCK); LONG r = NOWHERE;
    if (!l) return r;
    if (Examine(l, &b->fib)) {
        if (b->fib.fib_DirEntryType > 0) b->isdir = 1;
        else {
            r = BAD;
            if (b->fib.fib_Protection & FIBF_SCRIPT) {
                BPTR f = NameFromLock(l, b->file, NAME) ? Open(b->file, MODE_OLDFILE) : 0;
                if (f) { r = FGetC(f) == '/' && FGetC(f) == '*' ? REXX : SCRIPT; Close(f); }
            }
            else if (b->fib.fib_Protection & FIBF_EXECUTE) SetIoErr(ERROR_FILE_NOT_OBJECT);
            else if ((b->cli->cli_Module = LoadSeg(name))) { b->me->pr_HomeDir = ParentDir(l); r = PROGRAM; }
        }
    }
    if (r == BAD) { LONG e = IoErr(); UnLock(l); SetIoErr(e); } else UnLock(l);
    return r;
}

/* args: in b->work, with room for what is put in front */
static LONG before(struct Shell *b, const char *name, char *args, LONG quoted)
{
    char *to = b->line, *end = to + LINE - 4;
    if (quoted) *to++ = '"';
    for (; *name && to < end; name++) { if (quoted && (*name == '"' || *name == '*')) *to++ = '*'; *to++ = *name; }
    if (quoted) *to++ = '"';
    if (to != b->line) *to++ = ' ';
    if (to - b->line + k_len(args) + 1 > LINE) return 0;
    k_copy(to, args, LINE);
    k_copy(b->work, b->line, LINE);
    return 1;
}
static LONG special(const char *s) { for (; *s; s++) if (*s <= ' ' || *s == '"' || *s == ';' || *s == '=' || *s == '*') return 1; return 0; }

/* finds the command and runs it. The return code, the second result is in IoErr() */
static LONG options(const char *v, LONG len)    /* the words in the variable 'shell' */
{
    static const char *const WORDS[] = { "chain", "pipe", "errors", "edit" }; char t[8]; LONG r = 0, i = 0, n;
    while (i < len && v[i]) {
        for (n = 0; i < len && ISNAME(v[i]); i++) if (n < 7) t[n++] = v[i];
        t[n] = 0;
        for (n = 0; n < 4; n++) if (k_same(t, WORDS[n])) r |= 1 << n;
        if (i < len && v[i] && !ISNAME(v[i])) i++;
    }
    return r;
}
/* a local variable counts for every line and goes on to Run and System(); the global one only for lines that somebody types, and for messages */
static LONG opts(struct Shell *b)
{
    struct LocalVar *v = FindVar("shell", LV_VAR);
    if (v) return options(v->lv_Value, v->lv_Len);
    if (b->env < 0) return 0;
    return b->cli->cli_Interactive ? b->env : b->env & ERRORS;
}
static void getenv(struct Shell *b)
{
    APTR w = b->me->pr_WindowPtr; LONG n;
    b->me->pr_WindowPtr = (APTR)-1; n = GetVar("shell", b->work, 80, GVF_GLOBAL_ONLY); b->me->pr_WindowPtr = w;
    b->env = n > 0 ? options(b->work, n) : 0;
}
/* may the message say more? Every such line starts with "-> " */
static LONG hints(struct Shell *b) { return b->cli->cli_Interactive || opts(b) & ERRORS; }

static LONG near(const char *a, const char *b)  /* one letter wrong, missing, too many, or two exchanged */
{
    LONG x = k_len(a), y = k_len(b); UBYTE c, d;
#define LOW(q) ((q) >= 'A' && (q) <= 'Z' ? (q) | 32 : (q))
    if (x < 3 || x - y > 1 || y - x > 1) return 0;
    while (c = *a, d = *b, c && LOW(c) == LOW(d)) a++, b++;
    if (x > y) return k_same(a + 1, b);
    if (x < y) return k_same(a, b + 1);
    if (!c) return 0;
    if (k_same(a + 1, b + 1)) return 1;
    return a[1] && LOW(c) == LOW((UBYTE)b[1]) && LOW((UBYTE)a[1]) == LOW(d) && k_same(a + 2, b + 2);
}
static void suggest(struct Shell *b, const char *name)
{
    struct Segment *s; const char *p; BPTR l; APTR w; struct DateStamp t, u;
    for (p = name; *p; p++) if (*p == ':' || *p == '/') return;
    b->file[0] = 0;
    Forbid();
    for (s = BADDR(((struct DosInfo *)BADDR(((struct RootNode *)DOSBase->dl_Root)->rn_Info))->di_NetHand); s && !*b->file; s = BADDR(s->seg_Next))
        if (s->seg_UC != CMD_SYSTEM && s->seg_UC != CMD_DISABLED) {
            k_copy(b->raw, (char *)s->seg_Name + 1, s->seg_Name[0] < 79 ? s->seg_Name[0] + 1 : 80);
            if (near(name, b->raw)) k_copy(b->file, b->raw, NAME);
        }
    Permit();
    if (!*b->file) {
        w = b->me->pr_WindowPtr; b->me->pr_WindowPtr = (APTR)-1;
        if ((l = Lock("C:", SHARED_LOCK))) {
            DateStamp(&t);
            if (Examine(l, &b->fib)) while (ExNext(l, &b->fib)) {
                if (b->fib.fib_DirEntryType < 0 && near(name, b->fib.fib_FileName)) { k_copy(b->file, b->fib.fib_FileName, NAME); break; }
                DateStamp(&u);                   /* a floppy is slow: a second is enough */
                if (u.ds_Minute != t.ds_Minute || u.ds_Tick - t.ds_Tick > 50) break;
            }
            UnLock(l);
        }
        b->me->pr_WindowPtr = w;
    }
    if (*b->file) say("-> did you mean %s?\n", b->file);
}
static void whichline(struct Shell *b)          /* after a script has stopped: where */
{
    UBYTE *f = BADDR(b->cli->cli_CommandFile); BPTR in = b->cli->cli_CurrentInput; LONG pos, n = 0;
    if (NOTSCRIPT || !(opts(b) & ERRORS)) return;
    if (!(f && *f) && (pos = Seek(in, 0, OFFSET_BEGINNING)) > 0) {      /* not in the copy that Execute has made: the numbers there are others */
        while (pos-- > 0) if (FGetC(in) == '\n') n++;
        say("-> line %ld: %s\n", n, b->raw);
    } else say("-> in: %s\n", b->raw);
}

static void loaded(struct Shell *b)             /* Run may go on: the first command is in memory */
{
    if (!b->owed) return;
    ReplyPkt(b->owed, b->owed->dp_Res1, b->owed->dp_Res2); b->owed = NULL;
    UnLock(DupLock(b->me->pr_CurrentDir));                              /* waits a moment: "[CLI n]" is to come before our output */
}

static LONG run(struct Shell *b, char *name, char *args, LONG quoted)
{
    struct CommandLineInterface *cli = b->cli; BPTR seg = 0; LONG how = NOWHERE, rc, err, colon, echo; char *p; struct LocalVar *v;
    LONG inc;
    v = FindVar("echo", LV_VAR); echo = v && v->lv_Len >= 2 && (v->lv_Value[0] | 32) == 'o' && (v->lv_Value[1] | 32) == 'n' && (v->lv_Len == 2 || !v->lv_Value[2]);
    for (p = name, colon = 0; *p; p++) if (*p == ':' || *p == '/') colon = 1;
    inc = (name[0] | 32) == 'c' && name[1] == ':';
    b->isdir = 0; b->res = NULL;
    if (!colon) seg = resident(b, name);
    if (!seg) {
        BPTR *l; APTR w = b->me->pr_WindowPtr; WORD here;
        if (b->owed) {                          /* Run waits: it must not wait for somebody to put in a disk as well */
            b->me->pr_WindowPtr = (APTR)-1; how = disk(b, name); b->me->pr_WindowPtr = w;
            if (how == BAD || how == NOWHERE && IoErr() && IoErr() != ERROR_OBJECT_NOT_FOUND) { loaded(b); b->isdir = 0; how = disk(b, name); }
        } else how = disk(b, name);
        here = b->isdir;
        if (!colon && how == NOWHERE) {
            b->me->pr_WindowPtr = (APTR)-1;
            for (l = BADDR(cli->cli_CommandDir); l && how == NOWHERE; l = BADDR(l[0])) { BPTR old = CurrentDir(l[1]); how = disk(b, name); CurrentDir(old); }
            b->me->pr_WindowPtr = w;
            if (how == NOWHERE && k_len(name) < NAME - 3) { b->file[0] = 'C'; b->file[1] = ':'; k_copy(b->file + 2, name, NAME - 2); how = disk(b, b->file); }
        }
        b->isdir = here;
        if (how == NOWHERE && inc) seg = resident(b, name + 2);
        if (how == PROGRAM) seg = cli->cli_Module;
        if (how == SCRIPT || how == REXX) { if (!before(b, how == REXX ? name : b->file, args, how == SCRIPT && special(b->file)))      /* a comment of ARexx at its start: RX gets the name as typed, as 3.1 does it */
            goto toolong; if (echo) say("%s %s", name, b->work); k_copy(name, how == REXX ? "RX" : "Execute", NAME); return run(b, name, b->work, 0); }
        if (how == BAD) {
            err = IoErr(); loaded(b); if (echo) say("%s ", name);
            if (err == ERROR_NO_FREE_STORE) PrintFault(err, name);
            else if (err == ERROR_FILE_NOT_OBJECT || err == ERROR_OBJECT_WRONG_TYPE || !err) { PrintFault(ERROR_FILE_NOT_OBJECT, name); if (b->fib.fib_Protection & FIBF_EXECUTE && hints(b)) say("-> its E bit is off\n"); err = ERROR_FILE_NOT_OBJECT; }
            else PrintFault(err, name);
            SetIoErr(err); return 10;
        }
        if (!seg && b->isdir && !b->owed) {
            if ((*name || quoted) && !before(b, name, args, quoted || special(name))) goto toolong;
            k_copy(name, "CD", NAME);
            if (*args == ' ') args++;
            seg = resident(b, name);
        }
        if (!seg) { loaded(b); if (echo) say("%s ", name); say("%s: %s\n", name, text(-121)); if (b->cli->cli_Interactive) suggest(b, name); SetIoErr(ERROR_OBJECT_NOT_FOUND); return 10; }
    }
    if (echo) say("%s %s", name, args);
    loaded(b);
    if (openfiles(b)) {
    SetProgramName(name);
    cli->cli_Module = seg;
    Flush(Output());
    SelectInput(b->in ? b->in : cli->cli_StandardInput);
    SelectOutput(b->out ? b->out : cli->cli_StandardOutput);
    SetSignal(0, NOTSCRIPT ? CD_ : SIGBREAKF_CTRL_C);                   /* Ctrl-D is the script's */
    SetIoErr(0);
    b->started = 1;
    if (b->part && k_same(name, "Execute")) {    /* the lines of the script are to run now, not after this line: in a Shell of their own */
        struct TagItem tags[4];
        k_copy(k_copy(b->line, "Execute ", LINE), args, LINE - 8);
        tags[0].ti_Tag = SYS_Input; tags[0].ti_Data = Input(); tags[1].ti_Tag = SYS_Output; tags[1].ti_Data = Output();
        tags[2].ti_Tag = SYS_UserShell; tags[2].ti_Data = TRUE; tags[3].ti_Tag = TAG_END;
        rc = SystemTagList(b->line, tags); err = IoErr();
    } else { rc = RunCommand(seg, cli->cli_DefaultStack << 2, args, k_len(args)); err = IoErr(); }
    } else {
        err = IoErr(); say("%s: %s\n", name, text(-118));
        if (err && hints(b)) { say("-> "); PrintFault(err, *b->from && !b->in ? b->from : b->to); }
        rc = 10; err = 0;
    }
    SelectInput(cli->cli_CurrentInput); SelectOutput(cli->cli_StandardOutput);
    if (b->in && b->in != b->out) Close(b->in);
    if (b->out) Close(b->out);
    if (how == PROGRAM && cli->cli_Module) UnLoadSeg(cli->cli_Module);   /* the program may have kept it */
    cli->cli_Module = 0;
    if (b->me->pr_HomeDir) { UnLock(b->me->pr_HomeDir); b->me->pr_HomeDir = 0; }
    if (b->res) { Forbid(); if (b->res->seg_UC > 1) b->res->seg_UC--; Permit(); }
    if (rc == -1) { say("%s: %s\n", name, text(err == ERROR_NO_FREE_STORE ? err : -121)); rc = 10; }
    SetIoErr(rc ? err : 0);
    return rc;
toolong:
    PrintFault(ERROR_LINE_TOO_LONG, name); SetIoErr(ERROR_LINE_TOO_LONG); return 10;
}

static LONG failed(struct Shell *b)
{
    LONG rc = b->cli->cli_ReturnCode;
    if (rc < b->cli->cli_FailLevel || b->cli->cli_Interactive || b->hold) return 0;
    k_told((struct Base *)b, -161, b->name, rc); whichline(b);
    return 1;
}

/* one line. 0: go on, 1: the script ends here */
static LONG doline(struct Shell *b)
{
    LONG kind, i, rc, err, quoted, aliased; char *rest = b->line, *p, *text; struct LocalVar *a; LONG blank = 1;
    kind = item(b, b->name, &rest);
    if (kind == ITEM_ERROR) { k_line((struct Base *)b, -122); return 1; }
    if (kind != ITEM_UNQUOTED && kind != ITEM_QUOTED && kind != ITEM_EQUAL) return 0;
    if (kind == ITEM_EQUAL) { b->name[0] = '='; b->name[1] = 0; }
    quoted = kind == ITEM_QUOTED;
    if (quoted && *rest == ' ') rest++;
    aliased = 0; b->any = 1;
    text = b->work;
    *b->from = *b->to = 0;
    if (!quoted && (a = FindVar(b->name, LV_ALIAS))) {
        char *end = b->work + LINE - 2, *to = b->work, *t = a->lv_Value; LONG in = 0;
        for (i = 0; i < a->lv_Len && t[i] && to < end; i++) {
            if (!in && t[i] == '[' && i + 1 < a->lv_Len && t[i + 1] == ']') { to = k_copy(to, rest, end - to); in = 1; i++; }
            else *to++ = t[i];
        }
        if (in) { if (to < end) *to++ = ' '; }
        else if (*rest) { if (to < end) *to++ = ' '; to = k_copy(to, rest, end - to); }
        *to = 0;
        if (to >= end) goto toolong;
        for (p = b->work, i = 0; *p && *p != ' ' && i < NAME - 1; ) b->name[i++] = *p++;
        b->name[i] = 0;
        if (*p == ' ') p++;
        rest = p; aliased = 1;
    }
    if (!aliased) while (*rest == ' ' || *rest == '\t') rest++;
    /* the arguments go to the start of work, a name that is more than one word gives its rest to them */
    k_copy(b->line, rest, LINE);
    if (!redirect(b, b->line, k_same(b->name, "Run"), blank)) goto toolong;
    if (b->pout && !*b->to) { k_copy(b->to, b->pout, NAME); b->how = NEW; }
    if (b->pin && !*b->from) k_copy(b->from, b->pin, NAME);
    if (!expand(b, b->name, b->name + NAME)) goto toolong;
    text = b->work;
    if (!quoted) for (p = b->name; *p; p++) if (*p == ' ') { *p++ = 0; text = k_copy(text, p, LINE - 2); if (text > b->work) *text++ = ' '; break; }
    if (text - b->work + k_len(b->line) + 2 > LINE) goto toolong;
    k_copy(text, b->line, LINE);
    if (!expand(b, text, b->work + LINE - 1)) goto toolong;
    if ((rc = ticks(b, text, b->work + LINE - 1)) == 2) goto toolong;
    if (rc) { rc = b->cli->cli_ReturnCode; err = b->cli->cli_Result2; goto done; }
    p = b->work + k_len(b->work); *p++ = '\n'; *p = 0;
    rc = run(b, b->name, b->work, quoted); err = IoErr();
done:
    result(b, rc, err);
    return failed(b);
toolong:
    PrintFault(ERROR_LINE_TOO_LONG, b->name); rc = 10; err = ERROR_LINE_TOO_LONG;
    goto done;
}

/* dos.library's third start function: only the SFD file has it */
#define CliInit(dp) LP1(0x39c, LONG, CliInit, struct DosPacket *, dp, a0, , DOSBase)

/* ------------------------------------------------------------------ the prompt and the main loop */

/* ------------------------------------------------------------------ several commands in a line */

#define GAP(c) ((c) == ' ' || (c) == '\t' || (c) == '\n')
enum { LAST, AND, OR, THEN, INTO };              /* && || ;; | */

/* the first sign between two commands: a word of its own, outside quotes and back-ticks. The text ends before it, next is what follows */
static LONG sign(char *p, LONG opt, char **next)
{
    char *s = p; WORD quote = 0, tick = 0; LONG kind, n;
    for (; *p; p++) {
        if (*p == '*' && p[1]) { p++; continue; }
        if (*p == '`') { tick = !tick; continue; }
        if (tick) continue;
        if (*p == '"') { quote = !quote; continue; }
        if (quote) continue;
        kind = LAST; n = 2;
        if (p > s && GAP(p[-1])) {
            if (opt & CHAIN && p[0] == p[1] && (*p == '&' || *p == '|' || *p == ';')) kind = *p == '&' ? AND : *p == '|' ? OR : THEN;
            else if (opt & PIPE && *p == '|') kind = INTO, n = 1;
        }
        if (kind && GAP(p[n])) {
            char *q = p + n;
            while (GAP(*q)) q++;
            if (*q && *q != ';') { p[-1] = 0; *next = q; return kind; }
        }
        if (*p == ';') break;
    }
    return LAST;
}

static LONG chain(struct Shell *b)               /* like doline() */
{
    LONG opt = opts(b) & (CHAIN | PIPE), op, before = LAST, skip = 0, end = 0, n; char *all, *p, *next = NULL; char file[2][20];
    b->part = b->hold = 0; b->pin = b->pout = NULL;
    k_copy(b->raw, b->line, 80);
    if (!opt) return doline(b);
    for (p = b->line; *p && !(*p == '|' || (*p == '&' && p[1] == '&') || (*p == ';' && p[1] == ';')); p++) ;
    if (!*p || !(all = AllocVec(LINE, MEMF_PUBLIC))) return doline(b);
    k_copy(all, b->line, LINE);
    for (p = all; GAP(*p); p++) ;
    if ((p[0] | 32) == 'r' && (p[1] | 32) == 'u' && (p[2] | 32) == 'n' && GAP(p[3])) {  /* all of it is for the new Shell */
        n = !FindVar("shell", LV_VAR);
        if (n) SetVar("shell", opt == CHAIN ? "chain" : opt == PIPE ? "pipe" : "chain pipe", -1, LV_VAR | GVF_LOCAL_ONLY);
        end = doline(b);
        if (n) DeleteVar("shell", LV_VAR | GVF_LOCAL_ONLY);
        FreeVec(all); return end;
    }
    for (n = 0; n < 2; n++) { char *t = digits(k_copy(file[n], "T:pipe", 20), b->me->pr_TaskNum); *t++ = 'a' + n; *t = 0; }
    for (n = 0; ; n ^= 1, p = next) {
        op = sign(p, opt, &next);
        if (!skip) {
            k_copy(b->line, p, LINE);
            b->pin = before == INTO ? file[n ^ 1] : NULL; b->pout = op == INTO ? file[n] : NULL;
            b->part = op || before == INTO; b->hold = op == AND || op == OR || op == INTO;
            b->started = b->any = 0;
            if (b->pout) { BPTR f = Open(b->pout, MODE_NEWFILE); if (f) Close(f); }     /* it is there, also if the command writes elsewhere */
            if (b->pin) {                        /* [] is the name of what comes in; without it, it is the input */
                WORD quote = 0; char *q;
                for (q = b->line; *q; q++) {
                    if (*q == '*' && q[1]) q++;
                    else if (*q == '"') quote = !quote;
                    else if (!quote && q[0] == '[' && q[1] == ']') { insert(q, 2, b->pin, k_len(b->pin), b->line + LINE); q += k_len(b->pin) - 1; b->any = 2; }
                }
                if (b->any == 2) b->pin = NULL;
            }
            end = doline(b);
            if (before == INTO) DeleteFile(file[n ^ 1]);
            if (end || k_same(b->name, "Quit") || k_same(b->name, "EndCLI") || k_same(b->name, "EndShell") || SetSignal(0, 0) & SIGBREAKF_CTRL_D) break;
            if (op == INTO && !b->started) skip = 1;                    /* there was no first command: its message is enough */
        }
        if (!op) break;
        if (op == AND) skip = b->cli->cli_ReturnCode >= 5;
        else if (op == OR) skip = b->cli->cli_ReturnCode < 5;
        else if (op == THEN) {
            b->hold = 0;
            if (skip && failed(b)) { end = 1; break; }
            skip = 0;
        }
        before = op;
    }
    if (op == INTO) DeleteFile(file[n]);
    if (b->hold && !end) { b->hold = 0; end = failed(b); }
    FreeVec(all);
    return end;
}

static void prompt(struct Shell *b)
{
    UBYTE *s = BADDR(b->cli->cli_Prompt); LONG n = s ? *s++ : 0; char *to = b->work, *end = to + LINE - 1;
    if (n > 255) n = 0;
    k_copy(b->line, s, n + 1);
    for (s = b->line; *s && to < end - 12; s++) {
        if (*s != '%') { *to++ = *s; continue; }
        s++;
        switch (*s) {
        case 'n': case 'N': to = digits(to, b->me->pr_TaskNum); break;
        case 'r': case 'R': to = digits(to, b->cli->cli_ReturnCode); break;
        case 's': case 'S': { UBYTE *d = BADDR(b->cli->cli_SetName); LONG k = d ? *d++ : 0; while (k-- > 0 && to < end) *to++ = *d++; break; }
        case '%': *to++ = '%'; break;
        case 0: s--;
        default: *to++ = ' ';
        }
    }
    *to = 0;
    expand(b, b->work, end); ticks(b, b->work, end);
    FPutC(Output(), 15); PutStr(b->work); Flush(Output());
}

/* the line editor is a file on disk; the first Shell that wants it loads it, and it stays for the others. -3: read the line the usual way */
static LONG edit(struct Shell *b)
{
    struct FileHandle *f = BADDR(b->cli->cli_StandardInput); struct Segment *s; BPTR seg = 0; APTR w; LONG n = 0, c; char *l = b->line;
    if (b->noedit || !(opts(b) & EDIT) || f->fh_Pos < f->fh_End || !IsInteractive(b->cli->cli_StandardInput) || !IsInteractive(b->cli->cli_StandardOutput)) return -3;
    if (!b->editor) {
        b->noedit = 1;
        for (;;) {
            Forbid();
            if (!(s = FindSegment(EDITNAME, NULL, TRUE)) && seg && AddSegment(EDITNAME, seg, CMD_SYSTEM)) { s = FindSegment(EDITNAME, NULL, TRUE); seg = 0; }
            Permit();
            if (s || seg) break;
            w = b->me->pr_WindowPtr; b->me->pr_WindowPtr = (APTR)-1; seg = LoadSeg("L:" EDITNAME); b->me->pr_WindowPtr = w;
            if (!seg) return -3;
            if (((ULONG *)BADDR(seg))[2] != EDITMARK) break;
        }
        UnLoadSeg(seg);
        if (!s) return -3;
        b->editor = (ULONG *)BADDR(s->seg_Seg) + 3; b->noedit = 0;
    }
    b->ed.version = 1; b->ed.in = b->cli->cli_StandardInput; b->ed.out = b->cli->cli_StandardOutput; b->ed.prompt = b->work;
    for (;;) {
        b->ed.line = l + n; b->ed.room = LINE - 1 - n;
        c = ((LONG STACK (*)(struct EditCall *))b->editor)(&b->ed);
        if (c < 0) { if (c == -3) b->noedit = 1; return n ? n : c; }
        n += c;
        if (c && n < LINE - 100 && l[n - 1] == '+' && word(l) < l + n - 1) { l[n - 1] = '\n'; *b->work = 0; continue; }
        return n;
    }
}

static void shell(struct Shell *b, struct DosPacket *pkt)
{
    struct Process *me = b->me; struct CommandLineInterface *cli; LONG type, err, c;
    if (!pkt) {                                  /* the first Shell after a boot: nobody has made its CLI structure */
        if (!me->pr_CLI && !(me->pr_CLI = MKBADDR(AllocDosObject(DOS_CLI, NULL)))) return;
        cli = BADDR(me->pr_CLI); cli->cli_FailLevel = 10; cli->cli_Background = FALSE; if (cli->cli_DefaultStack < 1000) cli->cli_DefaultStack = 1000;
        type = 2; b->fn = CliInit(NULL); SetPrompt("%N> "); goto start;
    }
    if (!me->pr_CLI) {                                                  /* NewCLI and Run of 1.x start us as a process without one */
        if (!(me->pr_CLI = MKBADDR(AllocDosObject(DOS_CLI, NULL)))) { ReplyPkt(pkt, 0, ERROR_NO_FREE_STORE); return; }
        me->pr_Flags |= PRF_FREECLI;
    }
    type = (pkt->dp_Res1 ? 2 : 0) | (pkt->dp_Res2 ? 1 : 0);
    b->fn = type & 2 ? CliInitNewcli(pkt) : CliInitRun(pkt); err = IoErr();
    if (type & 1 || (b->fn >= 0 && err == (LONG)me)) return;          /* dos.library has answered */
    if (b->fn >= 0) {
        if (type == 2) ReplyPkt(pkt, pkt->dp_Res1, pkt->dp_Res2); else b->owed = pkt;
        pkt = NULL;
    } else if (b->fn & 8) { ReplyPkt(pkt, pkt->dp_Res1, pkt->dp_Res2); pkt = NULL; }
start:
    k_addcommands((struct Base *)b);                                    /* the first Shell: only now, dos.library makes the list in CliInit() */
    b->cli = cli = BADDR(me->pr_CLI);
    me->pr_HomeDir = 0; cli->cli_Module = 0; b->env = -1;
    if (SYSTEM) DeleteVar("echo", LV_VAR | GVF_LOCAL_ONLY);             /* Set echo on: also for Run, not for System() and back-ticks */
    number(b, "process", me->pr_TaskNum); result(b, 0, 0);

    for (;;) {
        LONG end = 0;
        SelectInput(cli->cli_CurrentInput); SelectOutput(cli->cli_StandardOutput);
        c = SetSignal(0, CD_);
        if (!NOTSCRIPT && c & SIGBREAKF_CTRL_D) { PrintFault(ERROR_BREAK, "SHELL"); result(b, 0, 0); end = 1; }
        else {
            cli->cli_Interactive = !cli->cli_Background && NOTSCRIPT && !SYSTEM ? DOSTRUE : FALSE;
            if (cli->cli_Interactive) { if (b->env < 0) getenv(b); prompt(b); }
            if (!cli->cli_Interactive || (c = edit(b)) == -3) c = readline(b);
            if (c == -1) end = 1;
            else if (c == -2) { PrintFault(ERROR_LINE_TOO_LONG, NULL); result(b, 10, ERROR_LINE_TOO_LONG); if (!cli->cli_Interactive) end = 1; }
            else {
                if (chain(b) && !cli->cli_Interactive) end = 1;
                if (k_same(b->name, "SetEnv") || k_same(b->name, "UnsetEnv")) b->env = -1;
                Flush(cli->cli_StandardOutput);
                SelectInput(cli->cli_CurrentInput); SelectOutput(cli->cli_StandardOutput);
                c = UnGetC(Input(), -1) ? 0 : '\n';                      /* what a command left of the line */
                while (c != '\n' && c != ENDSTREAMCH) c = FGetC(Input());
                if (SYSTEM && NOTSCRIPT) break;
                if (c == ENDSTREAMCH) end = 1;
            }
        }
        loaded(b);
        if (!end) continue;
        if (NOTSCRIPT) break;
        Close(cli->cli_CurrentInput); cli->cli_CurrentInput = cli->cli_StandardInput; SelectInput(cli->cli_CurrentInput);
        { UBYTE *f = BADDR(cli->cli_CommandFile); if (f && *f) { k_copy(b->file, f + 1, *f + 1); DeleteFile(b->file); *f = 0; } }
        cli->cli_FailLevel = 10;
        if (SYSTEM) break;
    }
    if (b->ed.mem) { b->ed.end = 1; ((LONG STACK (*)(struct EditCall *))b->editor)(&b->ed); }
    if (cli->cli_Interactive && !cli->cli_Background) k_told((struct Base *)b, -149, me->pr_TaskNum);
    Flush(Output());
    if (b->fn >= 0) {
        if (cli->cli_StandardOutput) Close(cli->cli_StandardOutput);
        if (cli->cli_StandardInput) {
            struct FileHandle *f = BADDR(cli->cli_StandardInput); ULONG *m = BADDR(f->fh_Buf);
            if (f->fh_Type || !m || m[0] != RUNTEXT || m[1] != (ULONG)m) m = NULL; else f->fh_Buf = 0;
            Close(cli->cli_StandardInput); FreeVec(m);
        }
    } else {
        if (!(b->fn & 2)) Close(cli->cli_StandardInput);
        if (b->fn & 1) Close(cli->cli_StandardOutput);
    }
    SelectInput(0); SelectOutput(0);
    UnLock(CurrentDir(0));
    if (pkt) ReplyPkt(pkt, cli->cli_ReturnCode, cli->cli_Result2);
}

STACK void k_shell(struct DosPacket *pkt, LONG first)  /* the start packet, or NULL: it is still to come, unless this is the first Shell */
{
    struct Base x, *b = &x; struct Shell *s; LONG *seg;
    x.sys = *(struct ExecBase **)4; x.me = (struct Process *)FindTask(NULL); x.dos = (struct DosLibrary *)OpenLibrary("dos.library", 36);
    if (!pkt && !first) pkt = WaitPkt();
    seg = BADDR(x.me->pr_SegList); if (!seg[4]) { seg[4] = seg[3]; seg[3] = 0; }
    if ((s = AllocVec(sizeof(struct Shell), MEMF_PUBLIC | MEMF_CLEAR))) {
        s->sys = x.sys; s->dos = x.dos; s->me = x.me;
        shell(s, pkt);
        FreeVec(s);
    } else if (pkt) ReplyPkt(pkt, pkt->dp_Res1 ? 0 : -1, ERROR_NO_FREE_STORE);
    CloseLibrary((struct Library *)x.dos);
}
