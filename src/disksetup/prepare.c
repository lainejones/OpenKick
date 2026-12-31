/* SPDX-License-Identifier: MPL-2.0 */
/* Install: see prepare.h.  Order of the work: read and explain (Prep_Plan), then - after somebody said yes - take the drive's volumes away
   from DOS, write the new table, look whether the drive really reaches where it says, format, mount. */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/errors.h>
#include <proto/exec.h>
#include <dos/dos.h>
#include <proto/dos.h>
#ifndef AMIPART_HOST
#include <exec/execbase.h>
#include <exec/resident.h>
#include <dos/dosextens.h>
#include <resources/filesysres.h>
#include <proto/expansion.h>
#endif

#include "clib.h"
#include "rdb.h"
#include "mbr.h"
#include "locale_support.h"
#include "quickformat.h"
#include "nativefmt.h"
#include "pfsresize.h"
#include "pfs3aio_bin.h"
#include "version.h"
#include "prepare.h"

#define GB4     8388608UL               /* 4 GB in blocks */
#define MB      ((UQUAD)1024 * 1024)
#define DOS(n)  (0x444F5300UL + (n))
#define T_PFS3  0x50465303UL
#define T_SFS0  0x53465300UL
#define T_SFS2  0x53465302UL
#define IS_DOS(t) (((t) & 0xFFFFFF00UL) == DOS(0))
#define IS_SFS(t) ((t) == T_SFS0 || (t) == T_SFS2)
#define SFS_MOST  (124 * 1024 * MB)     /* its own limit is 128 GB */

#define SAY(p, ...) do { if ((p)->text && (p)->len < PREP_TEXT - 260) { \
	snprintf((p)->text + (p)->len, 260, __VA_ARGS__); (p)->len += strlen((p)->text + (p)->len); } } while (0)
#define WHY(p, ...) snprintf((p)->why, sizeof((p)->why), __VA_ARGS__)
#define WARN(p, ...) do { SAY(p, "  ! " __VA_ARGS__); (p)->warnings++; } while (0)

static const struct { const char *name; ULONG type; } types[] = {
	{ "FFS", DOS(3) }, { "OFS", DOS(0) }, { "PFS3", T_PFS3 }, { "PFS", T_PFS3 }, { "SFS", T_SFS0 }, { "SFS2", T_SFS2 }, { NULL, 0 }
};

ULONG Prep_TypeByName(const char *s)
{
	int i, k;
	for (i = 0; types[i].name; i++) {
		for (k = 0; s[k] && types[i].name[k] && (s[k] & 0x5F) == (types[i].name[k] & 0x5F); k++) ;
		if (!s[k] && !types[i].name[k]) return types[i].type;
	}
	return 0;
}

void Prep_Defaults(struct Prep *p)
{
	memset(p, 0, sizeof(*p));
	p->dos_type = DOS(3);
	strcpy(p->sys_vol, "System");
	strcpy(p->work_vol, "Work");
}

static const char *kind(ULONG t)
{
	static const char *n[] = { "OFS", "FFS", "OFS international", "FFS international", "OFS dir cache", "FFS dir cache", "OFS long names", "FFS long names" };
	if (IS_DOS(t) && (t & 0xFF) < 8) return n[t & 0xFF];
	if (PFS_IsSupportedType(t)) return "PFS3";
	if (IS_SFS(t)) return "SFS";
	return "";
}

static ULONG be(const UBYTE *b) { return ((ULONG)b[0] << 24) | ((ULONG)b[1] << 16) | ((ULONG)b[2] << 8) | b[3]; }

/* the name of the volume in an old partition, from the disk; only for the list, so any doubt gives no name */
static BOOL volume(struct BlockDev *bd, const struct RDBInfo *rdb, const struct PartInfo *pi, char *out)
{
	ULONG buf[128];
	UBYTE *b = (UBYTE *)buf, *s = NULL;
	UQUAD at = RDB_PartStartBlock(rdb, pi), end = RDB_PartEndBlock(rdb, pi);
	ULONG spb = pi->sectors_per_block ? pi->sectors_per_block : 1, n = 0, k;

	out[0] = 0;
	if (end <= at || end > 0xFFFFFFFFUL || (bd->total_bytes && end > bd->total_bytes / 512)) return FALSE;
	if (IS_DOS(pi->dos_type)) {
		ULONG res = pi->reserved_blks ? pi->reserved_blks : 2, blocks = (ULONG)(end - at) / spb, root = (res + blocks - 1) / 2;
		if (!BlockDev_ReadBlock(bd, (ULONG)at + root * spb, b) || be(b) != 2) return FALSE;
		if (!BlockDev_ReadBlock(bd, (ULONG)at + root * spb + spb - 1, b) || be(b + 508) != 1) return FALSE;
		s = b + 433; n = b[432];
	} else if (PFS_IsSupportedType(pi->dos_type)) {
		if (!BlockDev_ReadBlock(bd, (ULONG)at + 2, b) || (be(b) & 0xFFFFFF00UL) != 0x50465300UL) return FALSE;
		s = b + 21; n = b[20];
	} else if (IS_SFS(pi->dos_type)) {
		ULONG x = pi->dos_type == T_SFS2 ? 2 : 0, sz;
		if (!BlockDev_ReadBlock(bd, (ULONG)at, b) || be(b) != pi->dos_type) return FALSE;
		sz = be(b + 52) / 512;
		if (!sz || sz > 64 || be(b + 104) >= (ULONG)(end - at) / sz) return FALSE;
		if (!BlockDev_ReadBlock(bd, (ULONG)at + be(b + 104) * sz, b) || be(b) != 0x4F424A43UL) return FALSE;
		s = b + 24 + 25 + x;
		while (n < 31 && s[n]) n++;
	}
	if (!s || n < 1 || n > 31) return FALSE;
	for (k = 0; k < n; k++) out[k] = s[k] < 32 || (s[k] >= 127 && s[k] < 160) ? '?' : s[k];
	out[n] = 0;
	return TRUE;
}

