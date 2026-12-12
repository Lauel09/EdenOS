#include <mach/mach.h>
#include <servers/bootstrap.h>
#include <stdio.h>
#include <string.h>
int main(void){
 setvbuf(stdout,NULL,_IONBF,0);
 mach_port_t p=MACH_PORT_NULL;
 kern_return_t kr=bootstrap_check_in(bootstrap_port,"org.ravyn.f4boottest",&p);
 printf("check_in kr=%d (%s) port=%d\n",kr,bootstrap_strerror(kr),(int)p);
 printf(kr==0?"BOOTNAME-PASS\n":"BOOTNAME-FAIL\n");
 return kr==0?0:1;
}
