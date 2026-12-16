// SPDX-License-Identifier: MPL-2.0
#include <Security/Security.h>
#include "sec_test_isolate.h"
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <dlfcn.h>
#include "B28-certs.h"
#include "B29-keys.h"

static CFMutableDictionaryRef D(void){ return CFDictionaryCreateMutable(NULL,0,&kCFTypeDictionaryKeyCallBacks,&kCFTypeDictionaryValueCallBacks); }
static void put(CFMutableDictionaryRef d,CFStringRef k,CFTypeRef v){ if(v) CFDictionarySetValue(d,k,v); }
static CFStringRef S(const char*s){ return CFStringCreateWithCString(NULL,s,kCFStringEncodingUTF8); }
static CFDataRef Data(const char*s){ return CFDataCreate(NULL,(const uint8_t*)s,strlen(s)); }
static CFNumberRef Num(long v){ return CFNumberCreate(NULL,kCFNumberLongType,&v); }
static void rel(CFTypeRef r){ if(r) CFRelease(r); }

static void cstr(CFTypeRef v,char*buf,size_t n){
 buf[0]=0; if(!v) return;
 if(CFGetTypeID(v)==CFStringGetTypeID()) CFStringGetCString(v,buf,n,kCFStringEncodingUTF8);
}
static int printable(const unsigned char*p,CFIndex n){ if(!n) return 1; for(CFIndex i=0;i<n;i++){ if(p[i]<32||p[i]>126) return 0; } return 1; }
static const char* reftype(CFTypeRef v){
 if(!v) return "NULL";
 CFTypeID t=CFGetTypeID(v);
 if(t==CFStringGetTypeID()) return "str";
 if(t==CFDataGetTypeID()) return "data";
 if(t==CFDictionaryGetTypeID()) return "dict";
 if(t==CFArrayGetTypeID()) return "array";
 if(t==CFNumberGetTypeID()) return "num";
 if(t==CFBooleanGetTypeID()) return "bool";
 if(t==CFDateGetTypeID()) return "date";
 if(t==SecKeyGetTypeID()) return "SecKey";
 if(t==SecCertificateGetTypeID()) return "SecCertificate";
 if(t==SecIdentityGetTypeID()) return "SecIdentity";
 if(t==SecKeychainItemGetTypeID()) return "SecKeychainItem";
 return "otherref";
}
static void valrepr(CFTypeRef v,char*buf,size_t n){
 buf[0]=0; if(!v){ snprintf(buf,n,"(absent)"); return; }
 CFTypeID t=CFGetTypeID(v);
 if(t==CFStringGetTypeID()){ char b[128]; cstr(v,b,sizeof b); snprintf(buf,n,"str:%s",b); }
 else if(t==CFDataGetTypeID()){ CFIndex l=CFDataGetLength(v); const unsigned char*p=CFDataGetBytePtr(v);
   if(printable(p,l)&&l<=64){ char b[80]={0}; memcpy(b,p,l<79?l:79); snprintf(buf,n,"data:\"%s\"",b); }
   else snprintf(buf,n,"data(len=%ld,%02x%02x%02x%02x)",(long)l,l>0?p[0]:0,l>1?p[1]:0,l>2?p[2]:0,l>3?p[3]:0); }
 else if(t==CFNumberGetTypeID()){ long long x=0; CFNumberGetValue(v,kCFNumberLongLongType,&x); snprintf(buf,n,"num:%lld",x); }
 else if(t==CFBooleanGetTypeID()) snprintf(buf,n,"bool:%s",CFBooleanGetValue(v)?"true":"false");
 else if(t==CFDateGetTypeID()) snprintf(buf,n,"date:present");
 else if(t==CFArrayGetTypeID()) snprintf(buf,n,"array(%ld)",(long)CFArrayGetCount(v));
 else if(t==CFDictionaryGetTypeID()) snprintf(buf,n,"dict(%ld)",(long)CFDictionaryGetCount(v));
 else snprintf(buf,n,"ref:%s",reftype(v));
}
static void printres(const char*name,OSStatus st,CFTypeRef r){
 char b[256]; valrepr(r,b,sizeof b);
 printf("%s st=%d res=%s\n",name,(int)st,b);
}
static void printattrs(const char*name,CFDictionaryRef d,const CFStringRef*keys,int nk){
 if(!d||CFGetTypeID(d)!=CFDictionaryGetTypeID()){ printf("%s attrs=NOTDICT(%s)\n",name,reftype(d)); return; }
 printf("%s attrs(count=%ld):",(const char*)name,(long)CFDictionaryGetCount(d));
 for(int i=0;i<nk;i++){ char kb[24]={0},vb[256]; CFStringGetCString(keys[i],kb,sizeof kb,kCFStringEncodingUTF8);
   valrepr(CFDictionaryGetValue(d,keys[i]),vb,sizeof vb); printf(" %s=%s",kb,vb); }
 printf("\n");
}
static int has(CFStringRef name){ void*p=dlsym(RTLD_DEFAULT,name); printf("sym %s=%d\n",name,p!=NULL); return p!=NULL; }

static void qdel(CFStringRef cls,CFStringRef k1,CFTypeRef v1,CFStringRef k2,CFTypeRef v2){
 CFMutableDictionaryRef q=D(); put(q,kSecClass,cls); if(k1)put(q,k1,v1); if(k2)put(q,k2,v2);
 SecItemDelete(q); CFRelease(q);
}
static void cleanup_all(void){
 qdel(kSecClassGenericPassword,kSecAttrAccount,S("a1"),NULL,NULL);
 qdel(kSecClassGenericPassword,kSecAttrService,S("B30svc1"),NULL,NULL);
 qdel(kSecClassGenericPassword,kSecAttrService,S("B30multi"),NULL,NULL);
 qdel(kSecClassGenericPassword,kSecAttrService,S("B30upd"),NULL,NULL);
 qdel(kSecClassInternetPassword,kSecAttrServer,S("example.test"),NULL,NULL);
 CFMutableDictionaryRef q=D(); put(q,kSecClass,kSecClassKey); put(q,kSecAttrApplicationTag,Data("B30tag1")); SecItemDelete(q); CFRelease(q);
 q=D(); put(q,kSecClass,kSecClassIdentity); put(q,kSecAttrApplicationTag,Data("B30tag1")); SecItemDelete(q); CFRelease(q);
 q=D(); put(q,kSecClass,kSecClassCertificate); SecKeychainItemRef dummy=NULL;(void)dummy;
 CFDataRef sub=SecCertificateCopyNormalizedSubjectSequence(SecCertificateCreateWithData(NULL,CFDataCreate(NULL,b28cert_leaf,b28cert_leaf_len)));
 if(sub){ put(q,kSecAttrSubject,sub); rel(sub); SecItemDelete(q); }
 CFRelease(q);
}