#ifndef AMIPART_HOST
/* the version of the file system in the machine for DOS\x; *wide: it can use what lies beyond 4 GB (Commodore's 40 cannot: it would wrap to the front of the drive) */
static ULONG resident(ULONG type, BOOL *wide)
{
	struct FileSysResource *r = OpenResource("FileSystem.resource");
	struct FileSysEntry *e;
	struct Resident *t = FindResident("filesystem");
	const char *s;
	ULONG v = 0;

	*wide = FALSE;
	if (r) {
		Forbid();
		for (e = (struct FileSysEntry *)r->fsr_FileSysEntries.lh_Head; e->fse_Node.ln_Succ; e = (struct FileSysEntry *)e->fse_Node.ln_Succ)
			if (e->fse_DosType == type) { v = e->fse_Version >> 16; break; }
		Permit();
	}
	if (t && t->rt_Version > v) v = t->rt_Version;
	if (v >= 44) *wide = TRUE;
	if (t && v <= t->rt_Version && (s = (const char *)t->rt_IdString))
		for (; *s; s++) if (s[0] == 'O' && s[1] == 'p' && s[2] == 'e' && s[3] == 'n' && s[4] == 'K') *wide = TRUE;
	return v;
}

static char *bstr(BPTR b, char *out)
{
	const UBYTE *s = (const UBYTE *)BADDR(b);
	ULONG n = s ? s[0] : 0, k;
	if (n > 31) n = 31;
	for (k = 0; k < n; k++) out[k] = s[k + 1];
	out[n] = 0;
	return out;
}

/* what of this drive is in use: a name of an assign or a volume, and why */
static BOOL inuse(struct BlockDev *bd, char *what, ULONG size)
{
	struct DosList *head, *dl;
	struct MsgPort *port[MAX_PARTITIONS];
	char  dev[MAX_PARTITIONS][32];
	UWORD n = 0, i;
	int   pass;
	BOOL  used = FALSE;
	char  nm[32];

	head = LockDosList(LDF_DEVICES | LDF_VOLUMES | LDF_ASSIGNS | LDF_READ);
	for (dl = head; (dl = NextDosEntry(dl, LDF_DEVICES)) && n < MAX_PARTITIONS; )
		if (dl->dol_Task && MountedFrom(dl, bd)) {
			port[n] = dl->dol_Task;
			bstr(dl->dol_Name, dev[n++]);
		}
	/* first SYS:, then the other names, then anything that is open */
	for (pass = 0; pass < 2 && !used; pass++)
		for (dl = head; !used && (dl = NextDosEntry(dl, LDF_ASSIGNS)); )
			for (i = 0; i < n; i++)
				if (dl->dol_Type == DLT_DIRECTORY && dl->dol_Task == port[i]) {
					bstr(dl->dol_Name, nm);
					if (!pass && strcmp(nm, "SYS")) continue;
					snprintf(what, size, pass ? "%s: is assigned to a drawer on %s:" : "The running system (%s:) is on %s:", nm, dev[i]);
					used = TRUE;
					break;
				}
	for (dl = head; !used && (dl = NextDosEntry(dl, LDF_VOLUMES)); )
		for (i = 0; i < n; i++)
			if (dl->dol_Task == port[i] && dl->dol_misc.dol_volume.dol_LockList) {
				snprintf(what, size, "Files or drawers of %s: (%s:) are open", bstr(dl->dol_Name, nm), dev[i]);
				used = TRUE;
				break;
			}
	UnLockDosList(LDF_DEVICES | LDF_VOLUMES | LDF_ASSIGNS | LDF_READ);
	return used;
}

