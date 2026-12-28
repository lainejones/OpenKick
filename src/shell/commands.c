/* SPDX-License-Identifier: MPL-2.0 */
/* The Shell's built-in commands. Each is a segment in the resident list and stands alone: any Shell can start it, with RunCommand(). */
#include "shell.h"
#define P(...) k_say((struct Base *)b, __VA_ARGS__)
#define FAULTED(rc) return PrintFault(IoErr(), NULL), (rc)

struct Cmd {
    struct ExecBase *sys; struct DosLibrary *dos; struct Process *me; struct CommandLineInterface *cli;     /* struct Base */
    LONG a[10];                                  /* what ReadArgs() found */
    LONG err;                                    /* the second result */
    char *args;
};
#define ERR(e) (b->err = (e))

/* in the order in which they go into the list: each one in front of the others */
static const struct { UBYTE no; char name[9]; } NAMES[] = {
    { C_NOTHING, ".key" }, { C_NOTHING, ".bra" }, { C_NOTHING, ".ket" }, { C_WHY, "Why" }, { C_UNSETENV, "Unsetenv" }, { C_UNSET, "Unset" },
    { C_UNALIAS, "Unalias" }, { C_STACK, "Stack" }, { C_SKIP, "Skip" }, { C_SETENV, "Setenv" }, { C_SET, "Set" }, { C_RUN, "Run" },
    { C_RESIDENT, "Resident" }, { C_QUIT, "Quit" }, { C_PROMPT, "Prompt" }, { C_PATH, "Path" }, { C_NEWSHELL, "NewShell" }, { C_NEWSHELL, "NewCLI" },
    { C_NOTHING, "Lab" }, { C_IF, "If" }, { C_GETENV, "Getenv" }, { C_GET, "Get" }, { C_FAULT, "Fault" }, { C_FAILAT, "Failat" }, { C_NOTHING, "EndSkip" },
    { C_ENDCLI, "EndShell" }, { C_NOTHING, "EndIf" }, { C_ENDCLI, "EndCLI" }, { C_ELSE, "Else" }, { C_ECHO, "Echo" }, { C_CD, "CD" }, { C_ASK, "Ask" },
    { C_ALIAS, "Alias" } };

void k_addcommands(struct Base *b)
{
    WORD i;
    Forbid();
    for (i = 0; i < sizeof NAMES / sizeof *NAMES; i++)
        if (!FindSegment(NAMES[i].name, NULL, FALSE) && !FindSegment(NAMES[i].name, NULL, TRUE))
            AddSegment(NAMES[i].name, MKBADDR(k_segs + 8 * NAMES[i].no), CMD_INTERNAL);
    Permit();
}

/* ------------------------------------------------------------------ variables */

static void value(struct Cmd *b, const char *v, LONG len) { LONG n; for (n = 0; n < len && v[n]; n++) ; FWrite(Output(), v, 1, n); }

