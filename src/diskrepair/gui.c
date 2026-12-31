/* SPDX-License-Identifier: MPL-2.0 */
/* The window of DiskRepair and DiskDefrag: GadTools, from 2.04 on, 640x200 is enough. Included by both; DiskDefrag defines PART.
 *
 * It opens when the program comes from Workbench or is started without arguments. The work is done by the same program, started once more as a command: what touches the disk is the same code with
 * and without the window, and its memory is given back by its end. Its output is a file handle of ours, whose packets come to tty; struct Show is what the two have in common besides. */
#include <exec/execbase.h>
#include <graphics/gfxbase.h>
#include <intuition/intuition.h>
#include <intuition/gadgetclass.h>
#include <libraries/asl.h>
#include <libraries/gadtools.h>
#include <workbench/startup.h>
#include <dos/dostags.h>
#include <proto/asl.h>
#include <proto/gadtools.h>
#include <proto/graphics.h>
#include <proto/intuition.h>

#ifdef PART
#define PROGRAM "DiskDefrag"
#else
#define PROGRAM "DiskRepair"
#endif
#define ABOUT (version + 6)

/* not left to the startup code: the commands run without them */
struct IntuitionBase *IntuitionBase = NULL; struct GfxBase *GfxBase = NULL; struct Library *GadToolsBase = NULL, *AslBase = NULL;
extern struct WBStartup *_WBenchMsg;

enum { G_DRIVES = 1, G_CHECK, G_WORK, G_BACK, G_COPY, G_STOP, G_UNDO, G_ASK, G_DELETED, G_DATA, G_LOG, G_COUNT };
static struct Screen *scr; static struct Window *win; static APTR vi; static struct TextAttr font; static struct TextFont *tf; static struct Gadget *glist, *g[G_COUNT];
static int fx, fy, gh, rowh, bar_y, columns, picked = -1, seenlines; static BOOL wdeleted, wdata;
static struct Drive { struct Node n; char name[34], volume[34], text[110]; } *drives; static int ndrives; static struct List dlist, logs; static int nlog; static BOOL loose;
static char self[300], chosen[34];
#ifndef PART
static char undodir[200] = "RAM:";
#endif
static struct MsgPort *tty; static BOOL running, halted; static struct Show shown;
#define DRIVES 60
#define LOGLINES 1500

static void initlist(struct List *l) { l->lh_Head = (struct Node *)&l->lh_Tail; l->lh_Tail = 0; l->lh_TailPred = (struct Node *)&l->lh_Head; }
static void set(int id, ULONG tag, ULONG value) { if (win && g[id]) GT_SetGadgetAttrs(g[id], win, 0, tag, value, TAG_END); }
static int ask(const char *text, const char *gads) { struct EasyStruct e = { sizeof(e), 0, (UBYTE *)PROGRAM, (UBYTE *)text, (UBYTE *)gads }; return EasyRequestArgs(win, &e, 0, 0); }

/* ---- the messages: the list is taken off once and put back when there is time (showlog) */
static void showlog(void) { if (loose && win) { loose = FALSE; GT_SetGadgetAttrs(g[G_LOG], win, 0, GTLV_Labels, (ULONG)&logs, GTLV_Top, nlog > seenlines ? nlog - seenlines : 0, TAG_END); } }
static void hidelog(void) { if (!loose) { loose = TRUE; set(G_LOG, GTLV_Labels, ~0UL); } }
static void clearlog(void) { struct Node *n; hidelog(); while ((n = RemHead(&logs))) FreeVec(n); nlog = 0; }
static void tell(const char *t)
{
    BOOL more = FALSE; hidelog();
    do {
        int n = strlen(t), w = columns < 30 ? 30 : columns, in = more ? 2 : 0; struct Node *l;
        if (n > w - in) { for (n = w - in; n > w / 2 && t[n] != ' '; n--); if (t[n] != ' ') n = w - in; }
        while (nlog >= LOGLINES || !(l = AllocVec(sizeof(*l) + in + n + 1, MEMF_ANY | MEMF_CLEAR))) { if (!(l = RemHead(&logs))) return; FreeVec(l); nlog--; }
        l->ln_Name = (char *)(l + 1); memcpy(l->ln_Name, "  ", in); memcpy(l->ln_Name + in, t, n); AddTail(&logs, l); nlog++;
        for (t += n; *t == ' '; t++); more = TRUE;
    } while (*t);
}

