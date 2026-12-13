#include <xpc/xpc.h>
#include <mach/mach.h>
#include <mach/bootstrap.h>
#include <dispatch/dispatch.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include <signal.h>
extern kern_return_t bootstrap_subset(mach_port_t, mach_port_t, mach_port_t *);

static void print_obj(xpc_object_t o, int depth, const char *key);
static void indent(int d){ for(int i=0;i<d;i++) fprintf(stderr,"  "); }
static void print_obj(xpc_object_t o, int depth, const char *key){
    if(!o){ indent(depth); fprintf(stderr,"%s=NULL\n",key?key:"obj"); return; }
    xpc_type_t t = xpc_get_type(o);
    indent(depth);
    if(key) fprintf(stderr,"%s",key);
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
        size_t len=xpc_data_get_length(o); const void *p=xpc_data_get_bytes_ptr(o);
        fprintf(stderr," DATA len=%zu hex=",len);
        const unsigned char *c=p; size_t n=len<64?len:64;
        for(size_t i=0;i<n;i++) fprintf(stderr,"%02x",c[i]);
        fprintf(stderr,"\n");
    } else if(t==XPC_TYPE_UUID){
        fprintf(stderr," UUID\n");
    } else if(t==XPC_TYPE_DATE){
        fprintf(stderr," DATE\n");
    } else if(t==XPC_TYPE_ERROR){
        fprintf(stderr," XPCERR\n");
    } else if(t==XPC_TYPE_FD){
        fprintf(stderr," FD\n");
    } else if(t==XPC_TYPE_NULL){
        fprintf(stderr," NULL\n");
    } else {
        fprintf(stderr," TYPE=%s\n",xpc_type_get_name(t));
    }
    fflush(stderr);
}
static mach_port_t subset;
static void onalarm(int s){ (void)s; fprintf(stderr,"SNIFF timeout-exit\n"); _exit(0); }
static void usage(void){ fprintf(stderr,"usage: B14-sniff -- launchctl-args...\n"); exit(2); }
int main(int argc, char **argv){
    if(argc<3 || strcmp(argv[1],"--")) usage();
    const char *lcargs[64]; int n=0;
    lcargs[n++]="/bin/launchctl";
    for(int i=2;i<argc && n<63;i++) lcargs[n++]=argv[i];
    lcargs[n]=NULL;
    kern_return_t kr = bootstrap_subset(bootstrap_port, mach_task_self(), &subset);
    fprintf(stderr,"SNIFF subset kr=%d port=%x\n",kr,subset); fflush(stderr);
    if(kr){ return 1; }
    kr = task_set_bootstrap_port(mach_task_self(), subset);
    fprintf(stderr,"SNIFF setport kr=%d\n",kr); fflush(stderr);
    const char *names[]={"com.apple.launchd", NULL};
    xpc_connection_t listener=NULL;
    for(int i=0;names[i];i++){
        listener = xpc_connection_create_mach_service(names[i], dispatch_get_main_queue(), XPC_CONNECTION_MACH_SERVICE_LISTENER);
        fprintf(stderr,"SNIFF listener %s -> %p\n",names[i],(void*)listener); fflush(stderr);
        if(listener) break;
    }
    if(!listener) return 1;
    xpc_connection_set_event_handler(listener, ^(xpc_object_t ev){
        fprintf(stderr,"SNIFF listener-event type=%s\n",xpc_type_get_name(xpc_get_type(ev))); fflush(stderr);
        if(xpc_get_type(ev)!=XPC_TYPE_CONNECTION) return;
        xpc_connection_t peer=ev;
        fprintf(stderr,"SNIFF peer connected\n"); fflush(stderr);
        xpc_connection_set_event_handler(peer, ^(xpc_object_t msg){
            fprintf(stderr,"SNIFF msg:\n"); print_obj(msg,1,NULL);
            xpc_object_t reply = xpc_dictionary_create(NULL,NULL,0);
            xpc_dictionary_set_uint64(reply,"error",0);
            xpc_connection_send_message(peer, reply);
            fprintf(stderr,"SNIFF replied error=0\n"); fflush(stderr);
        });
        xpc_connection_activate(peer);
    });
    xpc_connection_activate(listener);
    signal(SIGALRM, onalarm);
    alarm(20);
    pid_t pid=fork();
    if(pid==0){
        task_set_bootstrap_port(mach_task_self(), subset);
        execv("/bin/launchctl",(char*const*)lcargs);
        _exit(127);
    }
    fprintf(stderr,"SNIFF child pid=%d\n",(int)pid); fflush(stderr);
    dispatch_main();
    return 0;
}
