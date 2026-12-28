/* SPDX-License-Identifier: MPL-2.0 */
/* dosvec - which calls of dos.library, exec and utility.library lead out of the ROM? (patched by locale.library, SetPatch, ...) */
#include <exec/execbase.h>
#include <dos/dosextens.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdio.h>
static void look(struct Library *l) { LONG o; int n = 0; printf("%s %d.%d, %d bytes of jumps, %d of data:", l->lib_Node.ln_Name, l->lib_Version, l->lib_Revision, l->lib_NegSize, l->lib_PosSize); for (o = -6; o >= -(LONG)l->lib_NegSize; o -= 6) { UWORD *v = (UWORD *)((UBYTE *)l + o); ULONG a = *(ULONG *)(v + 1); if (*v != 0x4ef9) printf(" %ld:%04x", o, *v), n++; else if (a < 0xf80000 || a > 0xffffff) printf(" %ld", o), n++; } printf(n ? "\n" : " all in the ROM\n"); }
int main(void) { struct Library *u = OpenLibrary("utility.library", 0); look((struct Library *)DOSBase); look((struct Library *)SysBase); look(u); CloseLibrary(u); Forbid(); printf("locale.library %s\n", FindName(&SysBase->LibList, "locale.library") ? "is there" : "is not there"); Permit(); return 0; }