/* ---- the drives */
static void fstype(ULONG t, char *to)
{
    char c[4]; int i; for (i = 0; i < 4; i++) c[i] = t >> (24 - 8 * i);
    if (t >> 8 == 0x444f53) sprintf(to, "%s DOS\\%lu", c[3] & 1 ? "FFS" : "OFS", t & 255);
    else if (t >> 8 == 0x504653 || t >> 8 == 0x504453 || t == 0x6d754146 || t == 0x6d755046) strcpy(to, "PFS3");
    else if (t >> 8 == 0x534653) strcpy(to, "SFS");
    else for (i = 0; i < 4; i++) { if (c[i] >= ' ' && c[i] < 127) *to++ = c[i]; else to += sprintf(to, "\\%lu", (ULONG)(UBYTE)c[i]); *to = 0; }
}
static void cname(char *to, BSTR b) { UBYTE *s = BADDR(b); int n = s ? *s : 0; if (n > 31) n = 31; if (n) memcpy(to, s + 1, n); to[n] = 0; }
static void finddrives(void)
{
    struct DosList *dl; struct Drive *d, t; int i, j; set(G_DRIVES, GTLV_Labels, ~0UL); initlist(&dlist); ndrives = 0;
    dl = LockDosList(LDF_DEVICES | LDF_VOLUMES | LDF_READ);
    while ((dl = NextDosEntry(dl, LDF_DEVICES)) && ndrives < DRIVES) {
        struct DeviceNode *n = (struct DeviceNode *)dl; struct FileSysStartupMsg *m = BADDR(n->dn_Startup); struct DosEnvec *e; UBYTE *s; ULONG type; char kind[24], size[24], dev[64]; unsigned long long k; struct DosList *v;
        if ((ULONG)n->dn_Startup < 64 || !TypeOfMem(m) || !(e = BADDR(m->fssm_Environ)) || !TypeOfMem(e) || !(s = BADDR(m->fssm_Device)) || !TypeOfMem(s) || !drivername(s, dev) || e->de_TableSize < DE_UPPERCYL || e->de_TableSize > 64) continue;
        type = e->de_TableSize >= DE_DOSTYPE ? e->de_DosType : 0x444f5300; if (type >> 8 == 0x4d5344 || type >> 16 == 0x4344 || type >> 8 == 0x333134) continue;       /* MSD, CD, a network share ("314"): not ours */
        d = &drives[ndrives]; cname(d->name, n->dn_Name); strcat(d->name, ":"); d->volume[0] = 0;
        if (n->dn_Task) {
            v = LockDosList(LDF_VOLUMES | LDF_READ); while ((v = NextDosEntry(v, LDF_VOLUMES)) && v->dol_Task != n->dn_Task);
            if (v) { cname(d->volume, v->dol_Name); if (v->dol_misc.dol_volume.dol_DiskType) type = v->dol_misc.dol_volume.dol_DiskType; } UnLockDosList(LDF_VOLUMES | LDF_READ);
        }
        fstype(type, kind); if (!d->volume[0] && type == 0x444f5300) *kind = 0;       /* what the drive says when there is no disk */
        k = (unsigned long long)e->de_Surfaces * e->de_BlocksPerTrack * (e->de_HighCyl - e->de_LowCyl + 1) * e->de_SizeBlock / 256;
        if (k < 10240) sprintf(size, "%lu KB", (ULONG)k); else if (k >> 10 < 10240) sprintf(size, "%lu MB", (ULONG)(k >> 10)); else sprintf(size, "%lu GB", (ULONG)(k >> 20));
        sprintf(d->text, "%-10s %-31s %-9s %9s", d->name, d->volume[0] ? d->volume : n->dn_Task ? "(no disk, or not readable)" : "(not in use yet)", kind, size); ndrives++;
    }
    UnLockDosList(LDF_DEVICES | LDF_VOLUMES | LDF_READ);
    for (i = 1; i < ndrives; i++) { t = drives[i]; for (j = i; j && strcmp(drives[j - 1].name, t.name) > 0; j--) drives[j] = drives[j - 1]; drives[j] = t; }
    for (picked = -1, i = 0; i < ndrives; i++) { drives[i].n.ln_Name = drives[i].text; AddTail(&dlist, &drives[i].n); if (!strcmp(drives[i].name, chosen)) picked = i; }
    if (win) GT_SetGadgetAttrs(g[G_DRIVES], win, 0, GTLV_Labels, (ULONG)&dlist, GTLV_Selected, picked, TAG_END);
}

