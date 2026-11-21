/* Host-only clean-room exploration of CGS region iterator semantics and
 * SkyLight SLS* region alias names (dlsym = exported names only). */
#include <stdio.h>
#include <string.h>
#include <dlfcn.h>
#include <CoreGraphics/CoreGraphics.h>

typedef const void *Ref;
int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    void *cg = dlopen("/System/Library/Frameworks/CoreGraphics.framework/CoreGraphics", RTLD_NOW);
    Ref a=NULL,b=NULL,u=NULL;
    CGRect ra=CGRectMake(0,0,10,10), rb=CGRectMake(20,0,10,10);
    int (*newr)(const CGRect*,Ref*) = dlsym(cg,"CGSNewRegionWithRect");
    int (*uni)(Ref,Ref,Ref*) = dlsym(cg,"CGSUnionRegion");
    void *(*mk)(Ref) = dlsym(cg,"CGSRegionEnumerator");
    CGRect *(*nx)(void*) = dlsym(cg,"CGSNextRect");
    int (*rel)(void*) = dlsym(cg,"CGSReleaseRegionEnumerator");
    int (*count)(Ref) = dlsym(cg,"CGSGetRegionRectCount");
    newr(&ra,&a); newr(&rb,&b); uni(a,b,&u);
    printf("count union=%d\n", count(u));
    void *e = mk(u);
    for (int i=0;i<6;i++) {
        CGRect *r = nx(e);
        if (!r) { printf("next[%d]=NULL\n", i); break; }
        printf("next[%d]=%.0f,%.0f %.0fx%.0f\n", i, r->origin.x,r->origin.y,r->size.width,r->size.height);
    }
    printf("release=%d\n", rel(e));

    /* SLS* alias names in SkyLight (symbol names only) */
    void *sl = dlopen("/System/Library/PrivateFrameworks/SkyLight.framework/SkyLight", RTLD_NOW);
    if (!sl) { printf("SkyLight dlopen failed\n"); return 0; }
    const char *names[] = {
        "SLSNewRegionWithRect","SLSRegionIsEmpty","SLSRegionContainsPoint",
        "SLSPointInRegion","SLSUnionRegion","SLSIntersectRegion","SLSReleaseRegion",
        "SLSRegionEnumerator","SLSNextRect","SLSGetRegionBounds","SLSGetRegionRectCount",
        "SLSNewEmptyRegion","SLSRectInRegion","SLSRegionIsRectangular","SLSRegionsEqual",
        NULL
    };
    for (int i=0;names[i];i++)
        printf("SLS %s=%s\n", names[i], dlsym(sl,names[i]) ? "yes" : "no");
    return 0;
}
