/* SPDX-License-Identifier: MPL-2.0 */
/* bootprefs - Intuition's preferences, as numbers: what dos.library made of DEVS:system-configuration */
#include <intuition/intuition.h>
#include <proto/intuition.h>
#include <proto/exec.h>
#include <stdio.h>
int main(void) { static UBYTE p[240]; int i; IntuitionBase = (void *)OpenLibrary("intuition.library", 0); GetPrefs((struct Preferences *)p, 232); for (i = 0; i < 232; i++) printf("%02lx%s", (ULONG)p[i], i % 40 == 39 ? "\n" : ""); printf("\n"); return 0; }