/* the hard disk partition the running system started from, and its boot priority. FALSE: a floppy disk, a CD or something else that nobody starts from by itself */
static BOOL startdisk(char *name, LONG *pri)
{
	struct DosList *head, *sys, *dl;
	struct FileSysStartupMsg *m;
	const ULONG *e;                 /* struct DosEnvec */
	const UBYTE *d;
	BOOL  found = FALSE;

	head = LockDosList(LDF_DEVICES | LDF_ASSIGNS | LDF_READ);
	sys = FindDosEntry(head, (STRPTR)"SYS", LDF_ASSIGNS);
	if (sys && sys->dol_Task)
		for (dl = head; !found && (dl = NextDosEntry(dl, LDF_DEVICES)); ) {
			if (dl->dol_Task != sys->dol_Task) continue;
			m = (struct FileSysStartupMsg *)BADDR(dl->dol_misc.dol_handler.dol_Startup);
			if ((ULONG)dl->dol_misc.dol_handler.dol_Startup < 64 || !TypeOfMem(m)) break;
			e = (const ULONG *)BADDR(m->fssm_Environ);
			d = (const UBYTE *)BADDR(m->fssm_Device);
			if (!e || !TypeOfMem((APTR)e) || !d || !TypeOfMem((APTR)d)) break;
			if (!memcmp(d + 1, "trackdisk.device", 17)) break;      /* with its 0: MakeDosNode() counts that in the length, others do not */
			if (e[DE_TABLESIZE] >= DE_DOSTYPE && e[DE_DOSTYPE] >> 16 == 0x4344) break;      /* CD */
			*pri = e[DE_TABLESIZE] >= DE_BOOTPRI ? (LONG)e[DE_BOOTPRI] : 0;
			bstr(dl->dol_Name, name);
			found = TRUE;
		}
	UnLockDosList(LDF_DEVICES | LDF_ASSIGNS | LDF_READ);
	return found;
}

/* does the driver have commands for more than 4 GB, and do they do what they say?  A driver that forgets the upper half shows its front again at 4 GB. */
static BOOL reach(struct BlockDev *bd, BOOL *wraps)
{
	UBYTE *a;
	ULONG i, same = 0, plain = 0;

	*wraps = FALSE;
	if (bd->backend == BD_FILE) return TRUE;
	if (!(bd->nsd_read64 && bd->nsd_write64)) {
		bd->iotd.iotd_Req.io_Command = 24;              /* TD_READ64 of nothing */
		bd->iotd.iotd_Req.io_Length = bd->iotd.iotd_Req.io_Offset = bd->iotd.iotd_Req.io_Actual = 0;
		bd->iotd.iotd_Req.io_Data = NULL;
		bd->iotd.iotd_Req.io_Flags = 0;
		bd->iotd.iotd_Count = 0;
		if (DoIO((struct IORequest *)&bd->iotd)) return FALSE;
	}
	if (bd->total_bytes / 512 < GB4 + 16) return TRUE;
	a = AllocVec(16384, MEMF_PUBLIC);
	if (!a) return FALSE;
	if (!BlockDev_ReadBlocks(bd, 0, 16, a) || !BlockDev_ReadBlocks(bd, GB4, 16, a + 8192)) { FreeVec(a); return FALSE; }
	for (i = 0; i < 8192; i++) { same += a[i] == a[8192 + i]; plain += a[i] == a[0]; }
	FreeVec(a);
	*wraps = same == 8192 && plain != 8192;
	return !*wraps;
}

static BOOL taken(struct BlockDev *bd, const char *name)
{
	char on[600], *s;
	ULONG n = strlen(name), k;
	if (!DosNameInUse(name)) return FALSE;
	MountedPartitionsOnDevice(bd, on, sizeof(on));          /* those go away */
	for (s = on; *s; ) {
		for (k = 0; k < n && s[k] && (s[k] | 32) == (name[k] | 32); k++) ;
		if (k == n && (!s[k] || s[k] == ' ')) return FALSE;
		while (*s && *s != ' ') s++;
		while (*s == ' ') s++;
	}
	return TRUE;
}
#else
static BOOL reach(struct BlockDev *bd, BOOL *wraps) { *wraps = FALSE; return TRUE; }
static BOOL taken(struct BlockDev *bd, const char *name) { return FALSE; }
#endif

/* version << 16 | revision of a file system's file: the version from its first resident, the revision from the text " 19.2 " that goes with it */
static ULONG version(const UBYTE *c, ULONG size)
{
	ULONG i, j, a, b;
	for (i = 0; i + 26 <= size; i += 2)
		if (c[i] == 0x4A && c[i + 1] == 0xFC) break;
	if (i + 26 > size) return 0;
	for (j = 1; j + 12 < size; j++)
		if (c[j - 1] == ' ' && c[j] >= '0' && c[j] <= '9') {
			for (a = 0; j + 12 < size && c[j] >= '0' && c[j] <= '9'; j++) a = a * 10 + c[j] - '0';
			if (a != c[i + 11] || c[j] != '.') continue;
			for (b = 0, j++; j + 2 < size && c[j] >= '0' && c[j] <= '9'; j++) b = b * 10 + c[j] - '0';
			if (c[j] == ' ') return a << 16 | (b & 0xFFFF);
		}
	return (ULONG)c[i + 11] << 16;
}

