#include <mach/mach.h>
#include <servers/bootstrap.h>
#include <stdio.h>
int main(int argc,char**argv){
 setvbuf(stdout,NULL,_IONBF,0);
 const char*n=argc>1?argv[1]:"org.ravyn.nonexistent.f4";
 mach_port_t p=MACH_PORT_NULL;
 printf("looking up %s bootstrap_port=%d\n",n,(int)bootstrap_port);
 kern_return_t kr=bootstrap_look_up(bootstrap_port,n,&p);
 printf("look_up kr=%d (%s) port=%d\n",kr,bootstrap_strerror(kr),(int)p);
 return 0;
}
