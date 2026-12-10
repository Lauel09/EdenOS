/* Host-only clean-room exploration: exact region operation results. */
#include <stdio.h>
#include <dlfcn.h>
#include <CoreGraphics/CoreGraphics.h>
typedef const void *Ref;
static void *cg;
static int (*newr)(const CGRect*,Ref*), (*newempty)(Ref*);
static int (*uni)(Ref,Ref,Ref*), (*inter)(Ref,Ref,Ref*), (*dif)(Ref,Ref,Ref*), (*xor_)(Ref,Ref,Ref*);
static int (*inset)(Ref,CGFloat,CGFloat,Ref*), (*offset)(Ref,CGFloat,CGFloat,Ref*);
static int (*isempty)(Ref), (*isrect)(Ref), (*count)(Ref), (*equal)(Ref,Ref);
static int (*pointin)(Ref,const CGPoint*), (*rectin)(Ref,const CGRect*), (*intrect)(Ref,CGRect);
static int (*getbounds)(Ref,CGRect*), (*release)(Ref);
static void *(*mk)(Ref); static CGRect *(*nx)(void*); static int (*relenum)(void*);
static void init(void){
  cg=dlopen("/System/Library/Frameworks/CoreGraphics.framework/CoreGraphics",RTLD_NOW);
#define G(n) dlsym(cg,n)
  newr=G("CGSNewRegionWithRect"); newempty=G("CGSNewEmptyRegion");
  uni=G("CGSUnionRegion"); inter=G("CGSIntersectRegion"); dif=G("CGSDiffRegion"); xor_=G("CGSXorRegion");
  inset=G("CGSInsetRegion"); offset=G("CGSOffsetRegion");
  isempty=G("CGSRegionIsEmpty"); isrect=G("CGSRegionIsRectangular"); count=G("CGSGetRegionRectCount"); equal=G("CGSRegionsEqual");
  pointin=G("CGSPointInRegion"); rectin=G("CGSRectInRegion"); intrect=G("CGSRegionIntersectsRect");
  getbounds=G("CGSGetRegionBounds"); release=G("CGSReleaseRegion");
  mk=G("CGSRegionEnumerator"); nx=G("CGSNextRect"); relenum=G("CGSReleaseRegionEnumerator");
}
static void show(const char*n,Ref r){
  CGRect b; int rc=getbounds(r,&b);
  printf("%s: rc=%d empty=%d rect=%d count=%d bounds=%.0f,%.0f,%.0f,%.0f\n",n,rc,isempty(r),isrect(r),count(r),b.origin.x,b.origin.y,b.size.width,b.size.height);
  void*e=mk(r); for(int i=0;i<8;i++){CGRect*q=nx(e);if(!q)break;printf("  r%d=%.0f,%.0f,%.0f,%.0f\n",i,q->origin.x,q->origin.y,q->size.width,q->size.height);} relenum(e);
}
int main(void){
 setvbuf(stdout,NULL,_IONBF,0); init();
 Ref a=NULL,b=NULL,u=NULL,i=NULL,d=NULL,x=NULL,e=NULL,ii=NULL,oo=NULL;
 CGRect ra=CGRectMake(10,20,30,40), rb=CGRectMake(25,30,30,40);
 newr(&ra,&a); newr(&rb,&b);
 show("a",a); show("b",b);
 uni(a,b,&u); inter(a,b,&i); dif(a,b,&d); xor_(a,b,&x);
 show("union",u); show("intersect",i); show("diff",d); show("xor",x);
 newempty(&e); show("empty",e);
 inset(a,2,3,&ii); show("inset",ii);
 offset(a,5,6,&oo); show("offset",oo);
 /* boundaries */
 CGPoint p1={10,20},p2={40,60},p3={9.999,20},p4={40.001,60},p5={25,40};
 printf("point a: corner=%d farcorner=%d justoutside=%d paste=%d mid=%d\n",pointin(a,&p1),pointin(a,&p2),pointin(a,&p3),pointin(a,&p4),pointin(a,&p5));
 CGRect q1=CGRectMake(10,20,30,40),q2=CGRectMake(11,21,28,38),q3=CGRectMake(0,0,50,80),q4=CGRectMake(35,45,6,6);
 printf("rectin a: exact=%d inside=%d bigger=%d partial=%d\n",rectin(a,&q1),rectin(a,&q2),rectin(a,&q3),rectin(a,&q4));
 printf("intrect a: touch=%d overlap=%d away=%d\n",intrect(a,CGRectMake(40,60,5,5)),intrect(a,CGRectMake(35,55,5,5)),intrect(a,CGRectMake(100,100,5,5)));
 printf("equal a,a=%d a,b=%d\n",equal(a,a),equal(a,b));
 printf("release: a=%d b=%d\n",release(a),release(b));
 return 0;
}