static void sec_params(void){
 printf("== params ==\n");
 CFTypeRef r=(CFTypeRef)(uintptr_t)0x1234;
 OSStatus st;
 st=SecItemAdd(NULL,&r); printf("addNULL st=%d resUntouched=%d\n",(int)st,r==(CFTypeRef)(uintptr_t)0x1234);
 st=SecItemAdd(NULL,NULL); printf("addNULLres st=%d\n",(int)st);
 st=SecItemCopyMatching(NULL,&r); printf("copyNULL st=%d resUntouched=%d\n",(int)st,r==(CFTypeRef)(uintptr_t)0x1234);
 st=SecItemCopyMatching(NULL,NULL); printf("copyNULLres st=%d\n",(int)st);
 printf("delNULL st=%d\n",(int)SecItemDelete(NULL));
 printf("updNULL st=%d\n",(int)SecItemUpdate(NULL,NULL));
 CFMutableDictionaryRef e=D();
 st=SecItemAdd(e,&r); printf("addEmpty st=%d\n",(int)st);
 st=SecItemCopyMatching(e,&r); printf("copyEmpty st=%d\n",(int)st);
 printf("delEmpty st=%d updEmpty st=%d\n",(int)SecItemDelete(e),(int)SecItemUpdate(e,e));
 put(e,kSecClass,S("bogus1"));
 printf("addBogusClass st=%d copyBogus st=%d delBogus st=%d\n",(int)SecItemAdd(e,&r),(int)SecItemCopyMatching(e,&r),(int)SecItemDelete(e));
 CFRelease(e);
 /* non-dict query: host crashes in SecItemCategorizeQuery (2026-12-14), skip shape */
 /* wrong types */
 CFMutableDictionaryRef q=D(); put(q,kSecClass,kSecClassGenericPassword); put(q,kSecAttrAccount,Num(101)); put(q,kSecAttrService,S("B30svc1")); put(q,kSecValueData,Data("x"));
 printf("addAcctNum st=%d\n",(int)SecItemAdd(q,&r)); CFRelease(q);
 q=D(); put(q,kSecClass,kSecClassGenericPassword); put(q,kSecAttrAccount,S("a1")); put(q,kSecAttrService,S("B30svc1")); put(q,kSecValueData,S("strdata"));
 printf("addDataStr st=%d\n",(int)SecItemAdd(q,&r)); CFRelease(q);
 q=D(); put(q,kSecClass,kSecClassGenericPassword); put(q,kSecAttrAccount,S("a1")); put(q,kSecValueData,Data("x"));
 printf("addGenpNoService st=%d\n",(int)SecItemAdd(q,&r));
 CFDictionarySetValue(q,kSecAttrService,S("B30svc1")); CFDictionarySetValue(q,kSecValueData,Data("x"));
 printf("delGenpNoSvcItem st=%d\n",(int)SecItemDelete(q)); CFRelease(q);
 q=D(); put(q,kSecClass,kSecClassGenericPassword); put(q,kSecValueData,Data("x"));
 printf("addGenpNoSvcAcct st=%d\n",(int)SecItemAdd(q,&r)); CFRelease(q);
 q=D(); put(q,kSecClass,kSecClassGenericPassword); put(q,kSecAttrAccount,S("a1")); put(q,kSecAttrService,S("B30svc1")); put(q,kSecValueData,Data("x")); put(q,kSecAttrAccessible,S("bogusacc"));
 printf("addBadAccessible st=%d\n",(int)SecItemAdd(q,&r)); CFRelease(q);
 q=D(); put(q,kSecClass,kSecClassGenericPassword); put(q,kSecAttrAccount,S("a1")); put(q,kSecAttrService,S("B30svc1")); put(q,kSecValueData,Data("x")); put(q,kSecAttrApplicationTag,Data("t"));
 printf("addGenpBogusAttr st=%d delGenpBogusAttr st=%d\n",(int)SecItemAdd(q,&r),(int)SecItemDelete(q)); CFRelease(q);
 q=D(); put(q,kSecClass,kSecClassGenericPassword); put(q,kSecAttrAccount,S("a1")); put(q,kSecAttrService,S("B30svc1")); put(q,kSecValueData,Data("x")); put(q,S("boguskey1"),S("v"));
 printf("addUnknownAttr st=%d\n",(int)SecItemAdd(q,&r)); CFRelease(q);
 q=D(); put(q,kSecClass,kSecClassGenericPassword); put(q,kSecAttrAccount,S("a1")); put(q,kSecAttrService,S("B30svc1")); put(q,kSecValueData,Data("x")); put(q,kSecReturnData,kCFBooleanTrue);
 printf("copyQueryWithValueData setupadd st=%d\n",(int)SecItemAdd(q,&r)); rel(r); r=NULL;
 st=SecItemCopyMatching(q,&r); printf("copyQueryWithValueData st=%d res=%s\n",(int)st,reftype(r));
 printf("updQueryWithValueData st=%d\n",(int)SecItemUpdate(q,q));
 printf("delCleanGenp st=%d\n",(int)SecItemDelete(q)); CFRelease(q);
 /* update validations on existing item */
 q=D(); put(q,kSecClass,kSecClassGenericPassword); put(q,kSecAttrAccount,S("u1")); put(q,kSecAttrService,S("B30upd")); put(q,kSecValueData,Data("v1"));
 printf("updSuiteAdd st=%d\n",(int)SecItemAdd(q,&r)); rel(r); r=NULL; CFRelease(q);
 q=D(); put(q,kSecClass,kSecClassGenericPassword); put(q,kSecAttrAccount,S("u1")); put(q,kSecAttrService,S("B30upd"));
 CFMutableDictionaryRef ch=D();
 printf("updEmptyDict st=%d\n",(int)SecItemUpdate(q,ch));
 put(ch,kSecClass,kSecClassInternetPassword); printf("updChangeClass st=%d\n",(int)SecItemUpdate(q,ch)); CFRelease(ch);
 ch=D(); put(ch,kSecValueData,S("bogus")); printf("updDataStr st=%d\n",(int)SecItemUpdate(q,ch)); CFRelease(ch);
 ch=D(); put(ch,kSecAttrApplicationTag,Data("t")); printf("updBogusAttr st=%d\n",(int)SecItemUpdate(q,ch)); CFRelease(ch);
 ch=D(); put(ch,kSecAttrLabel,S("newlbl")); printf("updLabelOk st=%d\n",(int)SecItemUpdate(q,ch)); CFRelease(ch);
 printf("updSuiteDel st=%d\n",(int)SecItemDelete(q)); CFRelease(q);
 /* copy NULL result with valid query */
 q=D(); put(q,kSecClass,kSecClassGenericPassword); put(q,kSecAttrAccount,S("zz")); put(q,kSecAttrService,S("B30svc1"));
 printf("copyNULLResultValidQuery st=%d\n",(int)SecItemCopyMatching(q,NULL)); CFRelease(q);
}

static CFMutableDictionaryRef genq(const char*acct){ CFMutableDictionaryRef q=D(); put(q,kSecClass,kSecClassGenericPassword); put(q,kSecAttrService,S("B30svc1")); put(q,kSecAttrAccount,S(acct)); return q; }

