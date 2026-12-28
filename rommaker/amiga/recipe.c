/* SPDX-License-Identifier: MPL-2.0 */
/* recipe.c - recipe files (JSON, the same as the PC's), and paths. In a recipe paths have / and .. and count from the recipe's drawer */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rm.h"

const char *const use_key[] = {"3.1", "ours", "file", "out"};
const char *const low_key[] = {"copy", "blank", "file"};
static const char *const place_key[] = {"", "up", "down"};

/* ---- paths: a root (Volume: or /), then names with / between them */

static int root_len(const char *p)
{
#ifdef __amigaos__
	const char *c = strchr(p, ':');

	return c ? c - p + 1 : 0;
#else
	return *p == '/';
#endif
}

const char *path_file(const char *path)
{
	const char *f = path + root_len(path), *s = strrchr(f, '/');

	return s ? s + 1 : f;
}

void path_drawer(const char *path, char *out)
{
	int n = path_file(path) - path;

	if (n > root_len(path))
		n--;                                    /* without the last / */
	if (n >= PATHLEN)
		n = PATHLEN - 1;
	memmove(out, path, n);
	out[n] = 0;
}

void path_add(char *path, const char *name)
{
	int n = strlen(path);

	if (n > root_len(path) && path[n - 1] != '/' && n < PATHLEN - 1)
		path[n++] = '/';
	fmt(path + n, PATHLEN - n, "%s", name);
}

void path_join(const char *dir, const char *rel, char *out)
{
	char part[PATHLEN], back[PATHLEN];
	int n, r = root_len(rel);

	if (r) {
		fmt(back, sizeof(back), "%s", rel);
		back[r < PATHLEN ? r : PATHLEN - 1] = 0;
		rel += r;
	} else
		fmt(back, sizeof(back), "%s", dir);
	while (*rel) {
		n = strcspn(rel, "/\\");
		if (n && n < PATHLEN) {
			memcpy(part, rel, n);
			part[n] = 0;
			if (!strcmp(part, ".."))
				path_drawer(back, back);
			else if (strcmp(part, "."))
				path_add(back, part);
		}
		rel += n + !!rel[n];
	}
	strcpy(out, back);
}

/* p as seen from the drawer 'here', or as it is if it lies on another volume */
static void path_near(const char *here, const char *p, char *out)
{
	int i, same, r = root_len(p), ups = 0, n = 0;

	out[0] = 0;
	if (!r || root_len(here) != r) {
		fmt(out, PATHLEN, "%s", p);
		return;
	}
	for (i = 0, same = 0; ; i++) {                  /* how much both have in common, up to the end of a name */
		int a = here[i], b = p[i], ea = !a || a == '/', eb = !b || b == '/';

		if (i >= r && ea && eb)
			same = i;
		if (i == r - 1)
			same = r;
#ifdef __amigaos__
		if (a >= 'A' && a <= 'Z') a += 32;
		if (b >= 'A' && b <= 'Z') b += 32;
#endif
		if (a != b || !a)
			break;
	}
	if (i < r) {
		fmt(out, PATHLEN, "%s", p);
		return;
	}
	for (i = same + (here[same] == '/'); here[i]; i++)
		if (here[i] == '/')
			ups++;
	if (here[same] && here[same + (here[same] == '/')])
		ups++;
	while (ups-- && n < PATHLEN - 4) {
		strcpy(out + n, "../");
		n += 3;
	}
	fmt(out + n, PATHLEN - n, "%s", p + same + (p[same] == '/'));
	if (!out[0])
		strcpy(out, ".");
	else if ((n = strlen(out)) && out[n - 1] == '/')
		out[n - 1] = 0;
}

/* ---- reading JSON: one pass, the values go where they belong */

static struct { const char *p, *end; const char *fault; } js;