/* the text t (small letters) anywhere in the file, in any case */
static BOOL has(const UBYTE *c, ULONG size, const char *t)
{
	ULONG i, k;
	for (i = 0; i < size; i++) {
		for (k = 0; t[k] && i + k < size && (c[i + k] == t[k] || (t[k] >= 'a' && c[i + k] == t[k] - 32)); k++) ;
		if (!t[k]) return TRUE;
	}
	return FALSE;
}

static BOOL handler(struct Prep *p)
{
	struct FSInfo *fi = &p->rdb->filesystems[0];
	const char *file = p->file;
	UBYTE *code;
	LONG size;
	BPTR f;

	if (!file[0] && !PFS_IsSupportedType(p->dos_type)) return TRUE;         /* the machine's own */
	if (!file[0]) {
		size = pfs3aio_bin_size;
		if (!(code = AllocVec(size, MEMF_PUBLIC))) { WHY(p, "Not enough memory."); return FALSE; }
		memcpy(code, pfs3aio_bin, size);
	} else {
		if (!(f = Open((CONST_STRPTR)file, MODE_OLDFILE))) { WHY(p, "Cannot open the file system's file\n%s", file); return FALSE; }
		Seek(f, 0, OFFSET_END);
		size = Seek(f, 0, OFFSET_BEGINNING);
		if (size < 1000 || size > (LONG)MAX_FS_CODE_SIZE || !(code = AllocVec(size, MEMF_PUBLIC))) {
			Close(f); WHY(p, "%s\nis no file system's file, or too large.", file); return FALSE;
		}
		if (Read(f, code, size) != size) { Close(f); FreeVec(code); WHY(p, "Cannot read %s", file); return FALSE; }
		Close(f);
		if (!RDB_IsLoadFile(code, size)) { FreeVec(code); WHY(p, "%s\nis no Amiga program: not a file system.", file); return FALSE; }
		/* the wrong file system would be started for the partitions at every start of the machine */
		{
			BOOL sfs = has(code, size, "smartfilesystem"), pfs = !sfs && (has(code, size, "pfs3") || has(code, size, "professional file"));
			if (sfs != IS_SFS(p->dos_type) || pfs != (PFS_IsSupportedType(p->dos_type) != 0)) {
				FreeVec(code); WHY(p, "%s\nis a file system, but not %s.", file, kind(p->dos_type)); return FALSE;
			}
		}
	}
	memset(fi, 0, sizeof(*fi));
	fi->dos_type     = p->dos_type;
	fi->version      = version(code, size);
	fi->patch_flags  = 0x180;
	fi->stack_size   = 4096;
	fi->global_vec   = -1;
	fi->seg_list_blk = RDB_END_MARK;
	fi->code         = code;
	fi->code_size    = size;
	p->rdb->num_fs   = 1;
	return TRUE;
}

static BOOL goodname(const char *s, int most)
{
	int n;
	for (n = 0; s[n]; n++) if (s[n] == ':' || s[n] == '/' || s[n] == ' ' * (most == 30) || (UBYTE)s[n] < 32) return FALSE;
	return n > 0 && n <= most;
}

static BOOL same(const char *a, const char *b)
{
	for (; *a && *b; a++, b++) if (((*a >= 'a' && *a <= 'z') ? *a - 32 : *a) != ((*b >= 'a' && *b <= 'z') ? *b - 32 : *b)) return FALSE;
	return *a == *b;
}

/* DH0 and DH1, or the first pair that no other drive uses */
static BOOL names(struct Prep *p)
{
	int n, k, from = 0;
	if (!p->sys_name[0])
		for (n = 0; n < 60; n++) {
			DP_SNPRINTF(p->sys_name, "DH%d", n);
			if (!p->work_name[0]) DP_SNPRINTF(p->work_name, "DH%d", n + 1);
			if (!taken(p->bd, p->sys_name) && !taken(p->bd, p->work_name)) return TRUE;
			p->sys_name[0] = p->work_name[0] = 0;
		}
	/* the system's name was given: the next number */
	for (k = 0; p->sys_name[k] && (p->sys_name[k] < '0' || p->sys_name[k] > '9'); k++) ;
	for (n = k; p->sys_name[n] >= '0' && p->sys_name[n] <= '9' && from < 1000; n++) from = from * 10 + p->sys_name[n] - '0';
	if (!p->work_name[0])
		for (n = from + 1; n < from + 60; n++) {
			memcpy(p->work_name, p->sys_name, k > 18 ? 18 : k);
			snprintf(p->work_name + (k > 18 ? 18 : k), 13, "%d", n);
			if (!same(p->work_name, p->sys_name) && !taken(p->bd, p->work_name)) break;
		}
	if (!goodname(p->sys_name, 30) || !goodname(p->work_name, 30)) { WHY(p, "The names of the partitions must have 1 to 30 characters,\nand no colon, slash or space."); return FALSE; }
	if (same(p->sys_name, p->work_name)) { WHY(p, "The two partitions cannot both be called %s.", p->sys_name); return FALSE; }
	if (taken(p->bd, p->sys_name) || taken(p->bd, p->work_name)) {
		WHY(p, "%s: is in use already, on another drive.", taken(p->bd, p->sys_name) ? p->sys_name : p->work_name); return FALSE;
	}
	return TRUE;
}