static void sec_genp(void){
 printf("== genp ==\n");
 qdel(kSecClassGenericPassword,kSecAttrService,S("B30svc1"),NULL,NULL);
 CFMutableDictionaryRef a=genq("acct1");
 put(a,kSecValueData,Data("secret1")); put(a,kSecAttrLabel,S("mylabel")); put(a,kSecAttrDescription,S("mydesc")); put(a,kSecAttrComment,S("mycomment"));
 put(a,kSecAttrAccessible,kSecAttrAccessibleWhenUnlocked);
 CFTypeRef r=NULL; OSStatus st=SecItemAdd(a,&r); printres("genp.addDefaultRes",st,r); rel(r);
 st=SecItemAdd(a,NULL); printf("genp.addDup st=%d\n",(int)st);
 /* data only */
 CFMutableDictionaryRef q=genq("acct1"); put(q,kSecReturnData,kCFBooleanTrue); r=NULL; st=SecItemCopyMatching(q,&r); printres("genp.copyData",st,r); rel(r); CFRelease(q);
 /* attrs only */
 q=genq("acct1"); put(q,kSecReturnAttributes,kCFBooleanTrue); r=NULL; st=SecItemCopyMatching(q,&r);
 static const CFStringRef ak[]={NULL};
 (void)ak;
 const CFStringRef keys[]={kSecClass,kSecAttrAccount,kSecAttrService,kSecAttrLabel,kSecAttrDescription,kSecAttrComment,kSecAttrAccessible,kSecAttrCreationDate,kSecAttrModificationDate,kSecAttrGeneric,kSecAttrType,kSecAttrCreator,kSecAttrIsInvisible,kSecAttrIsNegative,kSecAttrSynchronizable,kSecAttrAccessGroup};
 if(r&&CFGetTypeID(r)==CFDictionaryGetTypeID()) printattrs("genp.copyAttrs",r,keys,16); else printres("genp.copyAttrs",st,r);
 if(r&&CFGetTypeID(r)==CFDictionaryGetTypeID()) printf("genp.copyAttrs hasVData=%d hasVRef=%d hasVPersist=%d\n",CFDictionaryContainsKey(r,kSecValueData)!=0,CFDictionaryContainsKey(r,kSecValueRef)!=0,CFDictionaryContainsKey(r,kSecValuePersistentRef)!=0);
 rel(r); CFRelease(q);
 /* ref only */
 q=genq("acct1"); put(q,kSecReturnRef,kCFBooleanTrue); r=NULL; st=SecItemCopyMatching(q,&r); printres("genp.copyRef",st,r); rel(r); CFRelease(q);
 /* persistent ref only */
 q=genq("acct1"); put(q,kSecReturnPersistentRef,kCFBooleanTrue); r=NULL; st=SecItemCopyMatching(q,&r);
 printf("genp.copyPersist st=%d resType=%s len=%ld\n",(int)st,reftype(r),r&&CFGetTypeID(r)==CFDataGetTypeID()?(long)CFDataGetLength(r):-1L);
 CFTypeRef pref=r?CFRetain(r):NULL; rel(r); CFRelease(q);
 /* lookup by persistent ref (no class) */
 CFMutableDictionaryRef pq=D(); if(pref)put(pq,kSecValuePersistentRef,pref); put(pq,kSecReturnData,kCFBooleanTrue);
 r=NULL; st=SecItemCopyMatching(pq,&r); printres("genp.byPersistRef",st,r); rel(r); CFRelease(pq);
 /* lookup via kSecMatchItemList with persistent ref data */
 q=genq("acct1"); put(q,kSecReturnData,kCFBooleanTrue);
 if(pref){ CFTypeRef arrv[]={pref}; CFArrayRef la=CFArrayCreate(NULL,arrv,1,NULL); put(q,kSecMatchItemList,la); rel(la); }
 r=NULL; st=SecItemCopyMatching(q,&r); printres("genp.byMatchItemListPersist",st,r); rel(r); CFRelease(q);
 rel(pref);
 /* all four return types */
 q=genq("acct1"); put(q,kSecReturnData,kCFBooleanTrue); put(q,kSecReturnAttributes,kCFBooleanTrue); put(q,kSecReturnRef,kCFBooleanTrue); put(q,kSecReturnPersistentRef,kCFBooleanTrue);
 r=NULL; st=SecItemCopyMatching(q,&r);
 if(r&&CFGetTypeID(r)==CFDictionaryGetTypeID()){
   char b1[128],b2[128],b3[128],b4[128],b5[128];
   valrepr(CFDictionaryGetValue(r,kSecValueData),b1,sizeof b1); valrepr(CFDictionaryGetValue(r,kSecValueRef),b2,sizeof b2);
   valrepr(CFDictionaryGetValue(r,kSecValuePersistentRef),b3,sizeof b3); valrepr(CFDictionaryGetValue(r,kSecAttrLabel),b4,sizeof b4);
   valrepr(CFDictionaryGetValue(r,kSecReturnData),b5,sizeof b5);
   printf("genp.copyAll4 st=%d dict vData=%s vRef=%s vPersistType=%s labl=%s rDataKey=%s\n",(int)st,b1,b2,reftype(CFDictionaryGetValue(r,kSecValuePersistentRef)),b4,b5);
 } else printres("genp.copyAll4",st,r);
 rel(r); CFRelease(q);
 /* data+attrs (2 types) */
 q=genq("acct1"); put(q,kSecReturnData,kCFBooleanTrue); put(q,kSecReturnAttributes,kCFBooleanTrue); r=NULL; st=SecItemCopyMatching(q,&r);
 if(r&&CFGetTypeID(r)==CFDictionaryGetTypeID()) printf("genp.copyDataAttrs st=%d vData=%s hasVRef=%d\n",(int)st,({char b[64];valrepr(CFDictionaryGetValue(r,kSecValueData),b,sizeof b);strdup(b);}),CFDictionaryContainsKey(r,kSecValueRef)!=0);
 else printres("genp.copyDataAttrs",st,r);
 rel(r); CFRelease(q);
 /* no return flags */
 q=genq("acct1"); r=(CFTypeRef)(uintptr_t)0x1234; st=SecItemCopyMatching(q,&r); printf("genp.copyNoFlags st=%d res=%s untouched=%d\n",(int)st,reftype(r),r==(CFTypeRef)(uintptr_t)0x1234);
 if(r&&(CFGetTypeID(r)==CFStringGetTypeID()||CFGetTypeID(r)==CFDataGetTypeID()||CFGetTypeID(r)==CFDictionaryGetTypeID()||CFGetTypeID(r)==CFArrayGetTypeID())) rel(r);
 CFRelease(q);
 /* not found */
 q=genq("nosuchacct"); put(q,kSecReturnData,kCFBooleanTrue); r=(CFTypeRef)(uintptr_t)0x1234; st=SecItemCopyMatching(q,&r);
 printf("genp.copyNotFound st=%d resIsNull=%d untouched=%d\n",(int)st,r==NULL,r==(CFTypeRef)(uintptr_t)0x1234); CFRelease(q);
 /* update data */
 q=genq("acct1"); CFMutableDictionaryRef ch=D(); put(ch,kSecValueData,Data("secret2")); put(ch,kSecAttrLabel,S("newlabel"));
 printf("genp.updateData st=%d\n",(int)SecItemUpdate(q,ch)); CFRelease(ch);
 put(q,kSecReturnData,kCFBooleanTrue); put(q,kSecReturnAttributes,kCFBooleanTrue); r=NULL; st=SecItemCopyMatching(q,&r);
 if(r&&CFGetTypeID(r)==CFDictionaryGetTypeID()){ char b[128]; valrepr(CFDictionaryGetValue(r,kSecValueData),b,sizeof b); char b2[128]; valrepr(CFDictionaryGetValue(r,kSecAttrLabel),b2,sizeof b2); printf("genp.afterUpdate st=%d vData=%s labl=%s\n",(int)st,b,b2);} else printres("genp.afterUpdate",st,r);
 rel(r); CFRelease(q);
 /* update not found */
 q=genq("ghostacct"); ch=D(); put(ch,kSecValueData,Data("z")); printf("genp.updateNotFound st=%d\n",(int)SecItemUpdate(q,ch)); CFRelease(ch); CFRelease(q);
 /* add return-attrs shape on acct2 */
 a=genq("acct2"); put(a,kSecValueData,Data("s2")); put(a,kSecReturnAttributes,kCFBooleanTrue); r=NULL; st=SecItemAdd(a,&r);
 if(r&&CFGetTypeID(r)==CFDictionaryGetTypeID()){ const CFStringRef keys2[]={kSecAttrLabel,kSecAttrAccount}; printattrs("genp.addAttrsRes",r,keys2,2); printf("genp.addAttrsRes hasVData=%d\n",CFDictionaryContainsKey(r,kSecValueData)!=0);} else printres("genp.addAttrsRes",st,r);
 rel(r); CFRelease(a);
 /* delete */
 q=genq("acct1"); printf("genp.delete1 st=%d deleteAgain st=%d\n",(int)SecItemDelete(q),(int)SecItemDelete(q)); CFRelease(q);
 qdel(kSecClassGenericPassword,kSecAttrService,S("B30svc1"),NULL,NULL);
}