static int skip(void)
{
	while (js.p < js.end && (*js.p == ' ' || *js.p == '\t' || *js.p == '\n' || *js.p == '\r'))
		js.p++;
	return js.p < js.end ? *js.p : 0;
}

static int want(int c)
{
	if (skip() != c) {
		if (!js.fault)
			js.fault = js.p;
		return 0;
	}
	js.p++;
	return 1;
}

static int hex4(const char *p, int *v)
{
	int i, c;

	for (*v = 0, i = 0; i < 4; i++) {
		c = p[i] | 32;
		if (c >= '0' && c <= '9') c -= '0';
		else if (c >= 'a' && c <= 'f') c -= 'a' - 10;
		else return 0;
		*v = *v * 16 + c;
	}
	return 1;
}

/* a text; what the Amiga's character set does not have becomes ? */
static int text(char *out, int size)
{
	int n = 0, c, v;

	if (!want('"'))
		return 0;
	while (js.p < js.end && *js.p != '"') {
		c = (U8)*js.p++;
		if (c == '\\' && js.p < js.end) {
			c = *js.p++;
			if (c == 'n') c = '\n';
			else if (c == 't') c = '\t';
			else if (c == 'u' && js.end - js.p >= 4 && hex4(js.p, &v)) {
				js.p += 4;
				c = v < 256 ? v : '?';
			}
		} else if (c >= 0xC0 && js.p < js.end && (*js.p & 0xC0) == 0x80) {      /* UTF-8 */
			v = c & (c >= 0xF0 ? 7 : c >= 0xE0 ? 15 : 31);
			while (js.p < js.end && (*js.p & 0xC0) == 0x80)
				v = v << 6 | (*js.p++ & 63);
			c = v < 256 ? v : '?';
		}
		if (n < size - 1)
			out[n] = c;
		n++;
	}
	if (n >= size && !js.fault)
		js.fault = js.p;
	out[n < size ? n : size - 1] = 0;
	return want('"');
}

/* a number, true, false or null */
static int number(int *v)
{
	int neg = 0, any = 0;

	skip();
	if (js.end - js.p >= 4 && (!strncmp(js.p, "true", 4) || !strncmp(js.p, "null", 4))) {
		*v = *js.p == 't';
		js.p += 4;
		return 1;
	}
	if (js.end - js.p >= 5 && !strncmp(js.p, "false", 5)) {
		*v = 0;
		js.p += 5;
		return 1;
	}
	if (js.p < js.end && *js.p == '-') {
		neg = 1;
		js.p++;
	}
	for (*v = 0; js.p < js.end && *js.p >= '0' && *js.p <= '9'; js.p++, any = 1)
		*v = *v * 10 + *js.p - '0';
	if (neg)
		*v = -*v;
	if (!any)
		return want('0');
	return 1;
}

/* anything, not looked at */
static int pass(int depth)
{
	static char t[600];
	int c = skip(), close, v;

	if (depth > 8)
		return want(0);
	if (c == '"')
		return text(t, sizeof(t));
	if (c != '{' && c != '[')
		return number(&v);
	close = c == '{' ? '}' : ']';
	js.p++;
	if (skip() == close) {
		js.p++;
		return 1;
	}
	for (;;) {
		if (c == '{' && (!text(t, sizeof(t)) || !want(':')))
			return 0;
		if (!pass(depth + 1))
			return 0;
		if (skip() != ',')
			return want(close);
		js.p++;
	}
}

static int pick(const char *const *list, int n, const char *t)
{
	int i;

	for (i = 0; i < n; i++)
		if (!strcmp(list[i], t))
			return i;
	return -1;
}

static int read_file(const char *here, char **where)
{
	static char t[PATHLEN], full[PATHLEN];

	if (skip() == 'n')
		return pass(0);
	if (!text(t, sizeof(t)))
		return 0;
	free(*where);
	*where = 0;
	if (!t[0])
		return 1;
	path_join(here, t, full);
	return (*where = copy_text(full)) != 0;
}

