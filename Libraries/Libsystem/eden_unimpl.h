#ifndef EDEN_UNIMPL_H
#define EDEN_UNIMPL_H
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static inline void eden_unimpl_write_all(const char *s, size_t n){ while(n){ ssize_t r=write(2,s,n); if(r<=0) break; s+=r; n-=r; } }
static inline void eden_unimpl_num(long v){ char b[24]; int i=23; b[i]='\0'; if(v==0) b[--i]='0'; while(v>0){ b[--i]='0'+(v%10); v/=10; } eden_unimpl_write_all(b+i, 23-i); }
static inline void eden_unimpl_report(const char *lib, const char *sym){
  eden_unimpl_write_all("[EDEN-UNIMPL] pid=",18); eden_unimpl_num((long)getpid());
  eden_unimpl_write_all(" ",1); eden_unimpl_write_all(lib,strlen(lib));
  eden_unimpl_write_all("::",2); eden_unimpl_write_all(sym,strlen(sym));
  eden_unimpl_write_all("\n",1);
  const char *s=getenv("EDEN_STRICT_ABI");
  if(s && s[0]=='1') abort();
}
#define EDEN_UNIMPL_LOG(lib, sym) do { static int _seen_##sym; if(!__sync_bool_compare_and_swap(&_seen_##sym,0,1)){} else eden_unimpl_report((lib),#sym); } while(0)
#endif
