#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdlib.h>
#include <unistd.h>
#include <mach/mach.h>
#include <mach/message.h>
#include <servers/bootstrap.h>
#include <mach-o/dyld.h>
#include <dispatch/dispatch.h>
#include <xpc/xpc.h>
extern void xpc_connection_activate(xpc_connection_t);
extern xpc_endpoint_t xpc_endpoint_create_bs_from_port(mach_port_t);
extern mach_port_t xpc_endpoint_copy_listener_port_4sim(xpc_endpoint_t);
extern void xpc_dictionary_set_mach_send(xpc_object_t, const char *, mach_port_t);
extern mach_port_t xpc_dictionary_copy_mach_send(xpc_object_t, const char *);
static char g_name[128];
static void act(xpc_connection_t c){ xpc_connection_activate(c); }

struct rawmsg {
  mach_msg_header_t h;
  mach_msg_body_t body;
  mach_msg_port_descriptor_t desc[1];
  int payload;
};
static int raw_send_port(mach_port_t dst, mach_port_t sendright, int magic){
  struct rawmsg m; memset(&m,0,sizeof m);
  m.h.msgh_bits=MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND,0)|MACH_MSGH_BITS_COMPLEX;
  m.h.msgh_remote_port=dst; m.h.msgh_id=4242;
  m.h.msgh_size=sizeof(m.h)+sizeof(m.body)+sizeof(m.desc)+sizeof(int);
  m.body.msgh_descriptor_count=1;
  m.desc[0].name=sendright; m.desc[0].disposition=MACH_MSG_TYPE_COPY_SEND; m.desc[0].type=MACH_MSG_PORT_DESCRIPTOR;
  m.payload=magic;
  return mach_msg_send(&m.h)==KERN_SUCCESS?0:1;
}
static int raw_recv_port(mach_port_t local, mach_port_t *out, int *magic, int timeout_ms){
  char buf[512]; memset(buf,0,sizeof buf);
  struct rawmsg *m=(struct rawmsg*)buf;
  m->h.msgh_size=sizeof(buf); m->h.msgh_local_port=local;
  kern_return_t kr=mach_msg(&m->h,MACH_RCV_MSG|MACH_RCV_TIMEOUT,0,sizeof(buf),local,timeout_ms,MACH_PORT_NULL);
  if(kr!=KERN_SUCCESS){ printf("F4X raw-recv kr=%d\n",(int)kr); return 1; }
  if(!(m->h.msgh_bits&MACH_MSGH_BITS_COMPLEX) || m->body.msgh_descriptor_count!=1){ printf("F4X raw-recv not-complex cnt=%u\n",m->body.msgh_descriptor_count); return 1; }
  *out=m->desc[0].name; if(magic) *magic=m->payload; return 0;
}