static void addgenp(const char*svc,const char*acct,const char*data){
 CFMutableDictionaryRef a=D(); put(a,kSecClass,kSecClassGenericPassword); put(a,kSecAttrService,S(svc)); put(a,kSecAttrAccount,S(acct)); put(a,kSecValueData,Data(data));
 SecItemAdd(a,NULL); CFRelease(a);
}
static void sec_multi(void){
 printf("== multi ==\n");
 qdel(kSecClassGenericPassword,kSecAttrService,S("B30multi"),NULL,NULL);
 addgenp("B30multi","m-c","dc"); addgenp("B30multi","m-a","da"); addgenp("B30multi","m-b","db");
 CFMutableDictionaryRef q=D(); put(q,kSecClass,kSecClassGenericPassword); put(q,kSecAttrService,S("B30multi")); put(q,kSecReturnAttributes,kCFBooleanTrue); put(q,kSecMatchLimit,kSecMatchLimitAll);
 CFTypeRef r=NULL; OSStatus st=SecItemCopyMatching(q,&r);
 if(r&&CFGetTypeID(r)==CFArrayGetTypeID()){
   printf("multi.all st=%d count=%ld accounts=",(int)st,(long)CFArrayGetCount(r));
   char accts[8][64]; int n=0;
   for(CFIndex i=0;i<CFArrayGetCount(r)&&n<8;i++){ CFTypeRef it=CFArrayGetValueAtIndex(r,i); if(it&&CFGetTypeID(it)==CFDictionaryGetTypeID()){ const void*v=CFDictionaryGetValue(it,kSecAttrAccount); if(v) cstr(v,accts[n++],64);} }
   for(int i=0;i<n;i++)for(int j=i+1;j<n;j++)if(strcmp(accts[i],accts[j])>0){char t[64];strcpy(t,accts[i]);strcpy(accts[i],accts[j]);strcpy(accts[j],t);}
   for(int i=0;i<n;i++) printf("%s%s",i?",":"",accts[i]);
   printf("\n");
 } else printres("multi.all",st,r);
 rel(r); CFRelease(q);
 /* numeric limit 2 */
 q=D(); put(q,kSecClass,kSecClassGenericPassword); put(q,kSecAttrService,S("B30multi")); put(q,kSecReturnData,kCFBooleanTrue); CFNumberRef two=Num(2); put(q,kSecMatchLimit,two); rel(two);
 r=NULL; st=SecItemCopyMatching(q,&r);
 printf("multi.limitNum2 st=%d resType=%s count=%ld\n",(int)st,reftype(r),r&&CFGetTypeID(r)==CFArrayGetTypeID()?(long)CFArrayGetCount(r):-1L); rel(r); CFRelease(q);
 /* limit one explicit */
 q=D(); put(q,kSecClass,kSecClassGenericPassword); put(q,kSecAttrService,S("B30multi")); put(q,kSecReturnData,kCFBooleanTrue); put(q,kSecMatchLimit,kSecMatchLimitOne);
 r=NULL; st=SecItemCopyMatching(q,&r); printres("multi.limitOne",st,r); rel(r); CFRelease(q);
 /* limitAll with no return flags: Apple returns empty array */
 q=D(); put(q,kSecClass,kSecClassGenericPassword); put(q,kSecAttrService,S("B30multi")); put(q,kSecMatchLimit,kSecMatchLimitAll);
 r=NULL; st=SecItemCopyMatching(q,&r); printf("multi.limitAllNoFlags st=%d resType=%s count=%ld\n",(int)st,reftype(r),r&&CFGetTypeID(r)==CFArrayGetTypeID()?(long)CFArrayGetCount(r):-1L); rel(r); CFRelease(q);
 /* query by account only + class (within all services) */
 q=D(); put(q,kSecClass,kSecClassGenericPassword); put(q,kSecAttrAccount,S("m-a")); put(q,kSecReturnData,kCFBooleanTrue); r=NULL; st=SecItemCopyMatching(q,&r); printres("multi.byAccountOnly",st,r); rel(r); CFRelease(q);
 /* query by label default (=service) */
 q=D(); put(q,kSecClass,kSecClassGenericPassword); put(q,kSecAttrLabel,S("B30multi")); put(q,kSecMatchLimit,kSecMatchLimitAll); put(q,kSecReturnAttributes,kCFBooleanTrue);
 r=NULL; st=SecItemCopyMatching(q,&r); printf("multi.byLabel st=%d count=%ld\n",(int)st,r&&CFGetTypeID(r)==CFArrayGetTypeID()?(long)CFArrayGetCount(r):-1L); rel(r); CFRelease(q);
 /* update causing duplicate: change m-c account to m-a -> -25299, original intact */
 q=D(); put(q,kSecClass,kSecClassGenericPassword); put(q,kSecAttrService,S("B30multi")); put(q,kSecAttrAccount,S("m-c"));
 CFMutableDictionaryRef ch=D(); put(ch,kSecAttrAccount,S("m-a"));
 printf("multi.updateDup st=%d\n",(int)SecItemUpdate(q,ch)); CFRelease(ch); CFRelease(q);
 q=D(); put(q,kSecClass,kSecClassGenericPassword); put(q,kSecAttrService,S("B30multi")); put(q,kSecAttrAccount,S("m-c")); put(q,kSecReturnData,kCFBooleanTrue);
 r=NULL; st=SecItemCopyMatching(q,&r); printres("multi.afterUpdDupIntact",st,r); rel(r); CFRelease(q);
 /* delete by service only deletes all 3 */
 q=D(); put(q,kSecClass,kSecClassGenericPassword); put(q,kSecAttrService,S("B30multi")); printf("multi.deleteByService st=%d\n",(int)SecItemDelete(q)); CFRelease(q);
 q=D(); put(q,kSecClass,kSecClassGenericPassword); put(q,kSecAttrService,S("B30multi")); put(q,kSecReturnData,kCFBooleanTrue); r=NULL; st=SecItemCopyMatching(q,&r); printf("multi.afterDeleteAll st=%d\n",(int)st); CFRelease(q);
 /* synchronizable semantics */
 CFMutableDictionaryRef a=D(); put(a,kSecClass,kSecClassGenericPassword); put(a,kSecAttrService,S("B30svc1")); put(a,kSecAttrAccount,S("syncacct")); put(a,kSecValueData,Data("sv")); put(a,kSecAttrSynchronizable,kCFBooleanTrue);
 printf("sync.addTrue st=%d\n",(int)SecItemAdd(a,NULL)); CFRelease(a);
 addgenp("B30svc1","nosyncacct","nv");
 struct { const char*name; CFTypeRef syncv; } cases[3]={{NULL,NULL}};
 (void)cases;
 q=D(); put(q,kSecClass,kSecClassGenericPassword); put(q,kSecAttrService,S("B30svc1")); put(q,kSecAttrAccount,S("syncacct")); put(q,kSecReturnData,kCFBooleanTrue); put(q,kSecAttrSynchronizable,kCFBooleanFalse);
 r=NULL; st=SecItemCopyMatching(q,&r); printres("sync.queryFalseOnTrueItem",st,r); rel(r); CFRelease(q);
 q=D(); put(q,kSecClass,kSecClassGenericPassword); put(q,kSecAttrService,S("B30svc1")); put(q,kSecAttrAccount,S("syncacct")); put(q,kSecReturnData,kCFBooleanTrue); put(q,kSecAttrSynchronizable,kCFBooleanTrue);
 r=NULL; st=SecItemCopyMatching(q,&r); printres("sync.queryTrueOnTrueItem",st,r); rel(r); CFRelease(q);
 q=D(); put(q,kSecClass,kSecClassGenericPassword); put(q,kSecAttrService,S("B30svc1")); put(q,kSecAttrAccount,S("syncacct")); put(q,kSecReturnData,kCFBooleanTrue); put(q,kSecAttrSynchronizable,kSecAttrSynchronizableAny);
 r=NULL; st=SecItemCopyMatching(q,&r); printres("sync.queryAnyOnTrueItem",st,r); rel(r); CFRelease(q);
 q=D(); put(q,kSecClass,kSecClassGenericPassword); put(q,kSecAttrService,S("B30svc1")); put(q,kSecAttrAccount,S("nosyncacct")); put(q,kSecReturnData,kCFBooleanTrue); put(q,kSecAttrSynchronizable,kCFBooleanTrue);
 r=NULL; st=SecItemCopyMatching(q,&r); printres("sync.queryTrueOnFalseItem",st,r); rel(r); CFRelease(q);
 q=D(); put(q,kSecClass,kSecClassGenericPassword); put(q,kSecAttrService,S("B30svc1")); put(q,kSecAttrAccount,S("nosyncacct")); put(q,kSecReturnData,kCFBooleanTrue); put(q,kSecAttrSynchronizable,kSecAttrSynchronizableAny);
 r=NULL; st=SecItemCopyMatching(q,&r); printres("sync.queryAnyOnFalseItem",st,r); rel(r); CFRelease(q);
 qdel(kSecClassGenericPassword,kSecAttrService,S("B30svc1"),NULL,NULL);
}

