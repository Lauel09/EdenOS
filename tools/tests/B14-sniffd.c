#include <xpc/xpc.h>
#include <dispatch/dispatch.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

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
        size_t n=len<48?len:48;
        for(size_t i=0;i<n;i++) fprintf(stderr,"%02x",c[i]);
        fprintf(stderr,"\n");
    } else if(t==XPC_TYPE_DOUBLE){
        fprintf(stderr," DBL=%g\n",xpc_double_get_value(o));
    } else {
        fprintf(stderr," TYPE=other\n");
    }
    fflush(stderr);
}
static void handle_peer(const char *svc, xpc_connection_t peer){
    xpc_connection_set_event_handler(peer, ^(xpc_object_t msg){
        fprintf(stderr,"SNIFFD [%s] msg:\n",svc);
        print_obj(msg,1,NULL);
        xpc_object_t reply = xpc_dictionary_create_reply(msg);
        if(reply){
            xpc_dictionary_set_uint64(reply,"error",0);
            xpc_connection_send_message(peer, reply);
            xpc_release(reply);
            fprintf(stderr,"SNIFFD [%s] replied error=0\n",svc);
        } else {
            fprintf(stderr,"SNIFFD [%s] no-reply-object\n",svc);
        }
        fflush(stderr);
    });
}
int main(void){
    setvbuf(stderr,NULL,_IOLBF,0);
    char peruser[128], sysdom[128], userdom[128], guiadm[128], piddom[128];
    snprintf(peruser,sizeof(peruser),"com.apple.launchd.peruser.%u",(unsigned)getuid());
    snprintf(sysdom,sizeof(sysdom),"com.apple.xpc.launchd.domain.system");
    snprintf(userdom,sizeof(userdom),"com.apple.xpc.launchd.domain.user.%u",(unsigned)getuid());
    snprintf(guiadm,sizeof(guiadm),"com.apple.xpc.launchd.domain.gui.%u",(unsigned)getuid());
    snprintf(piddom,sizeof(piddom),"com.apple.xpc.launchd.domain.pid.%d",(int)getpid());
    const char *names[]={"com.apple.launchd","com.apple.xpc.launchd","com.apple.launchd.xpc","launchd",peruser,"com.apple.launchd.user","com.apple.xpc.launchctl",sysdom,userdom,guiadm,piddom,NULL};
    for(int i=0;names[i];i++){
        const char *svc = strdup(names[i]);
        xpc_connection_t listener = xpc_connection_create_mach_service(svc, dispatch_get_main_queue(), XPC_CONNECTION_MACH_SERVICE_LISTENER);
        fprintf(stderr,"SNIFFD listener %s -> %p\n",svc,(void*)listener);
        if(!listener) continue;
        xpc_connection_set_event_handler(listener, ^(xpc_object_t ev){
            if(xpc_get_type(ev)!=XPC_TYPE_CONNECTION){ fprintf(stderr,"SNIFFD [%s] listener-event other\n",svc); return; }
            fprintf(stderr,"SNIFFD [%s] peer connected\n",svc);
            handle_peer(svc,ev);
            xpc_connection_resume(ev);
        });
        xpc_connection_resume(listener);
    }
    fprintf(stderr,"SNIFFD ready uid=%u pid=%d\n",(unsigned)getuid(),(int)getpid());
    dispatch_main();
    return 0;
}
