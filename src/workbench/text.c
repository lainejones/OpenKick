/* SPDX-License-Identifier: MPL-2.0 */
/* workbench.library: all it says, by number. The numbers are those of sys/workbench.catalog, so the language files that are there fit (tests/wbtext.c lists what a library gives for them) */
#include "workbench.h"
#include <libraries/locale.h>
#define LOCALE_BASE_NAME wb->loc
#include <inline/locale.h>
#define Z "\0"
#define LAST 179
/* one after the other; empty ones are numbers nobody uses here */
static const char english[] =
    "This drawer is not really a directory" Z "Cannot rename this disk" Z "This drawer does not have a parent to open" Z "Icons cannot be moved into this window" Z "'%s' cannot be moved out of its window" Z
    "Cannot copy '%s' to itself" Z "Cannot diskcopy, source disk is not a DOS disk" Z "Info failed." Z Z "Ran out of memory.  Please free some and try again." Z
/* 10 */ "The icon(s) have no default tool" Z "Cannot launch this program" Z "Not enough memory to run '%s'" Z "Unable to open your tool '%s'" Z "This drawer cannot be opened" Z
    "Error while %s: (%ld) %s" Z "examining drawer" Z "accessing %s" Z "opening %s" Z "reading" Z
/* 20 */ "writing" Z "moving %s" Z "removing %s" Z "examining %s" Z "writing %s" Z "creating %s" Z "Amiga Workbench  %lD graphics mem  %lD other mem" Z "version" Z "Retry" Z "Cancel" Z
/* 30 */ "Ok" Z "Save" Z "Ok|Cancel" Z "Retry|Cancel" Z "Remove|Cancel" Z "Replace|Replace All|Cancel" Z "Information" Z "Script" Z "Pure" Z "Archived" Z
/* 40 */ "Deletable" Z "Readable" Z "Writable" Z "Executable" Z "Stack:" Z "Volume:" Z "Blocks:" Z "Used:" Z "Free:" Z "Block size:" Z
/* 50 */ "Bytes:" Z "Last Changed:" Z "Created:" Z "Comment:" Z "Default Tool:" Z "Tool Types:" Z "Volume is" Z "Read Only" Z "Validating" Z "Read/Write" Z
/* 60 */ "???" Z "New" Z "Del" Z "Volume" Z "Drawer" Z "Tool" Z "Project" Z "Trashcan" Z "    Drawer" Z Z
/* 70: from here on the menus, each with its key behind it */ Z "Workbench" Z Z "Backdrop" Z "B" Z "Execute Command..." Z "E" Z "Redraw All" Z Z "Update All" Z
/* 80 */ Z "Last Message" Z Z "About..." Z "?" Z "Quit..." Z "Q" Z "Window" Z Z "New Drawer" Z
/* 90 */ "N" Z "Open Parent" Z Z "Close" Z "K" Z "Update" Z Z "Select Contents" Z "A" Z "Clean Up" Z
/* 100 */ "." Z "Snapshot" Z Z "Show" Z Z "View By" Z Z "Icons" Z Z "Open" Z
/* 110 */ "O" Z "Copy" Z "C" Z "Rename..." Z "R" Z "Information..." Z "I" Z "Snapshot" Z "S" Z "UnSnapshot" Z
/* 120 */ "U" Z "Leave Out" Z "L" Z "Put Away" Z "P" Z Z Z "Delete..." Z Z "Format Disk..." Z
/* 130 */ Z "Empty Trash" Z Z "Tools" Z Z "ResetWB" Z Z "Window" Z Z "All" Z
/* 140 */ Z "Icon" Z Z "Name" Z Z "Date" Z Z "Size" Z Z "Only Icons" Z
/* 150 */ Z "All Files" Z Z "Warning: you cannot get back\nwhat you delete!  Ok to delete:\n\n%lD file(s) and\n%lD drawer(s) (and their contents)?" Z "Do you really want\nto quit workbench?" Z
    "Unnamed" Z "  %ld%% full, %lD%lc free, %lD%lc in use" Z "Enter a new name for '%s'." Z "Rename" Z "New Name:" Z
/* 160 */ "Rename failed." Z "Enter Command Arguments:" Z "Enter Command and its Arguments:" Z "Execute Failed" Z "Output Window" Z "Command:" Z "Execute a File" Z
    "Cannot Quit yet, there are %lD WB launched program(s)" Z "Cannot Quit yet, open count = %lD" Z "Cannot 'Leave Out' this icon" Z
/* 170 */ "Cannot 'Put Away' this icon" Z "Disk is busy, cannot format" Z "This icon has already been left out" Z "Cannot rename a left out icon" Z "Icon '%s' cannot be deleted" Z
    "Attempting to load program '%s'..." Z "Program '%s'\nhas not yet returned.\nShould I wait some more?" Z "Error while copying '%s'\n%s%s" Z "\n\nRemove incomplete object?" Z "Cannot copy '%s'";

static const char *own(LONG n) { const char *s = english; while (n--) while (*s++) ; return s; }
const char *w_text(W, LONG n) { return n < 0 || n > LAST ? "" : wb->text ? wb->text[n] : own(n); }
/* -36: 3.1 gives nothing for an empty one */
const char *w_Quote(register LONG n R(d0), BASE) { const char *s = w_text(wb, n); return *s ? s : NULL; }

