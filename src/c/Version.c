/* SPDX-License-Identifier: MPL-2.0 */
#define EXTRA struct Library *locale; char *date;
#include "cmd.h"
#include <exec/resident.h>
#include <libraries/locale.h>
COMMAND("version", "NAME,VERSION/N,REVISION/N,FILE/S,FULL/S,UNIT/N,INTERNAL/S,RES/S")
enum { NAME, VERSION_, REVISION, FILE_, FULL, UNIT, INTERNAL, RES };
struct Ver { char name[108]; LONG ver, rev; char extra[24], date[20], rest[256]; };

static LONG digit(char c) { return c >= '0' && c <= '9'; }
static LONG number(char **p) { LONG n = 0; while (digit(**p)) n = (n << 3) + (n << 1) + *(*p)++ - '0'; return n; }
/* "name 12.34 (1.2.93) rest": the name ends at the first word that is a number, a dot and a number */
static void parse(struct Ver *v, char *s, LONG len)
{
    char *e = s, *p, *q, *t = v->name, *o; WORD n;
    while (len && *e && *e != '\n' && *e != '\r') { e++; len--; }
    while (s < e && *s == ' ') s++;
    for (p = s; p < e; p++) if (digit(*p) && (p == s || p[-1] == ' ')) { q = p; while (q < e && digit(*q)) q++; if (q + 1 < e && *q == '.' && digit(q[1])) break; }
    for (q = p; q > s && q[-1] == ' '; q--) ;
    for (n = 0; s < q && n < 107; n++) *t++ = *s++;
    *t = 0; v->ver = v->rev = -1; v->extra[0] = v->date[0] = v->rest[0] = 0;
    if (p >= e) return;
    v->ver = number(&p); p++; v->rev = number(&p);
    for (n = 0, o = v->extra; p < e && *p != ' ' && n < 23; n++) *o++ = *p++;
    *o = 0;
    while (p < e && *p == ' ') p++;
    if (p + 1 < e && *p == '(' && digit(p[1])) { for (p++, n = 0, o = v->date; p < e && *p != ')' && n < 19; n++) *o++ = *p++; *o = 0; if (p < e) p++; }
    while (p < e && *p == ' ') p++;
    for (n = 0, o = v->rest; p < e && n < 255; n++) *o++ = *p++;
    *o = 0;
}
/* looks for $VER: in the first 'len' of 'room' characters */
static LONG find(struct Ver *v, char *s, LONG len, LONG room)
{
    for (; len > 0 && room > 5; s++, len--, room--) if (*s == '$' && s[1] == 'V' && s[2] == 'E' && s[3] == 'R' && s[4] == ':') { parse(v, s + 5, room - 5); return 1; }
    return 0;
}
static void base(struct Cmd *b, struct Ver *v, struct Library *l, char *name)
{
    char *t = l->lib_IdString; WORD n; struct Resident *r;
    v->name[0] = v->extra[0] = v->date[0] = v->rest[0] = 0;
    if (t) parse(v, t, 200);
    if (!v->date[0] && (r = FindResident(name)) && r->rt_IdString) parse(v, r->rt_IdString, 200);       /* dos.library has its text only there */
    v->rest[0] = v->extra[0] = 0;
    for (t = l->lib_Node.ln_Name ? l->lib_Node.ln_Name : name, n = 0; *t && n < 107; n++) v->name[n] = *t++;
    v->name[n] = 0; v->ver = l->lib_Version; v->rev = l->lib_Revision;
}
static LONG resident(struct Cmd *b, struct Ver *v, char *name)
{
    struct Resident *r = FindResident(name);
    if (!r) return 0;
    parse(v, r->rt_IdString ? r->rt_IdString : "", 200);
    if (v->ver < 0) { v->ver = r->rt_Version; v->rev = 0; }
    if (!c_same(name, "shell")) { WORD n; for (n = 0; name[n] && n < 107; n++) v->name[n] = name[n]; v->name[n] = 0; }
    v->rest[0] = v->extra[0] = 0;
    return 1;
}
static LONG segments(struct Ver *v, BPTR seg) { for (; seg; seg = *(BPTR *)BADDR(seg)) { ULONG *p = BADDR(seg); if (find(v, (char *)(p + 1), p[-1] - 8, p[-1] - 8)) return 1; } return 0; }
/* a file: $VER:, or the text that a ROMTag points to, which has the name of the library in front of the number too. 0: none, -1: cannot be read */
static LONG file(struct Cmd *b, struct Ver *v, char *name)
{
    BPTR f = Open(name, MODE_OLDFILE), s; LONG n, keep = 0, ok = 0; char *t; ULONG magic = 0;
    if (!f) return -1;
    if (!(t = AllocVec(8192 + 512, MEMF_PUBLIC))) { Close(f); SetIoErr(ERROR_NO_FREE_STORE); return -1; }
    do {                                         /* the last 512 are looked at with what comes behind them */
        LONG i, last;
        if ((n = Read(f, t + keep, 8192)) < 0) break;
        n += keep; last = n - keep < 8192;
        if (!magic) magic = *(ULONG *)t;
        ok = find(v, t, last ? n : n - 512, n);
        if (ok || last) break;
        for (keep = 512, i = 0; i < keep; i++) t[i] = t[n - keep + i];
    } while (!CheckSignal(SIGBREAKF_CTRL_C));
    Close(f); FreeVec(t);
    if (!ok && magic == 0x3f3 && (s = LoadSeg(name))) {
        BPTR q;
        for (q = s; q && !ok; q = *(BPTR *)BADDR(q)) {
            ULONG *p = BADDR(q); UWORD *w = (UWORD *)(p + 1), *end = (UWORD *)((UBYTE *)p + p[-1] - 34);
            for (; w < end && !ok; w++) if (*w == RTC_MATCHWORD && ((struct Resident *)w)->rt_MatchTag == (struct Resident *)w) {
                struct Resident *r = (struct Resident *)w; char *id = r->rt_IdString;
                if (id) { parse(v, id, 200); v->rest[0] = 0; if (r->rt_Name) { WORD k; for (k = 0; r->rt_Name[k] && k < 107; k++) v->name[k] = r->rt_Name[k]; v->name[k] = 0; } if (v->ver < 0) { v->ver = r->rt_Version; v->rev = 0; } ok = 1; }
            }
        }
        UnLoadSeg(s);
    }
    return ok;
}
/* the date of a version text, day.month.year, the way this country writes it */
static void when(struct Cmd *b, char *s)
{
    char *p = s; LONG d = number(&p), m = 0, y = 0, f; struct Locale *l;
    if (*p == '.') { p++; m = number(&p); } if (*p == '.') { p++; y = number(&p); }
    if (y > 1999) y -= 2000; else if (y > 1899) y -= 1900;
    if (!d || !m || m > 12 || d > 31) { say("(%s)", s); return; }
    f = 'm';
    if ((b->locale = OpenLibrary("locale.library", 38))) {
        register struct Locale *r __asm("d0"); register struct Library *a6 __asm("a6") = b->locale; register char *a0 __asm("a0") = NULL;
        __asm volatile ("jsr a6@(-156:W)" : "=r"(r) : "r"(a6), "r"(a0) : "d1", "a1", "cc", "memory");
        l = r;
        if (l) { char *q = l->loc_ShortDateFormat; while (q && *q && *q != '%') q++; if (q && *q && (q[1] == 'd' || q[1] == 'e')) f = 'd';
            { register struct Locale *a0b __asm("a0") = l; register struct Library *a6b __asm("a6") = b->locale; __asm volatile ("jsr a6@(-42:W)" : : "r"(a6b), "r"(a0b) : "d0", "d1", "a1", "cc", "memory"); } }
        CloseLibrary(b->locale);
    }
    say(f == 'd' ? "(%02ld.%02ld.%02ld)" : "(%02ld/%02ld/%02ld)", f == 'd' ? d : m, f == 'd' ? m : d, y);
}
static LONG start(struct Cmd *b)
{
    struct Ver *v = AllocVec(sizeof *v, MEMF_PUBLIC); char *name = STR(NAME), *p; LONG ok = 0, rc = 0, n, path = 0; struct Library *l; struct Segment *s;
    if (!v) { SetIoErr(ERROR_NO_FREE_STORE); return fault(b, NULL); }
    if (!name) {
        say("Kickstart %ld.%ld", (LONG)SysBase->LibNode.lib_Version, (LONG)SysBase->SoftVer); v->ver = SysBase->LibNode.lib_Version; v->rev = SysBase->SoftVer;
        if ((l = OpenLibrary("version.library", 0))) { base(b, v, l, ""); CloseLibrary(l); say(", Workbench %ld.%ld", v->ver, v->rev); if (b->a[FULL] && v->date[0]) { PutStr(" "); when(b, v->date); } }
        PutStr("\n");
        goto check;
    }
    for (p = name; *p; p++) if (*p == ':' || *p == '/') path = 1;
    n = p - name;
#define ENDS(x) (n > sizeof x - 1 && c_same(name + n - sizeof x + 1, x))
    if (b->a[FILE_]) {
        char *t = v->rest; BPTR f = Lock(name, SHARED_LOCK);
        if (f && NameFromLock(f, t, 256)) { say("%s\n", t); UnLock(f); goto end; }
        UnLock(f); goto none;
    }
    if (n && name[n - 1] == ':') {
        struct DosList *d = LockDosList(LDF_DEVICES | LDF_READ); BPTR seg = 0; LONG there;
        name[n - 1] = 0; there = (d = FindDosEntry(d, name, LDF_DEVICES)) != NULL; if (d) seg = d->dol_misc.dol_handler.dol_SegList; name[n - 1] = ':';
        UnLockDosList(LDF_DEVICES | LDF_READ);
        if (!there) goto none;
        if (!(ok = segments(v, seg))) goto nothing;
        v->rest[0] = 0; goto print;
    }
    if (!path && !b->a[INTERNAL]) {
        Forbid();
        if ((l = (struct Library *)FindName(&SysBase->LibList, name)) || (l = (struct Library *)FindName(&SysBase->DeviceList, name)) || (l = (struct Library *)FindName(&SysBase->ResourceList, name))) l->lib_OpenCnt++;
        Permit();
        if (l) { if (FindName(&SysBase->ResourceList, name)) { l->lib_OpenCnt--; ok = resident(b, v, name); } if (!ok) base(b, v, l, name); if (l->lib_Node.ln_Type != NT_RESOURCE) l->lib_OpenCnt--; ok = 1; }
        if (!ok) ok = resident(b, v, name);
        if (!ok && ENDS(".library") && (l = OpenLibrary(name, 0))) { base(b, v, l, name); CloseLibrary(l); ok = 1; }
        if (!ok && ENDS(".device") && b->a[UNIT]) {
            struct MsgPort *q = CreateMsgPort(); struct IORequest *r = CreateIORequest(q, 256);
            if (r && !OpenDevice(name, NUM(UNIT), r, 0)) { base(b, v, (struct Library *)r->io_Device, name); CloseDevice(r); ok = 1; }
            DeleteIORequest(r); DeleteMsgPort(q);
        }
    }
    if (!ok && !path) {
        LONG kind = 0; BPTR seg = 0;
        Forbid(); if (!(s = FindSegment(name, NULL, FALSE))) s = FindSegment(name, NULL, TRUE); if (s) { kind = s->seg_UC; seg = s->seg_Seg; if (kind >= 0) s->seg_UC++; } Permit();
        if (s) { ok = kind < 0 ? resident(b, v, "shell") : segments(v, seg); if (kind >= 0) { Forbid(); s->seg_UC--; Permit(); } if (ok) goto print; }
    }
    if (!ok) {
        n = file(b, v, name);
        if (n < 0 && !path && ENDS(".device")) { char *t = v->rest, *f = "DEVS:"; while (*f) *t++ = *f++; for (f = name; (*t++ = *f++); ) ; n = file(b, v, v->rest); }
        if (n < 0) goto none;
        if (!n) goto nothing;
    }
print:
    PutStr(v->name);
    if (v->ver >= 0) { say(" %ld.%ld%s", v->ver, v->rev, v->extra); if (b->a[FULL] && v->date[0]) { PutStr(" "); when(b, v->date); } }
    PutStr("\n");
    if (b->a[FULL] && v->rest[0]) say("%s\n", v->rest);
check:
    if (b->a[VERSION_] && (v->ver < NUM(VERSION_) || (v->ver == NUM(VERSION_) && b->a[REVISION] && v->rev < NUM(REVISION)))) rc = 5;
    goto end;
nothing:
    say("Could not find version information for '%s'\n", name); rc = FAIL; goto end;
none:
    SetIoErr(ERROR_OBJECT_NOT_FOUND); rc = fault(b, NULL);
end:
    FreeVec(v);
    return rc;
}