/* one entry of 'modules' or 'outputs' */
static int entry(const char *here, struct RMod *m, struct ROut *o, char *problem)
{
	static char k[40], t[80];
	int v, have = 0;

	if (!want('{'))
		return 0;
	if (skip() == '}') {
		js.p++;
		goto end;
	}
	do {
		if (!text(k, sizeof(k)) || !want(':'))
			return 0;
		if (m && !strcmp(k, "name")) {
			have |= 1;
			if (!text(m->name, sizeof(m->name)))
				return 0;
		} else if (m && !strcmp(k, "use")) {
			have |= 2;
			if (!text(t, sizeof(t)))
				return 0;
			m->use = pick(use_key, 4, t);
		} else if (m && !strcmp(k, "place")) {
			if (skip() == 'n') {
				if (!pass(0))
					return 0;
			} else if (!text(t, sizeof(t)))
				return 0;
			else
				m->place = pick(place_key, 3, t[0] ? t : "?");
		} else if (m && !strcmp(k, "packed")) {
			if (!number(&m->packed))
				return 0;
		} else if (m && !strcmp(k, "file")) {
			if (!read_file(here, &m->file))
				return 0;
		} else if (o && !strcmp(k, "format")) {
			if (!text(t, sizeof(t)))
				return 0;
			for (v = 0; v < format_count && strcmp(formats[v].name, t); v++)
				;
			if (v == format_count && !problem[0])
				fmt(problem, 200, "unknown format '%s'", t);
			o->format = v;
			have |= 4;
		} else if (o && !strcmp(k, "low")) {
			if (!text(t, sizeof(t)))
				return 0;
			o->low = pick(low_key, 3, t);
			if (o->low < 0 && !problem[0])
				fmt(problem, 200, "'low' is copy, blank or file");
		} else if (o && !strcmp(k, "low file")) {
			if (!read_file(here, &o->lowfile))
				return 0;
		} else if (o && (!strcmp(k, "size") || !strcmp(k, "twice") || !strcmp(k, "swap") || !strcmp(k, "split"))) {
			if (!number(!strcmp(k, "size") ? &o->size : !strcmp(k, "twice") ? &o->twice : !strcmp(k, "swap") ? &o->swap : &o->split))
				return 0;
		} else if (!pass(0))
			return 0;
	} while (skip() == ',' && js.p++);
	if (!want('}'))
		return 0;
end:
	if (problem[0])
		return 1;
	if (m && have != 3)
		fmt(problem, 200, "a module in the recipe has no 'name' or 'use'");
	else if (m && (m->use < 0 || m->place < 0))
		fmt(problem, 200, "%s: 'use' is 3.1, ours, file or out; 'place' is up or down", m->name);
	else if (o && !(have & 4))
		fmt(problem, 200, "an output in the recipe has no 'format'");
	return 1;
}

void recipe_free(struct Recipe *r)
{
	int i;

	for (i = 0; i < r->nmods; i++)
		free(r->mods[i].file);
	for (i = 0; i < r->nouts; i++)
		free(r->outs[i].lowfile);
	memset(r, 0, sizeof(*r));
}

