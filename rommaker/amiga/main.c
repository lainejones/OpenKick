/* SPDX-License-Identifier: MPL-2.0 */
/* main.c - the command line. Without arguments, or from Workbench: the window (gui.c) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rm.h"

int gui_main(const char *recipe, const char *rom, const char *parts, void *wbstart);

#ifdef __amigaos__
#include <proto/dos.h>
#include <proto/exec.h>
#include <workbench/startup.h>
const char version[] = "$VER: RomMaker 1.0 (23.12.2026) MPL-2.0";
#define TEMPLATE "RECIPE,NEW/K,SHOW/S,MAKE/K,ROM/K,PARTS/K,ANYWAY/S,FORMATS/S"
#endif
enum { A_RECIPE, A_NEW, A_SHOW, A_MAKE, A_ROM, A_PARTS, A_ANYWAY, A_FORMATS, A_COUNT };

static struct Recipe recipe;

static void line(void *user, int level, const char *text)
{
	static char t[TEXTLEN + 20];

	if (!strncmp(text, "written ", 8) || !strncmp(text, "read back", 9))
		fmt(t, sizeof(t), "%s", text);
	else
		fmt(t, sizeof(t), "%-8s %s", level_name[level], text);
	puts(t);
}

static int show(struct Build *b, int *left)
{
	static U8 half[MAXROWS];
	static char t[200], num[3][16];
	int i;

	if (!build_halves(b, half, left))
		return 0;
	fmt(t, sizeof(t), "%-24s %-5s %-6s %-6s %8s %8s %8s", "module", "use", "packed", "half", "3.1", "ours", "in ROM");
	puts(t);
	for (i = 0; i < b->nrows; i++) {
		struct Row *r = b->rows + i;
		struct Code *c;

		num[0][0] = num[1][0] = num[2][0] = 0;
		if (r->item && b->rom)
			fmt(num[0], 16, "%d", r->old.n);
		if (ours(r->name, b->machine, b->cpu)) {
			c = row_plain(b, r, USE_OURS);
			fmt(num[1], 16, c ? "%d" : "missing", c ? c->n : 0);
		}
		if (r->use != USE_OUT) {
			if (!(c = row_code(b, r)))
				return 0;
			fmt(num[2], 16, "%d", c->n);
		}
		fmt(t, sizeof(t), "%-24s %-5s %-6s %-6s %8s %8s %8s", r->name, use_key[r->use], r->packed ? "yes" : "", half[i] < 2 ? half_name[half[i]] : "",
		    num[0], num[1], num[2]);
		puts(t);
	}
	puts(space_text(left, t, sizeof(t)));
	return 1;
}

static int run(char **a)
{
	static char full[A_COUNT][PATHLEN];
	struct Build *b;
	struct Row *moved[3];
	struct Msg *m;
	int i, n, left[2], level, rc = 0;

	if (a[A_FORMATS]) {
		for (i = 0; i < format_count; i++) {
			fmt(full[0], PATHLEN, "%-10s %-58s %s KB", formats[i].name, formats[i].title, formats[i].mega ? "512 or 1024" : "512");
			puts(full[0]);
		}
		return 0;
	}
	if (!a[A_RECIPE] || !!a[A_NEW] + !!a[A_SHOW] + !!a[A_MAKE] != 1) {
		fail("name a recipe and one of NEW, SHOW, MAKE");
		return 20;
	}
	for (i = A_ROM; i <= A_PARTS; i++)
		if (a[i]) {
			if (!path_full(a[i], full[i])) {
				fail("cannot read %s", a[i]);
				return 20;
			}
			a[i] = full[i];
		}
	if (a[A_NEW]) {
		const char *name = a[A_NEW];

		if (same_text(name, "A500") || same_text(name, "A600"))
			name = "A2000";
		for (i = 0; i < MACHINES && !same_text(machine_key[i], name); i++)
			;
		if (i == MACHINES) {
			fail("machines: A4000, A1200, CD32, A2000 (A500, A600)");
			return 20;
		}
		if (path_exists(a[A_RECIPE])) {
			fail("%s is there already", a[A_RECIPE]);
			return 20;
		}
		recipe_new(&recipe, i, 1);
		if (!(b = build_open(&recipe, a[A_ROM], a[A_PARTS])))
			return 20;
		if ((n = build_fit(b, moved)) == -1) {
			build_row(b, "icon.library")->packed = 1;
			puts("icon.library packed, so that it fits");
			n = build_fit(b, moved);
		}
		if (n == -1)
			puts("not everything fits: pack modules or leave some out");
		if (n > 0) {
			fputs("to the other half, so that it fits:", stdout);
			for (i = 0; i < n; i++)
				printf("%s %s", i ? "," : "", moved[i]->name);
			puts("");
		}
		build_recipe(b, &recipe);
		if (n < -1 || !recipe_write(a[A_RECIPE], &recipe) || !show(b, left))
			rc = 20;
		build_close(b);
		return rc;
	}
	if (!recipe_read(a[A_RECIPE], &recipe) || !(b = build_open(&recipe, a[A_ROM], a[A_PARTS])))
		return 20;
	if (a[A_SHOW]) {
		if (!show(b, left))
			rc = 20;
		else {
			n = left[0] >= 0 && left[1] >= 0;
			if ((n && !build_image(b)) || (level = build_check(b, n)) < 0)
				rc = 20;
			else {
				for (m = b->msgs; m; m = m->next)
					line(0, m->level, m->text);
				rc = !n || level == ERROR ? 10 : 0;
			}
		}
	} else if (!write_all(b, &recipe, a[A_MAKE], a[A_ANYWAY] != 0, line, 0)) {
		if (!strcmp(rm_err, "nothing written because of the warnings"))
			fail("nothing written because of the warnings (ANYWAY writes all the same)");
		rc = 20;
	}
	build_close(b);
	return rc;
}

#ifdef __amigaos__
int main(int argc, char **argv)
{
	LONG a[A_COUNT] = {0};
	struct RDArgs *rd;
	int rc;

	if (!argc)
		return gui_main(0, 0, 0, argv);
	if (!(rd = ReadArgs(TEMPLATE, a, 0))) {
		PrintFault(IoErr(), "RomMaker");
		return 20;
	}
	if (!a[A_NEW] && !a[A_SHOW] && !a[A_MAKE] && !a[A_FORMATS])
		rc = gui_main((char *)a[A_RECIPE], (char *)a[A_ROM], (char *)a[A_PARTS], 0);
	else if ((rc = run((char **)a)) == 20)
		printf("RomMaker: %s\n", rm_err);
	recipe_free(&recipe);
	FreeArgs(rd);
	return rc;
}
#else
/* on a PC, for the tests: the same words */
int main(int argc, char **argv)
{
	static const char *const word[] = {"", "NEW", "SHOW", "MAKE", "ROM", "PARTS", "ANYWAY", "FORMATS"};
	char *a[A_COUNT] = {0};
	int i, k, rc;

	for (i = 1; i < argc; i++) {
		for (k = 1; k < A_COUNT && strcmp(argv[i], word[k]); k++)
			;
		if (k == A_COUNT)
			a[A_RECIPE] = argv[i];
		else if (k == A_SHOW || k >= A_ANYWAY)
			a[k] = "";
		else if (i + 1 < argc)
			a[k] = argv[++i];
	}
	if ((rc = run(a)) == 20)
		printf("RomMaker: %s\n", rm_err);
	recipe_free(&recipe);
	return rc;
}
#endif