static void sec_inet(void){
 printf("== inet ==\n");
 qdel(kSecClassInternetPassword,kSecAttrServer,S("example.test"),NULL,NULL);
 CFMutableDictionaryRef a=D(); put(a,kSecClass,kSecClassInternetPassword); put(a,kSecAttrServer,S("example.test")); put(a,kSecAttrAccount,S("user1"));
 put(a,kSecAttrProtocol,kSecAttrProtocolHTTPS); CFNumberRef p443=Num(443); put(a,kSecAttrPort,p443); rel(p443);
 put(a,kSecAttrPath,S("/login")); put(a,kSecAttrAuthenticationType,kSecAttrAuthenticationTypeDefault); put(a,kSecAttrSecurityDomain,S("dom1"));
 put(a,kSecValueData,Data("inetpw")); put(a,kSecAttrLabel,S("inetlabel"));
 CFTypeRef r=NULL; OSStatus st=SecItemAdd(a,&r); printres("inet.add",st,r); rel(r);
 printf("inet.addDup st=%d\n",(int)SecItemAdd(a,NULL));
 CFMutableDictionaryRef q=D(); put(q,kSecClass,kSecClassInternetPassword); put(q,kSecAttrServer,S("example.test")); put(q,kSecAttrAccount,S("user1")); put(q,kSecReturnAttributes,kCFBooleanTrue); put(q,kSecReturnData,kCFBooleanTrue);
 r=NULL; st=SecItemCopyMatching(q,&r);
 const CFStringRef keys[]={kSecClass,kSecAttrServer,kSecAttrAccount,kSecAttrProtocol,kSecAttrPort,kSecAttrPath,kSecAttrAuthenticationType,kSecAttrSecurityDomain,kSecAttrLabel,kSecAttrCreationDate,kSecAttrSynchronizable};
 if(r&&CFGetTypeID(r)==CFDictionaryGetTypeID()){ printattrs("inet.copy",r,keys,11); char b[128]; valrepr(CFDictionaryGetValue(r,kSecValueData),b,sizeof b); printf("inet.copy vData=%s\n",b); } else printres("inet.copy",st,r);
 rel(r); CFRelease(q);
 /* minimal inet: server+account+data only, check default path/auth/port presence */
 qdel(kSecClassInternetPassword,kSecAttrServer,S("example.test"),kSecAttrAccount,S("user1"));
 a=D(); put(a,kSecClass,kSecClassInternetPassword); put(a,kSecAttrServer,S("example.test")); put(a,kSecAttrAccount,S("user2")); put(a,kSecValueData,Data("pw2"));
 printf("inet.addMinimal st=%d\n",(int)SecItemAdd(a,NULL)); CFRelease(a);
 q=D(); put(q,kSecClass,kSecClassInternetPassword); put(q,kSecAttrServer,S("example.test")); put(q,kSecAttrAccount,S("user2")); put(q,kSecReturnAttributes,kCFBooleanTrue);
 r=NULL; st=SecItemCopyMatching(q,&r); if(r&&CFGetTypeID(r)==CFDictionaryGetTypeID()) printattrs("inet.minimalAttrs",r,keys,11); else printres("inet.minimalAttrs",st,r); rel(r); CFRelease(q);
 /* inet without server */
 a=D(); put(a,kSecClass,kSecClassInternetPassword); put(a,kSecAttrAccount,S("u")); put(a,kSecValueData,Data("x")); printf("inet.addNoServer st=%d\n",(int)SecItemAdd(a,NULL)); CFRelease(a);
 /* update port */
 q=D(); put(q,kSecClass,kSecClassInternetPassword); put(q,kSecAttrServer,S("example.test")); put(q,kSecAttrAccount,S("user2"));
 CFMutableDictionaryRef ch=D(); CFNumberRef p8443=Num(8443); put(ch,kSecAttrPort,p8443); rel(p8443);
 printf("inet.updatePort st=%d\n",(int)SecItemUpdate(q,ch)); CFRelease(ch);
 put(q,kSecReturnData,kCFBooleanTrue); r=NULL; st=SecItemCopyMatching(q,&r); printres("inet.afterPortUpdate(foundByOldPortAbsentQuery)",st,r); rel(r); CFRelease(q);
 qdel(kSecClassInternetPassword,kSecAttrServer,S("example.test"),NULL,NULL);
}