static void add(struct Prep *p, const char *name, const char *vol, ULONG lo, ULONG hi, BOOL boot)
{
	struct RDBInfo *r = p->rdb;
	struct PartInfo *pi = &r->parts[r->num_parts++];
	UQUAD size = (UQUAD)(hi - lo + 1) * r->heads * r->sectors * 512;
	ULONG block = p->block;

	memset(pi, 0, sizeof(*pi));
	pi->is_new = 1;
	strncpy(pi->drive_name, name, 31);
	strncpy(pi->volume_name, vol, 31);
	pi->low_cyl = lo; pi->high_cyl = hi;
	pi->heads = r->heads; pi->sectors = r->sectors;
	pi->dos_type = p->dos_type;
	pi->flags = boot ? 1 : 0;
	pi->reserved_blks = 2;
	pi->max_transfer = 0x1FE00;
	pi->mask = 0x7FFFFFFE;
	pi->num_buffer = 30;
	pi->block_size = 512;
	/* large FFS partitions: larger blocks, or the check of the disk takes for ever; only a file system that knows them gets that large */
	if (!block) block = !IS_DOS(p->dos_type) || size <= 4096 * MB ? 512 : size <= 16384 * MB ? 1024 : size <= 65536 * MB ? 2048 : 4096;
	pi->sectors_per_block = block / 512;
	pi->want_format = 1;
}

/* one line of the list */
static void line(struct Prep *p, const struct RDBInfo *r, const struct PartInfo *pi, const char *vol)
{
	char sz[24], dt[20], v[40];
	FormatSize((RDB_PartEndBlock(r, pi) - RDB_PartStartBlock(r, pi)) * 512, sz);
	FormatDosType(pi->dos_type, dt);
	v[0] = 0;
	if (vol[0]) DP_SNPRINTF(v, "\"%s\"", vol);
	SAY(p, "  %s: %s %s, %s %s%s\n", pi->drive_name, v, sz, dt, kind(pi->dos_type), (pi->flags & 1) ? ", boots" : "");
}

static void lost(struct Prep *p)
{
	struct MBRInfo mbr;
	char on[300], sz[24], v[40], t[16];
	UWORD i;
	BOOL any = FALSE;

	p->lost = p->len;
	SAY(p, "ALL OF THIS IS ERASED:\n");
	if (RDB_Read(p->bd, p->old) && p->old->valid) {
		for (i = 0; i < p->old->num_parts; i++) {
			volume(p->bd, p->old, &p->old->parts[i], v);
			line(p, p->old, &p->old->parts[i], v);
		}
		any = p->old->num_parts > 0;
		if (!any) SAY(p, "  a partition table without partitions\n");
		if (p->old->chain_truncated && !RDB_IS_DRIVEINIT(p->old)) SAY(p, "  and more: the table is damaged and cannot be read to its end\n");
		any = TRUE;
	}
	memset(&mbr, 0, sizeof(mbr));
	if (MBR_Read(p->bd, &mbr)) {
		if (MBR_HasGPT(&mbr)) { SAY(p, "  a GPT partition table (from a PC or NAS) with all its partitions\n"); any = TRUE; }
		else if (mbr.valid)
			for (i = 0; i < MBR_MAX_PARTS; i++)
				if (mbr.parts[i].present) {
					MBR_TypeName(mbr.parts[i].type, t);
					FormatSize((UQUAD)mbr.parts[i].lba_size * 512, sz);
					SAY(p, "  a PC partition: %s, %s\n", t, sz);
					any = TRUE;
				}
		if (mbr.superfloppy) { SAY(p, "  a PC disk (FAT) without partitions\n"); any = TRUE; }
	}
	if (!any) SAY(p, "  no partitions found; anything else that is on the drive\n");
	if (MountedPartitionsOnDevice(p->bd, on, sizeof(on))) SAY(p, "  in use by DOS now, taken away: %.200s\n", on);
	p->lostend = p->len;
}

void Prep_Free(struct Prep *p)
{
	if (p->old) { RDB_FreeCode(p->old); FreeVec(p->old); }
	if (p->rdb) { RDB_FreeCode(p->rdb); FreeVec(p->rdb); }
	if (p->text) FreeVec(p->text);
	p->old = p->rdb = NULL; p->text = NULL; p->len = 0;
}

