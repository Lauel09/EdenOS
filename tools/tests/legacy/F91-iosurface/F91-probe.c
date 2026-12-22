/* SPDX-License-Identifier: MPL-2.0 */
#import <IOSurface/IOSurface.h>
#import <CoreFoundation/CoreFoundation.h>
#include <mach/mach.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdarg.h>
#include <xpc/xpc.h>
extern IOSurfaceRef IOSurfaceCreateChildSurface(IOSurfaceRef,CFDictionaryRef);
extern uint64_t IOSurfaceGetTraceID(IOSurfaceRef);
extern uint64_t IOSurfaceGetProtectionOptions(IOSurfaceRef);
extern kern_return_t IOSurfaceSetYCbCrMatrix(IOSurfaceRef,uint64_t);
extern kern_return_t IOSurfaceGetYCbCrMatrix(IOSurfaceRef,uint64_t*);
extern uint32_t IOSurfaceGetTileFormat(IOSurfaceRef);
extern int IOSurfaceGetCacheMode(IOSurfaceRef);
static void emit(const char *fmt,...) __attribute__((format(printf,1,2)));
static void emit(const char *fmt,...){va_list ap;va_start(ap,fmt);vprintf(fmt,ap);va_end(ap);fflush(stdout);}
static CFMutableDictionaryRef nd(void){return CFDictionaryCreateMutable(kCFAllocatorDefault,0,&kCFTypeDictionaryKeyCallBacks,&kCFTypeDictionaryValueCallBacks);}
static void di(CFMutableDictionaryRef d,CFStringRef k,long long v){CFNumberRef n=CFNumberCreate(kCFAllocatorDefault,kCFNumberLongLongType,&v);if(n){CFDictionarySetValue(d,k,n);CFRelease(n);}}
static void ds(CFMutableDictionaryRef d,CFStringRef k,const char *v){CFStringRef s=CFStringCreateWithCString(kCFAllocatorDefault,v,kCFStringEncodingUTF8);if(s){CFDictionarySetValue(d,k,s);CFRelease(s);}}
static void db(CFMutableDictionaryRef d,CFStringRef k,int v){CFDictionarySetValue(d,k,v?kCFBooleanTrue:kCFBooleanFalse);}
static IOSurfaceRef mk(CFMutableDictionaryRef d){IOSurfaceRef s=IOSurfaceCreate(d);if(d)CFRelease(d);return s;}
static IOSurfaceRef base16(void){CFMutableDictionaryRef d=nd();di(d,kIOSurfaceWidth,16);di(d,kIOSurfaceHeight,8);di(d,kIOSurfaceBytesPerElement,4);return mk(d);}
static long long numval(CFTypeRef v){long long x=-999;if(v&&CFGetTypeID(v)==CFNumberGetTypeID())CFNumberGetValue(v,kCFNumberLongLongType,&x);return x;}
static int isplaceholder(CFTypeRef v){
    if(!v||CFGetTypeID(v)!=CFStringGetTypeID())return 0;
    char b[96]="";CFStringGetCString((CFStringRef)v,b,sizeof(b),kCFStringEncodingUTF8);
    size_t n=strlen(b);
    const char *suf="not serializable</string>"; size_t sl=strlen(suf);
    return strncmp(b,"<string>typeID 0x",17)==0 && n>=sl && strcmp(b+n-sl,suf)==0;
}
static int streq(CFTypeRef v,const char *s){if(!v||CFGetTypeID(v)!=CFStringGetTypeID())return 0;char b[96]="";CFStringGetCString((CFStringRef)v,b,sizeof(b),kCFStringEncodingUTF8);return strcmp(b,s)==0;}
/* SER: pre-read serialization + materialization */
static void ser1(const char *tag,CFTypeRef v){
    IOSurfaceRef s=base16();IOSurfaceSetValue(s,CFSTR("CustK"),v);
    CFTypeRef got=IOSurfaceCopyValue(s,CFSTR("CustK"));
    emit("F91 SER %s placeholder=%d isnull=%d isdate=%d isstr=%d\n",tag,isplaceholder(got),got==kCFNull,got&&CFGetTypeID(got)==CFDateGetTypeID(),got&&CFGetTypeID(got)==CFStringGetTypeID());
    if(got)CFRelease(got);if(s)CFRelease(s);
}
static void gSER(void){
    CFDateRef date=CFDateCreate(kCFAllocatorDefault,0);
    CFUUIDRef uuid=CFUUIDCreate(kCFAllocatorDefault);
    CFURLRef url=CFURLCreateWithString(kCFAllocatorDefault,CFSTR("http://x"),NULL);
    ser1("fresh-null",kCFNull);
    ser1("fresh-date",date);
    ser1("fresh-uuid",uuid);
    ser1("fresh-url",url);
    ser1("fresh-str",CFSTR("hello"));
    {unsigned char b[2]={7,7};CFDataRef d=CFDataCreate(kCFAllocatorDefault,b,2);ser1("fresh-data",d);if(d)CFRelease(d);}
    /* materialization by a prior read (same key, other key, CopyAllValues, wrapper) */
    {IOSurfaceRef s=base16();CFTypeRef v=IOSurfaceCopyValue(s,CFSTR("CustK"));if(v)CFRelease(v);IOSurfaceSetValue(s,CFSTR("CustK"),kCFNull);CFTypeRef g=IOSurfaceCopyValue(s,CFSTR("CustK"));emit("F91 SER precopy-null isnull=%d placeholder=%d\n",g==kCFNull,isplaceholder(g));if(g)CFRelease(g);if(s)CFRelease(s);}
    {IOSurfaceRef s=base16();CFTypeRef v=IOSurfaceCopyValue(s,kIOSurfaceName);if(v)CFRelease(v);IOSurfaceSetValue(s,CFSTR("CustK"),date);CFTypeRef g=IOSurfaceCopyValue(s,CFSTR("CustK"));emit("F91 SER precopy-other-date isdate=%d placeholder=%d\n",g&&CFGetTypeID(g)==CFDateGetTypeID(),isplaceholder(g));if(g)CFRelease(g);if(s)CFRelease(s);}
    {IOSurfaceRef s=base16();CFDictionaryRef all=IOSurfaceCopyAllValues(s);if(all)CFRelease(all);IOSurfaceSetValue(s,CFSTR("CustK"),kCFNull);CFTypeRef g=IOSurfaceCopyValue(s,CFSTR("CustK"));emit("F91 SER preall-null isnull=%d placeholder=%d\n",g==kCFNull,isplaceholder(g));if(g)CFRelease(g);if(s)CFRelease(s);}
    {IOSurfaceRef s=base16();IOSurfaceRef w=IOSurfaceLookup(IOSurfaceGetID(s));CFTypeRef v=w?IOSurfaceCopyValue(w,CFSTR("CustK")):NULL;if(v)CFRelease(v);IOSurfaceSetValue(s,CFSTR("CustK"),kCFNull);CFTypeRef g=IOSurfaceCopyValue(s,CFSTR("CustK"));emit("F91 SER wrapcopy-null isnull=%d placeholder=%d\n",g==kCFNull,isplaceholder(g));if(g)CFRelease(g);if(w)CFRelease(w);if(s)CFRelease(s);}
    /* non-materializing ops */
    {IOSurfaceRef s=base16();(void)IOSurfaceGetWidth(s);IOSurfaceSetValue(s,CFSTR("CustK"),kCFNull);CFTypeRef g=IOSurfaceCopyValue(s,CFSTR("CustK"));emit("F91 SER getwidth-null placeholder=%d isnull=%d\n",isplaceholder(g),g==kCFNull);if(g)CFRelease(g);if(s)CFRelease(s);}
    {IOSurfaceRef s=base16();IOSurfaceRemoveValue(s,CFSTR("CustK"));IOSurfaceSetValue(s,CFSTR("CustK"),kCFNull);CFTypeRef g=IOSurfaceCopyValue(s,CFSTR("CustK"));emit("F91 SER remove-null placeholder=%d isnull=%d\n",isplaceholder(g),g==kCFNull);if(g)CFRelease(g);if(s)CFRelease(s);}
    {IOSurfaceRef s=base16();CFMutableDictionaryRef d=nd();ds(d,CFSTR("Other"),"x");IOSurfaceSetValues(s,d);CFRelease(d);IOSurfaceSetValue(s,CFSTR("CustK"),kCFNull);CFTypeRef g=IOSurfaceCopyValue(s,CFSTR("CustK"));emit("F91 SER setvalues-null placeholder=%d isnull=%d\n",isplaceholder(g),g==kCFNull);if(g)CFRelease(g);if(s)CFRelease(s);}
    /* nested serialization fresh */
    {IOSurfaceRef s=base16();CFMutableArrayRef a=CFArrayCreateMutable(kCFAllocatorDefault,0,&kCFTypeArrayCallBacks);CFArrayAppendValue(a,date);CFArrayAppendValue(a,kCFNull);CFArrayAppendValue(a,CFSTR("x"));IOSurfaceSetValue(s,CFSTR("CustK"),a);CFRelease(a);CFTypeRef g=IOSurfaceCopyValue(s,CFSTR("CustK"));CFTypeRef e0=(g&&CFGetTypeID(g)==CFArrayGetTypeID()&&CFArrayGetCount((CFArrayRef)g)>2)?CFArrayGetValueAtIndex((CFArrayRef)g,0):NULL;CFTypeRef e1=(g&&CFGetTypeID(g)==CFArrayGetTypeID()&&CFArrayGetCount((CFArrayRef)g)>2)?CFArrayGetValueAtIndex((CFArrayRef)g,1):NULL;CFTypeRef e2=(g&&CFGetTypeID(g)==CFArrayGetTypeID()&&CFArrayGetCount((CFArrayRef)g)>2)?CFArrayGetValueAtIndex((CFArrayRef)g,2):NULL;emit("F91 SER arr p0=%d p1=%d strx=%d cnt=%ld\n",isplaceholder(e0),isplaceholder(e1),streq(e2,"x"),g&&CFGetTypeID(g)==CFArrayGetTypeID()?CFArrayGetCount((CFArrayRef)g):-1L);if(g)CFRelease(g);if(s)CFRelease(s);}
    {IOSurfaceRef s=base16();CFMutableDictionaryRef d=nd();CFDictionarySetValue(d,CFSTR("inner"),date);IOSurfaceSetValue(s,CFSTR("CustK"),d);CFRelease(d);CFTypeRef g=IOSurfaceCopyValue(s,CFSTR("CustK"));CFTypeRef e=(g&&CFGetTypeID(g)==CFDictionaryGetTypeID())?CFDictionaryGetValue((CFDictionaryRef)g,CFSTR("inner")):NULL;emit("F91 SER dict-inner placeholder=%d\n",isplaceholder(e));if(g)CFRelease(g);if(s)CFRelease(s);}
    /* SetValues fresh null, and int-after-null */
    {IOSurfaceRef s=base16();CFMutableDictionaryRef d=nd();CFDictionarySetValue(d,CFSTR("CustK"),kCFNull);IOSurfaceSetValues(s,d);CFRelease(d);CFTypeRef g=IOSurfaceCopyValue(s,CFSTR("CustK"));emit("F91 SER setvalues-fresh-null placeholder=%d\n",isplaceholder(g));if(g)CFRelease(g);if(s)CFRelease(s);}
    /* creation-time name serialization */
    {CFMutableDictionaryRef d=nd();di(d,kIOSurfaceWidth,16);di(d,kIOSurfaceHeight,8);CFDictionarySetValue(d,kIOSurfaceName,kCFNull);IOSurfaceRef s=mk(d);CFTypeRef g=s?IOSurfaceCopyValue(s,kIOSurfaceName):NULL;CFTypeRef cp=s?IOSurfaceCopyValue(s,CFSTR("CreationProperties")):NULL;CFTypeRef cn=cp?CFDictionaryGetValue((CFDictionaryRef)cp,kIOSurfaceName):NULL;emit("F91 SER createname-null topplaceholder=%d cpplaceholder=%d\n",isplaceholder(g),isplaceholder(cn));if(g)CFRelease(g);if(cp)CFRelease(cp);if(s)CFRelease(s);}
    {CFMutableDictionaryRef d=nd();di(d,kIOSurfaceWidth,16);di(d,kIOSurfaceHeight,8);CFDictionarySetValue(d,kIOSurfaceName,date);IOSurfaceRef s=mk(d);CFTypeRef g=s?IOSurfaceCopyValue(s,kIOSurfaceName):NULL;emit("F91 SER createname-date topplaceholder=%d\n",isplaceholder(g));if(g)CFRelease(g);if(s)CFRelease(s);}
    if(date)CFRelease(date);if(uuid)CFRelease(uuid);if(url)CFRelease(url);
}
/* HDA coercion */
static void hda1(const char *tag,CFTypeRef v){
    IOSurfaceRef s=base16();IOSurfaceSetValue(s,CFSTR("HorizontalDisparityAdjustment"),v);
    CFTypeRef g=IOSurfaceCopyValue(s,CFSTR("HorizontalDisparityAdjustment"));
    emit("F91 HDA %s ll=%lld type-sint32=%d\n",tag,numval(g),g&&CFGetTypeID(g)==CFNumberGetTypeID()&&CFNumberGetType(g)==kCFNumberSInt32Type);
    if(g)CFRelease(g);if(s)CFRelease(s);
}
static void gHDA(void){
    {IOSurfaceRef s=base16();CFTypeRef g=IOSurfaceCopyValue(s,CFSTR("HorizontalDisparityAdjustment"));emit("F91 HDA initial ll=%lld type-sint32=%d\n",numval(g),g&&CFGetTypeID(g)==CFNumberGetTypeID()&&CFNumberGetType(g)==kCFNumberSInt32Type);if(g)CFRelease(g);if(s)CFRelease(s);}
    struct {const char *tag;long long v;} cs[]={{"32767",32767},{"32768",32768},{"65535",65535},{"65536",65536},{"100000",100000},{"-32769",-32769},{"2147483647",2147483647LL},{"4294967309",4294967309LL}};
    for(unsigned i=0;i<sizeof(cs)/sizeof(cs[0]);i++){CFNumberRef n=CFNumberCreate(kCFAllocatorDefault,kCFNumberLongLongType,&cs[i].v);hda1(cs[i].tag,n);if(n)CFRelease(n);}
    {double dv=40000.9;CFNumberRef n=CFNumberCreate(kCFAllocatorDefault,kCFNumberDoubleType,&dv);hda1("dbl40000.9",n);if(n)CFRelease(n);}
    {double dv=9.7;CFNumberRef n=CFNumberCreate(kCFAllocatorDefault,kCFNumberDoubleType,&dv);hda1("dbl9.7",n);if(n)CFRelease(n);}
    {float fv=1.5f;CFNumberRef n=CFNumberCreate(kCFAllocatorDefault,kCFNumberFloatType,&fv);hda1("flt1.5",n);if(n)CFRelease(n);}
    {IOSurfaceRef s=base16();IOSurfaceSetValue(s,CFSTR("HorizontalDisparityAdjustment"),CFSTR("str"));CFTypeRef g=IOSurfaceCopyValue(s,CFSTR("HorizontalDisparityAdjustment"));emit("F91 HDA set-str ll=%lld\n",numval(g));if(g)CFRelease(g);IOSurfaceSetValue(s,CFSTR("HorizontalDisparityAdjustment"),kCFBooleanTrue);g=IOSurfaceCopyValue(s,CFSTR("HorizontalDisparityAdjustment"));emit("F91 HDA set-bool ll=%lld isbool=%d\n",numval(g),g&&CFGetTypeID(g)==CFBooleanGetTypeID());if(g)CFRelease(g);if(s)CFRelease(s);}
    {IOSurfaceRef s=base16();CFMutableDictionaryRef d=nd();long long big=100000;CFNumberRef n=CFNumberCreate(kCFAllocatorDefault,kCFNumberLongLongType,&big);CFDictionarySetValue(d,CFSTR("HorizontalDisparityAdjustment"),n);if(n)CFRelease(n);IOSurfaceSetValues(s,d);CFRelease(d);CFTypeRef g=IOSurfaceCopyValue(s,CFSTR("HorizontalDisparityAdjustment"));emit("F91 HDA setvalues-100000 ll=%lld\n",numval(g));if(g)CFRelease(g);if(s)CFRelease(s);}
    {CFMutableDictionaryRef d=nd();di(d,kIOSurfaceWidth,16);di(d,kIOSurfaceHeight,8);di(d,CFSTR("HorizontalDisparityAdjustment"),33);IOSurfaceRef s=mk(d);CFTypeRef g=s?IOSurfaceCopyValue(s,CFSTR("HorizontalDisparityAdjustment")):NULL;emit("F91 HDA create33 top=%lld\n",numval(g));if(g)CFRelease(g);if(s)CFRelease(s);}
    /* numeric-only siblings */
    {IOSurfaceRef s=base16();long long nine=9;CFNumberRef n=CFNumberCreate(kCFAllocatorDefault,kCFNumberLongLongType,&nine);IOSurfaceSetValue(s,CFSTR("IOSurfaceFieldCount"),n);if(n)CFRelease(n);CFTypeRef g=IOSurfaceCopyValue(s,CFSTR("IOSurfaceFieldCount"));emit("F91 HDA fieldcount-num9 ll=%lld\n",numval(g));if(g)CFRelease(g);IOSurfaceSetValue(s,CFSTR("IOSurfaceFieldCount"),CFSTR("x"));g=IOSurfaceCopyValue(s,CFSTR("IOSurfaceFieldCount"));emit("F91 HDA fieldcount-str ll=%lld has=%d\n",numval(g),g!=NULL);if(g)CFRelease(g);if(s)CFRelease(s);}
    {IOSurfaceRef s=base16();long long nine=9;CFNumberRef n=CFNumberCreate(kCFAllocatorDefault,kCFNumberLongLongType,&nine);IOSurfaceSetValue(s,CFSTR("IOSurfaceColorSpaceID"),n);if(n)CFRelease(n);CFTypeRef g=IOSurfaceCopyValue(s,CFSTR("IOSurfaceColorSpaceID"));emit("F91 HDA colorspaceid-num9 ll=%lld\n",numval(g));if(g)CFRelease(g);IOSurfaceSetValue(s,CFSTR("IOSurfaceColorSpaceID"),kCFBooleanTrue);g=IOSurfaceCopyValue(s,CFSTR("IOSurfaceColorSpaceID"));emit("F91 HDA colorspaceid-bool ll=%lld\n",numval(g));if(g)CFRelease(g);if(s)CFRelease(s);}
}
/* CP contents */
static CFTypeRef cpget(IOSurfaceRef s,CFStringRef k){CFTypeRef cp=s?IOSurfaceCopyValue(s,CFSTR("CreationProperties")):NULL;CFTypeRef v=cp?CFDictionaryGetValue((CFDictionaryRef)cp,k):NULL;if(v)CFRetain(v);if(cp)CFRelease(cp);return v;}
static long cpcount(IOSurfaceRef s){CFTypeRef cp=s?IOSurfaceCopyValue(s,CFSTR("CreationProperties")):NULL;long n=cp&&CFGetTypeID(cp)==CFDictionaryGetTypeID()?CFDictionaryGetCount((CFDictionaryRef)cp):-1;if(cp)CFRelease(cp);return n;}
static void cprow(const char *tag,IOSurfaceRef s){
    CFTypeRef name=cpget(s,kIOSurfaceName);
    CFTypeRef top=s?IOSurfaceCopyValue(s,kIOSurfaceName):NULL;
    int same=(name&&top&&CFGetTypeID(name)==CFStringGetTypeID()&&CFGetTypeID(top)==CFStringGetTypeID())?(int)CFEqual(name,top):0;
    emit("F91 CP %s cnt=%ld hasw=%d hasbpe=%d hascast=%d castbool=%d bpe=%lld nameeqtop=%d custhas=%d\n",tag,cpcount(s),
         cpget(s,kIOSurfaceWidth)!=NULL,cpget(s,kIOSurfaceBytesPerElement)!=NULL,cpget(s,kIOSurfacePixelSizeCastingAllowed)!=NULL,
         (int)[(id)cpget(s,kIOSurfacePixelSizeCastingAllowed) isEqual:(id)kCFBooleanTrue],0,0,0);
    if(name)CFRelease(name);if(top)CFRelease(top);
}
static void gCP(void){
    {IOSurfaceRef s=base16();CFTypeRef bpe=cpget(s,kIOSurfaceBytesPerElement);CFTypeRef cast=cpget(s,kIOSurfacePixelSizeCastingAllowed);CFTypeRef nm=cpget(s,kIOSurfaceName);CFTypeRef top=s?IOSurfaceCopyValue(s,kIOSurfaceName):NULL;emit("F91 CP base16 cnt=%ld bpe=%lld casttrue=%d castisbool=%d nameisstr=%d nameeq=%d\n",cpcount(s),numval(bpe),cast==kCFBooleanTrue,cast&&CFGetTypeID(cast)==CFBooleanGetTypeID(),nm&&CFGetTypeID(nm)==CFStringGetTypeID(),nm&&top&&CFEqual(nm,top));if(bpe)CFRelease(bpe);if(cast)CFRelease(cast);if(nm)CFRelease(nm);if(top)CFRelease(top);if(s)CFRelease(s);}
    {CFMutableDictionaryRef d=nd();di(d,kIOSurfaceWidth,16);di(d,kIOSurfaceHeight,8);IOSurfaceRef s=mk(d);emit("F91 CP nobpe cnt=%ld hasbpe=%d\n",cpcount(s),cpget(s,kIOSurfaceBytesPerElement)!=NULL);if(s)CFRelease(s);}
    {CFMutableDictionaryRef d=nd();di(d,kIOSurfaceAllocSize,32768);IOSurfaceRef s=mk(d);CFTypeRef al=cpget(s,kIOSurfaceAllocSize);emit("F91 CP dimless cnt=%ld alloc=%lld hasw=%d hascast=%d\n",cpcount(s),numval(al),cpget(s,kIOSurfaceWidth)!=NULL,cpget(s,kIOSurfacePixelSizeCastingAllowed)!=NULL);if(al)CFRelease(al);if(s)CFRelease(s);}
    {CFMutableDictionaryRef d=nd();di(d,kIOSurfaceWidth,16);di(d,kIOSurfaceHeight,8);di(d,kIOSurfaceBytesPerElement,4);di(d,kIOSurfaceBytesPerRow,64);di(d,kIOSurfaceAllocSize,4096);di(d,kIOSurfaceElementWidth,2);di(d,kIOSurfaceElementHeight,3);di(d,kIOSurfacePixelFormat,0x42475241);di(d,kIOSurfaceCacheMode,256);db(d,kIOSurfaceIsGlobal,1);ds(d,CFSTR("CustK"),"cv");di(d,CFSTR("HorizontalDisparityAdjustment"),33);IOSurfaceRef s=mk(d);
     CFTypeRef cust=cpget(s,CFSTR("CustK"));CFTypeRef hda=cpget(s,CFSTR("HorizontalDisparityAdjustment"));CFTypeRef pf=cpget(s,kIOSurfacePixelFormat);CFTypeRef gl=cpget(s,kIOSurfaceIsGlobal);
     emit("F91 CP full cnt=%ld custcv=%d cp-hda=%lld cp-pf=%lld cp-globaltrue=%d topcust=%d\n",cpcount(s),streq(cust,"cv"),numval(hda),numval(pf),gl==kCFBooleanTrue,s&&IOSurfaceCopyValue(s,CFSTR("CustK"))!=NULL);
     if(cust)CFRelease(cust);if(hda)CFRelease(hda);if(pf)CFRelease(pf);if(gl)CFRelease(gl);if(s)CFRelease(s);}
    /* cast normalization */
    struct {const char *tag;int mode;} cv[]={{"absent",0},{"boolF",1},{"num0",2},{"strx",3}};
    for(unsigned i=0;i<4;i++){CFMutableDictionaryRef d=nd();di(d,kIOSurfaceWidth,16);di(d,kIOSurfaceHeight,8);di(d,kIOSurfaceBytesPerElement,4);
        if(cv[i].mode==1)db(d,kIOSurfacePixelSizeCastingAllowed,0);if(cv[i].mode==2)di(d,kIOSurfacePixelSizeCastingAllowed,0);if(cv[i].mode==3)ds(d,kIOSurfacePixelSizeCastingAllowed,"x");
        IOSurfaceRef s=mk(d);CFTypeRef cast=cpget(s,kIOSurfacePixelSizeCastingAllowed);emit("F91 CP cast-%s cptrue=%d cpisbool=%d allows=%d\n",cv[i].tag,cast==kCFBooleanTrue,cast&&CFGetTypeID(cast)==CFBooleanGetTypeID(),(int)IOSurfaceAllowsPixelSizeCasting(s));if(cast)CFRelease(cast);if(s)CFRelease(s);}
    /* name variants */
    {CFMutableDictionaryRef d=nd();di(d,kIOSurfaceWidth,16);di(d,kIOSurfaceHeight,8);long long nv=42;CFNumberRef n=CFNumberCreate(kCFAllocatorDefault,kCFNumberLongLongType,&nv);CFDictionarySetValue(d,kIOSurfaceName,n);CFRelease(n);IOSurfaceRef s=mk(d);CFTypeRef nm=cpget(s,kIOSurfaceName);CFTypeRef top=s?IOSurfaceCopyValue(s,kIOSurfaceName):NULL;emit("F91 CP name-num cp=%lld topnone=%d\n",numval(nm),top==NULL);if(nm)CFRelease(nm);if(top)CFRelease(top);if(s)CFRelease(s);}
    {CFMutableDictionaryRef d=nd();di(d,kIOSurfaceWidth,16);di(d,kIOSurfaceHeight,8);db(d,kIOSurfaceName,1);IOSurfaceRef s=mk(d);CFTypeRef nm=cpget(s,kIOSurfaceName);CFTypeRef top=s?IOSurfaceCopyValue(s,kIOSurfaceName):NULL;emit("F91 CP name-bool cpisbool=%d topnone=%d\n",nm&&CFGetTypeID(nm)==CFBooleanGetTypeID(),top==NULL);if(nm)CFRelease(nm);if(top)CFRelease(top);if(s)CFRelease(s);}
    {unsigned char bv[2]={7,7};CFDataRef data=CFDataCreate(kCFAllocatorDefault,bv,2);CFMutableDictionaryRef d=nd();di(d,kIOSurfaceWidth,16);di(d,kIOSurfaceHeight,8);CFDictionarySetValue(d,kIOSurfaceName,data);CFRelease(data);IOSurfaceRef s=mk(d);CFTypeRef nm=cpget(s,kIOSurfaceName);CFTypeRef top=s?IOSurfaceCopyValue(s,kIOSurfaceName):NULL;emit("F91 CP name-data cpdata=%d topnone=%d\n",nm&&CFGetTypeID(nm)==CFDataGetTypeID(),top==NULL);if(nm)CFRelease(nm);if(top)CFRelease(top);if(s)CFRelease(s);}
    {CFMutableDictionaryRef d=nd();di(d,kIOSurfaceWidth,16);di(d,kIOSurfaceHeight,8);CFDictionarySetValue(d,kIOSurfaceName,CFSTR(""));IOSurfaceRef s=mk(d);CFTypeRef nm=cpget(s,kIOSurfaceName);emit("F91 CP name-empty cpemptystr=%d cnt=%ld\n",streq(nm,""),cpcount(s));if(nm)CFRelease(nm);if(s)CFRelease(s);}
    /* width raw types in CP */
    {CFMutableDictionaryRef d=nd();double dv=16.9;CFNumberRef n=CFNumberCreate(kCFAllocatorDefault,kCFNumberDoubleType,&dv);CFDictionarySetValue(d,kIOSurfaceWidth,n);CFRelease(n);di(d,kIOSurfaceHeight,8);IOSurfaceRef s=mk(d);CFTypeRef wv=cpget(s,kIOSurfaceWidth);double got=-1;if(wv&&CFGetTypeID(wv)==CFNumberGetTypeID())CFNumberGetValue(wv,kCFNumberDoubleType,&got);emit("F91 CP width-dbl cpisdbl=%d cpval16f9=%d\n",wv&&CFGetTypeID(wv)==CFNumberGetTypeID()&&CFNumberGetType(wv)==kCFNumberFloat64Type,got>16.89&&got<16.91);if(wv)CFRelease(wv);if(s)CFRelease(s);}
    /* CP cust nonserializable */
    {CFDateRef date=CFDateCreate(kCFAllocatorDefault,0);CFMutableDictionaryRef d=nd();di(d,kIOSurfaceWidth,16);di(d,kIOSurfaceHeight,8);CFDictionarySetValue(d,CFSTR("CustK"),date);CFRelease(date);IOSurfaceRef s=mk(d);CFTypeRef cv2=cpget(s,CFSTR("CustK"));emit("F91 CP cust-date cpplaceholder=%d\n",isplaceholder(cv2));if(cv2)CFRelease(cv2);if(s)CFRelease(s);}
    /* planar CP has PlaneInfo */
    {CFMutableArrayRef a=CFArrayCreateMutable(kCFAllocatorDefault,0,&kCFTypeArrayCallBacks);CFMutableDictionaryRef p=nd();di(p,kIOSurfacePlaneWidth,16);di(p,kIOSurfacePlaneHeight,8);CFArrayAppendValue(a,p);CFRelease(p);CFMutableDictionaryRef d=nd();di(d,kIOSurfaceWidth,16);di(d,kIOSurfaceHeight,8);CFDictionarySetValue(d,kIOSurfacePlaneInfo,a);CFRelease(a);IOSurfaceRef s=mk(d);emit("F91 CP planar cnt=%ld hasplaneinfo=%d\n",cpcount(s),cpget(s,kIOSurfacePlaneInfo)!=NULL);if(s)CFRelease(s);}
    /* CP protected from SetValue */
    {IOSurfaceRef s=base16();long before=cpcount(s);long long nine=9;CFNumberRef n=CFNumberCreate(kCFAllocatorDefault,kCFNumberLongLongType,&nine);IOSurfaceSetValue(s,CFSTR("CreationProperties"),n);if(n)CFRelease(n);emit("F91 CP setattempt cntbefore=%ld cntafter=%ld\n",before,cpcount(s));if(s)CFRelease(s);}
    (void)cprow;
}
/* SNF sniff keys */
static void snf1(const char *key,const char *val){
    IOSurfaceRef s=base16();CFStringRef k=CFStringCreateWithCString(kCFAllocatorDefault,key,kCFStringEncodingUTF8);CFStringRef v=CFStringCreateWithCString(kCFAllocatorDefault,val,kCFStringEncodingUTF8);
    IOSurfaceSetValue(s,k,v);CFRelease(v);
    CFTypeRef g=IOSurfaceCopyValue(s,k);
    emit("F91 SNF %s=[%s] stored=%d match=%d\n",key,val,g!=NULL,streq(g,val));
    if(g)CFRelease(g);CFRelease(k);if(s)CFRelease(s);
}
static void gSNF(void){
    const char *cpv[]={"ITU_R_709_2","DCI_P3","ITU_R_2020","JEDEC_P22","EBU_3213","P3_D65","SMPTE_C","hello",""};
    for(unsigned i=0;i<sizeof(cpv)/sizeof(cpv[0]);i++)snf1("IOSurfaceColorPrimaries",cpv[i]);
    const char *tfv[]={"ITU_R_709_2","IEC_sRGB","sRGB","Linear","UseGamma","ITU_R_2020","hello"};
    for(unsigned i=0;i<sizeof(tfv)/sizeof(tfv[0]);i++)snf1("IOSurfaceTransferFunction",tfv[i]);
    {IOSurfaceRef s=base16();IOSurfaceSetValue(s,CFSTR("IOSurfaceTransferFunction"),CFSTR("sRGB"));CFTypeRef g=IOSurfaceCopyValue(s,CFSTR("IOSurfaceTransferFunction"));emit("F91 SNF TF sRGB canonical=%d\n",streq(g,"IEC_sRGB"));if(g)CFRelease(g);if(s)CFRelease(s);}
    {IOSurfaceRef s=base16();IOSurfaceSetValue(s,CFSTR("IOSurfaceTransferFunction"),CFSTR("ITU_R_2020"));CFTypeRef g=IOSurfaceCopyValue(s,CFSTR("IOSurfaceTransferFunction"));emit("F91 SNF TF 2020 canonical709=%d\n",streq(g,"ITU_R_709_2"));if(g)CFRelease(g);if(s)CFRelease(s);}
    const char *csv[]={"4:2:0","4:2:2","4:1:1","hello"};
    for(unsigned i=0;i<sizeof(csv)/sizeof(csv[0]);i++)snf1("IOSurfaceChromaSubsampling",csv[i]);
    snf1("IOSurfaceFieldDetail","SpatialFirstLineEarly");
    snf1("IOSurfaceFieldDetail","TemporalTopFirst");
    snf1("IOSurfaceFieldDetail","hello");
    snf1("IOSurfaceChromaLocation","hello");
    snf1("IOSurfaceAlphaChannelMode","hello");
    /* non-string chromasubs dropped (no crash on host) */
    {IOSurfaceRef s=base16();long long nine=9;CFNumberRef n=CFNumberCreate(kCFAllocatorDefault,kCFNumberLongLongType,&nine);IOSurfaceSetValue(s,CFSTR("IOSurfaceChromaSubsampling"),n);if(n)CFRelease(n);CFTypeRef g=IOSurfaceCopyValue(s,CFSTR("IOSurfaceChromaSubsampling"));emit("F91 SNF chromasubs-num stored=%d\n",g!=NULL);if(g)CFRelease(g);if(s)CFRelease(s);}
    /* SetValues sniff */
    {IOSurfaceRef s=base16();CFMutableDictionaryRef d=nd();ds(d,CFSTR("IOSurfaceColorPrimaries"),"hello");ds(d,CFSTR("IOSurfaceTransferFunction"),"Linear");ds(d,CFSTR("CustK"),"cv");IOSurfaceSetValues(s,d);CFRelease(d);CFTypeRef a=IOSurfaceCopyValue(s,CFSTR("IOSurfaceColorPrimaries"));CFTypeRef b=IOSurfaceCopyValue(s,CFSTR("IOSurfaceTransferFunction"));CFTypeRef c=IOSurfaceCopyValue(s,CFSTR("CustK"));emit("F91 SNF setvalues cp=%d tf=%d custcv=%d\n",a!=NULL,streq(b,"Linear"),streq(c,"cv"));if(a)CFRelease(a);if(b)CFRelease(b);if(c)CFRelease(c);if(s)CFRelease(s);}
    /* remove after recognized set */
    {IOSurfaceRef s=base16();IOSurfaceSetValue(s,CFSTR("IOSurfaceColorPrimaries"),CFSTR("DCI_P3"));IOSurfaceRemoveValue(s,CFSTR("IOSurfaceColorPrimaries"));CFTypeRef g=IOSurfaceCopyValue(s,CFSTR("IOSurfaceColorPrimaries"));emit("F91 SNF remove-after-set none=%d\n",g==NULL);if(g)CFRelease(g);if(s)CFRelease(s);}
    /* creation-time: top none, CP raw retained */
    {CFMutableDictionaryRef d=nd();di(d,kIOSurfaceWidth,16);di(d,kIOSurfaceHeight,8);ds(d,CFSTR("IOSurfaceColorPrimaries"),"ITU_R_709_2");IOSurfaceRef s=mk(d);CFTypeRef top=s?IOSurfaceCopyValue(s,CFSTR("IOSurfaceColorPrimaries")):NULL;CFTypeRef cv2=cpget(s,CFSTR("IOSurfaceColorPrimaries"));emit("F91 SNF create-cp topnone=%d cp709=%d\n",top==NULL,streq(cv2,"ITU_R_709_2"));if(top)CFRelease(top);if(cv2)CFRelease(cv2);if(s)CFRelease(s);}
}
/* CHD child */
static IOSurfaceRef richparent(void){
    CFMutableDictionaryRef d=nd();di(d,kIOSurfaceWidth,16);di(d,kIOSurfaceHeight,8);di(d,kIOSurfaceBytesPerElement,4);di(d,kIOSurfacePixelFormat,0x42475241);di(d,kIOSurfaceCacheMode,256);di(d,CFSTR("IOSurfaceSubsampling"),2);di(d,CFSTR("IOSurfaceBufferTileFormat"),7);ds(d,kIOSurfaceName,"parname");
    IOSurfaceRef s=mk(d);if(s){IOSurfaceSetValue(s,CFSTR("CustK"),CFSTR("parval"));IOSurfaceSetYCbCrMatrix(s,9);}return s;
}
static void gCHD(void){
    for(long long pv=0;pv<16;pv+=15){CFMutableDictionaryRef d=nd();di(d,kIOSurfaceWidth,16);di(d,kIOSurfaceHeight,8);di(d,CFSTR("IOSurfaceProtectionOptions"),pv);IOSurfaceRef p=mk(d);CFMutableDictionaryRef cd=nd();di(cd,kIOSurfaceWidth,8);di(cd,kIOSurfaceHeight,4);IOSurfaceRef ch=p?IOSurfaceCreateChildSurface(p,cd):NULL;CFRelease(cd);emit("F91 CHD parentprot%lld childcreated=%d\n",pv,ch!=NULL);if(ch)CFRelease(ch);if(p)CFRelease(p);}
    {CFMutableDictionaryRef d=nd();di(d,kIOSurfaceWidth,16);di(d,kIOSurfaceHeight,8);di(d,CFSTR("IOSurfaceProtectionOptions"),1);IOSurfaceRef p=mk(d);CFMutableDictionaryRef cd=nd();di(cd,kIOSurfaceWidth,8);di(cd,kIOSurfaceHeight,4);IOSurfaceRef ch=p?IOSurfaceCreateChildSurface(p,cd):NULL;CFRelease(cd);emit("F91 CHD parentprot1 childcreated=%d\n",ch!=NULL);if(ch)CFRelease(ch);if(p)CFRelease(p);}
    for(long long pv=-1;pv<100;pv+=100){IOSurfaceRef p=base16();CFMutableDictionaryRef cd=nd();di(cd,kIOSurfaceWidth,8);di(cd,kIOSurfaceHeight,4);di(cd,CFSTR("IOSurfaceProtectionOptions"),pv);IOSurfaceRef ch=IOSurfaceCreateChildSurface(p,cd);CFRelease(cd);emit("F91 CHD childprot%lld created=%d cprot=%llu\n",pv,ch!=NULL,(unsigned long long)IOSurfaceGetProtectionOptions(ch));if(ch)CFRelease(ch);if(p)CFRelease(p);}
    {IOSurfaceRef p=richparent();CFMutableDictionaryRef d=nd();IOSurfaceRef ch=IOSurfaceCreateChildSurface(p,d);CFRelease(d);uint64_t m=777;if(ch)IOSurfaceGetYCbCrMatrix(ch,&m);CFTypeRef cust=ch?IOSurfaceCopyValue(ch,CFSTR("CustK")):NULL;emit("F91 CHD empty pf0=%d cm0=%d subs0=%d tile0=%d allocEq=%d ycbcr=%llu custnone=%d cpcnt=%ld\n",(unsigned)IOSurfaceGetPixelFormat(ch)==0,IOSurfaceGetCacheMode(ch)==0,(int)IOSurfaceGetSubsampling(ch)==0,IOSurfaceGetTileFormat(ch)==0,ch&&IOSurfaceGetAllocSize(ch)==IOSurfaceGetAllocSize(p),(unsigned long long)(ch?m:777),cust==NULL,ch?cpcount(ch):-1L);if(cust)CFRelease(cust);if(ch)CFRelease(ch);if(p)CFRelease(p);}
    {IOSurfaceRef p=richparent();CFMutableDictionaryRef d=nd();di(d,kIOSurfaceWidth,8);di(d,kIOSurfaceHeight,4);di(d,kIOSurfacePixelFormat,0x42475241);di(d,kIOSurfaceCacheMode,512);di(d,kIOSurfaceBytesPerElement,8);ds(d,kIOSurfaceName,"childname");IOSurfaceRef ch=IOSurfaceCreateChildSurface(p,d);CFRelease(d);emit("F91 CHD explicit created=%d pf=%08x bpe=%zu allocEq=%d\n",ch!=NULL,(unsigned)IOSurfaceGetPixelFormat(ch),IOSurfaceGetBytesPerElement(ch),ch&&IOSurfaceGetAllocSize(ch)==IOSurfaceGetAllocSize(p));if(ch)CFRelease(ch);if(p)CFRelease(p);}
    {IOSurfaceRef p=richparent();CFMutableDictionaryRef d=nd();di(d,kIOSurfaceWidth,8);di(d,kIOSurfaceHeight,4);IOSurfaceRef ch=IOSurfaceCreateChildSurface(p,d);CFRelease(d);IOSurfaceSetValue(p,CFSTR("CustK"),CFSTR("par2"));CFTypeRef g=ch?IOSurfaceCopyValue(ch,CFSTR("CustK")):NULL;emit("F91 CHD parent-set-after childcustnone=%d\n",g==NULL);if(g)CFRelease(g);IOSurfaceSetValue(ch,CFSTR("CustK"),CFSTR("chval"));CFTypeRef g2=IOSurfaceCopyValue(p,CFSTR("CustK"));emit("F91 CHD child-set parentcust=%d\n",streq(g2,"par2"));if(g2)CFRelease(g2);if(ch)CFRelease(ch);if(p)CFRelease(p);}
    (void)IOSurfaceGetProtectionOptions;
}
/* PRG purge */
static void gPRG(void){
    {IOSurfaceRef s=base16();unsigned char *b=(unsigned char*)IOSurfaceGetBaseAddress(s);if(b)b[0]=0xAB;uint32_t old=99;kern_return_t k=IOSurfaceSetPurgeable(s,2,&old);emit("F91 PRG to-empty kr=%x old=%u byte=%u\n",k,old,b?(unsigned)b[0]:0);if(b)b[0]=0xCD;emit("F91 PRG empty-writeread byte=%u\n",b?(unsigned)b[0]:0);old=99;k=IOSurfaceSetPurgeable(s,1,&old);emit("F91 PRG empty-to-volatile kr=%x old=%u byte=%u\n",k,old,b?(unsigned)b[0]:0);if(b)b[0]=0x77;old=99;k=IOSurfaceSetPurgeable(s,0,&old);emit("F91 PRG volatile-to-nonvolatile kr=%x old=%u byte=%u\n",k,old,b?(unsigned)b[0]:0);if(s)CFRelease(s);}
    {IOSurfaceRef s=base16();unsigned char *b=(unsigned char*)IOSurfaceGetBaseAddress(s);uint32_t old=99;IOSurfaceSetPurgeable(s,2,&old);if(b)b[0]=0xCD;uint32_t o2=99;kern_return_t k=IOSurfaceSetPurgeable(s,0,&o2);emit("F91 PRG empty-to-nonvolatile kr=%x old=%u byte=%u\n",k,o2,b?(unsigned)b[0]:0);if(s)CFRelease(s);}
    {IOSurfaceRef s=base16();unsigned char *b=(unsigned char*)IOSurfaceGetBaseAddress(s);if(b)b[0]=0xAB;uint32_t old=99;kern_return_t k=IOSurfaceSetPurgeable(s,2,&old);emit("F91 PRG write-then-empty byte=%u\n",b?(unsigned)b[0]:0);(void)k;if(s)CFRelease(s);}
    {IOSurfaceRef s=base16();uint32_t seed=77;kern_return_t k=IOSurfaceLock(s,0,&seed);uint32_t old=99;kern_return_t k2=IOSurfaceSetPurgeable(s,2,&old);emit("F91 PRG locked-empty kr=%x,%x old=%u\n",k,k2,old);old=99;kern_return_t k3=IOSurfaceSetPurgeable(s,1,&old);emit("F91 PRG locked-empty-volatile kr=%x old=%u\n",k3,old);if(s)CFRelease(s);}
}
/* MCH mach/xpc identity */
static void gMCH(void){
    IOSurfaceRef s=base16();
    mach_port_t p1=IOSurfaceCreateMachPort(s);mach_port_t p2=IOSurfaceCreateMachPort(s);
    IOSurfaceRef a=p1?IOSurfaceLookupFromMachPort(p1):NULL;IOSurfaceRef b=p2?IOSurfaceLookupFromMachPort(p2):NULL;
    emit("F91 MCH ports distinct=%d\n",p1!=p2&&p1!=MACH_PORT_NULL);
    emit("F91 MCH lookups sameid=%d,%d tracesame=%d,%d\n",a&&IOSurfaceGetID(a)==IOSurfaceGetID(s),b&&IOSurfaceGetID(b)==IOSurfaceGetID(s),a&&IOSurfaceGetTraceID(a)==IOSurfaceGetTraceID(s),b&&IOSurfaceGetTraceID(b)==IOSurfaceGetTraceID(s));
    xpc_object_t o1=IOSurfaceCreateXPCObject(s);
    IOSurfaceRef x1=o1?IOSurfaceLookupFromXPCObject(o1):NULL;
    emit("F91 MCH xpc sameid=%d tracesame=%d\n",x1&&IOSurfaceGetID(x1)==IOSurfaceGetID(s),x1&&IOSurfaceGetTraceID(x1)==IOSurfaceGetTraceID(s));
    if(p1!=MACH_PORT_NULL)mach_port_deallocate(mach_task_self(),p1);
    {IOSurfaceRef r=IOSurfaceLookupFromMachPort(p1);emit("F91 MCH after-dealloc-p1 lookupnone=%d\n",r==NULL);if(r)CFRelease(r);}
    {IOSurfaceRef r=p2?IOSurfaceLookupFromMachPort(p2):NULL;emit("F91 MCH p2-still sameid=%d\n",r&&IOSurfaceGetID(r)==IOSurfaceGetID(s));if(r)CFRelease(r);}
    {IOSurfaceRef r=o1?IOSurfaceLookupFromXPCObject(o1):NULL;emit("F91 MCH xpc-after-p1dealloc sameid=%d\n",r&&IOSurfaceGetID(r)==IOSurfaceGetID(s));if(r)CFRelease(r);}
    if(p2!=MACH_PORT_NULL)mach_port_deallocate(mach_task_self(),p2);
    {IOSurfaceRef r=IOSurfaceLookupFromMachPort(p2);emit("F91 MCH after-dealloc-p2 lookupnone=%d\n",r==NULL);if(r)CFRelease(r);}
    {IOSurfaceRef r=o1?IOSurfaceLookupFromXPCObject(o1):NULL;emit("F91 MCH xpc-after-bothdealloc sameid=%d\n",r&&IOSurfaceGetID(r)==IOSurfaceGetID(s));if(r)CFRelease(r);}
    if(o1)xpc_release(o1);
    emit("F91 MCH createxpc-null=%d lookupport-null=%d\n",IOSurfaceCreateXPCObject(NULL)!=NULL,IOSurfaceLookupFromMachPort(MACH_PORT_NULL)!=NULL);
    if(a)CFRelease(a);if(b)CFRelease(b);if(x1)CFRelease(x1);if(s)CFRelease(s);
}
int main(int argc,char **argv){
    @autoreleasepool{
        const char *g=argc>1?argv[1]:"ALL";
        if(!strcmp(g,"SER")||!strcmp(g,"ALL"))gSER();
        if(!strcmp(g,"HDA")||!strcmp(g,"ALL"))gHDA();
        if(!strcmp(g,"CP")||!strcmp(g,"ALL"))gCP();
        if(!strcmp(g,"SNF")||!strcmp(g,"ALL"))gSNF();
        if(!strcmp(g,"CHD")||!strcmp(g,"ALL"))gCHD();
        if(!strcmp(g,"PRG")||!strcmp(g,"ALL"))gPRG();
        if(!strcmp(g,"MCH")||!strcmp(g,"ALL"))gMCH();
    }
    return 0;
}
