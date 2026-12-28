/* SPDX-License-Identifier: MPL-2.0 */
/* fpuprog - ordinary FPU code as a compiler makes it (-m68881): every line is a number as bits, to be compared with the same
 * program built for the PC (tests/fpucmp.py). fpuprog N: other start values, for several at once. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

static unsigned int w[2];
static void out(const char *n, int k, double d)
{
    unsigned long long u; memcpy(&u, &d, 8);
    printf("%s %d %08x%08x\n", n, k, (unsigned)(u >> 32), (unsigned)u);
}
static unsigned int rs;
static double rnd(void) { rs = rs * 1103515245u + 12345u; return (double)(rs >> 4) / 268435456.0; }

static double m[12][13];
static void lin(int seed)                       /* Gauss */
{
    int i, j, k; rs = seed;
    for (i = 0; i < 12; i++) for (j = 0; j < 13; j++) m[i][j] = rnd() + (i == j ? 13 : 0);
    for (k = 0; k < 12; k++) for (i = 0; i < 12; i++) if (i != k) { double f = m[i][k] / m[k][k]; for (j = k; j < 13; j++) m[i][j] -= f * m[k][j]; }
    for (i = 0; i < 12; i++) out("gauss", i, m[i][12] / m[i][i]);
}

static void mandel(int s)
{
    int x, y, n, sum = 0;
    for (y = 0; y < 40; y++) for (x = 0; x < 60; x++) {
        double cr = -2 + x * (0.05 + s * 0.0001), ci = -1 + y * 0.05, r = 0, i = 0, t;
        for (n = 0; n < 60 && r * r + i * i < 4; n++) { t = r * r - i * i + cr; i = 2 * r * i + ci; r = t; }
        sum = sum * 31 + n;
    }
    out("mandel", 0, (double)sum);
}

static double re[256], im[256];
static void fft(int dir)
{
    int n = 256, i, j = 0, k, l; double t;
    for (i = 0; i < n - 1; i++) { if (i < j) { t = re[i]; re[i] = re[j]; re[j] = t; t = im[i]; im[i] = im[j]; im[j] = t; } for (k = n / 2; k <= j; k /= 2) j -= k; j += k; }
    for (l = 1; l < n; l *= 2) for (k = 0; k < l; k++) {
        double a = dir * M_PI * k / l, c = cos(a), s = sin(a);
        for (i = k; i < n; i += 2 * l) { double x = c * re[i + l] - s * im[i + l], y = c * im[i + l] + s * re[i + l]; re[i + l] = re[i] - x; im[i + l] = im[i] - y; re[i] += x; im[i] += y; }
    }
}

int main(int argc, char **argv)
{
    int s = argc > 1 ? atoi(argv[1]) : 1, k; char b[80]; double e = 0;
    static const double big[] = { 1e300, 1e-300, 4e-310, 123456789.0, -0.5, 2.5, -2.5, 1e18 };
    lin(s); mandel(s);
    rs = s;
    for (k = 0; k < 256; k++) { re[k] = rnd() - 0.5; im[k] = 0; m[k / 13 % 12][k % 13] = 0; }
    { static double keep[256]; memcpy(keep, re, sizeof re); fft(1); out("fft", 3, re[3]); out("fft", 77, im[77]); fft(-1);
      for (k = 0; k < 256; k++) e += fabs(re[k] / 256 - keep[k]); printf("fftback %s\n", e < 1e-12 ? "ok" : "BAD"); }
    for (k = 0; k < 40; k++) {
        volatile double x = (k + s) * 0.37, v;            /* volatile: stored, so without the FPU's extra digits */
        volatile float g = (float)x, h;
        out("sin", k, sin(x)); out("cos", k, cos(x)); out("tan", k, tan(x)); out("exp", k, exp(x)); out("log", k, log(x)); out("log10", k, log10(x));
        out("sqrt", k, sqrt(x)); out("atan", k, atan(x)); out("atan2", k, atan2(x, 3 - x)); out("asin", k, asin(x / 20)); out("acos", k, acos(x / 20));
        out("sinh", k, sinh(x)); out("cosh", k, cosh(x)); out("tanh", k, tanh(x)); out("pow", k, pow(x, 1.7)); out("fmod", k, fmod(100 * x, 7.3));
        out("floor", k, floor(-x)); out("ceil", k, ceil(x)); out("float", k, (h = g * 1.1f, (double)h)); out("int", k, (v = x * -1000, (double)(int)v)); out("uint", k, (v = x * 1e8, (double)(unsigned)v));
        out("ldexp", k, ldexp(x, k - 20));
    }
    for (k = 0; k < 8; k++) { volatile double v = big[k]; volatile float g = k > 2 ? (float)v : 0; out("times", k, v * 0.7); out("over", k, v / 3); out("flt", k, (double)g); }
    sprintf(b, "%.6f %.3e %g", 3.14159265358979 * s, 12345.678 / s, 0.1 * s); printf("text %s\n", b);
    printf("read %d\n", fabs(atof("2.75e3") - 2750.0) < 1e-9);
    printf("end\n");
    return 0;
}
