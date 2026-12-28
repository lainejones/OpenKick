/* SPDX-License-Identifier: MPL-2.0 */
/* wbapp STEP ...: a program with AppIcons, AppMenuItems and an AppWindow; what it is given goes to Test:app.txt. Steps, in this order: a number waits so many seconds;
 * i icon without a place, j icon at 500,60, k icon with a long name; m, n menu items; w window with AppWindow; I J K M N W take them away again; u writes Test:new.info and tells the Workbench,
 * d deletes Test:proj.info and tells it, U and D the same without telling it, c tells it about a changed icon; p and q save and delete an icon with icon.library and tell nobody; v tells it about icons that are as they were or not there, x that a drawer is gone; l stays 100 seconds. At the end everything is taken away */
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/icon.h>
#include <proto/intuition.h>
#include <proto/wb.h>
#include <workbench/workbench.h>
#include <workbench/startup.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
struct Library *WorkbenchBase, *IconBase; static struct MsgPort *port; static FILE *f; static APTR app[128]; static struct Window *win; static struct DiskObject *ob[128];
static void stamp(void) { struct DateStamp d; DateStamp(&d); fprintf(f, "%6ld ", d.ds_Minute % 60 * 3000 + d.ds_Tick); }
static void poll(void)
{
    struct AppMessage *m; int i; char n[256];
    while ((m = (struct AppMessage *)GetMsg(port))) {
        stamp(); fprintf(f, "message type %d id %ld user %lx args %ld list %d version %d class %d mouse %d,%d time %d len %d node %d reply %d reserved %lx %lx\n", m->am_Type, m->am_ID, m->am_UserData, m->am_NumArgs, m->am_ArgList != NULL, m->am_Version, m->am_Class, m->am_MouseX, m->am_MouseY, m->am_Seconds != 0,
            m->am_Message.mn_Length, m->am_Message.mn_Node.ln_Type, m->am_Message.mn_ReplyPort != NULL, m->am_Reserved[0], m->am_Reserved[1]);
        for (i = 0; i < m->am_NumArgs; i++) { strcpy(n, "(no lock)"); if (m->am_ArgList[i].wa_Lock) NameFromLock(m->am_ArgList[i].wa_Lock, n, 256); fprintf(f, "       arg %d '%s' '%s'\n", i, n, m->am_ArgList[i].wa_Name ? (char *)m->am_ArgList[i].wa_Name : "(null)"); }
        ReplyMsg((struct Message *)m); fflush(f);
    }
}
static void nap(int ticks) { while (ticks > 0) { poll(); Delay(5); ticks -= 5; } }
static void update(const char *name, int act) { BPTR l = Lock("Test:", ACCESS_READ); UpdateWorkbench((STRPTR)name, l, act); UnLock(l); }
static int file(const char *from, const char *to) { static char b[4096]; BPTR h = Open(from, MODE_OLDFILE); LONG n; if (!h) return 0; n = Read(h, b, 4096); Close(h); if (!(h = Open(to, MODE_NEWFILE))) return 0; Write(h, b, n); Close(h); return 1; }
static void step(int c)
{
    static const char *names[] = { "one", "at", "A quite long name for an icon" }; struct DiskObject *o;
    stamp();
    switch (c) {
    case 'i': case 'j': case 'k': o = ob[c] = GetDiskObject("Test:proj"); if (!o) o = ob[c] = GetDefDiskObject(WBTOOL); o->do_Type = 0; o->do_CurrentX = c == 'j' ? 500 : NO_ICON_POSITION; o->do_CurrentY = c == 'j' ? 60 : NO_ICON_POSITION;
        app[c] = AddAppIconA(c, 0x1230 + c, (STRPTR)names[c - 'i'], port, 0, o, NULL); fprintf(f, "%c: %s ioerr %ld\n", c, app[c] ? "yes" : "no", IoErr()); break;
    case 'm': case 'n': app[c] = AddAppMenuItemA(c, 0x4560 + c, (STRPTR)(c == 'm' ? "First item" : "Second, much longer item"), port, NULL); fprintf(f, "%c: %s\n", c, app[c] ? "yes" : "no"); break;
    case 'w': if ((win = OpenWindowTags(NULL, WA_Left, 400, WA_Top, 150, WA_Width, 200, WA_Height, 80, WA_Title, (ULONG)"App", WA_DragBar, TRUE, WA_PubScreenName, (ULONG)"Workbench", TAG_DONE))) app[c] = AddAppWindowA(c, 0x7890, win, port, NULL); fprintf(f, "w: %s\n", app[c] ? "yes" : "no"); break;
    case 'I': case 'J': case 'K': c += 32; fprintf(f, "remove icon: %d\n", RemoveAppIcon(app[c])); app[c] = NULL; FreeDiskObject(ob[c]); break;
    case 'M': case 'N': c += 32; fprintf(f, "remove item: %d\n", RemoveAppMenuItem(app[c])); app[c] = NULL; break;
    case 'W': fprintf(f, "remove window: %d\n", RemoveAppWindow(app['w'])); app['w'] = NULL; CloseWindow(win); break;
    case 'u': case 'U': fprintf(f, "new %d\n", file("Test:proj.info", "Test:new.info")); if (c == 'u') update("new", UPDATEWB_ObjectAdded); break;
    case 'd': case 'D': fprintf(f, "deleted %d\n", DeleteFile("Test:proj.info")); if (c == 'd') update("proj", UPDATEWB_ObjectRemoved); break;
    case 'c': if ((o = GetDiskObject("Test:proj"))) { o->do_CurrentX = 200; o->do_CurrentY = 60; fprintf(f, "changed %d\n", PutDiskObject("Test:proj", o)); FreeDiskObject(o); update("proj", UPDATEWB_ObjectAdded); } break;
    case 'p': if ((o = GetDiskObject("Test:proj"))) { o->do_CurrentX = 200; o->do_CurrentY = 60; fprintf(f, "put %d\n", PutDiskObject("Test:put", o)); FreeDiskObject(o); } break;
    case 'q': fprintf(f, "delete %d\n", DeleteDiskObject("Test:proj")); break;
    case 'v': update("proj", UPDATEWB_ObjectAdded); update("draw", UPDATEWB_ObjectAdded); update("nothere", UPDATEWB_ObjectAdded); update("nothere", UPDATEWB_ObjectRemoved); fprintf(f, "again\n"); break;
    case 'x': update("draw", UPDATEWB_ObjectRemoved); fprintf(f, "draw removed\n"); break;
    case 'l': fprintf(f, "stay\n"); nap(5000);
    }
    stamp(); fprintf(f, "step done\n"); fflush(f);
}
int main(int c, char **v)
{
    int i; if (!(f = fopen("Test:app.txt", "a"))) return 20; if (!(WorkbenchBase = OpenLibrary("workbench.library", 0)) || !(IconBase = OpenLibrary("icon.library", 0)) || !(port = CreateMsgPort())) return 20;
    for (i = 1; i < c; i++) { if (atoi(v[i])) nap(atoi(v[i]) * 50); else { char *p; for (p = v[i]; *p; p++) { step(*p); nap(10); } } }
    for (i = 'i'; i <= 'w'; i++) if (app[i]) step(i - 32);
    poll(); DeleteMsgPort(port); CloseLibrary(IconBase); CloseLibrary(WorkbenchBase); fprintf(f, "end\n"); fclose(f); return 0;
}