static LONG list(struct Cmd *b, UBYTE type)
{
    struct LocalVar *v;
    for (v = (struct LocalVar *)b->me->pr_LocalVars.mlh_Head; v->lv_Node.ln_Succ; v = (struct LocalVar *)v->lv_Node.ln_Succ)
        if (v->lv_Node.ln_Type == type) { P("%-17s ", v->lv_Node.ln_Name); value(b, v->lv_Value, v->lv_Len); PutStr("\n"); }
    return 0;
}
static LONG listenv(struct Cmd *b)
{
    BPTR l = Lock("ENV:", SHARED_LOCK); struct FileInfoBlock *f = AllocDosObject(DOS_FIB, NULL);
    if (l && f && Examine(l, f)) while (ExNext(l, f) && !(SetSignal(0, 0) & SIGBREAKF_CTRL_C)) if (f->fib_DirEntryType < 0) P("%s\n", f->fib_FileName);
    if (f) FreeDosObject(DOS_FIB, f);
    UnLock(l);
    return 0;
}
static LONG setvar(struct Cmd *b, LONG type, LONG where)
{
    char *name = (char *)b->a[0], *text = (char *)b->a[1];
    if (!name) return where == GVF_GLOBAL_ONLY ? listenv(b) : list(b, type);
    if (where == GVF_LOCAL_ONLY && k_len(name) > 32) { SetIoErr(ERR(ERROR_LINE_TOO_LONG)); FAULTED(10); }
    if (text) { SetVar(name, text, -1, type | where); return 0; }
    if (type == LV_ALIAS) {
        struct LocalVar *v = FindVar(name, LV_ALIAS); LONG n;
        if (!v) { ERR(ERROR_OBJECT_NOT_FOUND); return 5; }
        for (n = 0; n < v->lv_Len && v->lv_Value[n] != '\n'; n++) ;
        value(b, v->lv_Value, n); PutStr("\n");
    }
    return 0;
}
static LONG unset(struct Cmd *b, LONG type, LONG where)
{
    char *name = (char *)b->a[0];
    if (!name) return where == GVF_GLOBAL_ONLY ? listenv(b) : list(b, type);
    if (where == GVF_LOCAL_ONLY && k_len(name) > 32) { SetIoErr(ERR(ERROR_LINE_TOO_LONG)); FAULTED(10); }
    DeleteVar(name, type | where);
    return 0;
}
static LONG getvar(struct Cmd *b, LONG where)
{
    char *t = AllocVec(1024, MEMF_PUBLIC); LONG n = -1;
    if (t) n = GetVar((char *)b->a[0], t, 1024, where); else SetIoErr(ERROR_NO_FREE_STORE);
    if (n < 0) { ERR(IoErr()); PrintFault(b->err, NULL); } else P("%s\n", t);
    FreeVec(t);
    return n < 0 ? 5 : 0;
}

/* ------------------------------------------------------------------ scripts: words of the lines still to come */

/* the next word of the line, at most 'room': what ended it. A quoted one is given back as '"' */
static LONG word(struct Cmd *b, char *to, LONG room)
{
    LONG c, n = 0;
    do c = FGetC(Input()); while (c == ' ' || c == '\t');
    if (c == '"') {
        while ((c = FGetC(Input())) != '"' && c != '\n' && c != ENDSTREAMCH) { if (c == '*') c = FGetC(Input()); if (n < room - 1) to[n++] = c; }
        to[n] = 0;
        return c == '"' ? c : '\n';
    }
    while (c != ENDSTREAMCH && c != '\n' && c != ' ' && c != '\t' && c != ';' && c != '=') { if (n < room - 1) to[n++] = c; c = FGetC(Input()); }
    to[n] = 0;
    return c;
}
static LONG endline(struct Cmd *b, LONG c) { while (c != '\n' && c != ENDSTREAMCH) c = FGetC(Input()); return c; }
static LONG scripted(struct Cmd *b)
{
    if (b->cli && b->cli->cli_CurrentInput != b->cli->cli_StandardInput) return 1;
    PutStr("Must be in a command file\n");
    return 0;
}