static SecCertificateRef leafcert(void){ CFDataRef d=CFDataCreate(NULL,b28cert_leaf,b28cert_leaf_len); SecCertificateRef c=SecCertificateCreateWithData(NULL,d); rel(d); return c; }
static void sec_cert(void){
 printf("== cert ==\n");
 qdel(kSecClassInternetPassword,kSecAttrServer,S("example.test"),NULL,NULL);
 SecCertificateRef cert=leafcert();
 printf("cert.createRef=%d\n",cert!=NULL);
 CFDataRef der=cert?SecCertificateCopyData(cert):NULL;
 if(der){ CFMutableDictionaryRef q=D(); put(q,kSecClass,kSecClassCertificate); put(q,kSecAttrSubject,SecCertificateCopyNormalizedSubjectSequence(cert)); SecItemDelete(q); CFRelease(q); }
 CFMutableDictionaryRef a=D(); put(a,kSecClass,kSecClassCertificate); if(cert)put(a,kSecValueRef,cert);
 CFTypeRef r=NULL; OSStatus st=SecItemAdd(a,&r); printres("cert.addByRefDefaultRes",st,r); rel(r);
 printf("cert.addDupByRef st=%d\n",(int)SecItemAdd(a,NULL));
 /* attrs+data */
 CFMutableDictionaryRef q=D(); put(q,kSecClass,kSecClassCertificate); if(der)put(q,kSecValueData,der); /* wrong-key query? no: use subject query instead below */
 CFRelease(q);
 q=D(); put(q,kSecClass,kSecClassCertificate); if(cert){ CFDataRef subj=SecCertificateCopyNormalizedSubjectSequence(cert); put(q,kSecAttrSubject,subj); rel(subj);} put(q,kSecReturnAttributes,kCFBooleanTrue); put(q,kSecReturnData,kCFBooleanTrue);
 r=NULL; st=SecItemCopyMatching(q,&r);
 const CFStringRef keys[]={kSecClass,kSecAttrLabel,kSecAttrSubject,kSecAttrIssuer,kSecAttrSerialNumber,kSecAttrSubjectKeyID,kSecAttrPublicKeyHash,kSecAttrCertificateType,kSecAttrCertificateEncoding,kSecAttrCreationDate};
 if(r&&CFGetTypeID(r)==CFDictionaryGetTypeID()){
   printattrs("cert.copyAttrs",r,keys,10);
   printf("cert.copyAttrs vDataEqDer=%d count=%ld\n",(der&&CFEqual(CFDictionaryGetValue(r,kSecValueData),der))?1:0,(long)CFDictionaryGetCount(r));
   CFTypeRef sl=CFDictionaryGetValue(r,kSecAttrSerialNumber);
   if(sl&&CFGetTypeID(sl)==CFDataGetTypeID()){ const unsigned char*p=CFDataGetBytePtr(sl); printf("cert.serialHex="); for(CFIndex i=0;i<CFDataGetLength(sl)&&i<20;i++)printf("%02x",p[i]); printf("\n"); }
   CFTypeRef pk=CFDictionaryGetValue(r,kSecAttrPublicKeyHash);
   if(pk&&CFGetTypeID(pk)==CFDataGetTypeID()){ const unsigned char*p=CFDataGetBytePtr(pk); printf("cert.pkhh="); for(CFIndex i=0;i<CFDataGetLength(pk);i++)printf("%02x",p[i]); printf("\n"); }
 } else printres("cert.copyAttrs",st,r);
 rel(r); CFRelease(q);
 /* ref */
 q=D(); put(q,kSecClass,kSecClassCertificate); if(cert){ CFDataRef subj=SecCertificateCopyNormalizedSubjectSequence(cert); put(q,kSecAttrSubject,subj); rel(subj);} put(q,kSecReturnRef,kCFBooleanTrue);
 r=NULL; st=SecItemCopyMatching(q,&r); printres("cert.copyRef",st,r);
 if(r&&cert&&CFGetTypeID(r)==SecCertificateGetTypeID()){ CFDataRef d2=SecCertificateCopyData(r); printf("cert.copyRef dataEq=%d\n",(d2&&der&&CFEqual(d2,der))?1:0); rel(d2);}
 rel(r); CFRelease(q);
 /* data only */
 q=D(); put(q,kSecClass,kSecClassCertificate); if(cert){ CFDataRef subj=SecCertificateCopyNormalizedSubjectSequence(cert); put(q,kSecAttrSubject,subj); rel(subj);} put(q,kSecReturnData,kCFBooleanTrue);
 r=NULL; st=SecItemCopyMatching(q,&r); printf("cert.copyData st=%d eqDer=%d type=%s\n",(int)st,(r&&der&&CFEqual(r,der))?1:0,reftype(r)); rel(r); CFRelease(q);
 /* add by data (after delete) */
 q=D(); put(q,kSecClass,kSecClassCertificate); if(cert){ CFDataRef subj=SecCertificateCopyNormalizedSubjectSequence(cert); put(q,kSecAttrSubject,subj); rel(subj);} printf("cert.deleteBySubject st=%d\n",(int)SecItemDelete(q)); CFRelease(q);
 a=D(); put(a,kSecClass,kSecClassCertificate); if(der)put(a,kSecValueData,der); put(a,kSecAttrLabel,S("mycertlabel"));
 printf("cert.addByData st=%d (label supplied)\n",(int)SecItemAdd(a,NULL)); CFRelease(a);
 q=D(); put(q,kSecClass,kSecClassCertificate); put(q,kSecAttrLabel,S("mycertlabel")); put(q,kSecReturnAttributes,kCFBooleanTrue); r=NULL; st=SecItemCopyMatching(q,&r);
 if(r&&CFGetTypeID(r)==CFDictionaryGetTypeID()) printattrs("cert.byLabelAttrs",r,keys,10); else printres("cert.byLabelAttrs",st,r);
 rel(r); CFRelease(q);
 /* bogus attr on cert */
 a=D(); put(a,kSecClass,kSecClassCertificate); if(der)put(a,kSecValueData,der); put(a,kSecAttrApplicationTag,Data("funnytag"));
 printf("cert.addBogusAttr st=%d\n",(int)SecItemAdd(a,NULL)); CFRelease(a);
 q=D(); put(q,kSecClass,kSecClassCertificate); put(q,kSecAttrLabel,S("mycertlabel")); printf("cert.deleteByLabel st=%d\n",(int)SecItemDelete(q)); CFRelease(q);
 rel(der); if(cert)CFRelease(cert);
}

