#include <mach/mach.h>
#include <mach/mach_vm.h>
#include <mach/vm_region.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
static void tryfix(uint64_t a){
  mach_vm_address_t x=(mach_vm_address_t)a;
  kern_return_t kr=mach_vm_allocate(mach_task_self(),&x,16384,VM_FLAGS_FIXED);
  printf("C16MAX fix 0x%llx kr=%d base_ok=%d\n",(unsigned long long)a,(int)kr,x==(mach_vm_address_t)a);
  if(kr==0) mach_vm_deallocate(mach_task_self(),x,16384);
}
static void region(uint64_t a){
  mach_vm_address_t x=(mach_vm_address_t)a; mach_vm_size_t sz=0;
  vm_region_basic_info_data_64_t info; mach_msg_type_number_t cnt=VM_REGION_BASIC_INFO_COUNT_64; mach_port_t obj=MACH_PORT_NULL;
  kern_return_t kr=mach_vm_region(mach_task_self(),&x,&sz,VM_REGION_BASIC_INFO_64,(vm_region_info_t)&info,&cnt,&obj);
  printf("C16MAX region 0x%llx kr=%d base=0x%llx size=0x%llx prot=%d\n",(unsigned long long)a,(int)kr,(unsigned long long)x,(unsigned long long)sz,(int)info.protection);
  if(obj!=MACH_PORT_NULL) mach_port_deallocate(mach_task_self(),obj);
}
int main(){
  setvbuf(stdout,NULL,_IONBF,0);
  printf("C16MAX pagesize=%ld\n",(long)getpagesize());
  mach_vm_address_t any=0; kern_return_t kr=mach_vm_allocate(mach_task_self(),&any,16384,VM_FLAGS_ANYWHERE);
  printf("C16MAX anywhere kr=%d addr=0x%llx\n",(int)kr,(unsigned long long)any);
  if(kr==0) mach_vm_deallocate(mach_task_self(),any,16384);
  uint64_t cands[]={0x2B8000000ull,0x400000000ull,0x800000000ull,0x1000000000ull,0x4000000000ull,0x10000000000ull,0x40000000000ull,0x100000000000ull,0x700000000000ull,0x7FFFFDFFC000ull};
  for(unsigned i=0;i<sizeof(cands)/sizeof(cands[0]);i++) tryfix(cands[i]);
  region(0xFC0000000ull); region(0xFFFFFC000ull); region(0x700000000000ull);
  pid_t p=fork();
  if(p==0){ volatile uint32_t v=*(volatile uint32_t*)(uintptr_t)0xFFFFFC000ull; _exit(v==0xfffffffe?0:0); }
  int st=0; waitpid(p,&st,0);
  printf("C16MAX commpage-read signaled=%d sig=%d\n",WIFSIGNALED(st),WIFSIGNALED(st)?WTERMSIG(st):0);
  printf("C16MAX done\n");
  return 0;
}