/* to the EndIf, or the Else, that belongs here */
static LONG skipif(struct Cmd *b, LONG orelse)
{
    char w[8]; LONG c, deep = 0; BPTR old = SelectInput(b->cli->cli_CurrentInput);
    do {
        if ((c = word(b, w, 8)) == '"') *w = 0;
        if (k_same(w, "if")) deep++;
        else if (k_same(w, "endif") && --deep < 0) break;
        else if (orelse && !deep && k_same(w, "else")) break;
        c = endline(b, c);
    } while (c != ENDSTREAMCH);
    if (c != ENDSTREAMCH) endline(b, c);
    else if (!w[0] || c == ENDSTREAMCH) deep = k_same(w, "endif") || (orelse && k_same(w, "else")) ? 0 : 99;
    SelectInput(old);
    if (deep != 99) return 0;
    PutStr("Missing ELSE or ENDIF\n");
    return 10;
}
static LONG compare(struct Cmd *b, LONG *a)      /* NOT WARN ERROR FAIL first EQ GT GE VAL EXISTS */
{
    LONG rc = b->cli->cli_ReturnCode, op, x, y; char *s = (char *)a[4], *t = NULL;
    if ((a[1] && rc >= 5) || (a[2] && rc >= 10) || (a[3] && rc >= 20)) return 1;
    if (a[9]) { BPTR l = Lock((char *)a[9], SHARED_LOCK); UnLock(l); return l != 0; }
    for (op = 5; op < 8; op++) if (a[op]) { t = (char *)a[op]; break; }
    if (!t) return !(a[1] || a[2] || a[3]) && s != NULL;
    if (!s) return 0;
    if (a[8]) {
        x = y = 0;
        if (StrToLong(s, &x) < 0) x = 0;
        if (StrToLong(t, &y) < 0) y = 0;
    } else {
        for (;; s++, t++) {
            x = *(UBYTE *)s; y = *(UBYTE *)t;
            if (x >= 'a' && x <= 'z') x -= 32;
            if (y >= 'a' && y <= 'z') y -= 32;
            if (x != y || !x) break;
        }
    }
    return op == 5 ? x == y : op == 6 ? x > y : x >= y;
}
static LONG skip(struct Cmd *b)
{
    char w[64], *want = (char *)b->a[0]; LONG c, r = -1; BPTR old = SelectInput(b->cli->cli_CurrentInput);
    if (b->a[1]) { Flush(Input()); Seek(Input(), 0, OFFSET_BEGINNING); }
    do {
        if ((c = word(b, w, 64)) == '"') *w = 0;
        if (k_same(w, "endskip")) r = 5;
        else if (k_same(w, "lab")) {
            if (c == '\n' || c == ENDSTREAMCH || c == ';') *w = 0; else c = word(b, w, 64);
            if (k_same(w, want ? want : "")) r = 0;
        }
        c = endline(b, c);
    } while (r < 0 && c != ENDSTREAMCH && !(SetSignal(0, 0) & SIGBREAKF_CTRL_C));
    SelectInput(old);
    if (r >= 0) return r;
    SetIoErr(ERR(ERROR_OBJECT_NOT_FOUND)); FAULTED(10);
}

/* ------------------------------------------------------------------ the rest, one by one */

static LONG echo(struct Cmd *b)
{
    char **w = (char **)b->a[0], *s; BPTR f = Output(); LONG n;
    if (!w) return 0;
    if (b->a[4] && !(f = Open((char *)b->a[4], MODE_NEWFILE))) { ERR(IoErr()); return 10; }
    if ((s = w[0]) && !w[1] && (b->a[2] || b->a[3])) {
        LONG len = k_len(s), from = 1, many = len;
        if (b->a[3]) { many = *(LONG *)b->a[3]; if (many < 0) many = 0; }
        if (b->a[2]) from = *(LONG *)b->a[2]; else if (many < len) from = len - many + 1;
        if (from > len) from = len;
        if (from < 1) from = 1;
        if (many > len - from + 1) many = len - from + 1;
        FWrite(f, s + from - 1, 1, many);
    } else for (n = 0; w[n]; n++) { if (n) FPutC(f, ' '); FPuts(f, w[n]); }
    if (!b->a[1]) FPutC(f, '\n');
    if (b->a[4]) Close(f);
    return 0;
}

