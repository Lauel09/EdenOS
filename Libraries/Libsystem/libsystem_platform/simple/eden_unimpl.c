#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static void w(const char *s, size_t n){ while(n){ ssize_t r=write(2,s,n); if(r<=0) break; s+=r; n-=r; } }
void __eden_unimpl_report(const char *lib, const char *sym){
  w("[EDEN-UNIMPL] pid=",18);
  char b[24]; int i=23; long v=(long)getpid(); b[i]='\0'; if(v==0) b[--i]='0'; while(v>0){ b[--i]='0'+(v%10); v/=10; } w(b+i,23-i);
  w(" ",1); w(lib,strlen(lib)); w("::",2); w(sym,strlen(sym)); w("\n",1);
  const char *s=getenv("EDEN_STRICT_ABI"); if(s && s[0]=='1') abort();
}
