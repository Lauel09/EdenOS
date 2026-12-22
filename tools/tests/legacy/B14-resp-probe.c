#include <stdio.h>
#include <stdint.h>
#include <unistd.h>
#include <string.h>
#include <stdlib.h>
extern int responsibility_get_responsible_for_pid(pid_t pid, pid_t *resp);
int main(int argc,char**argv){
    pid_t target = argc>1 ? (pid_t)atoi(argv[1]) : getpid();
    pid_t out = 777001;
    int r = responsibility_get_responsible_for_pid(target, &out);
    printf("resp2 target=%d r=%d out=%d self=%d\n",(int)target,r,(int)out,(int)getpid());
    fflush(stdout);
    return 0;
}
