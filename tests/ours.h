/* SPDX-License-Identifier: MPL-2.0 */
/* doscmp with -DOURS: src/dos/text.c linked in and asked instead of dos.library, so that vamos can run it (tests/dostext.c) */
STRPTR o_FilePart(STRPTR), o_PathPart(STRPTR); LONG o_AddPart(STRPTR, STRPTR, ULONG); LONG o_SplitName(STRPTR, UBYTE, STRPTR, WORD, LONG); LONG o_StrToLong(STRPTR, LONG *);
LONG o_ReadItem(STRPTR, LONG, struct CSource *, struct DosLibrary *), o_FindArg(STRPTR, STRPTR), o_ParsePattern(STRPTR, STRPTR, LONG, BOOL, struct DosLibrary *); LONG o_MatchPattern(STRPTR, STRPTR, BOOL);
struct RDArgs *o_ReadArgs(STRPTR, LONG *, struct RDArgs *, struct DosLibrary *); void o_FreeArgs(struct RDArgs *);
LONG o_CompareDates(struct DateStamp *, struct DateStamp *), o_Fault(LONG, STRPTR, STRPTR, LONG, struct DosLibrary *); LONG o_DateToStr(struct DateTime *, struct DosLibrary *), o_StrToDate(struct DateTime *, struct DosLibrary *);
#undef FilePart
#undef PathPart
#undef AddPart
#undef SplitName
#undef StrToLong
#undef ReadItem
#undef FindArg
#undef ReadArgs
#undef FreeArgs
#undef ParsePattern
#undef ParsePatternNoCase
#undef MatchPattern
#undef MatchPatternNoCase
#undef CompareDates
#undef DateToStr
#undef StrToDate
#undef Fault
#define FilePart(s) o_FilePart((STRPTR)(s))
#define PathPart(s) o_PathPart((STRPTR)(s))
#define AddPart(a, b, n) o_AddPart((STRPTR)(a), (STRPTR)(b), n)
#define SplitName(a, b, c, d, e) o_SplitName((STRPTR)(a), b, (STRPTR)(c), d, e)
#define StrToLong(s, v) o_StrToLong((STRPTR)(s), v)
#define ReadItem(b, n, c) o_ReadItem((STRPTR)(b), n, c, DOSBase)
#define FindArg(t, k) o_FindArg((STRPTR)(k), (STRPTR)(t))
#define ReadArgs(t, a, r) o_ReadArgs((STRPTR)(t), a, r, DOSBase)
#define FreeArgs(r) o_FreeArgs(r)
#define ParsePattern(s, d, n) o_ParsePattern((STRPTR)(s), (STRPTR)(d), n, 0, DOSBase)
#define ParsePatternNoCase(s, d, n) o_ParsePattern((STRPTR)(s), (STRPTR)(d), n, 1, DOSBase)
#define MatchPattern(p, s) o_MatchPattern((STRPTR)(p), (STRPTR)(s), 0)
#define MatchPatternNoCase(p, s) o_MatchPattern((STRPTR)(p), (STRPTR)(s), 1)
#define CompareDates(a, b) o_CompareDates(a, b)
#define DateToStr(d) o_DateToStr(d, DOSBase)
#define StrToDate(d) o_StrToDate(d, DOSBase)
#define Fault(c, h, b, n) o_Fault(c, (STRPTR)(h), (STRPTR)(b), n, DOSBase)