/* ---- the window */
static void put_(const char *t, ULONG at)    /* the line with the bar; at: 0 to 100 */
{
    struct RastPort *rp = win->RPort; int x = win->BorderLeft + 4, w = win->Width - win->BorderLeft - win->BorderRight - 8, h = fy + 4, n = strlen(t), in = (w - 4) * at / 100;
    if (n > (w - 12) / fx) n = (w - 12) / fx; DrawBevelBox(rp, x, bar_y, w, h, GT_VisualInfo, (ULONG)vi, GTBB_Recessed, TRUE, TAG_END);
    SetAPen(rp, 3); if (in) RectFill(rp, x + 2, bar_y + 1, x + 1 + in, bar_y + h - 2); SetAPen(rp, 0); if (in < w - 4) RectFill(rp, x + 2 + in, bar_y + 1, x + w - 3, bar_y + h - 2);
    SetAPen(rp, 1); SetDrMd(rp, JAM1); SetFont(rp, tf); Move(rp, x + 6, bar_y + 2 + tf->tf_Baseline); Text(rp, (STRPTR)t, n);
}
static void bar(void)
{
    static char t[100]; ULONG p = 0;
    if (!running) strcpy(t, halted ? "Stopped: see the text below." : shown.said ? shown.rc == 0 ? "Done." : shown.rc < 10 ? "Done: see the text below." : "Not done: see the text below." : "Choose a drive.");
    else if (shown.percent) sprintf(t, "%s   %lu %%", chosen, p = shown.percent - 1);
    else sprintf(t, "%s   working: %lu MB read", chosen, shown.blocks >> 11);
    put_(t, p);
}
static struct Gadget *gad(struct Gadget *last, int id, int kind, int x, int y, int w, int h, const char *text, ULONG place, ULONG tag, ULONG value, ULONG tag2, ULONG value2)
{
    struct NewGadget n; memset(&n, 0, sizeof(n)); n.ng_LeftEdge = x; n.ng_TopEdge = y; n.ng_Width = w; n.ng_Height = h; n.ng_GadgetText = (UBYTE *)text; n.ng_TextAttr = &font; n.ng_GadgetID = id; n.ng_Flags = place; n.ng_VisualInfo = vi;
    return g[id] = CreateGadget(kind, last, &n, GT_Underscore, '_', tag, value, tag2, value2, TAG_END);
}
#define OFF(x) GA_Disabled, (x) ? TRUE : FALSE
static BOOL gadgets(int left, int top, int w, int h)
{
    struct Gadget *l; int y = top + 2, x = left + 4, rows = h > 30 * fy ? 8 : 5, bw; memset(g, 0, sizeof(g)); glist = 0; w -= 8; if (!(l = CreateContext(&glist))) return FALSE;
    columns = (w - 26) / fx; if (rows > ndrives && ndrives > 3) rows = ndrives;
    if (IntuitionBase->LibNode.lib_Version < 39) rows++;
    l = gad(l, G_DRIVES, LISTVIEW_KIND, x, y, w, rows * fy + 4, 0, 0, GTLV_Labels, (ULONG)&dlist, GTLV_ShowSelected, 0); y += rows * fy + 6;
#ifdef PART
    bw = (w - 8) / 3;
    l = gad(l, G_CHECK, BUTTON_KIND, x, y, bw, gh, "_Look", PLACETEXT_IN, OFF(running), TAG_IGNORE, 0); l = gad(l, G_WORK, BUTTON_KIND, x + bw + 4, y, bw, gh, "_Defragment...", PLACETEXT_IN, OFF(running), TAG_IGNORE, 0);
    l = gad(l, G_STOP, BUTTON_KIND, x + w - bw, y, bw, gh, "_Stop", PLACETEXT_IN, OFF(!running), TAG_IGNORE, 0); y += rowh;
#else
    bw = (w - 16) / 5;
    l = gad(l, G_CHECK, BUTTON_KIND, x, y, bw, gh, "_Check", PLACETEXT_IN, OFF(running), TAG_IGNORE, 0); l = gad(l, G_WORK, BUTTON_KIND, x + bw + 4, y, bw, gh, "_Repair...", PLACETEXT_IN, OFF(running), TAG_IGNORE, 0);
    l = gad(l, G_BACK, BUTTON_KIND, x + 2 * (bw + 4), y, bw, gh, "_Undo...", PLACETEXT_IN, OFF(running), TAG_IGNORE, 0); l = gad(l, G_COPY, BUTTON_KIND, x + 3 * (bw + 4), y, bw, gh, "Copy _files...", PLACETEXT_IN, OFF(running), TAG_IGNORE, 0);
    l = gad(l, G_STOP, BUTTON_KIND, x + w - bw, y, bw, gh, "_Stop", PLACETEXT_IN, OFF(!running), TAG_IGNORE, 0); y += rowh;
    { int a = 14 * fx, c = 26 + 6, d = 14 * fx, e = 9 * fx, s = w - a - 3 * fx - 8 - 2 * c - d - e - 12;
      l = gad(l, G_UNDO, STRING_KIND, x + a, y, s, gh, "Undo files in", PLACETEXT_LEFT, GTST_String, (ULONG)undodir, GTST_MaxChars, sizeof(undodir) - 1); l = gad(l, G_ASK, BUTTON_KIND, x + a + s, y, 3 * fx, gh, "?", PLACETEXT_IN, OFF(running), TAG_IGNORE, 0);
      l = gad(l, G_DELETED, CHECKBOX_KIND, x + a + s + 3 * fx + 8, y + (gh - 11) / 2, 26, 11, "Deleted too", PLACETEXT_RIGHT, GTCB_Checked, wdeleted, OFF(running));
      l = gad(l, G_DATA, CHECKBOX_KIND, x + w - e - 26, y + (gh - 11) / 2, 26, 11, "Read all", PLACETEXT_RIGHT, GTCB_Checked, wdata, OFF(running)); y += rowh; }
#endif
    bar_y = y; y += fy + 7; h = top + h - y - 2; seenlines = (h - 4) / fy;
    l = gad(l, G_LOG, LISTVIEW_KIND, x, y, w, h, 0, 0, GTLV_ReadOnly, TRUE, GTLV_Labels, (ULONG)&logs); loose = FALSE;
    return l != 0;
}
static BOOL rebuild(void)       /* at the beginning, after a change of size, and when other gadgets shall be clickable */
{
    if (glist) { RemoveGList(win, glist, -1); FreeGadgets(glist); glist = 0; }
    SetAPen(win->RPort, 0); RectFill(win->RPort, win->BorderLeft, win->BorderTop, win->Width - win->BorderRight - 1, win->Height - win->BorderBottom - 1); RefreshWindowFrame(win);
    if (!gadgets(win->BorderLeft, win->BorderTop, win->Width - win->BorderLeft - win->BorderRight, win->Height - win->BorderTop - win->BorderBottom)) { memset(g, 0, sizeof(g)); FreeGadgets(glist); glist = 0; return FALSE; }
    AddGList(win, glist, ~0, -1, 0); RefreshGList(glist, win, 0, -1); GT_RefreshWindow(win, 0); loose = TRUE; showlog(); set(G_DRIVES, GTLV_Selected, picked); bar(); return TRUE;
}
static void able(void)
{
    int i; for (i = G_CHECK; i < G_LOG; i++) if (g[i] && i != G_UNDO) set(i, GA_Disabled, i == G_STOP ? !running : running);
}