static LONG cd(struct Cmd *b)
{
    char *name = (char *)b->a[0], *t = AllocVec(1024, MEMF_PUBLIC); struct FileInfoBlock *f = AllocDosObject(DOS_FIB, NULL); BPTR l = 0; LONG n = 0, any = 0;
    if (!t || !f) { SetIoErr(ERROR_NO_FREE_STORE); goto bad; }
    if (!name) { if (!NameFromLock(b->me->pr_CurrentDir, t, 1024)) goto bad; P("%s\n", t); goto good; }
    if (!(l = Lock(name, SHARED_LOCK))) {
        LONG err = IoErr();
        if (ParsePatternNoCase(name, t, 1024) > 0) {
            struct AnchorPath *a = AllocVec(sizeof(struct AnchorPath) + 512, MEMF_PUBLIC | MEMF_CLEAR);
            if (a) {
                a->ap_Strlen = 512; a->ap_BreakBits = SIGBREAKF_CTRL_C;
                for (err = MatchFirst(name, a); !err; err = MatchNext(a)) if (any = 1, a->ap_Info.fib_DirEntryType > 0) { if (!n++) k_copy(t, a->ap_Buf, 1024); }
                MatchEnd(a); FreeVec(a);
                if (err == ERROR_NO_MORE_ENTRIES) err = n ? 0 : any ? ERROR_OBJECT_NOT_FOUND : ERROR_DIR_NOT_FOUND;
            }
            if (n > 1) { PutStr("More than one directory matches\n"); ERR(0); goto out; }
            if (n == 1 && !err) l = Lock(t, SHARED_LOCK);
        }
        if (!l) { if (err) SetIoErr(err); goto bad; }
    }
    if (!Examine(l, f)) goto bad;
    if (f->fib_DirEntryType < 0) { SetIoErr(ERROR_OBJECT_WRONG_TYPE); goto bad; }
    if (NameFromLock(l, t, 1024)) SetCurrentDirName(t);
    l = CurrentDir(l);
good:
    n = 0;
    goto out2;
bad:
    ERR(IoErr()); PrintFault(b->err, NULL);
out:
    n = 20;
out2:
    UnLock(l); if (f) FreeDosObject(DOS_FIB, f);
    FreeVec(t);
    return n;
}

static LONG ask(struct Cmd *b)
{
    char w[8]; LONG c;
    for (;;) {
        P("%s ", b->a[0]); Flush(Output());
        c = word(b, w, 8);
        if (c != '\n' && c != ';' && c != ENDSTREAMCH) w[0] = 'x', w[1] = 0;
        endline(b, c);
        if (k_same(w, "y") || k_same(w, "yes")) return 5;
        if (!*w || k_same(w, "n") || k_same(w, "no")) return 0;
    }
}

static LONG fault(struct Cmd *b)
{
    LONG **n = (LONG **)b->a[0]; char t[100]; LONG rc = 0;
    for (; n && *n; n++) {
        P("Fault %3ld", **n);
        if (**n && Fault(**n, "", t, 100)) P("%s\n", t);
        ERR(**n); rc = 5;
    }
    return rc;
}

struct Way { BPTR next, lock; };
static LONG path(struct Cmd *b)                  /* PATH ADD SHOW RESET REMOVE QUIET */
{
    char **w = (char **)b->a[0], *t = AllocVec(1024, MEMF_PUBLIC); struct FileInfoBlock *f = AllocDosObject(DOS_FIB, NULL); LONG rc = 0; struct Way *y; BPTR *at;
    if (!t || !f) { SetIoErr(ERROR_NO_FREE_STORE); ERR(ERROR_NO_FREE_STORE); PrintFault(b->err, NULL); rc = 10; goto out; }
    if (b->a[3]) { while ((y = BADDR(b->cli->cli_CommandDir))) { b->cli->cli_CommandDir = y->next; UnLock(y->lock); FreeVec(y); } }
    for (; w && *w; w++) {
        BPTR l = Lock(*w, SHARED_LOCK); LONG file = 0;
        if (!l || !Examine(l, f) || (file = f->fib_DirEntryType < 0)) {
            ERR(file ? ERROR_OBJECT_WRONG_TYPE : IoErr()); PrintFault(b->err, file ? (char *)FilePart(*w) : *w); UnLock(l); rc = 10; goto out;
        }
        for (at = &b->cli->cli_CommandDir; (y = BADDR(*at)); at = &y->next) if (SameLock(y->lock, l) == LOCK_SAME) break;
        if (b->a[4]) { if (y) { *at = y->next; UnLock(y->lock); FreeVec(y); } }
        else if (!y && (y = AllocVec(sizeof *y, MEMF_PUBLIC))) { y->next = 0; y->lock = l; l = 0; *at = MKBADDR(y); }
        UnLock(l);
    }
    if (b->a[2] || !(b->a[0] || b->a[1] || b->a[3] || b->a[4])) {
        APTR win = b->me->pr_WindowPtr;
        if (b->a[5]) b->me->pr_WindowPtr = (APTR)-1;
        PutStr("Current_directory\n");
        for (y = BADDR(b->cli->cli_CommandDir); y; y = BADDR(y->next)) if (NameFromLock(y->lock, t, 1024)) P("%s\n", t);
        PutStr("C:\n");
        b->me->pr_WindowPtr = win;
    }
out:
    if (f) FreeDosObject(DOS_FIB, f);
    FreeVec(t);
    return rc;
}