static int run_server(void){
 dispatch_queue_t tq=dispatch_queue_create("f4.srv",DISPATCH_QUEUE_SERIAL);
 __block xpc_connection_t l2=NULL;
 __block int stage=0;
 mach_port_t lp=MACH_PORT_NULL;
 kern_return_t kr=bootstrap_check_in(bootstrap_port,g_name,&lp);
 if(kr!=KERN_SUCCESS){ printf("F4X server checkin-fail kr=%d\n",(int)kr); return 1; }
 mach_port_insert_right(mach_task_self(),lp,lp,MACH_MSG_TYPE_MAKE_SEND);
 xpc_connection_t la=xpc_connection_create(NULL,tq);
 if(!la){ printf("F4X server anon-null\n"); return 1; }
 __block mach_port_t la_port=MACH_PORT_NULL;
 { xpc_endpoint_t epla=xpc_endpoint_create(la); la_port=xpc_endpoint_copy_listener_port_4sim(epla); }
 xpc_connection_set_event_handler(la,^(xpc_object_t msg){
   if(xpc_get_type(msg)==XPC_TYPE_CONNECTION){
     xpc_connection_t peer=(xpc_connection_t)msg;
     xpc_connection_set_event_handler(peer,^(xpc_object_t m){
       if(xpc_get_type(m)!=XPC_TYPE_DICTIONARY) return;
       if(xpc_dictionary_get_int64(m,"need")==1){
         if(!l2){
           l2=xpc_connection_create(NULL,tq);
           xpc_connection_set_event_handler(l2,^(xpc_object_t m2){
             if(xpc_get_type(m2)==XPC_TYPE_CONNECTION){
               xpc_connection_t p2=(xpc_connection_t)m2;
               xpc_connection_set_event_handler(p2,^(xpc_object_t m3){
                 if(xpc_get_type(m3)!=XPC_TYPE_DICTIONARY) return;
                 int64_t vv=xpc_dictionary_get_int64(m3,"v");
                 xpc_object_t rep=xpc_dictionary_create_reply(m3);
                 if(rep){ xpc_dictionary_set_int64(rep,"echo",vv+1); xpc_connection_send_message(p2,rep); xpc_release(rep); }
                 mach_port_t ms=xpc_dictionary_copy_mach_send(m3,"ms");
                 if(ms!=MACH_PORT_NULL){
                   union{ mach_msg_header_t h; char b[64]; } mm; memset(&mm,0,sizeof mm);
                   mm.h.msgh_bits=MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND,0);
                   mm.h.msgh_remote_port=ms; mm.h.msgh_size=sizeof(mm.h)+8; mm.h.msgh_id=777;
                   *(int*)(mm.b+sizeof(mm.h))=4242;
                   kern_return_t k2=mach_msg_send(&mm.h);
                   printf("F4X server machsend kr=%d\n",(int)k2);
                   if(k2==0) stage|=8;
                 }
                 stage|=2;
               });
               act(p2);
             }
           });
           act(l2);
         }
         xpc_object_t rep=xpc_dictionary_create_reply(m);
         if(rep && l2){ xpc_dictionary_set_connection(rep,"ep",l2); xpc_dictionary_set_int64(rep,"stage",1); xpc_connection_send_message(peer,rep); xpc_release(rep); }
         stage|=1; printf("F4X server ep-reply-sent\n");
       }
     });
     act(peer);
   } else if(xpc_get_type(msg)==XPC_TYPE_ERROR){
     printf("F4X server la-error desc=%s\n",xpc_dictionary_get_string(msg,XPC_ERROR_KEY_DESCRIPTION)?:"?");
   }
 });
 act(la);
 printf("F4X server ready\n"); fflush(stdout);
 mach_port_t cli=MACH_PORT_NULL; int magic=0;
 if(raw_recv_port(lp,&cli,&magic,3000)){ printf("F4X server raw-handshake-fail magic=%d\n",magic); return 1; }
 printf("F4X server raw-handshake magic=%d\n",magic);
 if(raw_send_port(cli,la_port,99)){ printf("F4X server raw-send-la-fail\n"); return 1; }
 printf("F4X server la-sent\n");
 dispatch_semaphore_t done=dispatch_semaphore_create(0);
 dispatch_after(dispatch_time(DISPATCH_TIME_NOW,(int64_t)(400*NSEC_PER_MSEC)),tq,^{ if(stage==11) dispatch_semaphore_signal(done); });
 dispatch_after(dispatch_time(DISPATCH_TIME_NOW,(int64_t)(1800*NSEC_PER_MSEC)),tq,^{ dispatch_semaphore_signal(done); });
 dispatch_semaphore_wait(done,DISPATCH_TIME_FOREVER);
 printf("F4X server stage=%d\n",stage);
 return stage==11?0:1;
}

