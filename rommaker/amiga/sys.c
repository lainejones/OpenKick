/* SPDX-License-Identifier: MPL-2.0 */
/* sys.c - files, drawers and the ROM of this machine */
#include <string.h>
#include "rm.h"

#ifdef __amigaos__
#include <exec/execbase.h>
#include <exec/memory.h>
#include <dos/dosextens.h>
#include <proto/dos.h>
#include <proto/exec.h>

int path_full(const char *p, char *out)
{
	static char dir[PATHLEN], name[PATHLEN];
	BPTR l = Lock(p, SHARED_LOCK);
	int ok;

	name[0] = 0;
	if (!l) {
		fmt(dir, sizeof(dir), "%s", p);
		*PathPart(dir) = 0;
		fmt(name, sizeof(name), "%s", FilePart(p));
		if (!(l = Lock(dir, SHARED_LOCK)))
			return 0;
	}
	ok = NameFromLock(l, out, PATHLEN);
	UnLock(l);
	if (ok && name[0])
		path_add(out, name);
	return ok != 0;
}

int path_same(const char *a, const char *b)
{
	static char m[PATHLEN], n[PATHLEN];
	BPTR x = Lock(a, SHARED_LOCK), y = Lock(b, SHARED_LOCK);
	int same = x && y && (SameLock(x, y) == LOCK_SAME ||    /* (not every file system can tell) */
		(NameFromLock(x, m, PATHLEN) && NameFromLock(y, n, PATHLEN) && same_text(m, n)));

	if (x) UnLock(x);
	if (y) UnLock(y);
	return same;
}

int path_exists(const char *p)
{
	struct FileInfoBlock *f = AllocDosObject(DOS_FIB, 0);
	BPTR l = Lock(p, SHARED_LOCK);
	int r = 0;

	if (l && f && Examine(l, f))
		r = f->fib_DirEntryType > 0 ? 2 : 1;
	if (l) UnLock(l);
	if (f) FreeDosObject(DOS_FIB, f);
	return r;
}

int path_make(const char *p)
{
	BPTR l;

	if (!*p)
		return 1;
	if (path_exists(p))
		return path_exists(p) == 2;
	if (!(l = CreateDir(p)))
		return 0;
	UnLock(l);
	return 1;
}

void path_program(const char *name, char *out)
{
	BPTR l = GetProgramDir();

	if (!l || !NameFromLock(l, out, PATHLEN))
		strcpy(out, "PROGDIR:");
	path_add(out, name);
}

int dir_file(const char *dir, int index, char *name)
{
	struct FileInfoBlock *f = AllocDosObject(DOS_FIB, 0);
	BPTR l = Lock(dir, SHARED_LOCK);
	int ok = 0;

	if (l && f && Examine(l, f))
		while (ExNext(l, f))                            /* only what can be a ROM */
			if (f->fib_DirEntryType < 0 && f->fib_Size >= SIZE && f->fib_Size <= 2 * SIZE && !index--) {
				fmt(name, PATHLEN, "%s", (char *)f->fib_FileName);
				ok = 1;
				break;
			}
	if (l) UnLock(l);
	if (f) FreeDosObject(DOS_FIB, f);
	return ok;
}

const U8 *rom_here(void)
{
	const U8 *d = (const U8 *)BASE;
	extern struct ExecBase *SysBase;

	if ((U32)SysBase->LibNode.lib_Node.ln_Name < BASE)      /* exec's name is in the ROM; not so under a stand-in like vamos */
		return 0;
	return be32(d) == 0x11144EF9 && be32(d + SIZE - 20) == SIZE ? d : 0;
}

#ifndef ROMTOOL
void this_amiga(int *machine, int *cpu)
{
	extern struct ExecBase *SysBase;
	int aga = (*(volatile UWORD *)0xDFF004 >> 8 & 0x7F) >= 0x22;    /* VPOSR: Alice */
	const char *key = "A4000";

	if (!aga)
		key = "A2000";
	else if (OpenResource("card.resource"))                 /* only with a PCMCIA slot */
		key = "A1200";
	else {
		Forbid();
		if (FindName(&SysBase->DeviceList, "cd.device"))
			key = "CD32";
		Permit();
	}
	for (*machine = 0; strcmp(machine_key[*machine], key); ++*machine)
		;
	*cpu = SysBase->AttnFlags & AFF_68020 ? 1 : 0;
}
#endif

int stopped(void)
{
	return SetSignal(0, 0) & SIGBREAKF_CTRL_C ? 1 : 0;
}

#else
#include <dirent.h>
#include <stdlib.h>
#include <sys/stat.h>

int path_full(const char *p, char *out)
{
	static char t[4096], dir[4096];
	const char *s;

	if (realpath(p, t))
		return fmt(out, PATHLEN, "%s", t);
	s = strrchr(p, '/');
	fmt(dir, sizeof(dir), "%s", s ? p : ".");
	if (s)
		dir[s - p + 1] = 0;
	if (!realpath(dir, t))
		return 0;
	fmt(out, PATHLEN, "%s", t);
	path_add(out, s ? s + 1 : p);
	return 1;
}

int path_same(const char *a, const char *b)
{
	struct stat x, y;

	return !stat(a, &x) && !stat(b, &y) && x.st_ino == y.st_ino && x.st_dev == y.st_dev;
}

int path_exists(const char *p)
{
	struct stat x;

	return stat(p, &x) ? 0 : S_ISDIR(x.st_mode) ? 2 : 1;
}

int path_make(const char *p) { return path_exists(p) == 2 || !mkdir(p, 0777); }
void path_program(const char *name, char *out) { fmt(out, PATHLEN, "/nowhere/%s", name); }
int dir_file(const char *dir, int index, char *name) { return 0; }
const U8 *rom_here(void) { return 0; }
int stopped(void) { return 0; }
#endif
