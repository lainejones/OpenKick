/* SPDX-License-Identifier: MPL-2.0 */
/* singhost: src/singbas/singbas.c against the PC's FPU, millions of cases. gcc -O2 -m64 */
#include <stdio.h>
#include <string.h>
#include <math.h>
#define open xopen
#define nan xnan
#undef NAN
#include "../src/singbas/singbas.c"
static float F(U x) { float f; memcpy(&f, &x, 4); return f; }
static U B(float f) { U x; memcpy(&x, &f, 4); return x; }
static unsigned long long st = 88172645463325252ULL;
static U rnd(void) { st ^= st << 13; st ^= st >> 7; st ^= st << 17; return st >> 16; }
static const U sp[] = { 0, SIGN, 1, 0x80000001, 0x7FFFFF, 0x800000, 0x807FFFFF, 0x7F7FFFFF, 0xFF7FFFFF, INF, 0xFF800000, 0x3F800000,
    0xBF800000, 0x3F7FFFFF, 0x3F800001, 0x4B000000, 0x4B7FFFFF, 0x4F000000, 0xCF000000, 0x4EFFFFFF, 0x7FC00000, 0x34000000, 0x3F000000 };
#define NS (sizeof sp / 4)
static long bad;
static void c(const char *n, U a, U b, U got, float want)
{
    U w = B(want);
    if (isnan(want) ? !ISNAN(got) : got != w) if (bad++ < 10) printf("%s %08x %08x: %08x, should be %08x\n", n, a, b, got, w);
}
int main(void)
{
    long k, n = 20000000;
    for (k = 0; k < n; k++) {
        U a = rnd(), b = rnd();
        volatile float x, y;
        if (k < NS * NS) { a = sp[k / NS]; b = sp[k % NS]; }
        else if (k & 1) b = (b & 0x807FFFFF) | ((a & INF) + ((b >> 23) % 5 << 23) & INF);       /* exponents close together */
        x = F(a); y = F(b);
        c("add", a, b, s_add(a, b), x + y);
        c("mul", a, b, s_mul(a, b), x * y);
        c("div", a, b, s_div(a, b), x / y);
        c("flt", a, 0, s_flt((int)a), (float)(int)a);
        c("floor", a, 0, s_floor(a), floorf(x));
        c("ceil", a, 0, s_ceil(a), ceilf(x) + 0.0f);
        if (fabsf(x) < 2147483648.0f && s_fix(a) != (int)x) if (bad++ < 10) printf("fix %08x\n", a);
    }
    printf("singhost: %ld rounds, %ld wrong\n", n, bad);
    return bad != 0;
}
