/* SPDX-License-Identifier: MPL-2.0 */
/* reboot - a software reset through exec */
#include <proto/exec.h>
int main(void) { ColdReboot(); return 0; }
