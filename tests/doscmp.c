/* SPDX-License-Identifier: MPL-2.0 */
/* doscmp GROUP... [SEED COUNT] - asks dos.library and prints the answers, without addresses, so that 3.1's can be compared with ours (tests/dostest.py runs it).
 * Groups: path split num item args pat match date sdate fault field, and the same with random input: rpath rnum ritem rargs rpat rdate rsdate */
#include <exec/exec.h>
#include <dos/dosextens.h>
#include <dos/dosasl.h>
#include <dos/rdargs.h>
#include <dos/datetime.h>
#include <dos/dostags.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef OURS
#include "ours.h"                               /* tests/dostext.c: our functions in the place of the library's */
#endif
static ULONG seed = 1; static int count = 300;
static ULONG rnd(ULONG n) { seed = seed * 1103515245 + 12345; return (seed >> 12 & 0xfffff) % n; }
static void show(const char *s, int n) { int i; putchar('"'); for (i = 0; n < 0 ? s[i] : i < n; i++) { UBYTE c = s[i]; if (c >= 32 && c < 127 && c != '"' && c != '\\') putchar(c); else printf("\\%02x", c); } putchar('"'); }
static void err(void) { printf(" err %ld\n", IoErr()); }
/* a random text from an alphabet */
static char *text(char *b, const char *from, int most) { int n = rnd(most + 1), k = strlen(from), i; for (i = 0; i < n; i++) b[i] = from[rnd(k)]; b[i] = 0; return b; }

static void path1(char *s) { printf("path "); show(s, -1); printf(" file %ld path %ld\n", (LONG)(FilePart(s) - (STRPTR)s), (LONG)(PathPart(s) - (STRPTR)s)); }
static void add1(char *a, char *f, int n) { char b[300]; LONG r; int i; memset(b, '#', sizeof(b)); strcpy(b, a); SetIoErr(77); r = AddPart(b, f, n); printf("add "); show(a, -1); printf("+"); show(f, -1); printf(" %d: %ld ", n, r); show(b, -1); for (i = strlen(b) + 1; i < 300 && (b[i] == '#' || i <= (int)strlen(a)); i++) ; if (i < 300) printf(" touched %d", i); err(); }
static void path(void)
{
    static char *p[] = { "", "a", "a/b", "a:", "a:b", "a:b/c", "a/", "a//", "a//b", "/", "//", "/a", "//a", ":", ":a", ":a/b", "a:/b", "a:b/", "a:b//", "a:b:c", "a/b:c", "a:/", "a:b//c", "a b/c d", 0 };
    static char *f[] = { "", "x", "x/y", "/x", "//x", "/", "//", "///", ":x", ":", "v:x", "v:", "v:/x", "x/", "x:y:z", 0 }; int i, j;
    for (i = 0; p[i]; i++) path1(p[i]);
    for (i = 0; p[i]; i++) for (j = 0; f[j]; j++) add1(p[i], f[j], 100);
    for (i = 0; i < 9; i++) { add1("abc", "def", i); add1("abc/", "def", i); add1("ab:", "def", i); add1("a/b/c", "/d", i); add1("ab", ":d", i); add1("ab", "v:d", i); add1("ab", "", i); }
}
static void rpath(void) { char a[40], f[40]; while (count--) { text(a, "ab/:/", 8); text(f, "xy/:/", 7); path1(a); add1(a, f, rnd(4) ? 40 : rnd(12)); } }

static void split(void)
{
    static char *p[] = { "", "a", "a/b/c", "a//b", "abcdef/gh", "/x", "x/", 0 }; int i, n, o, k;
    for (i = 0; p[i]; i++) for (n = 0; n < 6; n++) { char b[20]; LONG pos = 0; for (k = 0; k < 6; k++) { memset(b, '#', 20); o = pos; pos = SplitName(p[i], '/', b, pos, n); printf("split "); show(p[i], -1); printf(" from %d size %d: %ld ", o, n, pos); show(b, 12); printf("\n"); if (pos < 0) break; }  }
}
static void num1(char *s) { LONG v = 0x55aa55aa, r; SetIoErr(77); r = StrToLong(s, &v); printf("num "); show(s, -1); printf(" %ld %ld", r, v); err(); }
static void num(void)
{
    static char *p[] = { "", " ", "0", "1", "-1", "+1", "- 1", "--1", "+-1", "12x", "x", "  12", "\t12", "\n12", "-", "+", " -", "2147483647", "2147483648", "-2147483648", "-2147483649", "4294967295", "4294967296", "99999999999", "0x10", "007", "1 2", "\xa0""5", 0 }; int i;
    for (i = 0; p[i]; i++) num1(p[i]);
}
static void rnum(void) { char b[40]; while (count--) num1(text(b, "0123456789 -+\t9a", 13)); }

