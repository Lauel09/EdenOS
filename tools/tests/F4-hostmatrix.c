#include <stdio.h>
#include <string.h>
#include <dispatch/dispatch.h>
#include <mach/mach.h>
#include <servers/bootstrap.h>
#include <xpc/xpc.h>
extern void xpc_connection_activate(xpc_connection_t);
int main(int argc,char**argv){
 setvbuf(stdout,NULL,_IONBF,0);
 const char*mode=argc>1?argv[1]:"listener";
 const char*name=argc>2?argv[2]:"org.ravyn.f4xpctest";
 if(strcmp(mode,"rawserver")==0){
   mach_port_t p=MACH_PORT_NULL;
   kern_return_t kr=bootstrap_check_in(bootstrap_port,name,&p);
   printf("raw check_in name=%s kr=%d port=%d\n",name,(int)kr,(int)p);
   if(kr) return 1;
   union{ mach_msg_header_t h; char b[512]; } m;
   m.h.msgh_size=sizeof(m.b); m.h.msgh_local_port=p;
   kr=mach_msg(&m.h,MACH_RCV_MSG|MACH_RCV_TIMEOUT,0,sizeof(m.b),p,3000,MACH_PORT_NULL);
   printf("raw recv kr=%d size=%u id=%u remote=%d\n",(int)kr,m.h.msgh_size,m.h.msgh_id,(int)m.h.msgh_remote_port);
   return kr==0?0:1;
 }
 if(strcmp(mode,"rawclient")==0){
   mach_port_t p=MACH_PORT_NULL;
   kern_return_t kr=bootstrap_look_up(bootstrap_port,name,&p);
   printf("raw look_up name=%s kr=%d port=%d\n",name,(int)kr,(int)p);
   if(kr) return 1;
   union{ mach_msg_header_t h; char b[64]; } m; memset(&m,0,sizeof m);
   m.h.msgh_bits=MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND,0);
   m.h.msgh_remote_port=p; m.h.msgh_size=sizeof(m.h)+8; m.h.msgh_id=5; *(int*)(m.b+sizeof(m.h))=1234;
   kr=mach_msg_send(&m.h); printf("raw send kr=%d\n",(int)kr); return kr?1:0;
 }
 if(strcmp(mode,"listener")==0){
   xpc_connection_t c=xpc_connection_create_mach_service(name,NULL,XPC_CONNECTION_MACH_SERVICE_LISTENER);
   printf("create_mach_service listener=%p\n",c);
   xpc_connection_set_event_handler(c,^(xpc_object_t m){
     if(xpc_get_type(m)==XPC_TYPE_ERROR) printf("listener event ERROR desc=%s\n",xpc_dictionary_get_string(m,XPC_ERROR_KEY_DESCRIPTION)?:"?");
     else printf("listener event type ok\n");
   });
   xpc_connection_activate(c);
   dispatch_semaphore_t s=dispatch_semaphore_create(0);
   dispatch_after(dispatch_time(DISPATCH_TIME_NOW,(int64_t)(1500*NSEC_PER_MSEC)),dispatch_get_global_queue(QOS_CLASS_DEFAULT,0),^{dispatch_semaphore_signal(s);});
   dispatch_semaphore_wait(s,DISPATCH_TIME_FOREVER);
   printf("listener done\n"); return 0;
 }
 if(strcmp(mode,"client")==0){
   xpc_connection_t c=xpc_connection_create_mach_service(name,NULL,0);
   printf("create_mach_service client=%p\n",c);
   __block int done=0;
   xpc_connection_set_event_handler(c,^(xpc_object_t m){
     if(xpc_get_type(m)==XPC_TYPE_ERROR){ printf("client event ERROR desc=%s\n",xpc_dictionary_get_string(m,XPC_ERROR_KEY_DESCRIPTION)?:"?"); done=1; }
     else printf("client event other\n");
   });
   xpc_connection_activate(c);
   dispatch_semaphore_t s=dispatch_semaphore_create(0);
   dispatch_after(dispatch_time(DISPATCH_TIME_NOW,(int64_t)(1500*NSEC_PER_MSEC)),dispatch_get_global_queue(QOS_CLASS_DEFAULT,0),^{dispatch_semaphore_signal(s);});
   dispatch_semaphore_wait(s,DISPATCH_TIME_FOREVER);
   printf("client done err=%d\n",done); return 0;
 }
 return 2;
}
