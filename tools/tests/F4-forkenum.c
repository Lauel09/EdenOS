#include <mach/mach.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
static void dump(const char*tag){
 mach_port_name_array_t names=NULL; mach_port_type_array_t types=NULL; mach_msg_type_number_t cnt=0, typescnt=0;
 kern_return_t kr=mach_port_names(mach_task_self(),&names,&cnt,&types,&typescnt);
 printf("%s kr=%d cnt=%u\n",tag,(int)kr,cnt);
 for(mach_msg_type_number_t i=0;i<cnt&&i<typescnt;i++) printf("%s port=%d type=%u\n",tag,(int)names[i],types[i]);
}
int main(void){
 setvbuf(stdout,NULL,_IONBF,0);
 mach_port_t p=MACH_PORT_NULL,m2=MACH_PORT_NULL;
 mach_port_allocate(mach_task_self(),MACH_PORT_RIGHT_RECEIVE,&p);
 mach_port_insert_right(mach_task_self(),p,p,MACH_MSG_TYPE_MAKE_SEND);
 mach_port_allocate(mach_task_self(),MACH_PORT_RIGHT_RECEIVE,&m2);
 printf("parent p=%d m2=%d\n",(int)p,(int)m2);
 dump("parent");
 pid_t pid=fork();
 if(pid==0){ dump("child"); _exit(0); }
 int st=0; waitpid(pid,&st,0);
 return 0;
}