static void item1(char *s, int len, int max)
{
    struct CSource cs; char b[80], in[100]; int k; strcpy(in, s); cs.CS_Buffer = in; cs.CS_Length = len < 0 ? strlen(s) : len; cs.CS_CurChr = 0; printf("item "); show(s, -1); printf(" len %ld max %d:", cs.CS_Length, max);
    for (k = 0; k < 9; k++) { LONG r; memset(b, '#', 80); r = ReadItem(b, max, &cs); printf(" [%ld ", r); show(b, -(b[0] == '#' && r <= 0) ? 1 : -1); printf(" @%ld]", cs.CS_CurChr); if (r == 0 || r == -1 || r == -2) break; }
    printf("\n");
}
static void item(void)
{
    static char *p[] = { "", "a", "a b", " a  b ", "\"a b\" c", "\"a", "\"a\"b", "a\"b\"", "a=b", "a= b", "=a", "=", " = ", "a =b", "\"*\"\"", "\"*n*N*e*E**x*y\"", "a*nb", "\"a*\"", "a;b", ";", "a ;b", "a\nb", "a\n", "\n", "\t a\tb", "\"\"", "\"\" x", "\"a\nb\"", "a\0b", "\"a*", "\"a\" = \"b\"", "=\"a b\"", 0 }; int i, m;
    for (i = 0; p[i]; i++) { item1(p[i], -1, 40); for (m = 0; m < 5; m++) item1(p[i], -1, m); }
    item1("abc def", 2, 40); item1("abc def", 4, 40); item1("\"abc def", 5, 40); item1("a\n", 3, 40);
}
static void ritem(void) { char b[40]; while (count--) item1(text(b, "ab \"*=;\nne\t\" ", 14), -1, rnd(3) ? 40 : rnd(8)); }