static SecKeyRef eckey(int privflag){
 CFDataRef d=CFDataCreate(NULL,privflag?b29ec256_priv:b29ec256_pub,privflag?b29ec256_priv_len:b29ec256_pub_len);
 CFMutableDictionaryRef at=D(); put(at,kSecAttrKeyType,kSecAttrKeyTypeEC); put(at,kSecAttrKeyClass,privflag?kSecAttrKeyClassPrivate:kSecAttrKeyClassPublic);
 SecKeyRef k=SecKeyCreateWithData(d,at,NULL); rel(at); rel(d); return k;
}
static void sec_key(void){
 printf("== key ==\n");
 { CFMutableDictionaryRef q=D(); put(q,kSecClass,kSecClassKey); put(q,kSecAttrApplicationTag,Data("B30tag1")); SecItemDelete(q); CFRelease(q); }
 SecKeyRef priv=eckey(1);
 printf("key.ecPrivCreate=%d\n",priv!=NULL);
 CFMutableDictionaryRef a=D(); put(a,kSecClass,kSecClassKey); if(priv)put(a,kSecValueRef,priv);
 put(a,kSecAttrApplicationTag,Data("B30tag1")); put(a,kSecAttrLabel,S("mykeylabel")); put(a,kSecAttrIsPermanent,kCFBooleanTrue);
 CFTypeRef r=NULL; OSStatus st=SecItemAdd(a,&r); printres("key.addByRef",st,r); rel(r);
 printf("key.addDup st=%d\n",(int)SecItemAdd(a,NULL));
 CFMutableDictionaryRef q=D(); put(q,kSecClass,kSecClassKey); put(q,kSecAttrApplicationTag,Data("B30tag1")); put(q,kSecReturnAttributes,kCFBooleanTrue); put(q,kSecReturnData,kCFBooleanTrue);
 r=NULL; st=SecItemCopyMatching(q,&r);
 const CFStringRef keys[]={kSecClass,kSecAttrLabel,kSecAttrApplicationTag,kSecAttrApplicationLabel,kSecAttrKeyType,kSecAttrKeyClass,kSecAttrKeySizeInBits,kSecAttrEffectiveKeySize,kSecAttrIsPermanent,kSecAttrIsSensitive,kSecAttrIsExtractable,kSecAttrCanEncrypt,kSecAttrCanDecrypt,kSecAttrCanSign,kSecAttrCanVerify,kSecAttrCreationDate};
 if(r&&CFGetTypeID(r)==CFDictionaryGetTypeID()){ printattrs("key.copyAttrs",r,keys,16); CFTypeRef vd=CFDictionaryGetValue(r,kSecValueData); printf("key.copyAttrs vDataType=%s len=%ld\n",reftype(vd),vd&&CFGetTypeID(vd)==CFDataGetTypeID()?(long)CFDataGetLength(vd):-1L);} else printres("key.copyAttrs",st,r);
 rel(r); CFRelease(q);
 /* ref usable for ECDSA sign */
 q=D(); put(q,kSecClass,kSecClassKey); put(q,kSecAttrApplicationTag,Data("B30tag1")); put(q,kSecAttrKeyClass,kSecAttrKeyClassPrivate); put(q,kSecReturnRef,kCFBooleanTrue);
 r=NULL; st=SecItemCopyMatching(q,&r); printf("key.copyRef st=%d type=%s\n",(int)st,reftype(r));
 if(r&&CFGetTypeID(r)==SecKeyGetTypeID()){
   CFDataRef msg=Data("b30msg"); CFErrorRef err=NULL;
   CFDataRef sig=SecKeyCreateSignature(r,kSecKeyAlgorithmECDSASignatureMessageX962SHA256,msg,&err);
   printf("key.refSigns st=%d sigLenPos=%d\n",sig!=0,sig&&CFDataGetLength(sig)>0?1:0); rel(sig); rel(msg);
 }
 rel(r); CFRelease(q);
 /* add by data: public key extrep + attrs */
 SecKeyRef pub=eckey(0);
 CFDataRef pubext=pub?SecKeyCopyExternalRepresentation(pub,NULL):NULL;
 a=D(); put(a,kSecClass,kSecClassKey); if(pubext)put(a,kSecValueData,pubext); put(a,kSecAttrKeyType,kSecAttrKeyTypeEC); put(a,kSecAttrKeyClass,kSecAttrKeyClassPublic); put(a,kSecAttrApplicationTag,Data("B30tagPub"));
 printf("key.addPubByData st=%d\n",(int)SecItemAdd(a,NULL)); CFRelease(a);
 q=D(); put(q,kSecClass,kSecClassKey); put(q,kSecAttrApplicationTag,Data("B30tagPub")); put(q,kSecReturnRef,kCFBooleanTrue); r=NULL; st=SecItemCopyMatching(q,&r);
 printf("key.copyPubRef st=%d type=%s\n",(int)st,reftype(r)); rel(r); CFRelease(q);
 { CFMutableDictionaryRef qq=D(); put(qq,kSecClass,kSecClassKey); put(qq,kSecAttrApplicationTag,Data("B30tagPub")); SecItemDelete(qq); CFRelease(qq); }
 /* inferred class: add key ref with no class key */
 a=D(); if(priv)put(a,kSecValueRef,priv); put(a,kSecAttrApplicationTag,Data("B30tagInferred"));
 printf("key.addNoClassInfer st=%d\n",(int)SecItemAdd(a,NULL)); CFRelease(a);
 q=D(); put(q,kSecClass,kSecClassKey); put(q,kSecAttrApplicationTag,Data("B30tagInferred")); put(q,kSecReturnData,kCFBooleanTrue); r=NULL; st=SecItemCopyMatching(q,&r); printres("key.inferredFound",st,r); rel(r); CFRelease(q);
 { CFMutableDictionaryRef qq=D(); put(qq,kSecClass,kSecClassKey); put(qq,kSecAttrApplicationTag,Data("B30tagInferred")); SecItemDelete(qq); CFRelease(qq); }
 { CFMutableDictionaryRef qq=D(); put(qq,kSecClass,kSecClassKey); put(qq,kSecAttrApplicationTag,Data("B30tag1")); SecItemDelete(qq); CFRelease(qq); }
 rel(pubext); if(pub)CFRelease(pub); if(priv)CFRelease(priv);
}

static void sec_identity(void){
 printf("== identity ==\n");
 { CFMutableDictionaryRef q=D(); put(q,kSecClass,kSecClassIdentity); put(q,kSecAttrApplicationTag,Data("B30tag1")); SecItemDelete(q); CFRelease(q); }
 SecCertificateRef cert=leafcert();
 CFDataRef privd=CFDataCreate(NULL,b28key_leaf_rsa,b28key_leaf_rsa_len);
 CFMutableDictionaryRef kat=D(); put(kat,kSecAttrKeyType,kSecAttrKeyTypeRSA); put(kat,kSecAttrKeyClass,kSecAttrKeyClassPrivate);
 SecKeyRef priv=SecKeyCreateWithData(privd,kat,NULL); rel(kat); rel(privd);
 SecIdentityRef ident=(cert&&priv)?SecIdentityCreate(NULL,cert,priv):NULL;
 printf("identity.create=%d priv=%d cert=%d\n",ident!=NULL,priv!=NULL,cert!=NULL);
 if(!ident){ if(cert)CFRelease(cert); if(priv)CFRelease(priv); return; }
 CFMutableDictionaryRef a=D(); put(a,kSecClass,kSecClassIdentity); put(a,kSecValueRef,ident); put(a,kSecAttrApplicationTag,Data("B30tag1")); put(a,kSecAttrLabel,S("myidentlabel"));
 CFTypeRef r=NULL; OSStatus st=SecItemAdd(a,&r); printres("identity.addByRef",st,r); rel(r);
 printf("identity.addDup st=%d\n",(int)SecItemAdd(a,NULL));
 CFMutableDictionaryRef q=D(); put(q,kSecClass,kSecClassIdentity); put(q,kSecAttrApplicationTag,Data("B30tag1")); put(q,kSecReturnRef,kCFBooleanTrue);
 r=NULL; st=SecItemCopyMatching(q,&r); printf("identity.copyRef st=%d type=%s\n",(int)st,reftype(r));
 if(r&&CFGetTypeID(r)==SecIdentityGetTypeID()){ SecCertificateRef c2=NULL; OSStatus s2=SecIdentityCopyCertificate(r,&c2); CFDataRef dd=c2?SecCertificateCopyData(c2):NULL; CFDataRef cd=SecCertificateCopyData(cert); printf("identity.refCopyCert st=%d dataEq=%d\n",(int)s2,(dd&&cd&&CFEqual(dd,cd))?1:0); rel(dd); rel(cd); if(c2)CFRelease(c2); }
 rel(r); CFRelease(q);
 q=D(); put(q,kSecClass,kSecClassIdentity); put(q,kSecAttrApplicationTag,Data("B30tag1")); put(q,kSecReturnAttributes,kCFBooleanTrue); put(q,kSecReturnData,kCFBooleanTrue);
 r=NULL; st=SecItemCopyMatching(q,&r);
 const CFStringRef keys[]={kSecClass,kSecAttrLabel,kSecAttrApplicationTag,kSecAttrKeyClass,kSecAttrKeyType,kSecAttrSubject,kSecAttrIssuer,kSecAttrCertificateType};
 if(r&&CFGetTypeID(r)==CFDictionaryGetTypeID()){ printattrs("identity.copyAttrs",r,keys,8); CFTypeRef vd=CFDictionaryGetValue(r,kSecValueData); printf("identity.copyAttrs vDataType=%s len=%ld\n",reftype(vd),vd&&CFGetTypeID(vd)==CFDataGetTypeID()?(long)CFDataGetLength(vd):-1L);} else printres("identity.copyAttrs",st,r);
 rel(r); CFRelease(q);
 q=D(); put(q,kSecClass,kSecClassIdentity); put(q,kSecAttrApplicationTag,Data("B30tag1")); printf("identity.delete st=%d\n",(int)SecItemDelete(q)); CFRelease(q);
 CFRelease(ident); if(cert)CFRelease(cert); if(priv)CFRelease(priv);
}

