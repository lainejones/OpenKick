/* SPDX-License-Identifier: MPL-2.0 */
/* ginfo: what a gadget class gets in its GadgetInfo, and what ObtainGIRPort() makes of it, in five kinds of windows and screens; also how wide the text of an old gadget is. For ginfo.py */
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <proto/utility.h>
#include <intuition/intuition.h>
#include <intuition/classes.h>
#include <intuition/classusr.h>
#include <intuition/gadgetclass.h>
#include <intuition/cghooks.h>
#include <utility/hooks.h>
#include <graphics/gfxmacros.h>
#include <stdio.h>
static struct { char *what; struct GadgetInfo gi; struct RastPort rp, orig; struct RastPort *r; APTR lrp; } L[12]; static UWORD nop=0xffff; static int n; static struct TextFont *t9; static struct TextAttr ta={"topaz.font",9,0,0}; static struct IntuiText it={2,0,JAM1,2,2,NULL,"WWWW",NULL}; static struct Gadget old_={NULL,120,40,100,20,0,GACT_RELVERIFY,GTYP_BOOLGADGET,NULL,NULL,&it,0,NULL,1,NULL}; static struct Window *W; 
static ULONG d(register Class *c __asm("a0"), register Object *o __asm("a2"), register Msg m __asm("a1"))
{
  struct GadgetInfo *gi=NULL; struct RastPort *rp=NULL; char *s="?"; static ULONG h;
  
  if(m->MethodID==GM_RENDER){gi=((struct gpRender*)m)->gpr_GInfo;rp=((struct gpRender*)m)->gpr_RPort;s="render";}
  else if(m->MethodID==GM_LAYOUT){gi=((struct gpLayout*)m)->gpl_GInfo;s="layout";}
  else if(m->MethodID==OM_SET){gi=((struct opSet*)m)->ops_GInfo;s="set";}
  else if(m->MethodID==GM_HITTEST) s="hit";
  if(gi&&n<12){L[n].what=s;L[n].gi=*gi;if(gi->gi_RastPort)L[n].orig=*gi->gi_RastPort;L[n].r=rp;if(rp)L[n].rp=*rp;L[n].lrp=gi->gi_Layer?gi->gi_Layer->rp:0;n++;}
  if(m->MethodID==GM_RENDER||m->MethodID==GM_LAYOUT) return 0;
  return CallHookPkt((struct Hook*)c->cl_Super,o,m);
}
static void sh(FILE*f,char*t,struct RastPort*r){fprintf(f,"  %s layer %s fg %d bg %d ol %d mask %x mode %d af %d lin %x tx %d cp %d,%d algo %d font %d flags %x\n",t,r->Layer==W->WLayer?"win":r->Layer==W->BorderRPort->Layer?"border":"other",r->FgPen,r->BgPen,r->AOlPen,r->Mask,r->DrawMode,r->AreaPtrn!=0,r->LinePtrn,r->TxSpacing,r->cp_x,r->cp_y,r->AlgoStyle,r->Font->tf_XSize*100+r->Font->tf_YSize,r->Flags);}
int main(int ac,char**av)
{
  Class *c; struct Gadget *g; FILE *f; int i,z; UWORD pat[1]={0x5555}; f=fopen("Test:gi","w"); fprintf(f,"start\n");
  for(z=0;z<5;z++){ struct Screen *S=NULL; n=0; if(z>1){S=OpenScreenTags(NULL,SA_Depth,2,z==2?SA_Quiet:TAG_IGNORE,TRUE,z==3?SA_ShowTitle:TAG_IGNORE,FALSE,SA_Pens,&nop,TAG_DONE);if(z==4)SetRast(&S->RastPort,0),SetFont(&S->RastPort,OpenFont(&ta)),S->RastPort.TxSpacing=9;}
  c=MakeClass(NULL,"gadgetclass",NULL,0,0); c->cl_Dispatcher.h_Entry=(HOOKFUNC)d;
  g=(struct Gadget*)NewObject(c,NULL,GA_Left,30,GA_Top,30,GA_Width,50,GA_Height,30,TAG_DONE);
  W=OpenWindowTags(NULL,WA_Left,10,WA_Top,20,WA_Width,300,WA_Height,150,S?WA_CustomScreen:TAG_IGNORE,S,WA_DragBar,TRUE,WA_DepthGadget,TRUE,z==1?WA_GimmeZeroZero:TAG_IGNORE,TRUE,TAG_DONE);
  {struct RastPort*r=W->RPort;SetAPen(r,2);SetBPen(r,3);SetWrMsk(r,1);SetDrMd(r,COMPLEMENT);SetDrPt(r,0x1234);r->TxSpacing=5;Move(r,7,9);SetAfPt(r,pat,0);SetOPen(r,1);r->AlgoStyle=2;t9=OpenFont(&ta);SetFont(r,t9);}
  fprintf(f,"open\n");AddGList(W,g,-1,-1,NULL); RefreshGList(g,W,NULL,1); SetGadgetAttrs(g,W,NULL,GA_Selected,FALSE,TAG_DONE); DoGadgetMethod(g,W,NULL,GM_LAYOUT,NULL,0);
  fprintf(f,"calls %d\n",n);fprintf(f,"== %s window\n",z==0?"plain":z==1?"gzz":z==2?"quiet":z==3?"no title":"own, screen rp changed"); sh(f,"window",W->RPort);
  for(i=0;i<n;i++){fprintf(f,"%s: gi_RastPort %s, layer->rp %s, arg %s\n",L[i].what,L[i].gi.gi_RastPort==W->RPort?"window":L[i].gi.gi_RastPort==W->BorderRPort?"border":L[i].gi.gi_RastPort==L[i].r?"arg":"other",L[i].lrp==W->RPort?"window":"other",!L[i].r?"-":L[i].r==W->RPort?"window":"other");sh(f,"gi ",&L[i].orig);if(L[i].r)sh(f,"arg",&L[i].rp);}
  fprintf(f,"bar layer %d ",W->WScreen->BarLayer!=0);fprintf(f,"scr rp %d bar rp %d; its layer %s; bitmap same %d\n",L[0].gi.gi_RastPort==&W->WScreen->RastPort,W->WScreen->BarLayer&&L[0].gi.gi_RastPort==W->WScreen->BarLayer->rp,!L[0].orig.Layer?"none":L[0].orig.Layer==W->WScreen->BarLayer?"bar":"?",L[0].orig.BitMap==W->RPort->BitMap); sh(f,"screen",&W->WScreen->RastPort);
  {struct RastPort q; int x,y,a=999,b=-1,k=0,p,u=999,v=-1; q=*W->RPort; AddGList(W,&old_,-1,-1,NULL); RefreshGList(&old_,W,NULL,1); for(y=40;y<60;y++)for(x=120;x<280;x++)if((p=ReadPixel(W->RPort,x,y))>0){k++;if(x<a)a=x;if(x>b)b=x;if(y<u)u=y;if(y>v)v=y;} RemoveGList(W,&old_,1); fprintf(f,"old gadget label: %d-%d x %d-%d, %d points\n",a,b,u,v,k);}
  if(n){struct GadgetInfo q=L[0].gi; struct RastPort m=*W->RPort,*o; m.FgPen=1;m.TxSpacing=77;m.Mask=0x55;
    q.gi_RastPort=&m;if((o=ObtainGIRPort(&q))){sh(f,"obtain, marked",o);fprintf(f,"  same %d\n",o==&m);ReleaseGIRPort(o);}else fprintf(f,"  marked: null\n");
    q.gi_RastPort=NULL;if((o=ObtainGIRPort(&q))){sh(f,"obtain, NULL rp",o);ReleaseGIRPort(o);}else fprintf(f,"  NULL rp: null\n");
    q=L[0].gi;q.gi_RastPort=W->RPort;q.gi_Layer=NULL;if(ac>1){if((o=ObtainGIRPort(&q))){sh(f,"obtain, no layer",o);ReleaseGIRPort(o);}else fprintf(f,"  no layer: null\n");}
    q=L[0].gi;q.gi_RastPort=&m;m.Layer=NULL;if((o=ObtainGIRPort(&q))){sh(f,"obtain, rp without layer",o);ReleaseGIRPort(o);}else fprintf(f,"  rp without layer: null\n");}
  RemoveGList(W,g,1);SetAfPt(W->RPort,NULL,0);CloseWindow(W);DisposeObject(g);FreeClass(c);if(S)CloseScreen(S);}
  fprintf(f,"end\n");fclose(f);return 0;
}