BOOL Prep_Plan(struct Prep *p, struct BlockDev *bd)
{
	struct RDBInfo *r;
	ULONG cyls, heads, secs, cb, last, most, top, sys, lo;
	UQUAD total;
	char  sz[32], sz2[24];
	BOOL  wide, wraps, fswide = TRUE, free_ = FALSE;
	ULONG ver = 0;

	Prep_Free(p);
	p->bd = bd; p->why[0] = 0; p->warnings = 0; p->formatted = 0; p->live = TRUE; p->past4 = FALSE; p->system = 0;
	p->old  = AllocVec(sizeof(*p->old), MEMF_PUBLIC | MEMF_CLEAR);
	p->rdb  = AllocVec(sizeof(*p->rdb), MEMF_PUBLIC | MEMF_CLEAR);
	p->text = AllocVec(PREP_TEXT, MEMF_PUBLIC | MEMF_CLEAR);
	if (!p->old || !p->rdb || !p->text) { WHY(p, "Not enough memory."); return FALSE; }

	FormatSize(bd->total_bytes, sz);
	if (bd->backend == BD_FILE) DP_SNPRINTF(p->drive, "image file %.60s, %s", bd->devname + 5, sz);
	else DP_SNPRINTF(p->drive, "%s unit %lu, %s%s%s", bd->devname, (unsigned long)bd->unit, bd->disk_brand, bd->disk_brand[0] ? ", " : "", sz);
	SAY(p, "%s\n", p->drive);
	if (!BlockDev_IsHardDisk(bd)) { WHY(p, "%s\nis not a hard disk.", p->drive); return FALSE; }
	if (bd->rc_block_size > 512) { WHY(p, "The drive has blocks of %lu bytes; only 512 work.", (unsigned long)bd->rc_block_size); return FALSE; }
	if (!BlockDev_GetGeometry(bd, &cyls, &heads, &secs) || !cyls || !heads || !secs) { WHY(p, "The drive does not say how large it is."); return FALSE; }

	lost(p);
	if (p->old->read_nomem) { WHY(p, "Not enough memory to read what is on the drive."); return FALSE; }
#ifndef AMIPART_HOST
	if (bd->backend == BD_DEVICE) {
		char what[120];
		if (inuse(bd, what, sizeof(what))) { p->system = 1; WHY(p, "%s.\nThis drive is in use and is not touched.", what); return FALSE; }
	}
#endif
	if (!goodname(p->sys_vol, 31) || (!p->no_work && !goodname(p->work_vol, 31)) || strlen(p->sys_vol) > 30 || strlen(p->work_vol) > 30) {
		WHY(p, "The names of the volumes must have 1 to 30 characters,\nand no colon or slash."); return FALSE;
	}
	if (!p->no_work && same(p->sys_vol, p->work_vol)) { WHY(p, "The two volumes cannot both be called %s.", p->sys_vol); return FALSE; }
	if (!NativeFormat_Supported(p->dos_type)) { WHY(p, "This file system is not known here."); return FALSE; }
	if (IS_SFS(p->dos_type) && !p->file[0]) { WHY(p, "SFS is not part of this program. Say where its file\nis (SmartFilesystem)."); return FALSE; }
	if (p->block && (p->block < 512 || p->block > 16384 || (p->block & (p->block - 1)) || (p->block > 512 && PFS_IsSupportedType(p->dos_type)))) {
		WHY(p, PFS_IsSupportedType(p->dos_type) ? "PFS3 has blocks of 512 bytes here." : "Block sizes are 512, 1024, 2048, 4096, 8192 and 16384."); return FALSE;
	}
	if (!names(p)) return FALSE;

	/* how far can the drive and the file system go? */
	r = p->rdb;
	RDB_InitFresh(r, cyls, heads, secs);
	if (!handler(p)) return FALSE;
	ver = r->num_fs ? r->filesystems[0].version >> 16 : 0;
#ifndef AMIPART_HOST
	if (IS_DOS(p->dos_type) && bd->backend == BD_DEVICE) {
		BOOL rwide;
		ULONG rver = resident(p->dos_type, &rwide), t = p->dos_type & 0xFF;
		if (ver) fswide = ver >= 44;
		else { ver = rver; fswide = rwide; }
		if ((t > 5 && ver < 46) || (t > 3 && ver < 39)) {
			WHY(p, "This Kickstart's file system (version %lu) does not know\n%s. It needs version %d, as a file.", (unsigned long)ver, kind(p->dos_type), t > 5 ? 46 : 39);
			return FALSE;
		}
		/* the partitions are used at once with the file system that is running, not with the one in the file */
		p->live = rwide >= fswide && !((t > 5 && rver < 46) || (t > 3 && rver < 39));
	}
#endif
	if (IS_DOS(p->dos_type) && r->num_fs && ver && ver < 44) fswide = FALSE;
	wide = reach(bd, &wraps);
	cb = heads * secs;
	total = (UQUAD)cyls * cb;
	if (bd->total_bytes && total > bd->total_bytes / 512) { cyls = (ULONG)(bd->total_bytes / 512 / cb); total = (UQUAD)cyls * cb; r->cylinders = cyls; r->hi_cyl = cyls - 1; }
	if (total > 0xFFFFFFFFUL) { cyls = 0xFFFFFFFFUL / cb; total = (UQUAD)cyls * cb; }

	/* the table: room for a second file system of the size later on, and never less than upstream takes */
	r->num_parts = 2;
	most = RDB_LayoutLastBlock(r) + 1;
	r->num_parts = 0;
	most += MAX_PARTITIONS + MAX_FILESYSTEMS;
	if (most > r->lo_cyl * cb) r->lo_cyl = (most + cb - 1) / cb;
	r->rdb_block_hi = r->lo_cyl * cb - 1;
	lo = r->lo_cyl;

	last = cyls;                                                    /* first cylinder not to be used */
	top = total > GB4 ? GB4 / cb : cyls;                            /* the same for the system */
	if ((!wide || !fswide) && total > GB4) last = top;
	if (last <= lo || (UQUAD)(last - lo) * cb * 512 < 4 * MB) { WHY(p, "The drive is too small."); return FALSE; }

	/* the system's part */
	if (p->no_work && !p->sys_size) sys = last - lo;
	else if (p->sys_size == PREP_REST) sys = top - lo;
	else {
		UQUAD want = p->sys_size;
		if (!want) {
			want = (UQUAD)(last - lo) * cb * 512;
			if (want >= 300 * MB) { want /= 4; if (want > 1000 * MB) want = 1000 * MB; if (want < 100 * MB) want = 100 * MB; }
		}
		if (want < 4 * MB) { WHY(p, "4 MB is the least for the system's partition."); return FALSE; }
		if (want > (UQUAD)(last - lo) * cb * 512) {
			FormatSize((UQUAD)(last - lo) * cb * 512, sz);
			WHY(p, "The system's partition can have %s on this drive.", sz); return FALSE;
		}
		sys = (ULONG)((want / 512 + cb - 1) / cb);
	}
	if (lo + sys > top) {
		if (p->sys_size && p->sys_size != PREP_REST) { WHY(p, "The system's partition must end below 4 GB, or older\nKickstarts cannot start from it."); return FALSE; }
		sys = top - lo;
	}
	add(p, p->sys_name, p->sys_vol, lo, lo + sys - 1, TRUE);

	/* the rest */
	lo += sys;
	if (!p->no_work && (UQUAD)(last - lo) * cb * 512 >= 4 * MB && lo < last) {
		ULONG work = last - lo;
		UQUAD want = p->work_size && p->work_size != PREP_REST ? p->work_size : (UQUAD)work * cb * 512;
		if (want > (UQUAD)work * cb * 512) {
			FormatSize((UQUAD)work * cb * 512, sz);
			WHY(p, "The second partition can have %s.", sz); return FALSE;
		}
		if (want < 4 * MB) { WHY(p, "4 MB is the least for a partition."); return FALSE; }
		if (IS_SFS(p->dos_type) && want > SFS_MOST) want = SFS_MOST;
		work = (ULONG)((want / 512 + cb - 1) / cb);
		if (work > last - lo) work = last - lo;
		add(p, p->work_name, p->work_vol, lo, lo + work - 1, FALSE);
		lo += work;
	} else if (!p->no_work && p->work_size && p->work_size != PREP_REST) { WHY(p, "There is no room for a second partition."); return FALSE; }
	else if (!p->no_work && lo < last) { r->parts[0].high_cyl = last - 1; lo = last; }
	free_ = lo < cyls;
	p->past4 = (UQUAD)lo * cb > GB4;

	SAY(p, "THE DRIVE GETS:\n");
	for (sys = 0; sys < r->num_parts; sys++) line(p, r, &r->parts[sys], r->parts[sys].volume_name);
	if (r->num_fs) {
		FormatSize(r->filesystems[0].code_size, sz);
		SAY(p, "  the file system %s in the partition table, %s", p->file[0] ? "from the file" : "pfs3aio", sz);
		if (r->filesystems[0].version) SAY(p, ", version %lu.%lu", (unsigned long)(r->filesystems[0].version >> 16), (unsigned long)(r->filesystems[0].version & 0xFFFF));
		SAY(p, "\n");
	}
	if (free_) {
		FormatSize((UQUAD)(cyls - lo) * cb * 512, sz);
		SAY(p, "  %s stay free\n", sz);
	}
	if (last < cyls) {
		if (wraps) WARN(p, "The drive's driver shows the front of the drive again at 4 GB.\n");
		else if (!wide) WARN(p, "The drive's driver has no commands for more than 4 GB.\n");
		if (!fswide) WARN(p, "This FFS (version %lu) cannot use what lies beyond 4 GB. PFS3 can.\n", (unsigned long)ver);
		SAY(p, "    So nothing is put there: it would land on top of the system.\n");
	} else if (p->past4) SAY(p, "    Kickstart 3.1's own %s cannot go beyond 4 GB.\n", IS_DOS(p->dos_type) && !r->num_fs ? "scsi.device and FFS" : "scsi.device");
	if (IS_SFS(p->dos_type)) {
#ifndef AMIPART_HOST
		if (!(SysBase->AttnFlags & AFF_68020)) WARN(p, "SFS is mostly built for a 68020 or better; this machine has less.\n");
#endif
		FormatSize(SFS_MOST, sz2);
		if (free_ && last == cyls && r->num_parts > 1 && !p->work_size) SAY(p, "    SFS partitions have at most %s here.\n", sz2);
	}
#ifndef AMIPART_HOST
	if (!p->live) SAY(p, "    The new partitions can be used after a restart.\n");
	if (bd->backend == BD_DEVICE) {
		LONG pri;
		if (startdisk(sz, &pri) && pri <= 0) {
			WARN(p, "This machine started from %s: (boot priority %ld). %s: gets 0\n", sz, (long)pri, p->sys_name);
			SAY(p, pri ? "    and comes first: the machine will try to start from it.\n" : "    too: the machine may start from it instead.\n");
		}
	}
#endif
	if (!RDB_WriteCheck(bd, r)) { RDB_WriteFailText(bd, r, p->why, sizeof(p->why)); return FALSE; }
	return TRUE;
}

