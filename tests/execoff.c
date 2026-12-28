/* SPDX-License-Identifier: MPL-2.0 */
/* execoff - the next Kickstart does not take over this one's ExecBase. Run it right before a restart into another KickSmash bank.
   Exec calls ColdCapture of the ExecBase it finds, and a TF4060 ($F00002) calls SumKickData through that base: an address in the
   ROM that is no longer there. Without a good ChkBase exec makes a new ExecBase, as after power on. */
#include <exec/execbase.h>
#include <proto/exec.h>

int main(void)
{
    Disable();
    SysBase->ChkBase = 0;
    CacheClearU();
    Enable();
    return 0;
}