static void args1(char *tmpl, char *line, int pre)
{
    LONG a[12]; struct RDArgs *r, *d; char in[200]; int i, n = 0; char *t;
    memset(a, 0, sizeof(a)); if (pre) for (i = 0; i < 12; i++) a[i] = 0x1234; strcpy(in, line);
    d = AllocDosObject(DOS_RDARGS, 0); d->RDA_Source.CS_Buffer = in; d->RDA_Source.CS_Length = strlen(in); d->RDA_Flags = RDAF_NOPROMPT;
    printf("args "); show(tmpl, -1); printf(" <- "); show(line, -1); printf(pre ? " preset:" : ":"); SetIoErr(77); r = ReadArgs(tmpl, a, d);
    if (!r) { printf(" no, cur %ld", d->RDA_Source.CS_CurChr); err(); }
    else {
        printf(r == d ? " yes" : " yes, another"); for (i = 1, t = tmpl; *t; t++) if (*t == ',') i++;
        for (t = tmpl; n < i; n++) {
            int m = 0, num = 0, sw = 0; char *e = t; while (*e && *e != ',') { if (*e == '/') { char c = e[1] & 0xdf; if (c == 'M') m = 1; if (c == 'N') num = 1; if (c == 'S' || c == 'T') sw = 1; } e++; }
            printf(" %d=", n); if (!a[n] || a[n] == 0x1234 || sw) printf("%ld", a[n]);
            else if (m) { LONG *l = (LONG *)a[n]; printf("{"); for (; *l; l++) { if (num) printf("%ld ", *(LONG *)*l); else { show((char *)*l, -1); printf(" "); } } printf("}"); }
            else if (num) printf("#%ld", *(LONG *)a[n]); else show((char *)a[n], -1);
            t = *e ? e + 1 : e;
        }
        printf(" cur %ld", d->RDA_Source.CS_CurChr); err(); FreeArgs(r);
    }
    FreeDosObject(DOS_RDARGS, d);
}
static char *tmpls[] = { "A", "A/A", "A/K", "A/S", "A/N", "A/T", "A/F", "A/M", "A/A,B", "A,B/A", "A/M,B/A", "A/M,B/A,C/A", "A/A/M,B/K", "FROM/M,TO/A", "FROM/A,TO=AS/K,ALL/S", "NAME=N=X/K/A,B/N,C/S", "A/K/N,B/F", "A/M/N", "A/S,B/M,C/K", "A/T,B/T", "A/K/F", "A/A,B/F", "FILES/M/A,OPT/K", "A,B,C", "A/N/A,B/K/N/A", "A/M,B/S,C/K/N", "A/K/S,B", 0 };
static void args(void)
{
    static char *l[] = { "", "\n", "x\n", "x y\n", "x y z\n", "x y z w\n", "a x\n", "A=x\n", "a = x\n", "a=\n", "a\n", "b x y\n", "b=x a=y\n", "5\n", "-5 7\n", "a 5 b 6\n", "5x\n", "\"x y\" z\n", "\"a\" x\n", "\"x\n", "to x from y\n", "x to y all\n", "as=y x\n", "x n=5 c\n", "x c 5\n", "a on\n", "a off b yes\n", "a no\n", "x ; y\n", "?\n", "x ?\n", "a \"\" b\n", "all all x to z\n", "x y opt z\n", "a b\n", 0 }; int i, j;
    for (i = 0; tmpls[i]; i++) for (j = 0; l[j]; j++) args1(tmpls[i], l[j], 0);
    for (i = 0; tmpls[i]; i++) { args1(tmpls[i], "\n", 1); args1(tmpls[i], "x\n", 1); args1(tmpls[i], "a\n", 1); }
    for (i = 0; tmpls[i]; i++) { args1(tmpls[i], "x", 0); args1(tmpls[i], "a x", 0); }
}
static void rargs(void)
{
    static char *w[] = { "a", "b", "c", "A", "x", "yy", "5", "-12", "\"a b\"", "=", "a=", "b=", "to", "from", "\"\"", "on", "yes", "=x", "a=5", "\"b\"", "n", "opt", ";", "\"", "a=b", "all", "name=5" }; int n;
    for (n = 0; tmpls[n]; n++) ;
    while (count--) { char b[200]; int k = rnd(7); b[0] = 0; while (k--) { strcat(b, w[rnd(sizeof(w) / 4)]); strcat(b, rnd(6) ? " " : "  "); } if (rnd(9)) strcat(b, "\n"); args1(tmpls[rnd(n)], b, 0); }
}
static void find(void)
{
    static char *k[] = { "A", "a", "B", "AS", "to", "S", "", "FROM", "FRO", "all", "X", "A/K", 0 }; int i, j;
    for (i = 0; tmpls[i]; i++) for (j = 0; k[j]; j++) { LONG r = FindArg(tmpls[i], k[j]); printf("find "); show(k[j], -1); printf(" in "); show(tmpls[i], -1); printf(" %ld\n", r); }
}

