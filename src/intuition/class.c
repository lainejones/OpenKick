/* SPDX-License-Identifier: MPL-2.0 */
/* intuition.library: classes and objects, with rootclass, icclass and modelclass */
#include "intuition.h"

static BOOL same(const char *a, const char *b) { while (*a && *a == *b) a++, b++; return *a == *b; }
static Class *find(struct IntBase *ib, ClassID id)
{
    Class *c, *hit = NULL; struct MinNode *n; if (!id) return NULL;
    Forbid(); for (n = ib->classes.mlh_Head; n->mln_Succ; n = n->mln_Succ) { c = (Class *)(n + 1); if (same((char *)c->cl_ID, (char *)id)) { hit = c; break; } } Permit(); return hit;
}
/* in front of every class: its node in the list of public ones */
#define NODE(c) ((struct MinNode *)(c) - 1)
#define CLSIZE (sizeof(struct MinNode) + sizeof(Class))

/* a new class without a dispatcher of its own does what the one above it does */
static ULONG pass(register Class *cl R(a0), register Object *o R(a2), register ULONG *m R(a1)) { return super(cl, o, m); }

Class *i_MakeClass(register ClassID id R(a0), register ClassID superid R(a1), register Class *above R(a2), register ULONG size R(d0), register ULONG flags R(d1), IB)
{
    struct MinNode *n; Class *c; if (superid) above = find(ib, superid); if (!above || id && find(ib, id)) return NULL;       /* a name counts more than a pointer */
    if (!(n = AllocMem(CLSIZE, MEMF_PUBLIC | MEMF_CLEAR))) return NULL;
    c = (Class *)(n + 1); c->cl_Dispatcher.h_Entry = (APTR)pass; c->cl_Super = above; c->cl_ID = id; c->cl_InstOffset = above->cl_InstOffset + above->cl_InstSize; c->cl_InstSize = size;
    Forbid(); above->cl_SubclassCount++; Permit(); return c;
}
void i_AddClass(register Class *c R(a0), IB)
{
    if (!c) return; Forbid(); if (!(c->cl_Flags & CLF_INLIST)) { AddTail((struct List *)&ib->classes, (struct Node *)NODE(c)); c->cl_Flags |= CLF_INLIST; } Permit();
}
void i_RemoveClass(register Class *c R(a0), IB)
{
    if (!c) return; Forbid(); if (c->cl_Flags & CLF_INLIST) { Remove((struct Node *)NODE(c)); c->cl_Flags &= ~CLF_INLIST; } Permit();
}
LONG i_FreeClass(register Class *c R(a0), IB)
{
    BOOL ok; if (!c) return FALSE; Forbid(); i_RemoveClass(c, ib); if ((ok = !c->cl_SubclassCount && !c->cl_ObjectCount)) c->cl_Super->cl_SubclassCount--; Permit();
    if (ok) FreeMem(NODE(c), CLSIZE); return ok;
}

APTR i_NewObjectA(register Class *c R(a0), register ClassID id R(a1), register struct TagItem *tags R(a2), IB)
{
    struct opSet m; if (!c && !(c = find(ib, id))) return NULL; m.MethodID = OM_NEW; m.ops_AttrList = tags; m.ops_GInfo = NULL; return (APTR)coerce(c, c, &m);
}
void i_DisposeObject(register APTR o R(a0), IB) { ULONG m = OM_DISPOSE; if (o) send(o, &m); }
ULONG i_SetAttrsA(register APTR o R(a0), register struct TagItem *tags R(a1), IB) { struct opSet m; if (!o) return 0; m.MethodID = OM_SET; m.ops_AttrList = tags; m.ops_GInfo = NULL; return send(o, &m); }
ULONG i_GetAttr(register ULONG id R(d0), register APTR o R(a0), register ULONG *to R(a1), IB) { struct opGet m; if (!o) return 0; m.MethodID = OM_GET; m.opg_AttrID = id; m.opg_Storage = to; return send(o, &m); }
APTR i_NextObject(register struct MinNode **at R(a0), IB) { struct MinNode *n = *at; if (!n || !n->mln_Succ) return NULL; *at = n->mln_Succ; return BASEOBJECT(n); }

static DISPATCHER(root)
{
    struct _Object *b;
    switch (m[0]) {
    case OM_NEW: cl = (Class *)o; if (!(b = AllocMem(SIZEOF_INSTANCE(cl), MEMF_PUBLIC | MEMF_CLEAR))) return 0; b->o_Class = cl; Forbid(); cl->cl_ObjectCount++; Permit(); return (ULONG)BASEOBJECT(b);
    case OM_DISPOSE: cl = OCLASS(o); FreeMem(_OBJECT(o), SIZEOF_INSTANCE(cl)); Forbid(); cl->cl_ObjectCount--; Permit(); return 0;
    case OM_ADDTAIL: AddTail(((struct opAddTail *)m)->opat_List, (struct Node *)_OBJECT(o)); return TRUE;
    case OM_REMOVE: Remove((struct Node *)_OBJECT(o)); return TRUE;
    }
    return 0;
}