BOOL Prep_Run(struct Prep *p, PrepSay say, void *ud)
{
	struct BlockDev *bd = p->bd;
	struct RDBInfo *r = p->rdb;
	ULONG first[128], again[128], i;
	char  err[200], who[48], l[120], v[40];

	p->why[0] = 0;
#ifndef AMIPART_HOST
	/* some time went by since the plan */
	if (bd->backend == BD_DEVICE && inuse(bd, err, sizeof(err))) { WHY(p, "%s.\nThis drive is in use. Nothing was written.", err); return FALSE; }
	/* all volumes are asked before the first one is taken away */
	if (bd->backend == BD_DEVICE && !DriveQuiet(bd, who, sizeof(who))) {
		WHY(p, "Files or drawers of %s: are open: close its windows,\nend programs that use it. Nothing was written.", who); return FALSE;
	}
#endif
	if (!TakeRangeOfflineWhy(bd, 0, 0xFFFFFFFFUL, who, sizeof(who), err, sizeof(err))) {
#ifndef AMIPART_HOST
		if (bd->backend == BD_DEVICE) DriveWake(bd);
#endif
		WHY(p, "%s: cannot be taken away from DOS:\n%s.\nNothing was written. If other partitions of the drive are gone\nnow, they are back after a restart.", who, err); return FALSE;
	}
	say(ud, "Writing the partition table");
	if (!RDB_Write(bd, r)) {
		RDB_WriteFailText(bd, r, err, sizeof(err));
		WHY(p, "The partition table could not be written.\n%s", err); return FALSE;
	}
	if (!BlockDev_ReadBlock(bd, 0, first) || be((UBYTE *)first) != IDNAME_RIGIDDISK) { WHY(p, "The new partition table cannot be read back."); return FALSE; }
	if (p->past4 && (!BlockDev_ReadBlock(bd, GB4, again) || !memcmp(first, again, 512))) {
		WHY(p, "The drive or its driver does not reach beyond 4 GB, though\nit says so. The table is written, nothing is formatted.\nStart again: it will be left out then."); return FALSE;
	}
	for (i = 0; i < r->num_parts; i++) {
		struct PartInfo *pi = &r->parts[i];
		DP_SNPRINTF(l, "Formatting %s: as \"%s\"", pi->drive_name, pi->volume_name);
		say(ud, l);
		err[0] = 0;
		if (!NativeFormat_Partition(bd, r, pi, err, sizeof(err))) { WHY(p, "%s: could not be formatted: %s", pi->drive_name, err); return FALSE; }
		if (!volume(bd, r, pi, v) || strcmp(v, pi->volume_name)) { WHY(p, "%s: was formatted, but reads back wrong.\nDo not use this drive.", pi->drive_name); return FALSE; }
		if (!BlockDev_ReadBlock(bd, 0, again) || memcmp(first, again, 512)) { WHY(p, "Formatting %s: changed the partition table. The drive or\nits driver is at fault. Do not use this drive.", pi->drive_name); return FALSE; }
		p->formatted++;
	}
#ifndef AMIPART_HOST
	if (bd->backend == BD_DEVICE && p->live) {
		if (!QuickFormat_EnsureHandler(r, p->dos_type, err, sizeof(err))) p->live = FALSE;
		for (i = 0; i < r->num_parts && p->live; i++) {
			struct PartInfo *pi = &r->parts[i];
			char m[40];
			if (MountPartition(bd, r, pi, m, err, sizeof(err))) {
				MaterializeVolume(m[0] ? m : pi->drive_name);
				DP_SNPRINTF(l, "%s: can be used now", m[0] ? m : pi->drive_name);
				say(ud, l);
			} else p->live = FALSE;
		}
	}
#endif
	return TRUE;
}
