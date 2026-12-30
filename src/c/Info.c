/* SPDX-License-Identifier: MPL-2.0 */
#include "cmd.h"
COMMAND("info", "DEVICE")
struct Dev { struct Dev *next; struct MsgPort *port; struct DosList *vol; LONG mounted; char name[1]; };
static ULONG mul(ULONG a, ULONG m) { return (((ULONG)(UWORD)(a >> 16) * (UWORD)m + (ULONG)(UWORD)(m >> 16) * (UWORD)a) << 16) + (ULONG)(UWORD)a * (UWORD)m; }      /* a network volume can have blocks of 64 KB */
static struct Dev *names(struct Cmd *b, LONG kind)
{
    struct Dev *first = NULL, **end = &first, *x; struct DosList *d = LockDosList(kind | LDF_READ);
    while ((d = NextDosEntry(d, kind))) {
        UBYTE *s = BADDR(d->dol_Name); WORD k;
        if (kind == LDF_DEVICES && !d->dol_Task) continue;
        if (!(x = AllocVec(sizeof *x + s[0], MEMF_PUBLIC))) break;
        for (k = 0; k < s[0]; k++) x->name[k] = s[k + 1];
        x->name[k] = 0; x->port = d->dol_Task; x->vol = d; x->mounted = d->dol_Task != NULL; x->next = NULL; *end = x; end = &x->next;
    }
    UnLockDosList(kind | LDF_READ);
    return first;
}
/* in whole numbers, rounded, however big: both are made small first */
static LONG percent(ULONG used, ULONG all) { while (all > 0xffff) { all >>= 1; used >>= 1; } if (!all) return 0; if (used > all) used = all; used = used * 100 + all / 2; return (UWORD)(used / (UWORD)all); }
static LONG start(struct Cmd *b)
{
    struct Dev *dev = names(b, LDF_DEVICES), *vol = names(b, LDF_VOLUMES), *d, *v; UBYTE room[sizeof(struct InfoData) + 4]; struct InfoData *i = (struct InfoData *)(((ULONG)room + 3) & ~3); char *want = STR(0), *only = NULL; LONG head = 0;
    if (want) {
        LONG n = c_len(want); if (n && want[n - 1] == ':') want[n - 1] = 0;
        for (v = vol; v; v = v->next) if (c_same(v->name, want)) { for (d = dev; d; d = d->next) if (d->port == v->port && v->port) want = d->name; if (!v->mounted) want = NULL; only = v->name; break; }
        if (!want) goto end;
    }
    for (d = dev; d; d = d->next) {
        const char *bad = NULL;
        if (want && !c_same(d->name, want)) continue;
        if (!DoPkt(d->port, ACTION_IS_FILESYSTEM, 0, 0, 0, 0, 0) && !want) continue;
        { UBYTE *p = (UBYTE *)(i + 1); while (p > (UBYTE *)i) *--p = 0; }
        if (!DoPkt(d->port, ACTION_DISK_INFO, MKBADDR(i), 0, 0, 0, 0)) { if (want) goto end; continue; }
        if (!head++) PutStr("\nMounted disks:\nUnit\t  Size\t  Used\t  Free Full Errs   Status   Name\n");
        say("%s:", d->name); { LONG k = c_len(d->name) + 1; while (k++ < 8) PutStr(" "); }
        if (i->id_DiskType == ID_NO_DISK_PRESENT) bad = "No disk present";
        else if (i->id_DiskType == ID_NOT_REALLY_DOS) bad = "Not a DOS disk";
        else if (i->id_DiskType == ID_KICKSTART_DISK) bad = "Kickstart disk";
        else if (!i->id_VolumeNode) bad = "Unreadable disk";
        if (bad) { say("  %s\n", bad); if (want && !only) only = d->name; continue; }
        {
            ULONG all = i->id_NumBlocks, size = i->id_BytesPerBlock, k = mul(all >> 20, size) + (mul(all >> 10 & 1023, size) >> 10); LONG unit = 'M';
            if (k < 1UL << 21) { k = mul(all >> 10, size) + (mul(all & 1023, size) >> 10); unit = 'K'; }         /* KB of 4 TB do not fit */ UBYTE *s; char name[32]; WORD n; struct DosList *l;
            if (k > 9999 && unit == 'K') { k >>= 10; unit = 'M'; }
            if (k > 9999) { k >>= 10; unit = 'G'; }
            if (k > 9999) { k >>= 10; unit = 'T'; }
            say("%5ld%lc %7ld %7ld%4ld%% %3ld  ", k, unit, i->id_NumBlocksUsed, all - i->id_NumBlocksUsed, percent(i->id_NumBlocksUsed, all), i->id_NumSoftErrors);
            PutStr(i->id_DiskState == ID_WRITE_PROTECTED ? "Read Only  " : i->id_DiskState == ID_VALIDATING ? "Validating " : "Read/Write ");
            name[0] = 0; l = LockDosList(LDF_VOLUMES | LDF_READ);
            while ((l = NextDosEntry(l, LDF_VOLUMES))) if (l == BADDR(i->id_VolumeNode)) { s = BADDR(l->dol_Name); for (n = 0; n < s[0] && n < 31; n++) name[n] = s[n + 1]; name[n] = 0; }
            UnLockDosList(LDF_VOLUMES | LDF_READ);
            say("%s\n", name);
            if (want && !only) { for (v = vol; v; v = v->next) if (v->vol == BADDR(i->id_VolumeNode)) only = v->name; }
        }
    }
    if (want ? only != NULL : 1) {
        PutStr("\nVolumes available:\n");
        if (want) say("%s [Mounted]\n", only);
        else for (v = vol; v; v = v->next) say(v->mounted ? "%s [Mounted]\n" : "%s \n", v->name);
    }
end:
    while (dev) { d = dev->next; FreeVec(dev); dev = d; }
    while (vol) { d = vol->next; FreeVec(vol); vol = d; }
    return 0;
}