struct ic { APTR target; struct TagItem *map; ULONG loop; };
static void icset(struct IntBase *ib, struct ic *d, const struct TagItem *l)
{
    struct TagItem *s = (struct TagItem *)l, *t; while ((t = NextTagItem(&s))) if (t->ti_Tag == ICA_TARGET) d->target = (APTR)t->ti_Data; else if (t->ti_Tag == ICA_MAP) d->map = (struct TagItem *)t->ti_Data;
}
DISPATCHER(i_ic)
{
    struct IntBase *ib = cl->cl_Dispatcher.h_Data; struct ic *d = INST_DATA(cl, o); struct opUpdate *u = (struct opUpdate *)m;
    switch (m[0]) {
    case OM_NEW: if (!(o = (Object *)super(cl, o, m))) return 0; icset(ib, INST_DATA(cl, o), ((struct opSet *)m)->ops_AttrList); return (ULONG)o;
    case OM_SET: icset(ib, d, ((struct opSet *)m)->ops_AttrList); return 0;
    case OM_UPDATE: case OM_NOTIFY:             /* the map changes the sender's list, as in 3.1; the counter stops a circle */
        if (!d->target || d->loop) return TRUE; d->loop++; i_tell(ib, d->target, d->map, u); d->loop--; return TRUE;
    case ICM_SETLOOP: d->loop++; return TRUE;
    case ICM_CLEARLOOP: d->loop--; return TRUE;
    case ICM_CHECKLOOP: return d->loop;
    }
    return super(cl, o, m);
}
DISPATCHER(i_model)
{
    struct IntBase *ib = cl->cl_Dispatcher.h_Data; struct List *l = INST_DATA(cl, o); struct Node *q, *next; ULONG k[2]; struct opUpdate n;
    switch (m[0]) {
    case OM_NEW: if (!(o = (Object *)super(cl, o, m))) return 0; l = INST_DATA(cl, o); l->lh_Head = (struct Node *)&l->lh_Tail; l->lh_TailPred = (struct Node *)&l->lh_Head; return (ULONG)o;
    case OM_DISPOSE: for (q = l->lh_Head; (next = q->ln_Succ); q = next) { k[0] = OM_REMOVE; send(BASEOBJECT(q), k); k[0] = OM_DISPOSE; send(BASEOBJECT(q), k); } break;
    case OM_ADDMEMBER: k[0] = OM_ADDTAIL; k[1] = (ULONG)l; return send(((struct opMember *)m)->opam_Object, k);
    case OM_REMMEMBER: k[0] = OM_REMOVE; return send(((struct opMember *)m)->opam_Object, k);
    case OM_UPDATE: case OM_NOTIFY:             /* every member, and the target, gets the list as it came: a map changes it */
        k[0] = ICM_CHECKLOOP; if (super(cl, o, k)) return TRUE;
        n = *(struct opUpdate *)m; n.MethodID = OM_UPDATE; if (n.opu_AttrList && !(n.opu_AttrList = CloneTagItems(n.opu_AttrList))) return TRUE;
        k[0] = ICM_SETLOOP; super(cl, o, k);
        for (q = l->lh_Head; (next = q->ln_Succ); q = next) { send(BASEOBJECT(q), &n); if (n.opu_AttrList) RefreshTagItemClones(n.opu_AttrList, ((struct opUpdate *)m)->opu_AttrList); }
        k[0] = ICM_CLEARLOOP; super(cl, o, k); n.MethodID = OM_NOTIFY; super(cl, o, &n); if (n.opu_AttrList) FreeTagItems(n.opu_AttrList); return TRUE;
    }
    return super(cl, o, m);
}

Class *i_addclass(struct IntBase *ib, const char *id, Class *above, ULONG size, APTR entry)
{
    struct MinNode *n; Class *c;
    if (above) c = i_MakeClass((ClassID)id, NULL, above, size, 0, ib);
    else { if (!(n = AllocMem(CLSIZE, MEMF_PUBLIC | MEMF_CLEAR))) return NULL; c = (Class *)(n + 1); c->cl_ID = (ClassID)id; }
    if (c) { c->cl_Dispatcher.h_Entry = entry; c->cl_Dispatcher.h_Data = ib; i_AddClass(c, ib); } return c;
}
void i_classes(IB)
{
    Class *r, *c; ib->classes.mlh_Head = (struct MinNode *)&ib->classes.mlh_Tail; ib->classes.mlh_Tail = NULL; ib->classes.mlh_TailPred = (struct MinNode *)&ib->classes.mlh_Head;
    if (!(r = i_addclass(ib, ROOTCLASS, NULL, 0, root))) return;
    if ((c = i_addclass(ib, IMAGECLASS, r, sizeof(struct Image), i_image))) { i_addclass(ib, FRAMEICLASS, c, 4, i_frame); i_addclass(ib, FILLRECTCLASS, c, 4, i_fill); i_addclass(ib, ITEXTICLASS, c, 0, i_itext); i_addclass(ib, SYSICLASS, c, 16, i_sys); }
    i_addclass(ib, POINTERCLASS, r, 14, i_pointer);
    if ((c = i_addclass(ib, ICCLASS, r, sizeof(struct ic), i_ic))) i_addclass(ib, MODELCLASS, c, sizeof(struct MinList), i_model);
    i_gadclasses(ib, r);
}
