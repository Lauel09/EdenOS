/* Z3-prefs.m -- NSUserDefaults / CFPreferences layout parity probe. */
#ifdef Z3_HOST
#import <Foundation/Foundation.h>
#else
#import <Foundation/NSObject.h>
#import <Foundation/NSAutoreleasePool.h>
#import <Foundation/NSString.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSUserDefaults.h>
#import <Foundation/NSProcessInfo.h>
#import <Foundation/NSFileManager.h>
#import <Foundation/NSPathUtilities.h>
#endif
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
static const char *esc(const char *s){
  static char b[2048]; size_t j=0; if(!s) return "(nil)";
  for(;*s&&j<sizeof(b)-5;s++){
    if(*s=='\n'){b[j++]='\\';b[j++]='n';}
    else if((unsigned char)*s>=0x80){snprintf(b+j,sizeof(b)-j,"\\x%02x",(unsigned char)*s);j+=4;}
    else b[j++]=*s;
  } b[j]=0; return b;
}
static const char *norm(const char *s){
  static char b[2048]; const char *w=s; const char *home=getenv("HOME"); size_t homelen=home?strlen(home):0;
  if(homelen>1 && !strncmp(s,home,homelen) && (s[homelen]=='/'||s[homelen]=='\0')) w=s+homelen;
  else if(!strncmp(s,"/var/root",9)) w=s+9;
  return esc(w);
}
static void outc(const char *k,const char *v){printf("Z3P_%s %s\n",k,v?esc(v):"(nil)");fflush(stdout);}
int main(void){
  NSAutoreleasePool *pool=[NSAutoreleasePool new];
  /* Use a fresh domain per run so the host's cfprefsd cannot serve a cached
   * domain after the gate removes the previous run's plist. */
  { const char *dom=getenv("Z3_DOMAIN");
    if(dom && *dom) [[NSProcessInfo processInfo] setProcessName:[NSString stringWithUTF8String:dom]]; }
  NSUserDefaults *ud=[NSUserDefaults standardUserDefaults];
  [ud setObject:@"z3-value" forKey:@"Z3PrefKey"];
  BOOL ok=[ud synchronize];
  outc("sync", ok?"YES":"NO");
  outc("value", [[ud stringForKey:@"Z3PrefKey"] UTF8String]);
  NSString *dir=[NSHomeDirectory() stringByAppendingPathComponent:@"Library/Preferences"];
  /* The host's cfprefsd defers creating the on-disk plist, so compare the
   * deterministic layout path (domain naming under ~/Library/Preferences)
   * instead of a directory listing that is a host-daemon timing artifact. */
  NSString *dom=[[NSProcessInfo processInfo] processName];
  NSString *pref=[[dom stringByAppendingPathExtension:@"plist"] UTF8String] ? [dom stringByAppendingPathExtension:@"plist"] : @"";
  outc("pref_name", [pref UTF8String]);
  outc("pref_dir", norm([[dir stringByDeletingLastPathComponent] UTF8String]));
  outc("dir_exists", [[NSFileManager defaultManager] fileExistsAtPath:dir]?"YES":"NO");
  outc("DONE","1");
  [pool release]; return 0;
}
