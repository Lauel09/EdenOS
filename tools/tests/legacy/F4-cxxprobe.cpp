#include <cstdio>
#include <cstring>
#include <dlfcn.h>
#include <expected>
#include <charconv>
#include <exception>
#include <iostream>
#include <system_error>
static int fails;
#define CHK(c,n) do{ printf("%s=%s\n",n,(c)?"ok":"BAD"); if(!(c)) fails++; }while(0)
static void* libcxx_handle(){
 static void*h=nullptr;
 if(!h) h=dlopen("/usr/lib/libc++.1.dylib",RTLD_NOW);
 return h;
}
static void* symfind(const char*m){
 void*h=libcxx_handle();
 return h?dlsym(h,m):nullptr;
}
static void sym(const char*m,const char*n){
 void*p=symfind(m);
 printf("sym-%s=%p\n",n,p);
 if(!p) fails++;
}
static void sym_optional(const char*m,const char*n){
 printf("sym-%s=%p (optional: INFO_NEEDED if 0)\n",n,symfind(m));
}
extern "C" void *__cxa_current_primary_exception();
typedef bool (*posix_term_fn)(FILE*);
typedef FILE* (*ostream_file_fn)(void*);
typedef std::exception_ptr (*from_native_fn)(void*);
int main(){
 setvbuf(stdout,NULL,_IONBF,0);
 printf("F4CXX-BEGIN\n");
 sym("_ZTINSt3__119bad_expected_accessIvEE","bad_expected_access_ti");
 sym("_ZTSNSt3__119bad_expected_accessIvEE","bad_expected_access_ts");
 sym("_ZTVNSt3__119bad_expected_accessIvEE","bad_expected_access_tv");
 sym("_ZNSt13exception_ptr31__from_native_exception_pointerEPv","from_native");
 sym("_ZNSt3__118__get_ostream_fileERNS_13basic_ostreamIcNS_11char_traitsIcEEEE","ostream_file");
 sym("_ZNSt3__119__is_posix_terminalEP7__sFILE","posix_terminal");
 sym_optional("_ZNSt3__127__from_chars_floating_pointIdEENS_19__from_chars_resultIT_EEPKcS5_NS_12chars_formatE","from_chars_double");
 sym_optional("_ZNSt3__127__from_chars_floating_pointIfEENS_19__from_chars_resultIT_EEPKcS5_NS_12chars_formatE","from_chars_float");
 sym("__cxa_call_terminate","cxa_call_terminate");
 sym("__cxa_init_primary_exception","cxa_init_primary");
 {
  std::expected<int,int> e=41;
  CHK(e.has_value()&&e.value()==41,"expected-value");
  std::expected<int,int> bad=std::unexpected(7);
  bool caught=false;
  try{ (void)bad.value(); }catch(const std::bad_expected_access<int>& ex){
   caught=true;
   CHK(ex.error()==7,"bad_expected_access-error");
   CHK(std::strcmp(ex.what(),"bad access to std::expected")==0,"bad_expected_access-what");
  }
  CHK(caught,"bad_expected_access-throws");
 }
 {
  bool ok=false;
  from_native_fn f4_from_native=(from_native_fn)symfind("_ZNSt13exception_ptr31__from_native_exception_pointerEPv");
  try{ throw 42; }catch(int){
   void* prim=__cxa_current_primary_exception();
   printf("primary-nonnull=%d\n",prim!=nullptr);
   std::exception_ptr p=f4_from_native(prim);
   int val=0;
   try{ std::rethrow_exception(p); }catch(int i){ val=i; }
   ok=(prim!=nullptr && val==42);
  }
  CHK(ok,"from_native-retains-primary");
 }
 {
  posix_term_fn f4_is_posix_terminal=(posix_term_fn)symfind("_ZNSt3__119__is_posix_terminalEP7__sFILE");
  ostream_file_fn f4_get_ostream_file=(ostream_file_fn)symfind("_ZNSt3__118__get_ostream_fileERNS_13basic_ostreamIcNS_11char_traitsIcEEEE");
  bool t=f4_is_posix_terminal(stdout);
  printf("posix_terminal_stdout=%d\n",t?1:0);
  FILE*of=f4_get_ostream_file((void*)&std::cout);
  printf("ostream_file_nonnull=%d\n",of!=nullptr);
  CHK(of!=nullptr,"ostream_file-nonnull");
 }
 printf("F4CXX-END fails=%d\n",fails);
 return fails?1:0;
}
