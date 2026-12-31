/* SPDX-License-Identifier: MPL-2.0 */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/execbase.h>
#include <dos/dosextens.h>
#include <dos/dostags.h>
#include <dos/rdargs.h>
#include <dos/stdio.h>
#include <dos/var.h>
#include <dos/dosasl.h>
#define __NOLIBBASE__
#include <proto/exec.h>
#include <proto/dos.h>

#define SysBase (b->sys)
#define DOSBase (b->dos)
#define CD_ (SIGBREAKF_CTRL_C | SIGBREAKF_CTRL_D)
#define RUNTEXT 0x52754E74                       /* the buffer of the text that Run gives a new Shell: this, its own address, the text */
#define ISNAME(c) (((c) | 32) >= 'a' && ((c) | 32) <= 'z')
#define ISNUM(c) ((c) >= '0' && (c) <= '9')

/* the start of the Shell's own memory and of a built-in command's: the macros above need no more */
struct Base { struct ExecBase *sys; struct DosLibrary *dos; struct Process *me; struct CommandLineInterface *cli; };

/* the numbers of the built-in commands' segments (entry.S), NAMES in commands.c in the order in which they go into the list */
enum { C_NOTHING, C_WHY, C_UNSETENV, C_UNSET, C_UNALIAS, C_STACK, C_SKIP, C_SETENV, C_SET, C_RUN, C_RESIDENT, C_QUIT, C_PROMPT, C_PATH, C_NEWSHELL,
       C_IF, C_GETENV, C_GET, C_FAULT, C_FAILAT, C_ENDCLI, C_ELSE, C_ECHO, C_CD, C_ASK, C_ALIAS };

#define STACK __attribute__((stkparm))          /* called from entry.S, or in it: not in registers */
extern char k_segs[];
void k_addcommands(struct Base *b);
STACK UWORD k_digit(ULONG *n);
LONG k_same(const char *a, const char *b);
LONG k_len(const char *s);
char *k_copy(char *to, const char *from, LONG room);
STACK void k_say(struct Base *b, const char *format, ...);
const char *k_text(struct Base *b, LONG code);  /* dos.library's texts, in the user's language: src/dos/text.c has the numbers */
STACK void k_told(struct Base *b, LONG code, ...);
void k_line(struct Base *b, LONG code);
STACK void k_shell(struct DosPacket *pkt, LONG first);
STACK LONG k_command(LONG no, char *args);