static void pat1(char *p, int size, char **names, int raw)
{
    int c; for (c = 0; c < 2; c++) {
        static char b[600]; LONG r; int i; memset(b, 0x55, sizeof(b)); SetIoErr(77); r = c ? ParsePatternNoCase(p, b, size) : ParsePattern(p, b, size); printf(c ? "nocase " : "pat "); show(p, -1); printf(" size %d: %ld", size, r); if (r < 0) { err(); continue; }
        if (raw) { printf(" "); show(b, -1); } for (i = size; i < 600 && b[i] == 0x55; i++) ; if (i < 600) printf(" BEYOND %d", i);
        printf(" :"); for (i = 0; names[i]; i++) { SetIoErr(77); printf("%ld", c ? MatchPatternNoCase(b, names[i]) : MatchPattern(b, names[i])); if (IoErr() != 77 && IoErr()) printf("(%ld)", IoErr()); } printf("\n");
    }
}
static char *names[] = { "", "a", "b", "A", "ab", "ba", "abc", "aaa", "aab", "a.info", "x.info", ".info", "a#b", "#", "?", "a?b", "(", "ab|", "~a", "'", "%", "c", "ac", "bc", "abab", "[a]", "-", "*", "a*b", "\xe4", "\xc4", "aBc", "z", 0 };
static char *pats[] = { "", "a", "ab", "#?", "#a", "a#?", "#?a", "#?.info", "~(#?.info)", "?", "??", "?b", "(a|b)", "(a|b|)", "(a|%)b", "#(ab)", "#(a|b)", "~a", "~(a|b)", "~~a", "[a]", "[ab]", "[a-c]", "[~a]", "[~a-b]", "[A-Z]", "[a", "a]", "[]", "[-a]", "[a-]", "'#", "'?", "a'#b", "''", "'", "#", "a#", "##a", "#%", "%", "%a", "a%", "(", ")", "(a", "a)", "()", "(a)(b)", "a|b", "|", "a|", "(a|b)c", "((a))", "((a|b)|c)", "~", "~#?", "a~b", "a~(b)", "#~a", "#[ab]", "#[~a]", "*", "a*", "*b", "#?#?", "#?a#?b#?", "[a-cx-z]", "['a]", "[a']b]", "(#?.info|a)", "~(a)#?", "\xe4", "\xc4", "[\xe4]", "a'", "#?(a|b)", "#(a#?)", "(~a|b)", "#'a", "[b-a]", "#(#a)", "~(#?a#?)", "%#a", "(%|a)", "'*", "'c", "a'b", "'%", "'(", "')", "'|", "'[", "']", "'~", "'-", "#'#a", "#'?", "['-a]", "[a'-c]", "~'a", "~|", "(~)", "(~|a)", "#(~a)", "#(~a)b", "~#a", "~#ab", "~(a#?)b", "(~a)b", "#~ab", "~~~a", "#(a|~b)", "~(~a)", 0 };
static void pat(void) { int i; for (i = 0; pats[i]; i++) pat1(pats[i], 200, names, 1); for (i = 0; pats[i]; i++) { int l = strlen(pats[i]), s; for (s = l; s <= 2 * l + 3; s++) pat1(pats[i], s, names + 32, 0); } }
static void rpat(void) { char b[40]; while (count--) { static char nm[12][12]; static char *l[13]; int i; for (i = 0; i < 12; i++) l[i] = text(nm[i], rnd(3) ? "ab" : "abcA#?'", 7); pat1(text(b, rnd(2) ? "ab#?(|)~" : "abc#?(|)~[-]%'*a", 11), 200, l, 1); } }

/* mostly ~ */
static void npat(void) { static char *k[] = { "", "a", "b", "aa", "ab", "ba", "bb", "aaa", "aab", "aba", "abb", "baa", "bab", "bba", "bbb", "abab", 0 }; char b[40]; while (count--) pat1(text(b, "ab~~#?(|)ab#~", 7), 200, k, 1); }