/* one conversion: %s, %ld, %lD (with commas), %lc, %%, all of them 32 bits; as locale.library has it also %2$s, the second one. Gives the letter, 0 for anything else */
static char conv(const char **f, LONG *at)
{
    const char *s = *f; LONG n = 0; char c; if (*s == '%') { *f = s + 1; return '%'; }
    while (*s >= '0' && *s <= '9') n = n * 10 + *s++ - '0'; if (*s == '$' && n > 0 && n < 9) { s++; *at = n - 1; } else if (n) return 0;
    if (*s == 'l') s++; c = *s; if (c == 'u') c = 'd'; *f = s + 1; return c == 's' || c == 'd' || c == 'D' || c == 'c' ? c : 0;
}
/* p[0] where to write, p[1] the last place, which stays free for the 0 */
void w_format(W, char **p, const char *f, const LONG *arg)
{
    char *t = p[0], *e = p[1], b[16], c; const char *s; LONG at = 0;
    while ((c = *f++)) {
        if (c == '%') {
            s = b; b[1] = 0; b[0] = '%'; if (!(c = conv(&f, &at))) break;
            if (c != '%') { LONG v = arg[at++]; if (c == 's') s = v ? (const char *)v : ""; else if (c == 'c') b[0] = v; else { char *q = b; if (v < 0) *q++ = '-', v = -v; if (c == 'D') w_number(wb, q, v); else { char r[12]; LONG k = 0; ULONG u = v, t; do { t = u / 10; r[k++] = '0' + (u - t * 10); u = t; } while (u); while (k) *q++ = r[--k]; *q = 0; } } }
            while (*s && t < e) *t++ = *s++;
        } else if (t < e) *t++ = c;
    }
    *t = 0; p[0] = t;
}
/* what a text wants for its arguments; D and d are the same */
static BOOL wants(const char *f, char *sig) { LONG at = 0, k; char c; for (k = 0; k < 9; k++) sig[k] = 0; while ((c = *f++)) if (c == '%') { if (!(c = conv(&f, &at))) return FALSE; if (c == '%') continue; if (at > 8) return FALSE; if (c == 'D') c = 'd'; if (sig[at] && sig[at] != c) return FALSE; sig[at++] = c; } return TRUE; }

/* the language file, at the start and when IPrefs says that the language is another one (back.c). The texts before stay until the end: open windows of other processes show them. A text whose arguments are not those of ours is not taken: a wrong file must not crash anything. Later versions mark the key of a gadget with _: that goes, as nothing here uses it */
void w_language(W)
{
    const char *s, *o; LONG n, k; char a[9], b[9], *to; const char **t;
    struct Locale *l; if (!(wb->loc = OpenLibrary("locale.library", 38))) return;
    if ((l = OpenLocale(NULL))) { if (l->loc_GroupSeparator) { wb->sep = *l->loc_GroupSeparator; wb->nosep = !wb->sep; } CloseLocale(l); }
    if ((wb->cat = OpenCatalogA(NULL, "sys/workbench.catalog", T(OC_BuiltInLanguage, (ULONG)"english"))) && (t = AllocVec((LAST + 2) * 4 + 8192, MEMF_PUBLIC))) {
        to = (char *)(t + LAST + 2); t[LAST + 1] = (const char *)wb->texts;
        for (n = 0; n <= LAST; n++) {
            o = own(n); s = GetCatalogStr(wb->cat, n, (char *)o); t[n] = o; if (s == o || (!*o && (n < 72 || n > 152 || !s[0] || s[1]))) continue;      /* a menu key that ours has not */
            wants(o, a); if (!wants(s, b)) continue; for (k = 0; k < 9; k++) if (a[k] != b[k]) break; if (k < 9) continue;
            for (k = 0; s[k]; k++) ; if (to + k + 1 > (char *)(t + LAST + 2) + 8192) continue;
            t[n] = to; for (; *s; s++) if (*s != '_' || n >= 70) *to++ = *s; *to++ = 0;
        }
        wb->text = wb->texts = t;
    }
}
void w_newlanguage(W)
{
    struct Dir *d; wb->text = NULL; wb->sep = wb->nosep = 0; if (wb->loc) { CloseCatalog(wb->cat); wb->cat = NULL; CloseLibrary(wb->loc); wb->loc = NULL; } w_language(wb);
    w_newstrip(wb); EACH(d, &wb->dirs) { BPTR p = d->lock ? ParentDir(d->lock) : 0; w_title(wb, d, d->lock && !p); if (p) UnLock(p); SetWindowTitles(d->w, d->title, (char *)-1); w_show(wb, d); } w_memory(wb);
}
void w_nolanguage(W) { const char **t; wb->text = NULL; while ((t = wb->texts)) { wb->texts = (const char **)t[LAST + 1]; FreeVec(t); } if (wb->loc) { CloseCatalog(wb->cat); wb->cat = NULL; CloseLibrary(wb->loc); wb->loc = NULL; } }
