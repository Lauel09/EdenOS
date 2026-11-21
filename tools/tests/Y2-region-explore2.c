/* Host-only clean-room exploration: try candidate ABI shapes via dlsym.
 * One candidate per process (argv[1]) so a bad signature crashes only it. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dlfcn.h>
#include <CoreGraphics/CoreGraphics.h>

typedef const void *Ref;
static void *h;
#define LOOK(n) dlsym(h, n)

int main(int argc, char **argv)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    const char *t = argc > 1 ? argv[1] : "";
    h = dlopen("/System/Library/Frameworks/CoreGraphics.framework/CoreGraphics", RTLD_NOW);
    if (!h) { printf("dlopen failed %s\n", dlerror()); return 1; }
    Ref a = NULL;
    CGRect ra = CGRectMake(10,20,30,40);
    ((int(*)(const CGRect*, Ref*))LOOK("CGSNewRegionWithRect"))(&ra,&a);
    fprintf(stderr, "PROBE %s a=%p\n", t, a);
    CGPoint pt = CGPointMake(15,25);

    if (!strcmp(t,"point-val")) {
        int (*f)(Ref, CGPoint) = (void*)LOOK("CGSPointInRegion");
        printf("point-val=%d\n", f(a, pt));
    } else if (!strcmp(t,"point-ptr")) {
        int (*f)(Ref, const CGPoint*) = (void*)LOOK("CGSPointInRegion");
        printf("point-ptr=%d\n", f(a, &pt));
    } else if (!strcmp(t,"point-xy")) {
        int (*f)(Ref, double, double) = (void*)LOOK("CGSPointInRegion");
        printf("point-xy=%d\n", f(a, 15, 25));
    } else if (!strcmp(t,"bounds-val")) {
        CGRect (*f)(Ref) = (void*)LOOK("CGSGetRegionBounds");
        CGRect r = f(a);
        printf("bounds-val=%.1f,%.1f %.1fx%.1f\n", r.origin.x,r.origin.y,r.size.width,r.size.height);
    } else if (!strcmp(t,"bounds-ptr")) {
        int (*f)(Ref, CGRect*) = (void*)LOOK("CGSGetRegionBounds");
        CGRect r; int rc = f(a, &r);
        printf("bounds-ptr rc=%d =%.1f,%.1f %.1fx%.1f\n", rc, r.origin.x,r.origin.y,r.size.width,r.size.height);
    } else if (!strcmp(t,"rectin-ptr")) {
        int (*f)(Ref, const CGRect*) = (void*)LOOK("CGSRectInRegion");
        CGRect q = CGRectMake(12,22,5,5);
        printf("rectin-ptr=%d\n", f(a, &q));
    } else if (!strcmp(t,"rectin-val")) {
        int (*f)(Ref, CGRect) = (void*)LOOK("CGSRectInRegion");
        printf("rectin-val=%d\n", f(a, CGRectMake(12,22,5,5)));
    } else if (!strcmp(t,"enum")) {
        void *(*f)(Ref) = (void*)LOOK("CGSRegionEnumerator");
        void *e = f(a);
        printf("enum=%p\n", e);
    } else if (!strcmp(t,"nextrect")) {
        void *(*mk)(Ref) = (void*)LOOK("CGSRegionEnumerator");
        CGRect *(*nx)(void*) = (void*)LOOK("CGSNextRect");
        void *e = mk(a);
        CGRect *r = nx(e);
        printf("nextrect=%p\n", r);
        if (r) printf("rect=%.1f,%.1f %.1fx%.1f\n", r->origin.x,r->origin.y,r->size.width,r->size.height);
    } else if (!strcmp(t,"cgnextrect")) {
        void *(*mk)(Ref) = (void*)LOOK("CGSRegionEnumerator");
        int (*nx)(void*, CGRect*) = (void*)LOOK("CGRegionEnumeratorGetNextRect");
        void *e = mk(a);
        CGRect r; int rc = nx(e, &r);
        printf("cgnextrect rc=%d =%.1f,%.1f %.1fx%.1f\n", rc, r.origin.x,r.origin.y,r.size.width,r.size.height);
    } else if (!strcmp(t,"releaseenum")) {
        void *(*mk)(Ref) = (void*)LOOK("CGSRegionEnumerator");
        int (*rel)(void*) = (void*)LOOK("CGSReleaseRegionEnumerator");
        void *e = mk(a);
        printf("releaseenum rc=%d\n", rel(e));
    }
    return 0;
}
