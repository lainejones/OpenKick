/* SPDX-License-Identifier: MPL-2.0 */
/* toolmain.c - RomTool's command line. Without a file, or with nothing to do, or from Workbench: the window (toolgui.c) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rt.h"

int gui_main(const char *file, const char *second, void *wbstart);

#ifdef __amigaos__
#include <proto/dos.h>
#include <proto/exec.h>
#include <workbench/startup.h>
const char version[] = "$VER: RomTool 1.0 (1.1.2027) MPL-2.0";
#define TEMPLATE "FILE,SECOND,SHOW/S,SPLIT/K,COMPARE/K,REMOVE/K,REPLACE/K,ADD/K,TOGETHER/S,SAVE/K,FOR/K,TWICE/S,PART/K,UNKNOWN/S"
#endif
enum { A_FILE, A_SECOND, A_SHOW, A_SPLIT, A_COMPARE, A_REMOVE, A_REPLACE, A_ADD, A_TOGETHER, A_SAVE, A_FOR, A_TWICE, A_PART, A_UNKNOWN, A_COUNT };

static char t[600];

static void show(struct Rom *r)
{
	int i, k;

	for (i = 0; i < r->ndid; i++)
		printf("  %s\n", r->did[i]);
	for (i = 0; i < r->nparts; i++) {
		struct Part *p = r->parts + i;

		puts(p->title);
		if (p->problem[0])
			printf("  %s\n", p->problem);
		for (k = 0; k < p->nmods; k++) {
			struct Mod *m = p->mods + k;
			char name[29];

			fmt(name, sizeof(name), "%s", m->name);
			fmt(t, sizeof(t), "  %06x-%06x %7d  %-28s %-8s %-10s %4d addresses", m->start, m->end, m->end - m->start, name, m->version,
			    m->ntags ? sure_text[m->sure] : "", m->nrel);
			puts(t);
		}
	}
}

static struct Item *find(struct Edit *e, int n, const char *name, int *part)
{
	int i, k;

	for (i = 0; i < n; i++)
		for (k = 0; k < e[i].n; k++)
			if (e[i].items[k]->ntags && same_text(e[i].items[k]->name, name)) {
				*part = i;
				return e[i].items[k];
			}
	return 0;
}

static int change(struct Rom *r, char **a)
{
	static struct Edit e[MAXPARTS];
	static char said[1200], names[80];
	struct Item *it, *old;
	int i, way = 0, part = -1, n, at = 0, ok = 0;
	U8 *d = 0;

	if (a[A_FOR]) {
		for (way = 0; way < WAYS && !same_text(way_key[way], a[A_FOR]); way++)
			;
		if (way == WAYS)
			return fail("FOR: plain, eprom or eproms");
	}
	if (a[A_PART]) {
		part = a[A_PART][0] - '1';
		if (part < 0 || part >= r->nparts || a[A_PART][1])
			return fail("PART: 1 to %d", r->nparts);
	}
	if (path_exists(a[A_SAVE]) && path_same(a[A_SAVE], r->path))
		return fail("that is the ROM you opened. Choose another name");
	for (i = 0; i < r->nparts; i++)
		if (!edit_open(e + i, r->parts + i))
			goto end;
	if (a[A_REMOVE]) {
		if (!(it = find(e, r->nparts, a[A_REMOVE], &at))) {
			fail("there is no %s in this ROM", a[A_REMOVE]);
			goto end;
		}
		edit_remove(e + at, it);
	}
	if (a[A_REPLACE]) {
		if (!(it = edit_take(e, a[A_REPLACE])))
			goto end;
		if (!(old = find(e, r->nparts, it->name, &at))) {
			fail("there is no %s in this ROM", it->name);
			goto end;
		}
		if (at && !(it = edit_take(e + at, a[A_REPLACE])))
			goto end;
		edit_replace(e + at, old, it);
	}
	if (a[A_ADD]) {
		at = part < 0 ? r->nparts - 1 : part;
		if (!(it = edit_take(e + at, a[A_ADD])) || !edit_add(e + at, it))
			goto end;
	}
	if (!(d = rom_changed(r, e, part, a[A_TOGETHER] != 0, &n, said, sizeof(said))) || !save_image(d, n, a[A_SAVE], way, a[A_TWICE] != 0, names, sizeof(names)))
		goto end;
	if (said[0])
		puts(said);
	printf("written and read back: %s\n", names);
	ok = 1;
end:
	free(d);
	for (i = 0; i < r->nparts; i++)
		edit_close(e + i);
	return ok;
}

static int run(char **a)
{
	struct Rom *r = rom_open(a[A_FILE], a[A_SECOND], !a[A_UNKNOWN]), *q;
	struct Diff *l;
	int i, n, ok = 1;

	if (!r)
		return 0;
	if (a[A_SHOW])
		show(r);
	if (a[A_COMPARE]) {
		if (!(q = rom_open(a[A_COMPARE], 0, 1)))
			ok = 0;
		else {
			ok = (n = rom_compare(r, q, &l)) >= 0;
			for (i = 0; i < n; i++) {
				char name[29];

				fmt(name, sizeof(name), "%s", l[i].name);
				fmt(t, sizeof(t), "  %-28s %-8s %-8s %s", name, l[i].a, l[i].b, how_text[l[i].how]);
				puts(t);
			}
			if (n >= 0)
				free(l);
			rom_close(q);
		}
	}
	if (ok && a[A_SPLIT]) {
		if ((n = rom_split(r, a[A_SPLIT])))
			printf("%d files -> %s\n", n, a[A_SPLIT]);
		else
			ok = 0;
	}
	if (ok && a[A_SAVE])
		ok = change(r, a);
	rom_close(r);
	return ok;
}

static int command(char **a)
{
	if ((a[A_REMOVE] || a[A_REPLACE] || a[A_ADD]) && !a[A_SAVE]) {
		puts("RomTool: say where the changed ROM shall go: SAVE file");
		return 20;
	}
	if (run(a))
		return 0;
	printf("RomTool: %s\n", rm_err);
	return 20;
}

#ifdef __amigaos__
int main(int argc, char **argv)
{
	LONG a[A_COUNT] = {0};
	struct RDArgs *rd;
	int rc;

	if (!argc)
		return gui_main(0, 0, argv);
	if (!(rd = ReadArgs(TEMPLATE, a, 0))) {
		PrintFault(IoErr(), "RomTool");
		return 20;
	}
	if (!a[A_FILE] || !(a[A_SHOW] || a[A_SPLIT] || a[A_COMPARE] || a[A_SAVE] || a[A_REMOVE] || a[A_REPLACE] || a[A_ADD]))
		rc = gui_main((char *)a[A_FILE], (char *)a[A_SECOND], 0);
	else
		rc = command((char **)a);
	FreeArgs(rd);
	return rc;
}
#else
/* on a PC, for the tests: the same words */
int main(int argc, char **argv)
{
	static const char *const word[] = {"", "SECOND", "SHOW", "SPLIT", "COMPARE", "REMOVE", "REPLACE", "ADD", "TOGETHER", "SAVE", "FOR", "TWICE", "PART", "UNKNOWN"};
	char *a[A_COUNT] = {0};
	int i, k;

	for (i = 1; i < argc; i++) {
		for (k = 1; k < A_COUNT && strcmp(argv[i], word[k]); k++)
			;
		if (k == A_COUNT)
			a[A_FILE] = argv[i];
		else if (k == A_SHOW || k == A_TOGETHER || k == A_TWICE || k == A_UNKNOWN)
			a[k] = "";
		else if (i + 1 < argc)
			a[k] = argv[++i];
	}
	return a[A_FILE] ? command(a) : 20;
}
#endif
