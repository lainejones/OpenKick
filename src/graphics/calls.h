/* SPDX-License-Identifier: MPL-2.0 */
/* the calls that are done: X(name, offset). For tests/gfxcmp.c and tests/gfxpatch.c */
#define CALLS X(InitRastPort, 0xc6) X(Move, 0xf0) X(InitArea, 0x11a) X(SetAPen, 0x156) X(SetBPen, 0x15c) X(SetDrMd, 0x162) X(InitBitMap, 0x186) \
    X(InitTmpRas, 0x1d4) X(AllocRaster, 0x1ec) X(FreeRaster, 0x1f2) X(AndRectRegion, 0x1f8) X(OrRectRegion, 0x1fe) X(NewRegion, 0x204) \
    X(ClearRectRegion, 0x20a) X(ClearRegion, 0x210) X(DisposeRegion, 0x216) X(XorRectRegion, 0x22e) X(OrRegionRegion, 0x264) X(XorRegionRegion, 0x26a) \
    X(AndRegionRegion, 0x270) X(ScalerDiv, 0x2ac) X(GetAPen, 0x35a) X(GetBPen, 0x360) X(GetDrMd, 0x366) X(GetOutlinePen, 0x36c) X(SetABPenDrMd, 0x37e) \
    X(AllocBitMap, 0x396) X(FreeBitMap, 0x39c) X(GetBitMapAttr, 0x3c0) X(SetOutlinePen, 0x3d2) X(SetWriteMask, 0x3d8) X(SetMaxPen, 0x3de) \
    X(SetRPAttrsA, 0x40e) X(GetRPAttrsA, 0x414) \
    X(BltBitMap, 0x1e) X(BltTemplate, 0x24) X(WaitBlit, 0xe4) X(SetRast, 0xea) X(QBlit, 0x114) X(QBSBlit, 0x126) X(BltClear, 0x12c) X(RectFill, 0x132) X(BltPattern, 0x138) \
    X(ScrollRaster, 0x18c) X(OwnBlitter, 0x1c8) X(DisownBlitter, 0x1ce) X(ClipBlit, 0x228) X(BltBitMapRastPort, 0x25e) X(BltMaskBitMapRastPort, 0x27c) X(EraseRect, 0x32a) X(ScrollRasterBF, 0x3ea) \
    X(DrawEllipse, 0xb4) X(AreaEllipse, 0xba) X(Draw, 0xf6) X(AreaMove, 0xfc) X(AreaDraw, 0x102) X(AreaEnd, 0x108) X(Flood, 0x14a) X(PolyDraw, 0x150) \
    X(ClearEOL, 0x2a) X(ClearScreen, 0x30) X(TextLength, 0x36) X(Text, 0x3c) X(SetFont, 0x42) X(OpenFont, 0x48) X(CloseFont, 0x4e) X(AskSoftStyle, 0x54) X(SetSoftStyle, 0x5a) \
    X(AskFont, 0x1da) X(AddFont, 0x1e0) X(RemFont, 0x1e6) X(TextExtent, 0x2b2) X(TextFit, 0x2b8) X(FontExtent, 0x2fa) X(WeighTAMatch, 0x324) X(ExtendFont, 0x330) X(StripFont, 0x336) \
    X(ReadPixel, 0x13e) X(WritePixel, 0x144) X(BitMapScale, 0x2a6) X(ReadPixelLine8, 0x300) X(WritePixelLine8, 0x306) X(ReadPixelArray8, 0x30c) X(WritePixelArray8, 0x312) X(WriteChunkyPixels, 0x420) \
    X(AddBob, 0x60) X(AddVSprite, 0x66) X(DoCollision, 0x6c) X(DrawGList, 0x72) X(InitGels, 0x78) X(InitMasks, 0x7e) X(RemIBob, 0x84) X(RemVSprite, 0x8a) X(SetCollision, 0x90) X(SortGList, 0x96) \
    X(AddAnimOb, 0x9c) X(Animate, 0xa2) X(GetGBuffers, 0xa8) X(InitGMasks, 0xae) X(FreeGBuffers, 0x258) \
    X(InitVPort, 0xcc) X(InitView, 0x168) X(CBump, 0x16e) X(CMove, 0x174) X(CWait, 0x17a) X(VBeamPos, 0x180) X(LockLayerRom, 0x1b0) X(UnlockLayerRom, 0x1b6) X(SyncSBitMap, 0x1bc) X(CopySBitMap, 0x1c2) \
    X(FreeCopList, 0x222) X(GetColorMap, 0x23a) X(FreeColorMap, 0x240) X(GetRGB4, 0x246) X(UCopperListInit, 0x252) X(SetRGB4CM, 0x276) X(AttemptLockLayerRom, 0x28e) \
    X(AttachPalExtra, 0x342) X(ObtainBestPenA, 0x348) X(GetRGB32, 0x384) X(ReleasePen, 0x3b4) X(ObtainPen, 0x3ba) X(AllocDBufInfo, 0x3c6) X(FreeDBufInfo, 0x3cc) X(SetRGB32CM, 0x3e4) X(FindColor, 0x3f0) \
    X(MakeVPort, 0xd8) X(CalcIVG, 0x33c) X(FreeVPortCopLists, 0x21c) X(ScrollVPort, 0x24c) X(SetRGB32, 0x354) X(SetRGB4, 0x120) X(LoadRGB4, 0xc0) X(LoadRGB32, 0x372) X(MrgCop, 0xd2) X(FreeCprList, 0x234) \
    X(WaitTOF, 0x10e) X(WaitBOVP, 0x192) X(LoadView, 0xde) X(ChangeVPBitMap, 0x3ae) \
    X(GetSprite, 0x198) X(FreeSprite, 0x19e) X(ChangeSprite, 0x1a4) X(MoveSprite, 0x1aa) X(AllocSpriteDataA, 0x3fc) X(FreeSpriteData, 0x408) X(GetExtSpriteA, 0x3a2) X(ChangeExtSpriteA, 0x402) \
    X(GfxNew, 0x294) X(GfxFree, 0x29a) X(GfxAssociate, 0x2a0) X(GfxLookUp, 0x2be) \
    X(VideoControl, 0x2c4) X(OpenMonitor, 0x2ca) X(CloseMonitor, 0x2d0) X(FindDisplayInfo, 0x2d6) X(NextDisplayInfo, 0x2dc) X(AddDisplayInfoData, 0x2e8) X(SetDisplayInfoData, 0x2ee) X(GetDisplayInfoData, 0x2f4) \
    X(GetVPModeID, 0x318) X(ModeNotAvailable, 0x31e) X(SetChipRev, 0x378) X(CoerceMode, 0x3a8) X(BestModeIDA, 0x41a)
/* those that belong together with the blitter's interrupt: in a copy of the library they must stay the original's */
#define TOGETHER(o) ((o) == 0xe4 || (o) == 0x114 || (o) == 0x126 || (o) == 0x1c8 || (o) == 0x1ce)
