#include <mach/mach.h>
#include <mach/message.h>
#include <stdio.h>
#include <string.h>
struct rawmsg { mach_msg_header_t h; mach_msg_body_t body; mach_msg_port_descriptor_t desc[1]; int payload; };
int main(void){
 setvbuf(stdout,NULL,_IONBF,0);
 mach_port_t p=MACH_PORT_NULL;
 mach_port_allocate(mach_task_self(),MACH_PORT_RIGHT_RECEIVE,&p);
 mach_port_insert_right(mach_task_self(),p,p,MACH_MSG_TYPE_MAKE_SEND);
 printf("selftest p=%d hdr=%zu body=%zu desc=%zu msg=%zu\n",(int)p,sizeof(mach_msg_header_t),sizeof(mach_msg_body_t),sizeof(mach_msg_port_descriptor_t),sizeof(struct rawmsg));
 struct rawmsg m; memset(&m,0,sizeof m);
 m.h.msgh_bits=MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND,0)|MACH_MSGH_BITS_COMPLEX;
 m.h.msgh_remote_port=p; m.h.msgh_id=1;
 m.h.msgh_size=sizeof(m.h)+sizeof(m.body)+sizeof(m.desc)+sizeof(int);
 m.body.msgh_descriptor_count=1; m.desc[0].name=p; m.desc[0].disposition=MACH_MSG_TYPE_COPY_SEND; m.desc[0].type=MACH_MSG_PORT_DESCRIPTOR; m.payload=77;
 kern_return_t kr=mach_msg_send(&m.h);
 printf("send kr=%d size=%u\n",(int)kr,m.h.msgh_size);
 char big[512]; memset(big,0,sizeof big); struct rawmsg *r=(struct rawmsg*)big; r->h.msgh_size=sizeof(big); r->h.msgh_local_port=p;
 kr=mach_msg(&r->h,MACH_RCV_MSG|MACH_RCV_TIMEOUT,0,sizeof(big),p,2000,MACH_PORT_NULL);
 printf("recv kr=%d size=%u bits=%x cnt=%u payload=%d descname=%d\n",(int)kr,r->h.msgh_size,r->h.msgh_bits,r->body.msgh_descriptor_count,*(int*)((char*)r+24+4+12),(int)r->desc[0].name);
 printf(kr==0?"COMPLEXSELF-PASS\n":"COMPLEXSELF-FAIL\n");
 return kr==0?0:1;
}