/* ---- the command */
static char cmd[1000];
static void addword(const char *key, const char *s)        /* KEY="..."; in quotes * is a sign of its own */
{
    char *p = cmd + strlen(cmd); *p++ = ' '; while (*key) *p++ = *key++; *p++ = '"'; for (; *s && p < cmd + sizeof(cmd) - 4; s++) { if (*s == '*' || *s == '"') *p++ = '*'; *p++ = *s; } *p++ = '"'; *p = 0;
}
static void begin(void) { cmd[0] = 0; addword("", self); memmove(cmd, cmd + 1, strlen(cmd)); addword("", chosen); }
static void go(void)
{
    BPTR in = Open("NIL:", MODE_OLDFILE), out = 0; struct FileHandle *f = AllocDosObject(DOS_FILEHANDLE, 0); LONG e;
    memset(&shown, 0, sizeof(shown)); shown.magic = SHOWN; shown.said = TRUE; shown.rc = 20; halted = FALSE; clearlog();
    if (f && in) {
        f->fh_Type = tty; f->fh_Port = tty; f->fh_Arg2 = (LONG)&shown; out = MKBADDR(f);            /* fh_Port: as a console, so that every line comes at once */
        running = TRUE; e = SystemTags(cmd, SYS_Input, in, SYS_Output, out, SYS_Asynch, TRUE, SYS_UserShell, TRUE, NP_StackSize, 32000, TAG_END); if (e != -1) { able(); bar(); return; }
        f->fh_Type = 0; f->fh_Port = 0; Close(out); f = 0; running = FALSE;
    }
    if (in) Close(in); if (f) FreeDosObject(DOS_FILEHANDLE, f); tell("The command cannot be started"); bar();
}
static void output(void)        /* what the command writes; its end is the end of its output */
{
    static char l[400]; static int n; struct Message *m;
    while ((m = GetMsg(tty))) {
        struct DosPacket *p = (struct DosPacket *)m->mn_Node.ln_Name; LONG r = DOSFALSE, e = ERROR_ACTION_NOT_KNOWN, i; struct MsgPort *to = p->dp_Port;
        if (p->dp_Type == ACTION_WRITE) {
            char *s = (char *)p->dp_Arg2; r = p->dp_Arg3; e = 0;
            for (i = 0; i < r; i++) if (s[i] == '\r') n = 0; else if (s[i] == '\n' || n == sizeof(l) - 1) { l[n] = 0; if (n) tell(l); n = 0; if (s[i] != '\n') l[n++] = s[i]; } else l[n++] = s[i];
        } else if (p->dp_Type == ACTION_END) { r = DOSTRUE; e = 0; if (n) { l[n] = 0; tell(l); n = 0; } running = FALSE; }
        else if (p->dp_Type == ACTION_READ) r = e = 0;
        p->dp_Res1 = r; p->dp_Res2 = e; p->dp_Port = tty; PutMsg(to, p->dp_Link);
        if (!running) { if (!shown.ended) tell("The command did not come to its end"); finddrives(); able(); showlog(); bar(); return; }
    }
}
static void stopit(void) { halted = running; Forbid(); if (running && shown.task) Signal(shown.task, SIGBREAKF_CTRL_C); Permit(); }
static BOOL chose(void)
{
    if (picked < 0) { ask("Choose a drive in the list first.", "OK"); return FALSE; }
    strcpy(chosen, drives[picked].name); return TRUE;
}
#ifndef PART
static BOOL askfile(const char *title, char *path, int size, BOOL drawer)        /* path: where it begins, and the answer */
{
    struct FileRequester *f; struct Requester block; BOOL ok = FALSE;
    if (!AslBase && !(AslBase = OpenLibrary("asl.library", 37))) { ask("There is no asl.library.", "OK"); return FALSE; }
    InitRequester(&block); Request(&block, win);
    if ((f = AllocAslRequestTags(ASL_FileRequest, ASLFR_Window, (ULONG)win, ASLFR_TitleText, (ULONG)title, ASLFR_InitialDrawer, (ULONG)path, ASLFR_DrawersOnly, drawer, ASLFR_InitialPattern, (ULONG)"#?.undo", ASLFR_DoPatterns, !drawer, TAG_END))) {
        if (AslRequest(f, 0) && strlen(f->fr_Drawer) < size) { strcpy(path, f->fr_Drawer); ok = drawer || f->fr_File[0] && AddPart(path, f->fr_File, size); } FreeAslRequest(f);
    }
    EndRequest(&block, win); return ok;
}
static void takedir(void) { if (g[G_UNDO]) strcpy(undodir, ((struct StringInfo *)g[G_UNDO]->SpecialInfo)->Buffer); }
#endif
static void act(int id)
{
    static char t[900];
#ifndef PART
    static char path[260];
#endif
    if (running) { if (id == G_STOP) stopit(); return; }
#ifdef PART
    if (id != G_CHECK && id != G_WORK || !chose()) return;
    begin(); if (id == G_WORK) {
        sprintf(t, "Defragment %s %s?\n\nClose everything that is open on it first, and make a\nbackup of what matters. It can take from minutes to hours.\n\nYou can stop at any time. If the power fails, nothing is\nlost: do not format the disk, but begin here again.\n\nOn PFS3 disks, deleted files can no longer be undeleted.", chosen, drives[picked].volume);
        if (!ask(t, "Defragment|Cancel")) return; strcat(cmd, " START");
    }
#else
    if (id == G_ASK) { takedir(); strcpy(path, undodir); if (askfile("Drawer for the undo files", path, sizeof(undodir) - 1, TRUE)) { strcpy(undodir, path); set(G_UNDO, GTST_String, (ULONG)undodir); } return; }
    if (id != G_CHECK && id != G_WORK && id != G_BACK && id != G_COPY || !chose()) return;
    takedir(); begin();
    if (id == G_WORK) {
        int i; BPTR l; char n[40]; for (i = 1; i < 1000; i++) { strcpy(path, undodir); sprintf(n, "%.24s", chosen); n[strlen(n) - 1] = 0; sprintf(n + strlen(n), "-%ld.undo", (long)i); if (!AddPart(path, n, sizeof(path))) return; if (!(l = Lock(path, ACCESS_READ))) break; UnLock(l); }
        sprintf(t, "Repair %s %s?\n\nClose everything that is open on it first. The disk is changed\nonly if everything can be repaired. Before that, its old\nblocks are saved to\n%s\nand \"Undo...\" brings them back.%s", chosen, drives[picked].volume, path,
            !strnicmp(undodir, "RAM:", 4) ? "\n\nRAM: is empty after a reset. A drawer on another disk is safer." : "");
        if (!ask(t, "Repair|Cancel")) return; strcat(cmd, " REPAIR"); addword("UNDO=", path);
    }
    if (id == G_BACK) {
        strcpy(path, undodir); if (!askfile("Undo file", path, sizeof(path), FALSE)) return;
        sprintf(t, "Take the repair of %s back with\n%s?", chosen, path); if (!ask(t, "Take back|Cancel")) return; addword("RESTORE=", path);
    }
    if (id == G_COPY) { path[0] = 0; if (!askfile("Drawer for the copies, on another disk", path, sizeof(path), TRUE)) return; addword("COPY=", path); }
    if (wdeleted && id != G_BACK) strcat(cmd, " DELETED"); if (wdata && id != G_BACK) strcat(cmd, " DATA");
#endif
    go();
}
static void whoami(void)
{
    BPTR dir = _WBenchMsg ? _WBenchMsg->sm_ArgList->wa_Lock : GetProgramDir(); char n[110];
    if (_WBenchMsg) strcpy(n, _WBenchMsg->sm_ArgList->wa_Name); else if (!GetProgramName(n, sizeof(n))) strcpy(n, PROGRAM);
    if (!dir || !NameFromLock(dir, self, sizeof(self)) || !AddPart(self, FilePart(n), sizeof(self))) strcpy(self, n);
}
static BOOL openit(void)
{
    struct TextFont *d; int w, h, top, tries;
    if (!(IntuitionBase = (struct IntuitionBase *)OpenLibrary("intuition.library", 37)) || !(GfxBase = (struct GfxBase *)OpenLibrary("graphics.library", 37)) || !(GadToolsBase = OpenLibrary("gadtools.library", 37))) return FALSE;
    if (!(tty = CreateMsgPort()) || !(drives = AllocVec(DRIVES * sizeof(*drives), MEMF_ANY | MEMF_CLEAR)) || !(scr = LockPubScreen(0)) || !(vi = GetVisualInfo(scr, TAG_END))) return FALSE;
    initlist(&logs); initlist(&dlist); d = GfxBase->DefaultFont;
    for (tries = 0; tries < 2; tries++) {
        if (tries) { font.ta_Name = (STRPTR)"topaz.font"; font.ta_YSize = 8; } else { font.ta_Name = (STRPTR)d->tf_Message.mn_Node.ln_Name; font.ta_YSize = d->tf_YSize; }
        if (!(tf = OpenFont(&font))) continue; fx = tf->tf_XSize; fy = tf->tf_YSize; gh = fy + 6; rowh = gh + 3;
        if (tries || 78 * fx <= scr->Width && 22 * fy + 40 <= scr->Height) break; CloseFont(tf); tf = 0;
    }
    if (!tf) return FALSE; whoami(); finddrives();
    top = scr->BarHeight + 1; w = 78 * fx + 30; if (w > scr->Width) w = scr->Width; h = 34 * fy + 40; if (h > scr->Height - top) h = scr->Height - top;
    if (!(win = OpenWindowTags(0, WA_PubScreen, (ULONG)scr, WA_Left, (scr->Width - w) / 2, WA_Top, top + (scr->Height - top - h) / 2, WA_Width, w, WA_Height, h, WA_MinWidth, 74 * fx < w ? 74 * fx : w, WA_MinHeight, 22 * fy + 20 < h ? 22 * fy + 20 : h, WA_MaxWidth, ~0, WA_MaxHeight, ~0,
        WA_Title, (ULONG)ABOUT, WA_DragBar, TRUE, WA_DepthGadget, TRUE, WA_CloseGadget, TRUE, WA_SizeGadget, TRUE, WA_SizeBBottom, TRUE, WA_Activate, TRUE, WA_SmartRefresh, TRUE,
        WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_REFRESHWINDOW | IDCMP_NEWSIZE | IDCMP_VANILLAKEY | IDCMP_INTUITICKS | IDCMP_DISKINSERTED | IDCMP_DISKREMOVED | LISTVIEWIDCMP | BUTTONIDCMP | STRINGIDCMP | CHECKBOXIDCMP, TAG_END))) return FALSE;
    return rebuild();
}
static int window(void)
{
    BOOL end = FALSE, ending = FALSE; ULONG sig; int ticks = 0; struct IntuiMessage *m; struct Node *n; int rc = 20;
    if (!openit()) goto done; rc = 0;
    while (!end) {
        sig = Wait(1UL << win->UserPort->mp_SigBit | 1UL << tty->mp_SigBit | SIGBREAKF_CTRL_C); if (sig & SIGBREAKF_CTRL_C) { ending = TRUE; stopit(); }
        output();
        while ((m = GT_GetIMsg(win->UserPort))) {
            ULONG c = m->Class; UWORD code = m->Code; struct Gadget *a = m->IAddress; GT_ReplyIMsg(m);
            if (c == IDCMP_REFRESHWINDOW) { GT_BeginRefresh(win); GT_EndRefresh(win, TRUE); bar(); }
            if (c == IDCMP_NEWSIZE && !rebuild()) { ending = TRUE; stopit(); break; }
            if (c == IDCMP_INTUITICKS) { showlog(); if (running && ++ticks % 5 == 0) bar(); }
            if ((c == IDCMP_DISKINSERTED || c == IDCMP_DISKREMOVED) && !running) finddrives();
            if (c == IDCMP_CLOSEWINDOW) { if (!running) ending = TRUE; else if (ask("It is still at work. Stop it and close the window?", "Stop|Go on")) { ending = TRUE; stopit(); } }
            if (c == IDCMP_VANILLAKEY) {
                code |= 32;
#ifdef PART
                act(code == 'l' ? G_CHECK : code == 'd' ? G_WORK : code == 's' ? G_STOP : 0);
#else
                act(code == 'c' ? G_CHECK : code == 'r' ? G_WORK : code == 'u' ? G_BACK : code == 'f' ? G_COPY : code == 's' ? G_STOP : 0);
#endif
            }
            if (c == IDCMP_GADGETUP) {
                if (a->GadgetID == G_DRIVES) { if (running) set(G_DRIVES, GTLV_Selected, picked); else if (code < ndrives) picked = code, strcpy(chosen, drives[code].name); }
                else if (a->GadgetID == G_DELETED) wdeleted = (a->Flags & GFLG_SELECTED) != 0; else if (a->GadgetID == G_DATA) wdata = (a->Flags & GFLG_SELECTED) != 0; else act(a->GadgetID);
            }
        }
        end = ending && !running;       /* the command writes to our port, so it has to end first */
    }
done:
    if (rc) { static struct EasyStruct e = { sizeof(e), 0, (UBYTE *)PROGRAM, (UBYTE *)"The window does not open.", (UBYTE *)"OK" }; if (IntuitionBase && _WBenchMsg) EasyRequestArgs(0, &e, 0, 0); else if (!_WBenchMsg) printf("The window does not open. In a shell: " PROGRAM " DRIVE:, or " PROGRAM " ? for all arguments\n"); }
    if (win) { if (glist) { RemoveGList(win, glist, -1); } CloseWindow(win); } if (glist) FreeGadgets(glist); if (vi) FreeVisualInfo(vi); if (scr) UnlockPubScreen(0, scr); if (tf) CloseFont(tf);
    if (tty) { while ((n = RemHead(&logs))) FreeVec(n); DeleteMsgPort(tty); } FreeVec(drives);
    if (AslBase) CloseLibrary(AslBase); if (GadToolsBase) CloseLibrary(GadToolsBase); if (GfxBase) CloseLibrary((struct Library *)GfxBase); if (IntuitionBase) CloseLibrary((struct Library *)IntuitionBase);
    return rc;
}

