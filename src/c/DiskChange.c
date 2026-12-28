/* SPDX-License-Identifier: MPL-2.0 */
#include "cmd.h"
COMMAND("diskchange", "DEVICE/A")
static LONG start(struct Cmd *b) { return Inhibit(STR(0), DOSTRUE) && Inhibit(STR(0), DOSFALSE) ? 0 : fault(b, NULL); }