static LONG resident(struct Cmd *b)              /* NAME FILE REMOVE ADD REPLACE PURE SYSTEM */
{
    char *name = (char *)b->a[0], *file = (char *)b->a[1]; struct Segment *s; LONG uc = b->a[6] ? CMD_SYSTEM : 1;       /* nobody uses it: 1. FindSegment() does not find a 0 */ BPTR seg = 0, l;
    if (!name) {
        struct DosInfo *i = BADDR(((struct RootNode *)DOSBase->dl_Root)->rn_Info);
        PutStr("NAME              USE COUNT\n\n");
        for (s = BADDR(i->di_NetHand); s; s = BADDR(s->seg_Next)) {
            char t[80]; LONG u;
            Forbid(); u = s->seg_UC; k_copy(t, (char *)s->seg_Name + 1, s->seg_Name[0] < 79 ? s->seg_Name[0] + 1 : 80); Permit();
            if (u == CMD_SYSTEM && uc > 0) continue;
            P("%-17s ", t);
            if (u >= 0) P("%4ld\n", u - 1); else P("%s\n", u == CMD_INTERNAL ? "INTERNAL" : u == CMD_SYSTEM ? "SYSTEM" : "DISABLED");
        }
        return 0;
    }
    if (b->a[2]) {
        LONG ok = 0;
        Forbid();
        s = FindSegment(name, NULL, FALSE); if (!s) s = FindSegment(name, NULL, TRUE);
        if (s && s->seg_UC <= CMD_INTERNAL) { s->seg_UC = CMD_DISABLED; ok = 1; }
        else if (s && (seg = s->seg_Seg, RemSegment(s))) ok = 1;
        Permit();
        if (ok) { return 0; }
        ERR(s ? ERROR_OBJECT_IN_USE : ERROR_OBJECT_NOT_FOUND);
        goto bad;
    }
    if (!file && b->a[4]) {                      /* a disabled one works again */
        Forbid();
        s = FindSegment(name, NULL, TRUE); if (s && s->seg_UC == CMD_DISABLED) s->seg_UC = CMD_INTERNAL; else s = NULL;
        Permit();
        if (s) return 0;
    }
    if (!file) { file = name; name = (char *)FilePart(name); }
    if (!(l = Lock(file, SHARED_LOCK))) goto fail;
    if (!b->a[5]) {
        struct FileInfoBlock *f = AllocDosObject(DOS_FIB, NULL); LONG pure = f && Examine(l, f) && f->fib_Protection & FIBF_PURE;
        if (f) FreeDosObject(DOS_FIB, f);
        if (!pure) { UnLock(l); ERR(ERROR_OBJECT_WRONG_TYPE); goto bad; }
    }
    UnLock(l);
    if (!(seg = LoadSeg(file))) goto fail;
    if (!b->a[3]) {
        BPTR old = 0; LONG busy = 0;
        Forbid();
        s = FindSegment(name, NULL, FALSE);
        if (!s && uc < 0) s = FindSegment(name, NULL, TRUE);
        if (s && s->seg_UC > 1) busy = 1;
        else if (s && (s->seg_UC == 1 || s->seg_UC == CMD_SYSTEM)) { old = s->seg_UC < 0 ? 0 : s->seg_Seg; s->seg_Seg = seg; s->seg_UC = uc; } else s = NULL;
        Permit();
        if (busy) { UnLoadSeg(seg); ERR(ERROR_OBJECT_IN_USE); goto bad; }
        if (old) UnLoadSeg(old);
        if (s) return 0;
    }
    if (AddSegment(name, seg, uc)) return 0;
    UnLoadSeg(seg);
fail:
    ERR(IoErr());
bad:
    PrintFault(b->err, NULL);
    return 5;
}

