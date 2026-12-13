#include <CoreFoundation/CoreFoundation.h>
#include <xpc/xpc.h>
#include <stdio.h>
#include <string.h>
extern CFTypeRef __CFXPCCreateCFObjectFromXPCObject(xpc_object_t obj);
static void show(const char *label, xpc_object_t o){
    CFTypeRef cf = __CFXPCCreateCFObjectFromXPCObject(o);
    if(!cf){ printf("%s -> NULL\n",label); return; }
    CFStringRef desc = CFCopyDescription(cf);
    char buf[1024];
    if(desc && CFStringGetCString(desc,buf,sizeof buf,kCFStringEncodingUTF8))
        printf("%s -> %s\n",label,buf);
    else
        printf("%s -> (nodesc) type=%s\n",label,CFGetTypeID(cf)==CFStringGetTypeID()?"CFString":CFGetTypeID(cf)==CFNumberGetTypeID()?"CFNumber":CFGetTypeID(cf)==CFBooleanGetTypeID()?"CFBoolean":CFGetTypeID(cf)==CFDictionaryGetTypeID()?"CFDictionary":CFGetTypeID(cf)==CFArrayGetTypeID()?"CFArray":CFGetTypeID(cf)==CFDataGetTypeID()?"CFData":CFGetTypeID(cf)==CFDateGetTypeID()?"CFDate":CFGetTypeID(cf)==CFUUIDGetTypeID()?"CFUUID":"other");
    if(desc) CFRelease(desc);
    CFRelease(cf);
    fflush(stdout);
}
int main(void){
    show("str", xpc_string_create("hello"));
    show("i64neg", xpc_int64_create(-42));
    show("i64big", xpc_int64_create(9007199254740993LL));
    show("u64big", xpc_uint64_create(18014398509481984ULL));
    show("boolT", xpc_bool_create(true));
    show("boolF", xpc_bool_create(false));
    show("dbl", xpc_double_create(2.5));
    show("data", xpc_data_create("abc",3));
    show("date", xpc_date_create(1234567890123456789LL));
    uint8_t uuidb[16]={0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15};
    show("uuid", xpc_uuid_create(uuidb));
    xpc_object_t arr=xpc_array_create(NULL,0);
    xpc_array_append_value(arr,xpc_string_create("one"));
    xpc_array_append_value(arr,xpc_int64_create(7));
    show("array",arr);
    xpc_object_t d=xpc_dictionary_create(NULL,NULL,0);
    xpc_dictionary_set_string(d,"k1","v1");
    xpc_dictionary_set_int64(d,"k2",-9);
    xpc_dictionary_set_bool(d,"k3",true);
    xpc_object_t inner=xpc_dictionary_create(NULL,NULL,0);
    xpc_dictionary_set_string(inner,"inner","yes");
    xpc_dictionary_set_value(d,"k4",inner);
    show("dict",d);
    return 0;
}
