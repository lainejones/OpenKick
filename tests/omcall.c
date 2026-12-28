/* SPDX-License-Identifier: MPL-2.0 */
/* for gfxspy: OpenMonitor, FindDisplayInfo and GetDisplayInfoData for a monitor that is not there yet; WaitTOF between them marks which calls belong to which */
#include <proto/exec.h>
#include <proto/graphics.h>
#include <graphics/displayinfo.h>
#include <graphics/gfxnodes.h>
#include <graphics/monitor.h>
int main(void) { UBYTE b[128]; struct MonitorSpec *m; WaitTOF(); m = OpenMonitor(NULL, 0x11000); if (m) CloseMonitor(m); WaitTOF(); FindDisplayInfo(0x11000); WaitTOF(); GetDisplayInfoData(NULL, b, 96, DTAG_MNTR, 0x11000); WaitTOF(); m = (struct MonitorSpec *)GfxNew(MONITOR_SPEC_TYPE); WaitTOF(); if (m) GfxFree((struct ExtendedNode *)m); WaitTOF(); return 0; }
