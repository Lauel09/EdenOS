/* SPDX-License-Identifier: MPL-2.0 */
#import <objc/runtime.h>
#import <objc/message.h>
#import <Foundation/NSObject.h>
#import <Foundation/NSException.h>
#import <Foundation/NSString.h>
#import <IOSurface/IOSurface.h>
#import <CoreFoundation/CoreFoundation.h>
#include <mach/mach.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
extern uintptr_t IOSurfaceGetGraphicsCommPageAddress(IOSurfaceRef);
extern IOSurfaceRef IOSurfaceCreateChildSurface(IOSurfaceRef,CFDictionaryRef);
@interface LenObj : NSObject { NSUInteger _n; }
- (instancetype)initWithN:(NSUInteger)n;
@end
@implementation LenObj
- (instancetype)initWithN:(NSUInteger)n { if ((self = [super init])) _n = n; return self; }
- (NSUInteger)length { return _n; }
@end
@interface NoLen : NSObject @end
@implementation NoLen @end
@interface LenRaise : NSObject @end
@implementation LenRaise
- (NSUInteger)length { [NSException raise:NSRangeException format:@"lenboom"]; return 0; }
@end
static void emit(const char *fmt,...) __attribute__((format(printf,1,2)));
static void emit(const char *fmt,...){va_list ap;va_start(ap,fmt);vprintf(fmt,ap);va_end(ap);fflush(stdout);}
static CFMutableDictionaryRef nd(void){return CFDictionaryCreateMutable(kCFAllocatorDefault,0,&kCFTypeDictionaryKeyCallBacks,&kCFTypeDictionaryValueCallBacks);}
static void di(CFMutableDictionaryRef d,CFStringRef k,long long v){CFNumberRef n=CFNumberCreate(kCFAllocatorDefault,kCFNumberLongLongType,&v);if(n){CFDictionarySetValue(d,k,n);CFRelease(n);}}
static void ds(CFMutableDictionaryRef d,CFStringRef k,const char *v){CFStringRef s=CFStringCreateWithCString(kCFAllocatorDefault,v,kCFStringEncodingUTF8);if(s){CFDictionarySetValue(d,k,s);CFRelease(s);}}
static IOSurfaceRef mk(CFMutableDictionaryRef d){IOSurfaceRef s=IOSurfaceCreate(d);if(d)CFRelease(d);return s;}
static IOSurfaceRef base16(void){CFMutableDictionaryRef d=nd();di(d,kIOSurfaceWidth,16);di(d,kIOSurfaceHeight,8);di(d,kIOSurfaceBytesPerElement,4);return mk(d);}
static IOSurfaceRef mat16(void){IOSurfaceRef s=base16();CFTypeRef nm=IOSurfaceCopyValue(s,kIOSurfaceName);if(nm)CFRelease(nm);return s;}
static CFTypeRef wrapget(IOSurfaceRef s,CFStringRef k){IOSurfaceRef w=s?IOSurfaceLookup(IOSurfaceGetID(s)):NULL;if(!w)return NULL;CFTypeRef g=IOSurfaceCopyValue(w,k);CFRelease(w);return g;}
static const char *tname(CFTypeRef v){
    if(!v)return "none";CFTypeID t=CFGetTypeID(v);
    if(v==kCFNull)return "null";if(t==CFStringGetTypeID())return "string";if(t==CFNumberGetTypeID())return "number";
    if(t==CFBooleanGetTypeID())return "bool";if(t==CFDataGetTypeID())return "data";if(t==CFArrayGetTypeID())return "array";
    if(t==CFDictionaryGetTypeID())return "dict";if(t==CFSetGetTypeID())return "set";if(t==CFDateGetTypeID())return "date";
    if(t==CFUUIDGetTypeID())return "uuid";if(t==CFURLGetTypeID())return "url";
    if(t==IOSurfaceGetTypeID())return "surface";
    return "other";
}
static const char *excname(id e){
    typedef id (*F0)(id,SEL);id nm=((F0)(void*)objc_msgSend)(e,sel_registerName("name"));
    typedef const char *(*F1)(id,SEL);return nm?((F1)(void*)objc_msgSend)(nm,sel_registerName("UTF8String")):"?";
}
static long long numval(CFTypeRef v){long long x=-999999;if(v&&CFGetTypeID(v)==CFNumberGetTypeID())CFNumberGetValue(v,kCFNumberLongLongType,&x);return x;}
static int streq(CFTypeRef v,const char *s){if(!v||CFGetTypeID(v)!=CFStringGetTypeID())return 0;char b[96]="";CFStringGetCString((CFStringRef)v,b,sizeof(b),kCFStringEncodingUTF8);return strcmp(b,s)==0;}
static CFMutableDictionaryRef numkeydict(void){
    CFMutableDictionaryRef d=nd();long long seven=7;CFNumberRef n=CFNumberCreate(kCFAllocatorDefault,kCFNumberLongLongType,&seven);CFDictionarySetValue(d,n,CFSTR("sevenv"));if(n)CFRelease(n);ds(d,CFSTR("sk"),"sv");return d;
}
static CFTypeRef deepval(int depth){
    CFTypeRef cur=CFRetain(CFSTR("leaf"));
    for(int i=0;i<depth;i++){CFMutableArrayRef a=CFArrayCreateMutable(kCFAllocatorDefault,0,&kCFTypeArrayCallBacks);CFArrayAppendValue(a,cur);CFRelease(cur);cur=a;}
    return cur;
}
static CFTypeRef deepdictval(int depth){
    CFTypeRef cur=CFRetain(CFSTR("leaf"));
    for(int i=0;i<depth;i++){CFMutableDictionaryRef d=nd();CFDictionarySetValue(d,CFSTR("k"),cur);CFRelease(cur);cur=d;}
    return cur;
}
static int arrdepth(CFTypeRef v){int d=0;CFTypeRef c=v;while(c&&CFGetTypeID(c)==CFArrayGetTypeID()&&CFArrayGetCount((CFArrayRef)c)>0&&d<300){c=CFArrayGetValueAtIndex((CFArrayRef)c,0);d++;}return d;}
static const char *arrbottom(CFTypeRef v){while(v&&CFGetTypeID(v)==CFArrayGetTypeID()&&CFArrayGetCount((CFArrayRef)v)>0)v=CFArrayGetValueAtIndex((CFArrayRef)v,0);return tname(v);}
/* sniff length thresholds (signed 64-bit compare vs prefix length) */
static void snifflen(const char *tag,CFStringRef key,unsigned long long n){
    @try{
        IOSurfaceRef s=base16();id v=[[LenObj alloc] initWithN:(NSUInteger)n];
        IOSurfaceSetValue(s,key,(CFTypeRef)v);
        CFTypeRef g=IOSurfaceCopyValue(s,key);emit("F97 LEN %s len=%llu stored=%s\n",tag,n,tname(g));if(g)CFRelease(g);if(s)CFRelease(s);
    }@catch(id e){emit("F97 LEN %s len=%llu EXC %s\n",tag,n,excname(e));}
}
static void sniffdata(const char *tag,CFStringRef key,CFIndex n){
    @try{
        IOSurfaceRef s=base16();uint8_t b[64]={0};CFDataRef d=CFDataCreate(kCFAllocatorDefault,b,n);
        IOSurfaceSetValue(s,key,d);
        CFTypeRef g=IOSurfaceCopyValue(s,key);emit("F97 LEN %s len=%ld stored=%s\n",tag,(long)n,tname(g));if(g)CFRelease(g);if(d)CFRelease(d);if(s)CFRelease(s);
    }@catch(id e){emit("F97 LEN %s len=%ld EXC %s\n",tag,(long)n,excname(e));}
}
static void sniffobj(const char *tag,CFStringRef key,id v){
    @try{
        IOSurfaceRef s=base16();IOSurfaceSetValue(s,key,(CFTypeRef)v);
        CFTypeRef g=IOSurfaceCopyValue(s,key);emit("F97 LEN %s stored=%s\n",tag,tname(g));if(g)CFRelease(g);if(s)CFRelease(s);
    }@catch(id e){emit("F97 LEN %s EXC %s\n",tag,excname(e));}
}
static void gLEN(void){
    snifflen("CP0",CFSTR("IOSurfaceColorPrimaries"),0);
    snifflen("CP6",CFSTR("IOSurfaceColorPrimaries"),6);
    snifflen("CP14",CFSTR("IOSurfaceColorPrimaries"),14);
    snifflen("CP15",CFSTR("IOSurfaceColorPrimaries"),15);
    snifflen("CP100",CFSTR("IOSurfaceColorPrimaries"),100);
    snifflen("CPmax64",CFSTR("IOSurfaceColorPrimaries"),9223372036854775807ULL);
    snifflen("CP2^63",CFSTR("IOSurfaceColorPrimaries"),9223372036854775808ULL);
    snifflen("CPall1",CFSTR("IOSurfaceColorPrimaries"),18446744073709551615ULL);
    snifflen("TF16",CFSTR("IOSurfaceTransferFunction"),16);
    snifflen("TF17",CFSTR("IOSurfaceTransferFunction"),17);
    sniffdata("CPdata14",CFSTR("IOSurfaceColorPrimaries"),14);
    sniffdata("CPdata15",CFSTR("IOSurfaceColorPrimaries"),15);
    sniffdata("TFdata16",CFSTR("IOSurfaceTransferFunction"),16);
    sniffdata("TFdata17",CFSTR("IOSurfaceTransferFunction"),17);
    sniffobj("nolenCP",CFSTR("IOSurfaceColorPrimaries"),[[NoLen alloc] init]);
    sniffobj("lenraiseCP",CFSTR("IOSurfaceColorPrimaries"),[[LenRaise alloc] init]);
    snifflen("CS100",CFSTR("IOSurfaceChromaSubsampling"),100);
    {NSMutableString *ms=[NSMutableString stringWithString:@"DCI_P3"];IOSurfaceRef s=base16();IOSurfaceSetValue(s,CFSTR("IOSurfaceColorPrimaries"),ms);CFTypeRef g=IOSurfaceCopyValue(s,CFSTR("IOSurfaceColorPrimaries"));emit("F97 LEN mutstr-cp stored=%s eq=%d\n",tname(g),streq(g,"DCI_P3"));if(g)CFRelease(g);if(s)CFRelease(s);}
    {NSMutableString *ms=[NSMutableString stringWithString:@"sRGB"];IOSurfaceRef s=base16();IOSurfaceSetValue(s,CFSTR("IOSurfaceTransferFunction"),ms);CFTypeRef g=IOSurfaceCopyValue(s,CFSTR("IOSurfaceTransferFunction"));emit("F97 LEN mutstr-srgb canon=%d\n",streq(g,"IEC_sRGB"));if(g)CFRelease(g);if(s)CFRelease(s);}
    {NSMutableString *ms=[NSMutableString stringWithCapacity:1000];for(int i=0;i<1000;i++)[ms appendString:@"a"];sniffobj("mutstr-longCP",CFSTR("IOSurfaceColorPrimaries"),ms);}
}
/* value gate: nested dict key types, depth, cycles */
static void keycase(const char *tag,CFTypeRef key){
    IOSurfaceRef s=mat16();CFMutableDictionaryRef d=nd();CFDictionarySetValue(d,key,CFSTR("dv"));
    IOSurfaceSetValue(s,CFSTR("CustK"),d);CFRelease(d);
    CFTypeRef lg=IOSurfaceCopyValue(s,CFSTR("CustK"));CFTypeRef wg=wrapget(s,CFSTR("CustK"));
    const char *lv=lg&&CFGetTypeID(lg)==CFDictionaryGetTypeID()?tname(CFDictionaryGetValue((CFDictionaryRef)lg,key)):"none";
    const char *wv=wg&&CFGetTypeID(wg)==CFDictionaryGetTypeID()?tname(CFDictionaryGetValue((CFDictionaryRef)wg,key)):"none";
    /* surface key: classify value without CFDictionaryGetValue on decoded dict edge */
    emit("F97 KEY %s local=%s lval=%s wrap=%s wval=%s\n",tag,tname(lg),lv,tname(wg),wv);
    if(lg)CFRelease(lg);if(wg)CFRelease(wg);if(s)CFRelease(s);
}
static void nkcase(const char *tag,int mode){
    IOSurfaceRef s=mat16();CFMutableDictionaryRef bad=numkeydict();CFTypeRef v=NULL;
    if(mode==0)v=(CFTypeRef)bad;
    else if(mode==1){CFMutableArrayRef a=CFArrayCreateMutable(kCFAllocatorDefault,0,&kCFTypeArrayCallBacks);CFArrayAppendValue(a,bad);v=a;}
    else if(mode==2){CFMutableDictionaryRef d=nd();CFDictionarySetValue(d,CFSTR("inner"),bad);v=d;CFRelease(bad);bad=NULL;}
    else{CFTypeRef vs[1]={(CFTypeRef)bad};v=CFSetCreate(kCFAllocatorDefault,vs,1,&kCFTypeSetCallBacks);}
    IOSurfaceSetValue(s,CFSTR("CustBad"),v);
    CFTypeRef lg=IOSurfaceCopyValue(s,CFSTR("CustBad"));CFTypeRef wg=wrapget(s,CFSTR("CustBad"));
    emit("F97 VAL nk-%s local=%s wrap=%s\n",tag,tname(lg),tname(wg));
    if(lg)CFRelease(lg);if(wg)CFRelease(wg);if(v&&v!=(CFTypeRef)bad)CFRelease(v);if(bad)CFRelease(bad);if(s)CFRelease(s);
}
static void depcase(const char *tag,CFTypeRef v){
    IOSurfaceRef s=mat16();IOSurfaceSetValue(s,CFSTR("CustDeep"),v);
    CFTypeRef lg=IOSurfaceCopyValue(s,CFSTR("CustDeep"));CFTypeRef wg=wrapget(s,CFSTR("CustDeep"));
    emit("F97 DEP %s local=%s ldepth=%d lbottom=%s wrap=%s wdepth=%d\n",tag,tname(lg),arrdepth(lg),arrbottom(lg),tname(wg),arrdepth(wg));
    if(lg)CFRelease(lg);if(wg)CFRelease(wg);if(s)CFRelease(s);
}
static void gVAL(void){
    nkcase("top",0);nkcase("inarray",1);nkcase("indict",2);nkcase("inset",3);
    keycase("bool",kCFBooleanTrue);
    keycase("null",kCFNull);
    {CFDateRef dt=CFDateCreate(kCFAllocatorDefault,5);keycase("date",dt);if(dt)CFRelease(dt);}
    {CFUUIDRef u=CFUUIDCreate(kCFAllocatorDefault);keycase("uuid",u);if(u)CFRelease(u);}
    {CFURLRef u=CFURLCreateWithString(kCFAllocatorDefault,CFSTR("http://x/y"),NULL);keycase("url",u);if(u)CFRelease(u);}
    {long long seven=7;CFNumberRef n=CFNumberCreate(kCFAllocatorDefault,kCFNumberLongLongType,&seven);keycase("number",n);if(n)CFRelease(n);}
    {uint8_t bb[1]={1};CFDataRef dk=CFDataCreate(kCFAllocatorDefault,bb,1);keycase("data",dk);if(dk)CFRelease(dk);}
    {CFMutableArrayRef ak=CFArrayCreateMutable(kCFAllocatorDefault,0,&kCFTypeArrayCallBacks);CFArrayAppendValue(ak,CFSTR("x"));keycase("array",ak);CFRelease(ak);}
    {CFMutableDictionaryRef inner=nd();CFDictionarySetValue(inner,CFSTR("a"),CFSTR("b"));keycase("dict",inner);CFRelease(inner);}
    {IOSurfaceRef other=base16();keycase("surface",other);if(other)CFRelease(other);}
    /* pre-materialization: date/null keys serialize to placeholders */
    {IOSurfaceRef s=base16();CFMutableDictionaryRef d=nd();CFDateRef dt=CFDateCreate(kCFAllocatorDefault,5);CFDictionarySetValue(d,dt,CFSTR("dv"));IOSurfaceSetValue(s,CFSTR("CustK"),d);CFRelease(d);
     CFTypeRef lg=IOSurfaceCopyValue(s,CFSTR("CustK"));emit("F97 KEY datepre local=%s valbydate=%s cnt=%ld\n",tname(lg),lg&&CFGetTypeID(lg)==CFDictionaryGetTypeID()?tname(CFDictionaryGetValue((CFDictionaryRef)lg,dt)):"none",lg&&CFGetTypeID(lg)==CFDictionaryGetTypeID()?(long)CFDictionaryGetCount((CFDictionaryRef)lg):-1L);
     if(lg)CFRelease(lg);if(dt)CFRelease(dt);if(s)CFRelease(s);}
    {IOSurfaceRef s=base16();CFMutableDictionaryRef d=nd();CFDictionarySetValue(d,kCFNull,CFSTR("dv"));IOSurfaceSetValue(s,CFSTR("CustK"),d);CFRelease(d);
     CFTypeRef lg=IOSurfaceCopyValue(s,CFSTR("CustK"));emit("F97 KEY nullpre local=%s valbynull=%s cnt=%ld\n",tname(lg),lg&&CFGetTypeID(lg)==CFDictionaryGetTypeID()?tname(CFDictionaryGetValue((CFDictionaryRef)lg,kCFNull)):"none",lg&&CFGetTypeID(lg)==CFDictionaryGetTypeID()?(long)CFDictionaryGetCount((CFDictionaryRef)lg):-1L);
     if(lg)CFRelease(lg);if(s)CFRelease(s);}
    /* depth boundaries */
    {CFTypeRef v=deepval(62);depcase("arr62",v);CFRelease(v);}
    {CFTypeRef v=deepval(63);depcase("arr63",v);CFRelease(v);}
    {CFTypeRef v=deepdictval(62);depcase("dict62",v);CFRelease(v);}
    {CFTypeRef v=deepdictval(63);depcase("dict63",v);CFRelease(v);}
    {CFTypeRef inner=deepval(61);CFTypeRef vs[1]={inner};CFSetRef st=CFSetCreate(kCFAllocatorDefault,vs,1,&kCFTypeSetCallBacks);CFRelease(inner);depcase("setarr61",st);if(st)CFRelease(st);}
    {CFTypeRef inner=deepval(62);CFTypeRef vs[1]={inner};CFSetRef st=CFSetCreate(kCFAllocatorDefault,vs,1,&kCFTypeSetCallBacks);CFRelease(inner);depcase("setarr62",st);if(st)CFRelease(st);}
    /* cyclic values unpinned: the host segfaults in-process on them */
    /* post-set mutation of a stored mutable value is visible locally and on wrapper */
    {IOSurfaceRef s=mat16();CFMutableArrayRef a=CFArrayCreateMutable(kCFAllocatorDefault,0,&kCFTypeArrayCallBacks);CFArrayAppendValue(a,CFSTR("one"));IOSurfaceSetValue(s,CFSTR("CustMut"),a);
     CFMutableDictionaryRef bad=numkeydict();CFArrayAppendValue(a,bad);CFRelease(bad);
     CFTypeRef lg=IOSurfaceCopyValue(s,CFSTR("CustMut"));CFTypeRef wg=wrapget(s,CFSTR("CustMut"));
     emit("F97 VAL mut local=%s cnt=%ld e1=%s wrap=%s cnt=%ld e1=%s\n",tname(lg),lg&&CFGetTypeID(lg)==CFArrayGetTypeID()?(long)CFArrayGetCount((CFArrayRef)lg):-1L,lg&&CFGetTypeID(lg)==CFArrayGetTypeID()&&CFArrayGetCount((CFArrayRef)lg)>1?tname(CFArrayGetValueAtIndex((CFArrayRef)lg,1)):"none",
       tname(wg),wg&&CFGetTypeID(wg)==CFArrayGetTypeID()?(long)CFArrayGetCount((CFArrayRef)wg):-1L,wg&&CFGetTypeID(wg)==CFArrayGetTypeID()&&CFArrayGetCount((CFArrayRef)wg)>1?tname(CFArrayGetValueAtIndex((CFArrayRef)wg,1)):"none");
     if(lg)CFRelease(lg);if(wg)CFRelease(wg);CFRelease(a);if(s)CFRelease(s);}
    {IOSurfaceRef s=mat16();CFTypeRef v=deepval(63);IOSurfaceSetValue(s,kIOSurfaceName,v);CFRelease(v);
     CFTypeRef g=IOSurfaceCopyValue(s,kIOSurfaceName);emit("F97 VAL name-deep63 stored=%s\n",tname(g));if(g)CFRelease(g);if(s)CFRelease(s);}
}
/* SetValues two-pass semantics */
static void svcase(const char *tag,CFStringRef tkey,CFTypeRef tval){
    IOSurfaceRef s=mat16();CFMutableDictionaryRef kv=nd();CFDictionarySetValue(kv,tkey,tval);
    CFMutableDictionaryRef bad=numkeydict();CFDictionarySetValue(kv,CFSTR("CustBad"),bad);CFRelease(bad);
    IOSurfaceSetValues(s,kv);CFRelease(kv);
    CFTypeRef g=IOSurfaceCopyValue(s,tkey);CFTypeRef gb=IOSurfaceCopyValue(s,CFSTR("CustBad"));
    emit("F97 SVX %s typed=%s num=%lld bad=%s\n",tag,tname(g),numval(g),tname(gb));
    if(g)CFRelease(g);if(gb)CFRelease(gb);if(s)CFRelease(s);
}
static void gSVX(void){
    {long long v=100000;CFNumberRef n=CFNumberCreate(kCFAllocatorDefault,kCFNumberLongLongType,&v);svcase("HDA",CFSTR("HorizontalDisparityAdjustment"),n);if(n)CFRelease(n);}
    {long long v=9;CFNumberRef n=CFNumberCreate(kCFAllocatorDefault,kCFNumberLongLongType,&v);svcase("CSID",CFSTR("IOSurfaceColorSpaceID"),n);if(n)CFRelease(n);}
    {long long v=9;CFNumberRef n=CFNumberCreate(kCFAllocatorDefault,kCFNumberLongLongType,&v);svcase("FieldCount",CFSTR("IOSurfaceFieldCount"),n);if(n)CFRelease(n);}
    svcase("Name",kIOSurfaceName,CFSTR("myname"));
    {long long v=9;CFNumberRef n=CFNumberCreate(kCFAllocatorDefault,kCFNumberLongLongType,&v);svcase("WidthKey",kIOSurfaceWidth,n);if(n)CFRelease(n);}
    svcase("CS",CFSTR("IOSurfaceChromaSubsampling"),CFSTR("4:2:0"));
    svcase("CustGood",CFSTR("CustGood"),CFSTR("yes"));
    {IOSurfaceRef s=mat16();CFMutableDictionaryRef kv=nd();CFDictionarySetValue(kv,CFSTR("CustOk"),CFSTR("yes"));CFDictionarySetValue(kv,CFSTR("IOSurfaceColorPrimaries"),CFSTR("DCI_P3"));IOSurfaceSetValues(s,kv);CFRelease(kv);
     CFTypeRef g=IOSurfaceCopyValue(s,CFSTR("CustOk"));CFTypeRef gc=IOSurfaceCopyValue(s,CFSTR("IOSurfaceColorPrimaries"));
     emit("F97 SVX allvalid ok=%s cp=%s\n",tname(g),tname(gc));if(g)CFRelease(g);if(gc)CFRelease(gc);if(s)CFRelease(s);}
    @try{
        IOSurfaceRef s=mat16();CFMutableDictionaryRef kv=nd();CFDictionarySetValue(kv,CFSTR("CustOk"),CFSTR("yes"));long long nine=9;CFNumberRef n=CFNumberCreate(kCFAllocatorDefault,kCFNumberLongLongType,&nine);CFDictionarySetValue(kv,CFSTR("IOSurfaceColorPrimaries"),n);if(n)CFRelease(n);
        IOSurfaceSetValues(s,kv);CFRelease(kv);
        CFTypeRef g=IOSurfaceCopyValue(s,CFSTR("CustOk"));emit("F97 SVX raise-order ok=%s\n",tname(g));if(g)CFRelease(g);if(s)CFRelease(s);
    }@catch(id e){emit("F97 SVX raise EXC %s\n",excname(e));}
    /* after a raise from SetValues, arbitrary keys from that call are absent */
    {IOSurfaceRef s=mat16();CFMutableDictionaryRef kv=nd();CFDictionarySetValue(kv,CFSTR("CustOk"),CFSTR("yes"));long long nine=9;CFNumberRef n=CFNumberCreate(kCFAllocatorDefault,kCFNumberLongLongType,&nine);CFDictionarySetValue(kv,CFSTR("IOSurfaceColorPrimaries"),n);if(n)CFRelease(n);
     @try{IOSurfaceSetValues(s,kv);} @catch(id e){(void)e;}
     CFRelease(kv);
     CFTypeRef g=IOSurfaceCopyValue(s,CFSTR("CustOk"));emit("F97 SVX raise-nostore ok=%s\n",tname(g));if(g)CFRelease(g);if(s)CFRelease(s);}
    /* an invalid typed value also blocks arbitrary keys in the same call */
    {IOSurfaceRef s=mat16();CFMutableDictionaryRef kv=nd();CFTypeRef v=deepval(63);CFDictionarySetValue(kv,kIOSurfaceName,v);CFRelease(v);CFDictionarySetValue(kv,CFSTR("CustOk"),CFSTR("yes"));IOSurfaceSetValues(s,kv);CFRelease(kv);
     CFTypeRef gn=IOSurfaceCopyValue(s,kIOSurfaceName);CFTypeRef go=IOSurfaceCopyValue(s,CFSTR("CustOk"));
     emit("F97 SVX name-deep63 name=%s ok=%s\n",tname(gn),tname(go));if(gn)CFRelease(gn);if(go)CFRelease(go);if(s)CFRelease(s);}
}
/* creation-time gate */
static void createcase(const char *tag,CFStringRef k,CFTypeRef v){
    CFMutableDictionaryRef d=nd();di(d,kIOSurfaceWidth,16);di(d,kIOSurfaceHeight,8);CFDictionarySetValue(d,k,v);
    IOSurfaceRef s=mk(d);
    CFTypeRef lcp=s?IOSurfaceCopyValue(s,CFSTR("CreationProperties")):NULL;
    CFTypeRef lk=lcp?CFDictionaryGetValue((CFDictionaryRef)lcp,k):NULL;
    emit("F97 CRE %s created=%d cpval=%s\n",tag,s!=NULL,tname(lk));
    if(lcp)CFRelease(lcp);if(s)CFRelease(s);
}
static void gCRE(void){
    {CFTypeRef v=deepval(62);createcase("deep62",CFSTR("CustDeep"),v);CFRelease(v);}
    {CFTypeRef v=deepval(63);createcase("deep63",CFSTR("CustDeep"),v);CFRelease(v);}
    {CFMutableDictionaryRef bad=numkeydict();createcase("nkdict",CFSTR("CustBad"),bad);CFRelease(bad);}
    {CFMutableDictionaryRef bad=numkeydict();createcase("CP-nkdict",CFSTR("IOSurfaceColorPrimaries"),bad);CFRelease(bad);}
    {CFTypeRef v=deepval(80);createcase("CP-deep80",CFSTR("IOSurfaceColorPrimaries"),v);CFRelease(v);}
    {CFMutableDictionaryRef bad=numkeydict();createcase("HDA-nkdict",CFSTR("HorizontalDisparityAdjustment"),bad);CFRelease(bad);}
    {CFMutableDictionaryRef d=nd();di(d,kIOSurfaceWidth,64);di(d,kIOSurfaceHeight,64);
     CFMutableDictionaryRef p0=nd();di(p0,kIOSurfacePlaneWidth,64);di(p0,kIOSurfacePlaneHeight,64);di(p0,kIOSurfaceBytesPerElement,4);
     CFMutableDictionaryRef bad=numkeydict();CFDictionarySetValue(p0,CFSTR("CustBad"),bad);CFRelease(bad);
     CFMutableArrayRef planes=CFArrayCreateMutable(kCFAllocatorDefault,0,&kCFTypeArrayCallBacks);CFArrayAppendValue(planes,p0);
     CFDictionarySetValue(d,kIOSurfacePlaneInfo,planes);CFRelease(planes);CFRelease(p0);
     IOSurfaceRef s=mk(d);emit("F97 CRE plane-nk created=%d\n",s!=NULL);if(s)CFRelease(s);}
    {CFMutableDictionaryRef d=nd();di(d,kIOSurfaceWidth,16);di(d,kIOSurfaceHeight,8);long long seven=7;CFNumberRef n=CFNumberCreate(kCFAllocatorDefault,kCFNumberLongLongType,&seven);CFDictionarySetValue(d,n,CFSTR("sevenv"));if(n)CFRelease(n);
     IOSurfaceRef s=mk(d);emit("F97 CRE topnumkey created=%d\n",s!=NULL);if(n)CFRelease(n);if(s)CFRelease(s);}
    {CFMutableDictionaryRef d=nd();di(d,kIOSurfaceWidth,16);di(d,kIOSurfaceHeight,8);CFDateRef dt=CFDateCreate(kCFAllocatorDefault,5);CFDictionarySetValue(d,dt,CFSTR("dv"));
     IOSurfaceRef s=mk(d);CFTypeRef lcp=s?IOSurfaceCopyValue(s,CFSTR("CreationProperties")):NULL;
     emit("F97 CRE datekey created=%d cpcnt=%ld valbydate=%s\n",s!=NULL,lcp?(long)CFDictionaryGetCount((CFDictionaryRef)lcp):-1L,lcp?tname(CFDictionaryGetValue((CFDictionaryRef)lcp,dt)):"none");
     if(lcp)CFRelease(lcp);if(dt)CFRelease(dt);if(s)CFRelease(s);}
    {CFMutableDictionaryRef d=nd();di(d,kIOSurfaceWidth,16);di(d,kIOSurfaceHeight,8);CFTypeRef v=deepval(62);CFDictionarySetValue(d,CFSTR("CustDeep"),v);CFRelease(v);
     IOSurfaceRef s=mk(d);CFTypeRef wcp=s?wrapget(s,CFSTR("CreationProperties")):NULL;CFTypeRef wi=wcp?CFDictionaryGetValue((CFDictionaryRef)wcp,CFSTR("CustDeep")):NULL;
     emit("F97 CRE deep62wrap created=%d winner=%s wdepth=%d\n",s!=NULL,tname(wi),arrdepth(wi));
     if(wcp)CFRelease(wcp);if(s)CFRelease(s);}
    {CFMutableDictionaryRef d=nd();di(d,kIOSurfaceWidth,16);di(d,kIOSurfaceHeight,8);NSMutableString *msk=[NSMutableString stringWithString:@"CustMSKey"];CFDictionarySetValue(d,msk,CFSTR("dv"));
     IOSurfaceRef s=mk(d);emit("F97 CRE mskey created=%d\n",s!=NULL);if(s)CFRelease(s);}
    {IOSurfaceRef parent=base16();CFMutableDictionaryRef bad=numkeydict();CFMutableDictionaryRef cd=nd();CFDictionarySetValue(cd,CFSTR("CustBad"),bad);CFRelease(bad);
     IOSurfaceRef ch=parent?IOSurfaceCreateChildSurface(parent,cd):NULL;CFRelease(cd);emit("F97 CRE child-nkdict created=%d\n",ch!=NULL);if(ch)CFRelease(ch);if(parent)CFRelease(parent);}
    {IOSurfaceRef parent=base16();CFTypeRef v=deepval(63);CFMutableDictionaryRef cd=nd();CFDictionarySetValue(cd,CFSTR("CustDeep"),v);CFRelease(v);
     IOSurfaceRef ch=parent?IOSurfaceCreateChildSurface(parent,cd):NULL;CFRelease(cd);emit("F97 CRE child-deep63 created=%d\n",ch!=NULL);if(ch)CFRelease(ch);if(parent)CFRelease(parent);}
    {IOSurfaceRef parent=base16();CFTypeRef v=deepval(62);CFMutableDictionaryRef cd=nd();CFDictionarySetValue(cd,CFSTR("CustDeep"),v);CFRelease(v);
     IOSurfaceRef ch=parent?IOSurfaceCreateChildSurface(parent,cd):NULL;CFRelease(cd);emit("F97 CRE child-deep62 created=%d\n",ch!=NULL);if(ch)CFRelease(ch);if(parent)CFRelease(parent);}
}
/* non-finite / signed-zero numbers through the kernel-meta sync */
static void numdesc(char *buf,size_t cap,CFTypeRef v,int pinType){
    if(!v||CFGetTypeID(v)!=CFNumberGetTypeID()){snprintf(buf,cap,"%s",tname(v));return;}
    double dv=0;CFNumberGetValue(v,kCFNumberDoubleType,&dv);
    if(pinType)snprintf(buf,cap,"number nan=%d inf=%d negzero=%d type=%ld",isnan(dv)?1:0,isinf(dv)?1:0,(dv==0&&signbit(dv))?1:0,(long)CFNumberGetType((CFNumberRef)v));
    else snprintf(buf,cap,"number nan=%d inf=%d negzero=%d",isnan(dv)?1:0,isinf(dv)?1:0,(dv==0&&signbit(dv))?1:0);
}
static void numcase(const char *tag,CFNumberRef n,int pinType){
    IOSurfaceRef s=mat16();IOSurfaceSetValue(s,CFSTR("CustNum"),n);
    CFTypeRef lg=IOSurfaceCopyValue(s,CFSTR("CustNum"));CFTypeRef wg=wrapget(s,CFSTR("CustNum"));
    char lb[96],wb[96];numdesc(lb,sizeof(lb),lg,pinType);numdesc(wb,sizeof(wb),wg,pinType);
    emit("F97 NUM %s local=%s wrap=%s\n",tag,lb,wb);
    if(lg)CFRelease(lg);if(wg)CFRelease(wg);if(s)CFRelease(s);
}
static void gNUM(void){
    {double v=NAN;CFNumberRef n=CFNumberCreate(kCFAllocatorDefault,kCFNumberDoubleType,&v);numcase("nan",n,1);if(n)CFRelease(n);}
    {double v=INFINITY;CFNumberRef n=CFNumberCreate(kCFAllocatorDefault,kCFNumberDoubleType,&v);numcase("pinf",n,1);if(n)CFRelease(n);}
    {double v=-INFINITY;CFNumberRef n=CFNumberCreate(kCFAllocatorDefault,kCFNumberDoubleType,&v);numcase("ninf",n,1);if(n)CFRelease(n);}
    {double v=-0.0;CFNumberRef n=CFNumberCreate(kCFAllocatorDefault,kCFNumberDoubleType,&v);numcase("negzero",n,1);if(n)CFRelease(n);}
    {double v=1.5;CFNumberRef n=CFNumberCreate(kCFAllocatorDefault,kCFNumberDoubleType,&v);numcase("dbl15",n,1);if(n)CFRelease(n);}
    {float v=NAN;CFNumberRef n=CFNumberCreate(kCFAllocatorDefault,kCFNumberFloatType,&v);numcase("nanf32",n,0);if(n)CFRelease(n);}
    {IOSurfaceRef s=mat16();CFMutableArrayRef a=CFArrayCreateMutable(kCFAllocatorDefault,0,&kCFTypeArrayCallBacks);double nv=NAN;CFNumberRef n=CFNumberCreate(kCFAllocatorDefault,kCFNumberDoubleType,&nv);CFArrayAppendValue(a,n);if(n)CFRelease(n);CFArrayAppendValue(a,CFSTR("x"));IOSurfaceSetValue(s,CFSTR("CustArr"),a);CFRelease(a);
     CFTypeRef lg=IOSurfaceCopyValue(s,CFSTR("CustArr"));CFTypeRef wg=wrapget(s,CFSTR("CustArr"));
     char lb[96]="none",wb[96]="none";
     if(lg&&CFGetTypeID(lg)==CFArrayGetTypeID()&&CFArrayGetCount((CFArrayRef)lg)>0)numdesc(lb,sizeof(lb),CFArrayGetValueAtIndex((CFArrayRef)lg,0),0);
     if(wg&&CFGetTypeID(wg)==CFArrayGetTypeID()&&CFArrayGetCount((CFArrayRef)wg)>0)numdesc(wb,sizeof(wb),CFArrayGetValueAtIndex((CFArrayRef)wg,0),0);
     emit("F97 NUM arrnan local=%s wrap=%s\n",lb,wb);
     if(lg)CFRelease(lg);if(wg)CFRelease(wg);if(s)CFRelease(s);}
    {CFMutableDictionaryRef d=nd();di(d,kIOSurfaceWidth,16);di(d,kIOSurfaceHeight,8);double nv=NAN;CFNumberRef n=CFNumberCreate(kCFAllocatorDefault,kCFNumberDoubleType,&nv);CFDictionarySetValue(d,CFSTR("CustNan"),n);if(n)CFRelease(n);
     IOSurfaceRef s=mk(d);CFTypeRef wcp=s?wrapget(s,CFSTR("CreationProperties")):NULL;CFTypeRef wi=wcp?CFDictionaryGetValue((CFDictionaryRef)wcp,CFSTR("CustNan")):NULL;
     char wb[96];numdesc(wb,sizeof(wb),wi,0);
     emit("F97 NUM cpnans created=%d wrap=%s\n",s!=NULL,wb);
     if(wcp)CFRelease(wcp);if(s)CFRelease(s);}
    /* surface as a value, post-materialization */
    {IOSurfaceRef s=mat16();IOSurfaceRef other=base16();IOSurfaceSetValue(s,CFSTR("CustSurf"),other);
     CFTypeRef lg=IOSurfaceCopyValue(s,CFSTR("CustSurf"));CFTypeRef wg=wrapget(s,CFSTR("CustSurf"));
     emit("F97 NUM surfasval local=%s sameid=%d wrap=%s\n",tname(lg),lg&&CFGetTypeID(lg)==IOSurfaceGetTypeID()&&IOSurfaceGetID((IOSurfaceRef)lg)==IOSurfaceGetID(other),tname(wg));
     if(lg)CFRelease(lg);if(wg)CFRelease(wg);CFRelease(other);if(s)CFRelease(s);}
}
static void gCOM(void){
    IOSurfaceRef a=base16();IOSurfaceRef b=base16();
    uintptr_t pa=IOSurfaceGetGraphicsCommPageAddress(a);
    emit("F97 COM validnz=%d,%d eq=%d\n",pa!=0,IOSurfaceGetGraphicsCommPageAddress(b)!=0,pa==IOSurfaceGetGraphicsCommPageAddress(b));
    emit("F97 COM seq null=%d str=%d bool=%d valid=%d nulleq=%d\n",
      IOSurfaceGetGraphicsCommPageAddress(NULL)!=0,
      IOSurfaceGetGraphicsCommPageAddress((IOSurfaceRef)CFSTR("x"))!=0,
      IOSurfaceGetGraphicsCommPageAddress((IOSurfaceRef)kCFBooleanTrue)!=0,
      pa!=0,
      IOSurfaceGetGraphicsCommPageAddress(NULL)==pa);
    if(a)CFRelease(a);if(b)CFRelease(b);
}
int main(int argc,char **argv){
    @autoreleasepool{
        const char *g=argc>1?argv[1]:"ALL";
        if(!strcmp(g,"LEN")||!strcmp(g,"ALL"))gLEN();
        if(!strcmp(g,"VAL")||!strcmp(g,"ALL"))gVAL();
        if(!strcmp(g,"SVX")||!strcmp(g,"ALL"))gSVX();
        if(!strcmp(g,"CRE")||!strcmp(g,"ALL"))gCRE();
        if(!strcmp(g,"NUM")||!strcmp(g,"ALL"))gNUM();
        if(!strcmp(g,"COM")||!strcmp(g,"ALL"))gCOM();
    }
    return 0;
}