static LONG run(struct Cmd *b)
{
    char *t = (char *)b->a[0], *p = b->args; LONG n; ULONG *m; BPTR in; struct FileHandle *f; struct TagItem tags[4];
    while (*p == ' ') p++;
    if (!(p[0] == '?' && p[1] == '\n') && *p != '\n') t = p;     /* as typed: the lines that a '+' has joined too */
    if (!t) t = "";
    n = k_len(t);
    if (n && t[n - 1] == '\n') n--;
    /* no SetVBuf() for the text: 3.1's Close() crashes after it. Close() leaves a buffer that is not its own alone, the new Shell frees it */
    if ((m = AllocVec(n + 10, MEMF_PUBLIC)) && (in = Open("NIL:", MODE_OLDFILE))) {
        char *to = (char *)(m + 2);
        m[0] = RUNTEXT; m[1] = (ULONG)m;
        CopyMem(t, to, n); to[n] = to[n + 1] = '\n';
        f = BADDR(in); f->fh_Buf = MKBADDR(m); f->fh_Pos = 8; f->fh_End = n + 10;
        tags[0].ti_Tag = SYS_Input; tags[0].ti_Data = in; tags[1].ti_Tag = SYS_Output; tags[1].ti_Data = Output();
        tags[2].ti_Tag = SYS_UserShell; tags[2].ti_Data = TRUE; tags[3].ti_Tag = TAG_END;
        if (SystemTagList(NULL, tags) != -1) return 0;
        ERR(IoErr());
        f->fh_Buf = 0; Close(in);
    } else ERR(IoErr());
    if (m) FreeVec(m); else ERR(ERROR_NO_FREE_STORE);
    PrintFault(b->err, "Run");
    return 10;
}