int recipe_read(const char *path, struct Recipe *r)
{
	static char here[PATHLEN], full[PATHLEN], k[40], t[PATHLEN], problem[200];
	int n, v = 0, version = 0, outs = 0, machine = -1;
	char *d;

	memset(r, 0, sizeof(*r));
	r->cpu = 1;
	problem[0] = 0;
	if (!path_full(path, full))
		return fail("cannot read %s", path);
	path_drawer(full, here);
	fmt(r->name, sizeof(r->name), "%s", path_file(full));
	if ((d = strrchr(r->name, '.')) && d != r->name)
		*d = 0;
	if (!(d = (char *)file_read(path, &n)))
		return 0;
	js.p = d;
	js.end = d + n;
	js.fault = 0;
	if (!want('{'))
		goto bad;
	if (skip() != '}')
		do {
			if (!text(k, sizeof(k)) || !want(':'))
				goto bad;
			if (!strcmp(k, "openkick recipe")) {
				if (!number(&version))
					goto bad;
			} else if (!strcmp(k, "name")) {
				if (!text(r->name, sizeof(r->name)))
					goto bad;
			} else if (!strcmp(k, "machine")) {
				if (!text(t, sizeof(t)))
					goto bad;
				machine = pick(machine_key, MACHINES, t);
			} else if (!strcmp(k, "cpu")) {
				if (!text(t, sizeof(t)))
					goto bad;
				if ((v = pick(cpu_key, CPUS, t)) < 0 && !problem[0])
					fmt(problem, sizeof(problem), "'cpu' is 68000 or 68020");
				r->cpu = v < 0 ? 1 : v;
			} else if ((!strcmp(k, "rom") || !strcmp(k, "parts")) && skip() == '"') {
				if (!text(t, sizeof(t)))
					goto bad;
				if (t[0])
					path_join(here, t, k[0] == 'r' ? r->rom : r->parts);
			} else if (!strcmp(k, "modules") || !strcmp(k, "outputs")) {
				int mods = k[0] == 'm';

				if (!want('['))
					goto bad;
				outs |= !mods;
				if (skip() == ']')
					js.p++;
				else {
					do {
						struct RMod *m = 0;
						struct ROut *o = 0;

						if (mods ? r->nmods == MAXROWS : r->nouts == MAXOUTS) {
							fmt(problem, sizeof(problem), "too many %s", k);
							goto bad;
						}
						if (mods)
							m = &r->mods[r->nmods++];
						else {
							o = &r->outs[r->nouts++];
							o->size = 512;
							o->twice = -1;
						}
						if (!entry(here, m, o, problem))
							goto bad;
					} while (skip() == ',' && js.p++);
					if (!want(']'))
						goto bad;
				}
			} else if (!pass(0))
				goto bad;
		} while (skip() == ',' && js.p++);
	if (!want('}'))
		goto bad;
	if (version != 1 || machine < 0) {
		fail("%s is not a recipe this version can read (version or machine)", path);
		goto out;
	}
	if (problem[0]) {
		fail("%s", problem);
		goto out;
	}
	r->machine = machine;
	if (!outs) {
		r->nouts = 1;
		r->outs[0].size = 512;
		r->outs[0].twice = -1;
	}
	free(d);
	return 1;
bad:
	if (problem[0])
		fail("%s", problem);
	else {
		const char *p;

		for (v = 1, p = d; js.fault && p < js.fault; p++)
			v += *p == '\n';
		fail("%s is not a recipe this version can read (line %d)", path, v);
	}
out:
	free(d);
	recipe_free(r);
	return 0;
}

/* ---- writing */

static FILE *wf;

static void put_text(const char *s)
{
	char t[8];

	fputc('"', wf);
	for (; *s; s++) {
		int c = (U8)*s;

		if (c == '"' || c == '\\') {
			fputc('\\', wf);
			fputc(c, wf);
		} else if (c < 32 || c > 126) {
			fmt(t, sizeof(t), "\\u%04x", c);
			fputs(t, wf);
		} else
			fputc(c, wf);
	}
	fputc('"', wf);
}

static void put_pair(const char *before, const char *k, const char *v)
{
	fputs(before, wf);
	put_text(k);
	fputs(": ", wf);
	put_text(v);
}

static void put_flag(const char *k, int v)
{
	fputs(", ", wf);
	put_text(k);
	fputs(v ? ": true" : ": false", wf);
}

