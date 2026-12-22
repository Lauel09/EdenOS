#include <xpc/xpc.h>
#include <dispatch/dispatch.h>
#include <mach/mach.h>
#include <servers/bootstrap.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

extern int xpc_pipe_send(xpc_object_t obj, uint64_t id, void *local, void *remote);
extern int xpc_pipe_receive(void *local, void **remote, xpc_object_t *result, uint64_t *id, void *creds);

static void print_obj(xpc_object_t o, int depth, const char *key);
static void indent(int d){ for(int i=0;i<d;i++) fputc(' ',stderr); }
static void print_obj(xpc_object_t o, int depth, const char *key){
    if(!o){ indent(depth); fprintf(stderr,"%s=NULL\n",key?key:"obj"); return; }
    xpc_type_t t = xpc_get_type(o);
    indent(depth);
    if(key && *key) fprintf(stderr,"%s",key);
    if(t==XPC_TYPE_DICTIONARY){
        fprintf(stderr," DICT\n");
        xpc_dictionary_apply(o, ^bool(const char *k, xpc_object_t v){ print_obj(v,depth+1,k); return true; });
    } else if(t==XPC_TYPE_ARRAY){
        fprintf(stderr," ARRAY[%zu]\n",(size_t)xpc_array_get_count(o));
        xpc_array_apply(o, ^bool(size_t i, xpc_object_t v){ print_obj(v,depth+1,""); return true; });
    } else if(t==XPC_TYPE_STRING){
        fprintf(stderr," STR=%s\n",xpc_string_get_string_ptr(o));
    } else if(t==XPC_TYPE_INT64){
        fprintf(stderr," I64=%lld\n",(long long)xpc_int64_get_value(o));
    } else if(t==XPC_TYPE_UINT64){
        fprintf(stderr," U64=%llu\n",(unsigned long long)xpc_uint64_get_value(o));
    } else if(t==XPC_TYPE_BOOL){
        fprintf(stderr," BOOL=%d\n",xpc_bool_get_value(o));
    } else if(t==XPC_TYPE_DATA){
        size_t len=xpc_data_get_length(o); const unsigned char *c=xpc_data_get_bytes_ptr(o);
        fprintf(stderr," DATA len=%zu hex=",len);
        size_t n=len<64?len:64;
        for(size_t i=0;i<n;i++) fprintf(stderr,"%02x",c[i]);
        fprintf(stderr,"\n");
    } else if(t==XPC_TYPE_DOUBLE){
        fprintf(stderr," DBL=%g\n",xpc_double_get_value(o));
    } else {
        fprintf(stderr," TYPE=%s\n",xpc_type_get_name(t));
    }
    fflush(stderr);
}
static void handle_port(const char *svc, mach_port_t port){
    char creds[256];
    void *src=NULL;
    xpc_object_t msg=NULL;
    uint64_t id=0;
    int ret = xpc_pipe_receive((void*)(uintptr_t)port, &src, &msg, &id, creds);
    fprintf(stderr,"SNIFFD2 [%s] recv ret=%d id=%llu src=%p\n",svc,ret,(unsigned long long)id,src);
    if(ret<0 || !msg){ fprintf(stderr,"SNIFFD2 [%s] recv failed\n",svc); fflush(stderr); return; }
    print_obj(msg,1,NULL);
    xpc_object_t reply = xpc_dictionary_create(NULL,NULL,0);
    xpc_dictionary_set_uint64(reply,"error",0);
    int sret = xpc_pipe_send(reply, id, (void*)(uintptr_t)port, src);
    fprintf(stderr,"SNIFFD2 [%s] replied sret=%d\n",svc,sret); fflush(stderr);
    xpc_release(reply);
    xpc_release(msg);
}
int main(void){
    setvbuf(stderr,NULL,_IOLBF,0);
    char peruser[128];
    snprintf(peruser,sizeof(peruser),"com.apple.launchd.peruser.%u",(unsigned)getuid());
    const char *names[]={"com.apple.launchd","com.apple.xpc.launchd","com.apple.launchd.xpc","launchd",peruser,"com.apple.launchd.user","com.apple.launchd.system",NULL};
    for(int i=0;names[i];i++){
        const char *svc = strdup(names[i]);
        mach_port_t port = MACH_PORT_NULL;
        kern_return_t kr = bootstrap_check_in(bootstrap_port, svc, &port);
        fprintf(stderr,"SNIFFD2 check_in %s kr=%d port=%x\n",svc,kr,port);
        if(kr!=0) continue;
        dispatch_source_t src = dispatch_source_create(DISPATCH_SOURCE_TYPE_MACH_RECV, port, 0, dispatch_get_main_queue());
        dispatch_source_set_event_handler(src, ^{
            handle_port(svc, port);
        });
        dispatch_resume(src);
    }
    fprintf(stderr,"SNIFFD2 ready uid=%u pid=%d\n",(unsigned)getuid(),(int)getpid());
    dispatch_main();
    return 0;
}