static BPTR bstr(struct Cmd *b, const char *s)
{
    LONG n; UBYTE *t;
    if (!s) return 0;
    n = k_len(s); if (n > 255) n = 255;
    if ((t = AllocVec(n + 2, MEMF_PUBLIC))) { *t = n; k_copy(t + 1, s, n + 1); }
    return MKBADDR(t);
}
static LONG newshell(struct Cmd *b)
{
    struct { BPTR names[2]; struct StandardPacket sp; } *m; struct MsgPort *port = CreateMsgPort(); struct Process *p; struct TagItem tags[8], *t = tags; LONG ok = 0;
    char *win = (char *)b->a[0]; struct Segment *s;
    ERR(ERROR_NO_FREE_STORE);
    m = AllocVec(sizeof *m, MEMF_PUBLIC | MEMF_CLEAR);
    if (m && port) {
        m->names[0] = bstr(b, win ? win : "CON:0/0//130/AmigaShell/CLOSE"); m->names[1] = bstr(b, (char *)b->a[1]);
        Forbid(); s = FindSegment("shell", NULL, TRUE); Permit();
#define TAG(x, y) t->ti_Tag = x, t++->ti_Data = (ULONG)(y)
        TAG(NP_Seglist, s ? s->seg_Seg : 0); TAG(NP_FreeSeglist, FALSE); TAG(NP_Name, "Shell Process"); TAG(NP_Cli, TRUE); TAG(NP_CommandName, "NewShell");
        TAG(NP_StackSize, 3200); TAG(NP_CurrentDir, 0); TAG(TAG_MORE, NULL);
        { struct TagItem two[8]; t[-1].ti_Data = (ULONG)two; t = two;
          TAG(NP_Input, 0); TAG(NP_Output, 0); TAG(NP_CloseInput, FALSE); TAG(NP_CloseOutput, FALSE); TAG(NP_WindowPtr, -1); TAG(NP_HomeDir, 0); TAG(NP_Priority, b->me->pr_Task.tc_Node.ln_Pri); TAG(TAG_END, 0);
          p = s ? CreateNewProc(tags) : NULL; }
        if (p) {
            struct DosPacket *d = &m->sp.sp_Pkt;
            m->sp.sp_Msg.mn_Node.ln_Name = (char *)d; d->dp_Link = &m->sp.sp_Msg; d->dp_Port = port;
            d->dp_Type = 1; d->dp_Res1 = 1; d->dp_Res2 = 0;
            d->dp_Arg1 = DupLock(b->me->pr_CurrentDir); d->dp_Arg2 = MKBADDR(m->names); d->dp_Arg4 = b->me->pr_CLI; d->dp_Arg5 = (LONG)b->me->pr_FileSystemTask;
            PutMsg(&p->pr_MsgPort, &m->sp.sp_Msg); WaitPort(port); GetMsg(port);
            ok = d->dp_Res1; ERR(d->dp_Res2); if (!ok) UnLock(d->dp_Arg1);          /* a new Shell keeps the lock, one that could not start does not */
        } else ERR(IoErr());
        FreeVec(BADDR(m->names[0])); FreeVec(BADDR(m->names[1]));
    }
    FreeVec(m); if (port) DeleteMsgPort(port);
    if (ok) { ERR(0); return 0; }
    PrintFault(b->err, "NewShell"); PutStr("NewShell failed\n");
    return 10;
}

static LONG quit(struct Cmd *b)
{
    if (b->cli && b->cli->cli_CurrentInput != b->cli->cli_StandardInput) {
        BPTR old = SelectInput(b->cli->cli_CurrentInput);
        while (FGetC(Input()) != ENDSTREAMCH) ;
        SelectInput(old);
    }
    return b->a[0] ? *(LONG *)b->a[0] : 0;
}

static LONG endcli(struct Cmd *b)
{
    struct CommandLineInterface *c = b->cli; struct FileHandle *f; UBYTE *n; char t[128];
    if (c->cli_Interactive) P("Process %ld ending", b->me->pr_TaskNum);
    if (c->cli_CurrentInput != c->cli_StandardInput) {
        Close(c->cli_CurrentInput); c->cli_CurrentInput = c->cli_StandardInput;
        if ((n = BADDR(c->cli_CommandFile)) && *n) { k_copy(t, (char *)n + 1, *n < 127 ? *n + 1 : 128); DeleteFile(t); *n = 0; }
    }
    c->cli_Background = DOSTRUE;
    if ((f = BADDR(c->cli_StandardInput))) f->fh_Pos = f->fh_End = 0;
    return 0;
}

/* ------------------------------------------------------------------ which one was it */

static const char *const TEMPLATE[] = { NULL, "", "NAME", "NAME", "NAME", "SIZE/N", "LABEL,BACK/S", "NAME,STRING/F", "NAME,STRING/F", "COMMAND/F",
    "NAME,FILE,REMOVE/S,ADD/S,REPLACE/S,PURE=FORCE/S,SYSTEM/S", "RC/N", "PROMPT", "PATH/M,ADD/S,SHOW/S,RESET/S,REMOVE/S,QUIET/S", "WINDOW,FROM",
    "NOT/S,WARN/S,ERROR/S,FAIL/S,,EQ/K,GT/K,GE/K,VAL/S,EXISTS/K", "NAME/A", "NAME/A", "/N/M", "RCLIM/N", "", NULL, "/M,NOLINE/S,FIRST/K/N,LEN/K/N,TO/K",
    "DIR", "PROMPT/A", "NAME,STRING/F" };