static int work(void);
static int program(void)
{
    struct FileHandle *f; int rc; char *s = 0;
    if (!_WBenchMsg) for (s = (char *)GetArgStr(); s && (*s == ' ' || *s == '\t' || *s == '\n'); s++);
    if (_WBenchMsg || s && !*s) return window();
    if ((f = BADDR(Output())) && f->fh_Arg2 && !(f->fh_Arg2 & 1) && TypeOfMem((APTR)f->fh_Arg2) && ((struct Show *)f->fh_Arg2)->magic == SHOWN) { show = (struct Show *)f->fh_Arg2; show->task = FindTask(0); }
    rc = work(); fflush(stdout); Forbid(); show->rc = rc; show->ended = TRUE; show->task = 0; Permit(); return show == &alone ? rc : 0;       /* the shell would say "failed" */
}

/* A stack of our own if the one we got is too small: a shell gives 4096 as a rule. (The C library's __stack does nothing unless its __stkinit is linked in, and that one fails under vamos,
 * which has no bounds in the task; there vamos -s says how much.) No exit() anywhere in the program: it would leave with the wrong stack. onown() has nothing else in it: gcc clears arguments from the stack late */
#define STACK 32000
static struct StackSwapStruct newstack; static int ownrc;
static __attribute__((noinline, noclone)) void onown(void) { StackSwap(&newstack); ownrc = program(); StackSwap(&newstack); }
int main(void)
{
    struct Task *me = FindTask(0); APTR s;
    if (!me->tc_SPUpper || (UBYTE *)me->tc_SPUpper - (UBYTE *)me->tc_SPLower >= STACK) return program();
    if (!(s = AllocMem(STACK, MEMF_PUBLIC))) { if (!_WBenchMsg) printf("Not enough memory\n"); return 20; }
    newstack.stk_Lower = s; newstack.stk_Upper = (ULONG)s + STACK; newstack.stk_Pointer = (APTR)((ULONG)s + STACK); onown(); FreeMem(s, STACK); return ownrc;
}
