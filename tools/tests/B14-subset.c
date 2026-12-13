#include <mach/mach.h>
#include <servers/bootstrap.h>
#include <stdio.h>
int main(void){
    mach_port_t sub=MACH_PORT_NULL, rp;
    kern_return_t kr;
    kr = bootstrap_subset(bootstrap_port, bootstrap_port, &sub);
    printf("req=bootstrap_port kr=%d sub=%x\n",kr,sub); fflush(stdout);
    kr = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &rp);
    mach_port_insert_right(mach_task_self(), rp, rp, MACH_MSG_TYPE_MAKE_SEND);
    sub=MACH_PORT_NULL;
    kr = bootstrap_subset(bootstrap_port, rp, &sub);
    printf("req=allocport kr=%d sub=%x\n",kr,sub); fflush(stdout);
    sub=MACH_PORT_NULL;
    kr = bootstrap_subset(bootstrap_port, mach_task_self(), &sub);
    printf("req=taskself kr=%d sub=%x\n",kr,sub); fflush(stdout);
    return 0;
}