static LONG command(struct Cmd *b, LONG no)
{
    LONG *a = b->a, n; struct CommandLineInterface *cli = b->cli;
    switch (no) {
    case C_WHY: {
        char t[100]; LONG e = cli->cli_Result2;
        if (e && Fault(e, NULL, t, 100)) P("Last command failed because : %s\n", t); else PutStr("The last command did not set a return code\n");
        ERR(e); return 5; }
    case C_UNSETENV: return unset(b, LV_VAR, GVF_GLOBAL_ONLY);
    case C_UNSET: return unset(b, LV_VAR, GVF_LOCAL_ONLY);
    case C_UNALIAS: return unset(b, LV_ALIAS, GVF_LOCAL_ONLY);
    case C_SETENV: return setvar(b, LV_VAR, GVF_GLOBAL_ONLY);
    case C_SET: return setvar(b, LV_VAR, GVF_LOCAL_ONLY);
    case C_ALIAS: return setvar(b, LV_ALIAS, GVF_LOCAL_ONLY);
    case C_GETENV: return getvar(b, GVF_GLOBAL_ONLY);
    case C_GET: return getvar(b, GVF_LOCAL_ONLY);
    case C_STACK:
        if (!a[0]) { P("Current stack size is %ld bytes\n", cli->cli_DefaultStack << 2); return 0; }
        n = *(LONG *)a[0];
        if (n < 1600) { PutStr("Requested size too small\n"); return 10; }
        if ((ULONG)n > AvailMem(MEMF_LARGEST)) { PutStr("Requested size too large\n"); return 10; }
        cli->cli_DefaultStack = n >> 2; return 0;
    case C_SKIP: return scripted(b) ? skip(b) : 10;
    case C_IF: if (!scripted(b)) return 10; return !compare(b, a) != !a[0] ? 0 : skipif(b, 1);
    case C_ELSE: return scripted(b) ? skipif(b, 0) : 10;
    case C_RUN: return run(b);
    case C_RESIDENT: return resident(b);
    case C_QUIT: return quit(b);
    case C_PROMPT: SetPrompt(a[0] ? (char *)a[0] : "%N.%S> "); return 0;
    case C_PATH: return path(b);
    case C_NEWSHELL: return newshell(b);
    case C_FAULT: return fault(b);
    case C_FAILAT:
        if (!a[0]) { P("Fail limit: %ld\n", cli->cli_FailLevel); return 0; }
        n = *(LONG *)a[0];
        if (n < 1) { PutStr("Bad return code specified\n"); return 20; }
        cli->cli_FailLevel = n; return 0;
    case C_ENDCLI: return endcli(b);
    case C_ECHO: return echo(b);
    case C_CD: return cd(b);
    case C_ASK: return ask(b);
    }
    return 0;
}

STACK LONG k_command(LONG no, char *args)
{
    struct Cmd x, *b = &x; struct RDArgs *r = NULL; LONG rc, i;
    x.sys = *(struct ExecBase **)4; x.me = (struct Process *)FindTask(NULL);
    if (!(x.dos = (struct DosLibrary *)OpenLibrary("dos.library", 36))) return 20;
    x.cli = BADDR(x.me->pr_CLI); x.err = 0; x.args = args;
    for (i = 0; i < 10; i++) x.a[i] = 0;
    if (TEMPLATE[no] && !(r = ReadArgs(TEMPLATE[no], x.a, NULL)) && no != C_WHY && no != C_ENDCLI) {
        x.err = IoErr(); PrintFault(x.err, NULL);
        rc = no == C_CD || no == C_FAILAT ? 20 : 10;
        if (no == C_NEWSHELL) { PutStr("NewShell failed\n"); x.err = 0; }
        if (no == C_FAULT) x.err = 0;
    } else rc = command(b, no);
    if (r) FreeArgs(r);
    SetIoErr(x.err);
    { struct Library *d = (struct Library *)x.dos; CloseLibrary(d); }
    return rc;
}
