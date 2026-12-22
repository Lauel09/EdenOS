#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <dispatch/dispatch.h>
#include <mach/mach.h>
static void mark(const char*n,int ok){ printf("%s=%s\n",n,ok?"ok":"BAD"); }
int main(void){
 setvbuf(stdout,NULL,_IONBF,0);
 printf("F4DSP-BEGIN\n");
 dispatch_queue_t q=dispatch_queue_create("f4.dsp",DISPATCH_QUEUE_SERIAL);
 mark("queue-create",q!=NULL);
 for(int i=0;i<4;i++) dispatch_async(q,^{printf("serial %d\n",i);});
 dispatch_sync(q,^{printf("serial MARK\n");});
 __block int64_t sum=0;
 dispatch_apply(4,q,^(size_t i){ sum+=(int64_t)i; });
 printf("apply sum=%lld\n",(long long)sum);
 dispatch_barrier_async(q,^{printf("barrier\n");});
 dispatch_sync(q,^{printf("barrier MARK\n");});
 {
   dispatch_group_t g=dispatch_group_create();
   mark("group-create",g!=NULL);
   dispatch_semaphore_t gs=dispatch_semaphore_create(0);
   for(int i=0;i<3;i++) dispatch_group_async(g,q,^{printf("group %d\n",i);});
   dispatch_group_notify(g,q,^{printf("group NOTIFY\n"); dispatch_semaphore_signal(gs);});
   dispatch_semaphore_wait(gs,DISPATCH_TIME_FOREVER);
   printf("group MARK\n");
 }
 {
   dispatch_once_t once=0; __block int n=0;
   for(int i=0;i<3;i++) dispatch_once(&once,^{n++;});
   printf("once n=%d\n",n);
 }
 {
   dispatch_semaphore_t sem=dispatch_semaphore_create(0);
   dispatch_async(q,^{dispatch_semaphore_signal(sem);});
   long rc=dispatch_semaphore_wait(sem,DISPATCH_TIME_FOREVER);
   printf("sem rc=%ld\n",rc);
 }
 {
   dispatch_semaphore_t ts=dispatch_semaphore_create(0);
   __block volatile int fired=0;
   dispatch_source_t t=dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER,0,0,q);
   mark("timer-create",t!=NULL);
   dispatch_source_set_timer(t,dispatch_time(DISPATCH_TIME_NOW,(int64_t)(30*NSEC_PER_MSEC)),(uint64_t)(30*NSEC_PER_MSEC),0);
   dispatch_source_set_event_handler(t,^{ if(!fired){fired=1; printf("timer FIRED\n"); dispatch_source_cancel(t); dispatch_semaphore_signal(ts);} });
   dispatch_resume(t);
   long rc=dispatch_semaphore_wait(ts,dispatch_time(DISPATCH_TIME_NOW,(int64_t)(1500*NSEC_PER_MSEC)));
   printf("timer wait=%s fired=%d\n",rc==0?"ok":"timeout",fired);
   dispatch_release(t);
 }
 {
   mach_port_t p=MACH_PORT_NULL;
   kern_return_t kr=mach_port_allocate(mach_task_self(),MACH_PORT_RIGHT_RECEIVE,&p);
   mark("machport-alloc",kr==KERN_SUCCESS);
   dispatch_source_t ms=dispatch_source_create(DISPATCH_SOURCE_TYPE_MACH_RECV,(uintptr_t)p,0,q);
   mark("machrecv-create",ms!=NULL);
   dispatch_semaphore_t mss=dispatch_semaphore_create(0);
   __block volatile int got=0;
   dispatch_source_set_event_handler(ms,^{ got++; dispatch_semaphore_signal(mss); });
   dispatch_resume(ms);
   if(mach_port_insert_right(mach_task_self(),p,p,MACH_MSG_TYPE_MAKE_SEND)==KERN_SUCCESS){
     union{ mach_msg_header_t h; char b[64]; } m; memset(&m,0,sizeof m);
     m.h.msgh_bits=MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND,0);
     m.h.msgh_remote_port=p; m.h.msgh_size=sizeof(m.h)+8; m.h.msgh_id=99; *(int*)(m.b+sizeof(m.h))=7;
     kern_return_t sk=mach_msg_send(&m.h);
     printf("mach send kr=%d\n",(int)sk);
   }
   long rc=dispatch_semaphore_wait(mss,dispatch_time(DISPATCH_TIME_NOW,(int64_t)(1500*NSEC_PER_MSEC)));
   printf("machrecv wait=%s got-positive=%d\n",rc==0?"ok":"timeout",got>0);
   dispatch_source_cancel(ms);
 }
 printf("F4DSP-END\n");
 return 0;
}
