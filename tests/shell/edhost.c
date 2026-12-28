/* SPDX-License-Identifier: MPL-2.0 */
/* edhost - the line editor (src/shedit/edit.c) on the PC: random keys, a pretend console, and after every key the screen must show the line and the cursor
 * where they belong. gcc -DHOST -o edhost edhost.c ../../src/shedit/edit.c; edhost [SEEDS] */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../src/shedit/edit.h"
static int W, H, late, cx, cy, pend, st; static char par[40]; static int np;
static unsigned char scr[60][140]; static UBYTE in[4096]; static int ni, no; static struct Ed e; static struct EditCall call; static int keys, seed, bad; static char pr[64]; static int top;
static void nl(void) { cx = 0; if (++cy == H) { memmove(scr[0], scr[1], sizeof scr[0] * (H - 1)); memset(scr[H - 1], ' ', sizeof scr[0]); cy--; } }
static void ch(unsigned char c)
{
    int n;
    if (st) { if (c < 64) { par[np++] = c; return; } par[np] = 0; st = np = 0; n = par[0] ? atoi(par) : 1;
        switch (c) {
        case 'A': cy -= n; pend = 0; if (cy < 0) { printf("seed %d: above the window\n", seed); bad = 1; cy = 0; } break;
        case 'B': cy += n; pend = 0; if (cy >= H) { printf("seed %d: below the window\n", seed); bad = 1; cy = H - 1; } break;
        case 'C': cx += n; pend = 0; break;
        case 'D': cx -= n; pend = 0; if (cx < 0) { printf("seed %d: left of the window\n", seed); bad = 1; cx = 0; } break;
        case 'J': memset(scr[cy] + cx, ' ', W - cx); for (n = cy + 1; n < H; n++) memset(scr[n], ' ', W); break;
        case 'n': ni += sprintf((char *)in + ni, "\x9b%d;%dR", cy + 1, cx + 1); break;
        case 'q': ni += sprintf((char *)in + ni, "\x9b" "1;1;%d;%d r", H, W); break;
        default: printf("seed %d: unknown sequence %c\n", seed, c); bad = 1; }
        return; }
    if (c == 0x9b) { st = 1; return; }
    if (c == 7) return;
    if (c == 12) { memset(scr, ' ', sizeof scr); cx = cy = pend = 0; return; }
    if (c == '\r') { cx = 0; pend = 0; return; }
    if (c == '\n') { pend = 0; nl(); return; }
    if (pend) { pend = 0; nl(); }
    scr[cy][cx++] = c;
    if (cx == W) { if (late) { cx = W - 1; pend = 1; } else nl(); }     /* consoles differ: the cursor waits at the edge, or goes on at once */
}
void ed_write(struct Ed *b, const char *s, LONG n) { while (n--) ch(*s++); }
static void check(void)                          /* before every key: the screen, found from where the cursor is */
{
    static unsigned char want[140 * 60]; int p = e.col, i, y0, n = strlen(pr);
    if (st || e.nout) { printf("seed %d: something was not written\n", seed); bad = 1; return; }
    if (e.shown != e.len || e.at != e.cur) return;                      /* Ctrl-R shows something else */
    y0 = cy - (p + e.cur) / W;
    if (y0 + p / W >= 0 && scr[y0 + p / W][p % W] == '(') return;        /* by chance as long as the line; no line here has a ( */
    if (cx != (p + e.cur) % W && !(pend && (p + e.cur) % W == 0)) { printf("seed %d, key %d: cursor in column %d, not %d\n", seed, keys, cx, (p + e.cur) % W); bad = 1; }
    memset(want, ' ', sizeof want); memcpy(want, pr, n); memcpy(want + p, e.line, e.len);
    for (i = 0; i < p + e.len + W; i++) { int y = y0 + i / W; if (y < 0 || y >= H) continue; if (scr[y][i % W] != want[i]) { printf("seed %d, key %d: '%c' at %d, not '%c'\n", seed, keys, scr[y][i % W], i, want[i]); bad = 1; return; } }
}
LONG ed_read(struct Ed *b, LONG wait)
{
    static const char *const K[] = { "\x9b" "A", "\x9b" "B", "\x9b" "C", "\x9b" "D", "\x9bT", "\x9bS", "\x9b @", "\x9b A", "\x8", "\x7f", "\x1", "\x1a", "\xb", "\x15", "\x17", "\x19", "\x14", "\xf", "\x10", "\x12", "\x9", "\x2", "\x9b?~", "\x1b[A", "\x9bZ" };
    if (no < ni) return in[no++];
    no = ni = 0;
    if (wait) return -2;
    check();
    if (bad) return -1;
    if (++keys % 400 == 0) in[ni++] = 13;
    else switch (rand() % 8) {
    case 0: case 1: { const char *k = K[rand() % (sizeof K / sizeof *K)]; int r = 1 + (rand() % 5 ? 0 : rand() % 12); while (r--) ni += sprintf((char *)in + ni, "%s", k); break; }
    case 2: { int r = 1 + rand() % 30; while (r--) in[ni++] = 'a' + rand() % 26; break; }
    case 3: in[ni++] = rand() % 40 ? ' ' : 13; break;
    default: in[ni++] = rand() % 30 ? 'a' + rand() % 26 : 0xe4; }
    return in[no++];
}
void ed_paste(struct Ed *b) {}
void ed_complete(struct Ed *b, LONG list) { if (list) { ed_out(b, "\r\nlist of names\n", 16); ed_redraw(b); } else ed_change(b, b->cur, 0, "completed ", 10, K_OTHER); }
int main(int c, char **v)
{
    static char line[ROOM]; int n = c > 1 ? atoi(v[1]) : 2000, i, r; long all = 0;
    for (seed = 1; seed <= n && !bad; seed++) {
        srand(seed); memset(&e, 0, sizeof e); memset(scr, ' ', sizeof scr); cx = cy = pend = st = np = ni = no = keys = 0;
        W = 20 + rand() % 100; H = 24 + rand() % 30; late = seed & 1;
        e.call = &call; e.line = line; e.room = seed % 3 ? 300 : 100; call.prompt = pr;
        for (i = rand() % H; i--; ) ch('\n');
        while (keys < 4000 && !bad) {
            sprintf(pr, "%.*s> ", rand() % (W - 3 < 18 ? W - 3 : 18), "Workbench:Tools/Commodities");
            for (i = 0; pr[i]; i++) ch(pr[i]);
            r = ed_line(&e);
            if (r == -3) { printf("seed %d: no answer\n", seed); bad = 1; }
            if (cx) { printf("seed %d: not at the start of a line after Return\n", seed); bad = 1; }
        }
        all += keys;
    }
    printf("%d seeds, %ld keys: %s\n", seed - 1, all, bad ? "WRONG" : "ok");
    return bad;
}