int recipe_write(const char *path, const struct Recipe *r)
{
	static char here[PATHLEN], near[PATHLEN], full[PATHLEN];
	int i, ok;

	if (!path_full(path, full))
		return fail("cannot write %s", path);
	path_drawer(full, here);
	if (!(wf = fopen(path, "wb")))
		return fail("cannot write %s", path);
	fputs("{\n  \"openkick recipe\": 1", wf);
	if (r->name[0])
		put_pair(",\n  ", "name", r->name);
	put_pair(",\n  ", "machine", machine_key[r->machine]);
	put_pair(",\n  ", "cpu", cpu_key[r->cpu]);
	if (r->rom[0]) {
		path_near(here, r->rom, near);
		put_pair(",\n  ", "rom", near);
	}
	if (r->parts[0]) {
		path_near(here, r->parts, near);
		put_pair(",\n  ", "parts", near);
	}
	fputs(",\n  \"modules\": [", wf);
	for (i = 0; i < r->nmods; i++) {
		const struct RMod *m = r->mods + i;

		put_pair(i ? ",\n    {" : "\n    {", "name", m->name);
		put_pair(", ", "use", use_key[m->use]);
		if (m->packed)
			put_flag("packed", 1);
		if (m->place)
			put_pair(", ", "place", place_key[m->place]);
		if (m->file && m->use == USE_FILE) {
			path_near(here, m->file, near);
			put_pair(", ", "file", near);
		}
		fputc('}', wf);
	}
	fputs(r->nmods ? "\n  ],\n  \"outputs\": [" : "],\n  \"outputs\": [", wf);
	for (i = 0; i < r->nouts; i++) {
		const struct ROut *o = r->outs + i;

		put_pair(i ? ",\n    {" : "\n    {", "format", formats[o->format].name);
		if (o->size == 1024) {
			fputs(", \"size\": 1024", wf);
			put_pair(", ", "low", low_key[o->low]);
			if (o->low == LOW_FILE && o->lowfile) {
				path_near(here, o->lowfile, near);
				put_pair(", ", "low file", near);
			}
		}
		if (o->twice >= 0)
			put_flag("twice", o->twice);
		if (!strcmp(formats[o->format].name, "custom")) {
			put_flag("swap", o->swap);
			put_flag("split", o->split);
		}
		fputc('}', wf);
	}
	fputs(r->nouts ? "\n  ]\n}\n" : "]\n}\n", wf);
	ok = !ferror(wf);
	if (fclose(wf) || !ok)
		return fail("cannot write %s", path);
	return 1;
}

void recipe_new(struct Recipe *r, int machine, int cpu)
{
	const struct Ours *o;
	const struct Preset *p;
	int i;

	memset(r, 0, sizeof(*r));
	r->machine = machine;
	r->cpu = cpu;
	fmt(r->name, sizeof(r->name), "openkick-%s", machine_key[machine]);
	for (i = 0; r->name[i]; i++)
		if (r->name[i] >= 'A' && r->name[i] <= 'Z')
			r->name[i] += 32;
	for (o = ours_table; o->name; o++)
		if (o == ours(o->name, machine, cpu)) {
			strcpy(r->mods[r->nmods].name, o->name);
			r->mods[r->nmods++].use = USE_OURS;
		}
	for (p = preset_table; p->name; p++) {                  /* what a release packs, moves and leaves out */
		if (!(p->machines >> machine & 1))
			continue;
		for (i = 0; i < r->nmods && strcmp(r->mods[i].name, p->name); i++)
			;
		if (i == r->nmods)
			strcpy(r->mods[r->nmods++].name, p->name);
		if (p->out)
			r->mods[i].use = USE_OUT;
		r->mods[i].packed = p->packed;
		r->mods[i].place = p->place;
	}
	r->nouts = 2;
	for (i = 0; i < 2; i++) {
		r->outs[i].size = 512;
		r->outs[i].twice = -1;
	}
	while (strcmp(formats[r->outs[1].format].name, strcmp(machine_key[machine], "A2000") ? "eproms" : "eprom"))
		r->outs[1].format++;
}
