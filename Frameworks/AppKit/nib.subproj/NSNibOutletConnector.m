/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <AppKit/NSNibOutletConnector.h>
#import <Foundation/NSKeyValueCoding.h>
#import <Foundation/NSException.h>
#import <objc/runtime.h>
#include <string.h>

static Ivar eden_findOutletIvar(Class cls, const char *labelC) {
   size_t labelLen = strlen(labelC);
   Class cur = cls;
   while (cur != Nil) {
      /* 1. Direct exact or underscored ivar lookup */
      Ivar iv = class_getInstanceVariable(cur, labelC);
      if (iv != NULL) return iv;

      char underscored[256];
      if (labelLen + 2 < sizeof(underscored)) {
         underscored[0] = '_';
         memcpy(underscored + 1, labelC, labelLen + 1);
         iv = class_getInstanceVariable(cur, underscored);
         if (iv != NULL) return iv;
      }

      /* 2. Swift-mangled ivar fallback (e.g. "Module.Class.label" or "$__lazy_storage_$_label") */
      unsigned int ivarCount = 0;
      Ivar *ivars = class_copyIvarList(cur, &ivarCount);
      if (ivars != NULL) {
         Ivar found = NULL;
         for (unsigned int i = 0; i < ivarCount; i++) {
            const char *iname = ivar_getName(ivars[i]);
            if (iname == NULL) continue;
            size_t ilen = strlen(iname);
            if (ilen > labelLen && strcmp(iname + ilen - labelLen, labelC) == 0) {
               char prev = iname[ilen - labelLen - 1];
               if (prev == '.' || prev == '_' || prev == '$') {
                  found = ivars[i];
                  break;
               }
            }
         }
         free(ivars);
         if (found != NULL) return found;
      }
      cur = class_getSuperclass(cur);
   }
   return NULL;
}

@implementation NSNibOutletConnector

-(void)establishConnection {
   if(_source==nil || [_label length]==0)
    return;

   /* 1. Setter method (set<CapitalizedLabel>:) */
   NSString *first=[[_label substringToIndex:1] uppercaseString];
   NSString *rest=[_label substringFromIndex:1];
   NSString *methodName=[NSString stringWithFormat:@"set%@%@:",first,rest];
   SEL       selector=NSSelectorFromString(methodName);

   if(selector!=NULL && [_source respondsToSelector:selector]){
    [_source performSelector:selector withObject:_destination];
    return;
   }

   /* 2. Direct / underscored / Swift-mangled ivar */
   const char *labelC = [_label UTF8String];
   if (labelC != NULL) {
    Ivar iv = eden_findOutletIvar(object_getClass(_source), labelC);
    if (iv != NULL) {
     object_setIvar(_source, iv, _destination);
     return;
    }
   }

   /* 3. KVC fallback (-setValue:forKey:) */
   @try {
    [_source setValue:_destination forKey:_label];
   } @catch (NSException *ex) {
    (void)ex;
   }
}

@end
