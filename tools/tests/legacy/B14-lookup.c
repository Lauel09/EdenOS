#include <mach/mach.h>
#include <servers/bootstrap.h>
#include <stdio.h>
static const char *names[] = {
 "com.apple.launchd","com.apple.xpc.launchd","com.apple.launchd.xpc",
 "launchd","com.apple.launchd.user","com.apple.launchd.system",
 "com.apple.xpc.launchctl","com.apple.launchd.peruser.501", NULL};
int main(void){
    for(int i=0;names[i];i++){
        mach_port_t p=MACH_PORT_NULL;
        kern_return_t kr = bootstrap_look_up(bootstrap_port, names[i], &p);
        printf("look_up %-32s kr=%d port=%x\n", names[i], kr, p); fflush(stdout);
        if(kr==0){
            mach_port_t np=MACH_PORT_NULL;
            kern_return_t k2 = bootstrap_check_in(bootstrap_port, names[i], &np);
            printf("  check_in kr=%d port=%x\n", k2, np); fflush(stdout);
        }
    }
    return 0;
}
