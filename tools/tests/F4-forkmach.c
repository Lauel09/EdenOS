#include <mach/mach.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/wait.h>
int main(void){
 setvbuf(stdout,NULL,_IONBF,0);
 mach_port_t p=MACH_PORT_NULL;
 kern_return_t kr=mach_port_allocate(mach_task_self(),MACH_PORT_RIGHT_RECEIVE,&p);
 printf("alloc kr=%d port=%d\n",kr,(int)p);
 kr=mach_port_insert_right(mach_task_self(),p,p,MACH_MSG_TYPE_MAKE_SEND);
 printf("make_send kr=%d\n",kr);
 pid_t pid=fork();
 if(pid==0){
   union{ mach_msg_header_t h; char b[64]; } m; memset(&m,0,sizeof m);
   m.h.msgh_bits=MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND,0);
   m.h.msgh_remote_port=p; m.h.msgh_size=sizeof(m.h)+8; m.h.msgh_id=4242;
   *(int*)(m.b+sizeof(m.h))=4242;
   kr=mach_msg_send(&m.h);
   printf("child send kr=%d (invalid_dest=%d)\n",kr,MACH_SEND_INVALID_DEST);
   _exit(kr==KERN_SUCCESS?0:1);
 }
 union{ mach_msg_header_t h; char b[256]; mach_msg_trailer_t t; } m; memset(&m,0,sizeof m);
 m.h.msgh_size=sizeof(m.b); m.h.msgh_local_port=p;
 kr=mach_msg(&m.h,MACH_RCV_MSG|MACH_RCV_TIMEOUT,0,sizeof(m.b),p,3000,MACH_PORT_NULL);
 printf("parent recv kr=%d id=%u val=%d\n",kr,m.h.msgh_id,kr==0?*(int*)(m.b+sizeof(m.h)):-1);
 int st=0; waitpid(pid,&st,0); printf("child exit=%d\n",WEXITSTATUS(st));
 printf(kr==0?"FORKMACH-PASS\n":"FORKMACH-FAIL\n");
 return kr==0?0:1;
}