static void sec_searchlist(void){
 printf("== searchlist ==\n");
 char pa[512], pb[512]; sec_test_temp_kc_path(pa, sizeof pa, "B30kcA"); sec_test_temp_kc_path(pb, sizeof pb, "B30kcB");
 remove(pa); remove(pb);
 SecKeychainRef ka=NULL,kb=NULL;
 OSStatus st=SecKeychainCreate(pa,0,NULL,false,NULL,&ka); printf("kcA.create st=%d ref=%d\n",(int)st,ka!=NULL);
 st=SecKeychainCreate(pb,0,NULL,false,NULL,&kb); printf("kcB.create st=%d ref=%d\n",(int)st,kb!=NULL);
 if(!ka||!kb){ if(ka)CFRelease(ka); if(kb)CFRelease(kb); return; }
 CFMutableDictionaryRef a=D(); put(a,kSecClass,kSecClassGenericPassword); put(a,kSecAttrService,S("B30svc1")); put(a,kSecAttrAccount,S("kcacctA")); put(a,kSecValueData,Data("pwA")); put(a,kSecUseKeychain,ka);
 printf("kcA.addViaUseKeychain st=%d\n",(int)SecItemAdd(a,NULL)); CFRelease(a);
 a=D(); put(a,kSecClass,kSecClassGenericPassword); put(a,kSecAttrService,S("B30svc1")); put(a,kSecAttrAccount,S("kcacctB")); put(a,kSecValueData,Data("pwB")); put(a,kSecUseKeychain,kb);
 printf("kcB.addViaUseKeychain st=%d\n",(int)SecItemAdd(a,NULL)); CFRelease(a);
 /* search list both */
 CFMutableDictionaryRef q=D(); put(q,kSecClass,kSecClassGenericPassword); put(q,kSecAttrService,S("B30svc1")); put(q,kSecReturnData,kCFBooleanTrue); put(q,kSecMatchLimit,kSecMatchLimitAll);
 CFTypeRef kaa[]={(CFTypeRef)ka,(CFTypeRef)kb}; CFArrayRef sl=CFArrayCreate(NULL,kaa,2,NULL); put(q,kSecMatchSearchList,sl); rel(sl);
 CFTypeRef r=NULL; st=SecItemCopyMatching(q,&r);
 printf("searchlist.both st=%d count=%ld\n",(int)st,r&&CFGetTypeID(r)==CFArrayGetTypeID()?(long)CFArrayGetCount(r):-1L); rel(r); CFRelease(q);
 /* UseKeychain single in query */
 q=D(); put(q,kSecClass,kSecClassGenericPassword); put(q,kSecAttrService,S("B30svc1")); put(q,kSecAttrAccount,S("kcacctA")); put(q,kSecReturnData,kCFBooleanTrue); put(q,kSecUseKeychain,ka);
 r=NULL; st=SecItemCopyMatching(q,&r); printres("searchlist.useKcA",st,r); rel(r); CFRelease(q);
 /* legacy API on kcA */
 SecKeychainItemRef it=NULL; uint32_t pl=0; void*pd=NULL;
 st=SecKeychainAddGenericPassword(ka,7,"B30svc1",9,"legacctA",5,"pwleg",&it);
 printf("legacy.addGen st=%d\n",(int)st); if(it)CFRelease(it);
 st=SecKeychainFindGenericPassword(ka,7,"B30svc1",9,"legacctA",&pl,&pd,&it);
 printf("legacy.findGen st=%d len=%u data=%.*s\n",(int)st,pl,pl>0&&(char*)pd?*(char*)pd:0,(char*)pd?(char*)pd:"");
 if(pd) free(pd); if(it)CFRelease(it);
 CFRelease(ka); CFRelease(kb);
 remove(pa); remove(pb);
}

static void sec_constants(void){
 printf("== constants ==\n");
 const CFStringRef*ks[]={&kSecClass,&kSecClassGenericPassword,&kSecClassInternetPassword,&kSecClassCertificate,&kSecClassKey,&kSecClassIdentity,
 &kSecValueData,&kSecValueRef,&kSecValuePersistentRef,&kSecReturnData,&kSecReturnAttributes,&kSecReturnRef,&kSecReturnPersistentRef,
 &kSecMatchLimit,&kSecMatchLimitOne,&kSecMatchLimitAll,&kSecMatchSearchList,&kSecMatchItemList,&kSecAttrAccount,&kSecAttrService,&kSecAttrServer,
 &kSecAttrProtocol,&kSecAttrPort,&kSecAttrPath,&kSecAttrSecurityDomain,&kSecAttrAuthenticationType,&kSecAttrLabel,&kSecAttrApplicationTag,
 &kSecAttrApplicationLabel,&kSecAttrAccessible,&kSecAttrAccessibleWhenUnlocked,&kSecAttrSynchronizable,&kSecAttrSynchronizableAny,
 &kSecAttrCreationDate,&kSecAttrModificationDate,&kSecAttrSubject,&kSecAttrIssuer,&kSecAttrSerialNumber,&kSecAttrSubjectKeyID,&kSecAttrPublicKeyHash,
 &kSecAttrCertificateType,&kSecAttrCertificateEncoding,&kSecAttrKeyType,&kSecAttrKeyClass,&kSecAttrKeySizeInBits,&kSecUseKeychain,&kSecUseDataProtectionKeychain};
 const char*ns[]={"kSecClass","genp","inet","cert","keys","idnt","v_Data","v_Ref","v_PersistentRef","r_Data","r_Attributes","r_Ref","r_PersistentRef","m_Limit","m_LimitOne","m_LimitAll","m_SearchList","m_ItemList","acct","svce","srvr","ptcl","port","path","sdmn","atyp","labl","atag","klbl","pdmn","ak","sync","syna","cdat","mdat","subj","issr","slnr","skid","pkhh","ctyp","cenc","type","kcls","bsiz","kSecUseKeychain","kSecUseDataProtectionKeychain"};
 for(unsigned i=0;i<sizeof(ks)/sizeof(ks[0]);i++){ char b[128]={0}; cstr(*ks[i],b,sizeof b); char eb[128]={0}; CFStringGetCString(*ks[i],eb,sizeof eb,kCFStringEncodingUTF8); printf("const %s=%s\n",ns[i],eb); }
 printf("errcodes param=-50 dup=-25299 notfound=-25300 nosuchattr=-25303\n");
}

int main(int argc,char**argv){ sec_test_disable_ui();
 setvbuf(stdout,NULL,_IONBF,0);
 const char*sec=argc>1?argv[1]:"all";
 int all=!strcmp(sec,"all");
 has("SecItemAdd"); has("SecItemCopyMatching"); has("SecItemUpdate"); has("SecItemDelete"); has("SecItemImport"); has("SecItemExport");
 has("SecKeychainCreate"); has("SecKeychainOpen"); has("SecIdentityCopyPreferred");
 if(all||!strcmp(sec,"params")) sec_params();
 cleanup_all();
 if(all||!strcmp(sec,"genp")) sec_genp();
 cleanup_all();
 if(all||!strcmp(sec,"multi")) sec_multi();
 cleanup_all();
 if(all||!strcmp(sec,"inet")) sec_inet();
 cleanup_all();
 if(all||!strcmp(sec,"cert")) sec_cert();
 cleanup_all();
 if(all||!strcmp(sec,"key")) sec_key();
 cleanup_all();
 if(all||!strcmp(sec,"identity")) sec_identity();
 cleanup_all();
 if(all||!strcmp(sec,"searchlist")) sec_searchlist();
 if(all||!strcmp(sec,"constants")) sec_constants();
 cleanup_all();
 return 0;
}