static void date1(LONG d, LONG m, LONG t, int f, int fl)
{
    struct DateTime dt; char a[40], b[40], c[40]; LONG r; memset(a, '#', 40); memset(b, '#', 40); memset(c, '#', 40); dt.dat_Stamp.ds_Days = d; dt.dat_Stamp.ds_Minute = m; dt.dat_Stamp.ds_Tick = t; dt.dat_Format = f; dt.dat_Flags = fl; dt.dat_StrDay = a; dt.dat_StrDate = b; dt.dat_StrTime = c;
    SetIoErr(77); r = DateToStr(&dt); printf("date %ld %ld %ld format %d flags %d: %ld ", d, m, t, f, fl, r); show(a, 18); show(b, 18); show(c, 18); printf(" %ld %ld %ld", dt.dat_Stamp.ds_Days, dt.dat_Stamp.ds_Minute, dt.dat_Stamp.ds_Tick); err();
}
static void date(void)
{
    static LONG d[] = { 0, 1, 58, 59, 60, 364, 365, 366, 789, 790, 7999, 8000, 8034, 8035, 8036, 10000, 17897, 17898, 28123, 36500, 44561, 46385, 65535, 100000, -1, 0x7fffffff }; struct DateStamp now; int i, f; struct DateStamp x, y;
    for (i = 0; i < sizeof(d) / 4; i++) for (f = 0; f < 6; f++) date1(d[i], i * 57, i * 119, f, 0);
    for (i = 0; i < 6; i++) { date1(8000, 1439 + i, 2999, 0, 0); date1(8000, 0, 2998 + i, 0, 0); } date1(8000, -1, 0, 0, 0); date1(8000, 0, -1, 0, 0); date1(8000, 1, 1, 0, 2); date1(8000, 1, 1, -1, 0);
    DateStamp(&now); for (i = -9; i < 4; i++) date1(now.ds_Days + i, 1, 1, i & 3, 1);
    for (i = 0; i < 27; i++) { x.ds_Days = i % 3; x.ds_Minute = i / 3 % 3; x.ds_Tick = i / 9; y.ds_Days = y.ds_Minute = y.ds_Tick = 1; printf("%ld ", (LONG)CompareDates(&x, &y)); } x.ds_Days = -1; printf("%ld\n", (LONG)CompareDates(&x, &y));
}
static void rdate(void) { while (count--) date1(rnd(2) ? rnd(37000) : rnd(1000000), rnd(1440), rnd(3000), rnd(4), 0); }
static void sdate1(char *d, char *t, int f, int fl)
{
    struct DateTime dt; LONG r; dt.dat_Stamp.ds_Days = 5000; dt.dat_Stamp.ds_Minute = 600; dt.dat_Stamp.ds_Tick = 700; dt.dat_Format = f; dt.dat_Flags = fl; dt.dat_StrDay = 0; dt.dat_StrDate = d; dt.dat_StrTime = t; SetIoErr(77);
    r = StrToDate(&dt); printf("sdate "); if (d) show(d, -1); printf(" "); if (t) show(t, -1); printf(" format %d flags %d: %ld  %ld %ld %ld", f, fl, r, dt.dat_Stamp.ds_Days, dt.dat_Stamp.ds_Minute, dt.dat_Stamp.ds_Tick); err();
}
static void sdate(void)
{
    static char *d[] = { "", "24-Dec-92", "24-dec-92", "24-DECEMBER-92", "1-Jan-78", "31-Dec-77", "1-Jan-00", "31-Dec-45", "1-Jan-46", "29-Feb-92", "29-Feb-93", "30-Feb-92", "31-Apr-90", "0-Jan-90", "32-Jan-90", "92-12-24", "12-24-92", "24-12-92", "24-12-1992", "1992-12-24", "24/12/92", "24 Dec 92", "24-Dec", "24-Dec-9", "24-Dec-992", "4-Dec-92", "04-Dec-92", " 24-Dec-92", "24-Dec-92 ", "24-Dec-92x", "today", "Tomorrow", "YESTERDAY", "monday", "Tues", "sun", "friday", "xx", "-", "--", "1-1-1", "24-Dex-92", "24-De-92", "24-Jun-92", "24-Ma-92", "24.12.92", 0 };
    static char *t[] = { "", "0:0", "12:34", "12:34:56", "1:2:3", "24:00", "23:59:59", "12:60", "12:34:60", "12", "12:", ":12", "12:34:", "12:3x", " 12:34", "12:34 ", "123:4", "12-34", "x", "012:34", "12:034", 0 }; int i, f;
    for (i = 0; d[i]; i++) for (f = 0; f < 4; f++) sdate1(d[i], 0, f, 0);
    for (i = 0; t[i]; i++) sdate1(0, t[i], 0, 0); sdate1("24-Dec-92", "12:34", 0, 0); sdate1("x", "12:34", 0, 0); sdate1("24-Dec-92", "x", 0, 0); sdate1(0, 0, 0, 0);
}
/* what lies behind the end of a text that stops too early: "a|b" stands for a, a zero, b */
static void behind(void)
{
    static char *t[] = { "9", "9|", "9|30", "9|30:20", "9|x", "9|99", "12|7", "12:|7", "12:34|7", "12:34:|7", "12:34:5|7", "|7", "", 0 };
    static char *d[] = { "21", "21|5-92", "21|05-92", "21|x", "21-|5-92", "21-5|92", "21-5|", "21-5-|92", "21-5-9|2", "21-May|92", "|5-92", "13-12-92", "19-12-92", "100-1-1", "300-1-1", "1000-1-1", "1992-1-1", "2000-1-1", "1-100-1", "1-1-100", "1-1-1992", 0 };
    int i, j, f; char b[40], *p;
    for (i = 0; t[i]; i++) { memset(b, 0, 40); strcpy(b, t[i]); if ((p = strchr(b, '|'))) *p = 0; printf("%s ", t[i]); sdate1(0, b, 0, 0); }
    for (i = 0; d[i]; i++) for (f = 0; f < 4; f++) { memset(b, 0, 40); strcpy(b, d[i]); if ((p = strchr(b, '|'))) *p = 0; printf("%s ", d[i]); sdate1(b, 0, f, 0); }
}
static void rsdate(void) { while (count--) { char a[20], b[20]; int k = rnd(4); if (k == 0) sprintf(a, "%ld-%ld-%ld", rnd(33), rnd(14), rnd(101)); else if (k == 1) sprintf(a, "%02ld-%02ld-%02ld", rnd(33), rnd(33), rnd(33)); else if (k == 2) { static char *m = "JanFebMarAprMayJunJulAugSepOctNovDec"; sprintf(a, "%ld-%.3s-%02ld", rnd(33), m + 3 * rnd(12), rnd(100)); } else text(a, "0123-/: Jan", 9); if (rnd(4)) sprintf(b, rnd(2) ? "%ld:%ld:%ld" : "%ld:%02ld", rnd(26), rnd(62), rnd(62)); else text(b, "0123:: 9", 8); sdate1(a, b, rnd(4), rnd(3) ? 0 : 1); if (count % 8 == 0) fflush(stdout); } }

