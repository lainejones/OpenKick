/* SPDX-License-Identifier: MPL-2.0 */
/* what the Shell hands over to L:Shell-Edit */
struct EditCall {
    LONG version;                                /* 1 */
    void *mem;                                   /* the editor's own, 0 at first; kept by the Shell */
    LONG in, out;                                /* handles */
    char *line; LONG room;                       /* the line goes here, room counts the 0 */
    const char *prompt;                          /* is on the screen already */
    LONG end;                                    /* the Shell ends: write the history, give mem back */
};                                               /* back: the length, -1 end of file, -3 this console cannot do it */
#define EDITNAME "Shell-Edit"
#define EDITMARK 0x53484544                     /* 'SHED' behind the first two instructions of the file, then the entry */