static int run_client(void){
 mach_port_t lp=MACH_PORT_NULL; int found=0;
 for(int i=0;i<60;i++){
   if(bootstrap_look_up(bootstrap_port,g_name,&lp)==KERN_SUCCESS){ found=1; break; }
   usleep(20*1000);
 }
 if(!found){ printf("F4X client lookup-timeout\n"); return 1; }
 printf("F4X client lookup-ok\n");
 mach_port_t rp=MACH_PORT_NULL;
 if(mach_port_allocate(mach_task_self(),MACH_PORT_RIGHT_RECEIVE,&rp)!=KERN_SUCCESS){ printf("F4X client rp-alloc-fail\n"); return 1; }
 mach_port_insert_right(mach_task_self(),rp,rp,MACH_MSG_TYPE_MAKE_SEND);
 if(raw_send_port(lp,rp,4242)){ printf("F4X client raw-send-fail\n"); return 1; }
 mach_port_t la_send=MACH_PORT_NULL; int magic=0;
 if(raw_recv_port(rp,&la_send,&magic,2000)){ printf("F4X client raw-recv-la-fail\n"); return 1; }
 printf("F4X client raw-la magic=%d\n",magic);
 xpc_endpoint_t ep=xpc_endpoint_create_bs_from_port(la_send);
 if(!ep){ printf("F4X client bs-from-port-null\n"); return 1; }
 xpc_connection_t c1=xpc_connection_create_from_endpoint(ep);
 if(!c1){ printf("F4X client c1-null\n"); return 1; }
 xpc_connection_set_event_handler(c1,^(xpc_object_t m){ if(xpc_get_type(m)==XPC_TYPE_ERROR) printf("F4X client c1-error desc=%s\n",xpc_dictionary_get_string(m,XPC_ERROR_KEY_DESCRIPTION)?:"?"); });
 act(c1);
 __block xpc_object_t reply1=NULL; __block int got1=0;
 dispatch_semaphore_t s1=dispatch_semaphore_create(0);
 dispatch_async(dispatch_get_global_queue(QOS_CLASS_DEFAULT,0),^{
   xpc_object_t msg=xpc_dictionary_create(NULL,NULL,0);
   xpc_dictionary_set_int64(msg,"need",1);
   reply1=xpc_connection_send_message_with_reply_sync(c1,msg);
   xpc_release(msg); got1=1; dispatch_semaphore_signal(s1);
 });
 if(dispatch_semaphore_wait(s1,dispatch_time(DISPATCH_TIME_NOW,(int64_t)(1800*NSEC_PER_MSEC)))!=0||!got1||!reply1||xpc_get_type(reply1)!=XPC_TYPE_DICTIONARY){
   printf("F4X client reply1-fail\n"); return 1; }
 printf("F4X client stage=%lld\n",(long long)xpc_dictionary_get_int64(reply1,"stage"));
 xpc_connection_t c2=xpc_dictionary_create_connection(reply1,"ep");
 if(!c2){ printf("F4X client create-from-ep-null\n"); return 1; }
 printf("F4X client ep-ok\n");
 xpc_connection_set_event_handler(c2,^(xpc_object_t m){ if(xpc_get_type(m)==XPC_TYPE_ERROR) printf("F4X client c2-error\n"); });
 act(c2);
 __block int64_t echo=-1; __block int got2=0;
 dispatch_semaphore_t s2=dispatch_semaphore_create(0);
 dispatch_async(dispatch_get_global_queue(QOS_CLASS_DEFAULT,0),^{
   xpc_object_t msg=xpc_dictionary_create(NULL,NULL,0);
   xpc_dictionary_set_int64(msg,"v",41);
   xpc_dictionary_set_mach_send(msg,"ms",rp);
   xpc_object_t rep=xpc_connection_send_message_with_reply_sync(c2,msg);
   if(rep&&xpc_get_type(rep)==XPC_TYPE_DICTIONARY) echo=xpc_dictionary_get_int64(rep,"echo");
   if(rep) xpc_release(rep);
   xpc_release(msg); got2=1; dispatch_semaphore_signal(s2);
 });
 if(dispatch_semaphore_wait(s2,dispatch_time(DISPATCH_TIME_NOW,(int64_t)(1800*NSEC_PER_MSEC)))!=0||!got2){ printf("F4X client reply2-timeout\n"); return 1; }
 printf("F4X client echo=%lld\n",(long long)echo);
 union{ mach_msg_header_t h; char b[128]; } mm; memset(&mm,0,sizeof mm);
 mm.h.msgh_size=sizeof(mm.b); mm.h.msgh_local_port=rp;
 kern_return_t kr=mach_msg(&mm.h,MACH_RCV_MSG|MACH_RCV_TIMEOUT,0,sizeof(mm.b),rp,1500,MACH_PORT_NULL);
 int val=(kr==MACH_MSG_SUCCESS)?*(int*)(mm.b+sizeof(mm.h)):-1;
 printf("F4X client machrecv kr=%d val=%d\n",(int)kr,val);
 int ok=(echo==42&&val==4242&&magic==99);
 printf(ok?"F4X client-ok\n":"F4X client-bad\n");
 return ok?0:1;
}

int main(int argc,char**argv){
 setvbuf(stdout,NULL,_IONBF,0);
 if(argc>=3){
   snprintf(g_name,sizeof g_name,"%s",argv[2]);
   if(strcmp(argv[1],"server")==0){ int rc=run_server(); fflush(stdout); _exit(rc); }
   if(strcmp(argv[1],"client")==0){ int rc=run_client(); fflush(stdout); _exit(rc); }
 }
 snprintf(g_name,sizeof g_name,"org.ravyn.f4xpc%d",(int)getpid());
 char exe[4096]; exe[0]=0;
 if(argv[0] && argv[0][0]=='/') snprintf(exe,sizeof exe,"%s",argv[0]);
 else { uint32_t esz=sizeof exe; if(_NSGetExecutablePath(exe,&esz)!=0){ printf("F4X exe-path-fail\n"); return 1; } }
 pid_t srv=fork();
 if(srv==0){ execl(exe,exe,"server",g_name,(char*)0); _exit(127); }
 pid_t cli=fork();
 if(cli==0){ execl(exe,exe,"client",g_name,(char*)0); _exit(127); }
 int s1=0,s2=0; waitpid(srv,&s1,0); waitpid(cli,&s2,0);
 int ok=WIFEXITED(s1)&&WEXITSTATUS(s1)==0&&WIFEXITED(s2)&&WEXITSTATUS(s2)==0;
 printf("F4X parent srv=%d cli=%d\n",WIFEXITED(s1)?WEXITSTATUS(s1):-1,WIFEXITED(s2)?WEXITSTATUS(s2):-1);
 printf(ok?"F4-XPXPROC-PASS\n":"F4-XPXPROC-FAIL\n");
 return ok?0:1;
}