/* where the calendar ends */
static void limit(void)
{
    LONG d; int y, m; static char *mon[] = { "Jan", "Dec" };
    for (d = 24830; d < 24845; d++) date1(d, 1, 1, 0, 0); for (d = 36415; d < 36530; d++) date1(d, 1, 1, 1, 0);
    for (y = 0; y < 100; y++) for (m = 0; m < 2; m++) { char a[20]; sprintf(a, "%d-%s-%02d", m ? 31 : 1, mon[m], y); sdate1(a, 0, 0, 0); }
    for (m = 1; m < 32; m++) { char a[20]; sprintf(a, "%d-Sep-77", m); sdate1(a, 0, 0, 0); sprintf(a, "%d-Oct-77", m); sdate1(a, 0, 0, 0); }
}

static void fault(void)
{
    int i, k; char b[120]; for (i = -3; i < 340; i++) { LONG r; memset(b, '#', 120); b[119] = 0; SetIoErr(77); r = Fault(i, "x", b, 100); printf("fault %d: %ld ", i, r); show(b, -1); err(); if (i > 1 && i < 100) i += 6; }
    for (k = 0; k < 14; k++) { LONG r; memset(b, '#', 120); r = Fault(205, "ab", b, k); printf("fault size %d: %ld ", k, r); show(b, 14); printf("\n"); memset(b, '#', 120); r = Fault(205, 0, b, k); printf(" no header: %ld ", r); show(b, 14); r = Fault(205, "", b, 90); printf(" empty: %ld ", r); show(b, -1); printf("\n"); }
    for (i = -9; i < 9; i++) { LONG r = Fault(i * 100000, 0, b, 100); printf("fault %d: %ld ", i * 100000, r); show(b, -1); printf("\n"); }
}
/* patterns that nest further than a stack of 4 KB goes: an error is fine, a crash is not. Not the same answers as 3.1, whose stack frames have another size */
static void deep(void)
{
    static char pat[900], par[1900], s[900]; int n, i;
    static char *e[] = { "a", "a", "a", "b", "#?", "a", "#?.x", "a", "a#b", "ac", "~a", "a", "~a", "b", "[a]", "b", "(a|b)", "c", 0 };
    for (i = 0; e[i]; i += 2) { SetIoErr(77); ParsePattern(e[i], par, 40); printf("%s: IoErr %ld", e[i], IoErr()); SetIoErr(77); n = MatchPattern(par, e[i + 1]); printf(", %s %d IoErr %ld\n", e[i + 1], n, IoErr()); }
    for (n = 5; n < 800; n = n * 3 / 2) {
        for (i = 0; i < n; i++) s[i] = 'a'; s[n] = 0;
        SetIoErr(77); ParsePattern("#(a|b)", par, 40); i = MatchPattern(par, s); printf("#(a|b) on %d: %d err %ld\n", n, i, IoErr());
        { int k = n < 400 ? n : 400; memset(pat, '(', k); pat[k] = 'a'; memset(pat + k + 1, ')', k); pat[2 * k + 1] = 0; }
        SetIoErr(77); i = ParsePattern(pat, par, 1800); printf("%d brackets: %d err %ld", n < 400 ? n : 400, i, IoErr());
        if (i > 0) { SetIoErr(77); i = MatchPattern(par, "a"); printf(" match %d err %ld", i, IoErr()); } printf("\n"); fflush(stdout);
    }
}
static LONG ticks(void) { struct DateStamp d; DateStamp(&d); return d.ds_Minute * 3000 + d.ds_Tick; }
/* how many calls in a second */
static void speed(void)
{
    static LONG arr[8]; static char buf[300], par[100], a[12], b[16], c[16]; int k; struct DateTime dt; struct RDArgs *rd = AllocDosObject(DOS_RDARGS, 0); LONG v;
    static char *n[] = { "ReadArgs", "Parse #?.info", "Match #?.info", "Match ~(#?.info)", "DateToStr", "StrToDate", "AddPart", "FilePart", "StrToLong", "Fault", 0 };
    for (k = 0; n[k]; k++) {
        LONG t, e, m = 0; int i; t = ticks(); while (ticks() == t) ; t = ticks(); ParsePattern(k == 3 ? "~(#?.info)" : "#?.info", par, 100);
        memset(&dt, 0, sizeof(dt)); dt.dat_Stamp.ds_Days = 5400; dt.dat_StrDay = a; dt.dat_StrDate = b; dt.dat_StrTime = c; if (k == 5) { strcpy(b, "24-Dec-92"); strcpy(c, "12:34:56"); }
        do { for (i = 0; i < 20; i++, m++) switch (k) {
            case 0: memset(arr, 0, sizeof(arr)); rd->RDA_Source.CS_Buffer = "file1 to file2 all\n"; rd->RDA_Source.CS_Length = 19; rd->RDA_Source.CS_CurChr = 0; rd->RDA_DAList = 0; rd->RDA_Buffer = 0; if (ReadArgs("FROM/A,TO/A/K,ALL/S,CLONE/S", arr, rd)) FreeArgs(rd); break;
            case 1: ParsePattern("#?.info", par, 100); break;
            case 2: case 3: MatchPattern(par, "a.long.name.of.a.file.info"); break;
            case 4: DateToStr(&dt); break; case 5: StrToDate(&dt); break;
            case 6: strcpy(buf, "Work:tools/more"); AddPart(buf, "file", 300); break;
            case 7: FilePart("Work:tools/more/file.info"); break;
            case 8: StrToLong("1234567", &v); break; case 9: Fault(205, "List", buf, 100); break;
        } } while ((e = ticks() - t) < 100);
        printf("%-18s %7ld\n", n[k], m * 50 / e); fflush(stdout);
    }
}
static void field(void)
{
    struct Process *me = (APTR)FindTask(0); char b[300], l[300]; LONG v; int i; BPTR o; struct MsgPort *m;
#define BOTH(set, get, val) v = (LONG)set(val); printf(#set " gave %s, then " #get " %s", v ? "something" : "0", (LONG)get() == (LONG)(val) ? "right" : "WRONG"); printf(", back %s\n", (LONG)set((APTR)v) == (LONG)(val) ? "right" : "WRONG");
    SetIoErr(5); printf("IoErr %ld, SetIoErr gives %ld, field %ld\n", IoErr(), SetIoErr(6), me->pr_Result2); o = Output();
    { BPTR in = Input(), x; x = SelectInput(o); printf("SelectInput %d %d\n", x == in, Input() == o); SelectInput(in); x = SelectOutput(in); i = Output() == in; SelectOutput(o); printf("SelectOutput %d %d\n", x == o, i); }
    m = GetConsoleTask(); v = (LONG)SetConsoleTask((APTR)4); i = GetConsoleTask() == (APTR)4; SetConsoleTask(m); printf("console task %d %d\n", (APTR)v == (APTR)m, i); m = GetFileSysTask(); v = (LONG)SetFileSysTask((APTR)8); i = GetFileSysTask() == (APTR)8; SetFileSysTask(m); printf("file system task %d %d\n", (APTR)v == (APTR)m, i);
    { STRPTR s = GetArgStr(); BOOL r = (BOOL)SetArgStr("x"); i = !strcmp(GetArgStr(), "x"); SetArgStr(s); printf("arg str %d %d\n", r, i); } { BPTR d = GetProgramDir(), x = SetProgramDir(o); i = GetProgramDir() == o; SetProgramDir(d); printf("program dir %d %d\n", x == d, i); }
    { BPTR d = CurrentDir(0), x; x = CurrentDir(d); printf("current dir %ld field %d\n", (LONG)x, me->pr_CurrentDir == d); }
    printf("cli %d max %ld find %d %d %d\n", Cli() == BADDR(me->pr_CLI), MaxCli() >= 1 ? 1L : 0L, FindCliProc(me->pr_TaskNum) == me, FindCliProc(0) == 0, FindCliProc(9999) == 0);
#define NAME(set, get, what) { char was[300]; get(was, 300); for (i = 0; i < 5; i++) { static int len[] = { 0, 3, 59, 90, 254 }; int k; memset(l, 'n', 300); l[len[i]] = 0; SetIoErr(77); v = set(l); printf(what " set %d: %ld %ld;", len[i], v, IoErr()); for (k = 0; k < 6; k++) { static int sz[] = { 300, 80, 4, 3, 1, 0 }; memset(b, '#', 300); SetIoErr(77); v = get(b, sz[k]); printf(" [%d %ld len %d err %ld]", sz[k], v, (int)(b[0] == '#' ? -1 : strlen(b)), IoErr()); } printf("\n"); } set(was); }
    NAME(SetCurrentDirName, GetCurrentDirName, "dir name") NAME(SetProgramName, GetProgramName, "program name") NAME(SetPrompt, GetPrompt, "prompt")
    { APTR c = (APTR)me->pr_CLI; me->pr_CLI = 0; memset(b, '#', 300); for (i = 0; i < 3; i++) { SetIoErr(77); v = i == 0 ? GetCurrentDirName(b, 40) : i == 1 ? GetProgramName(b, 40) : GetPrompt(b, 40); l[0] = 0; { LONG e = IoErr(); BOOL s = i == 0 ? SetCurrentDirName("a") : i == 1 ? SetProgramName("a") : SetPrompt("a"); sprintf(l, "no cli %d: %ld err %ld text %.6s set %d err %ld", i, v, e, b, s, IoErr()); } puts(l); } printf("Cli %d\n", Cli() == 0); me->pr_CLI = (BPTR)c; }
    SetSignal(0x3000, 0xf000); printf("signals %lx %lx %lx\n", CheckSignal(0x1000), CheckSignal(0x1000), CheckSignal(0xf000));
}
int main(int c, char **v)
{
    static struct { char *n; void (*f)(void); } g[] = { { "path", path }, { "split", split }, { "num", num }, { "item", item }, { "args", args }, { "find", find }, { "pat", pat }, { "date", date }, { "sdate", sdate }, { "fault", fault }, { "limit", limit }, { "npat", npat }, { "behind", behind }, { "deep", deep }, { "speed", speed }, { "field", field }, { "rpath", rpath }, { "rnum", rnum }, { "ritem", ritem }, { "rargs", rargs }, { "rpat", rpat }, { "rdate", rdate }, { "rsdate", rsdate } }; int i, k, n = 300;
    if (c > 2 && atoi(v[c - 1])) { seed = atoi(v[c - 2]); n = atoi(v[c - 1]); c -= 2; }
    printf("dos.library %d.%d\n", ((struct Library *)DOSBase)->lib_Version, ((struct Library *)DOSBase)->lib_Revision);
    for (i = 1; i < c; i++) for (k = 0; k < sizeof(g) / sizeof(*g); k++) if (!strcmp(v[i], g[k].n)) { count = n; printf("== %s\n", v[i]); g[k].f(); fflush(stdout); }
    printf("ended\n"); return 0;
}
