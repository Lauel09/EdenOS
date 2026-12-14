/* Copyright (c) 2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <Onyx2D/O2DataProvider.h>
#import <Foundation/NSData.h>
#import <Foundation/NSFileManager.h>
#import <Foundation/NSStream.h>
#import <Foundation/NSURL.h>
#import <Foundation/NSValue.h>
#import <string.h>

@implementation O2DataProvider

-initWithData:(NSData *)data {
   _inputStream=[[NSInputStream inputStreamWithData:data] retain];
   [_inputStream open];
   _data=[data retain];
   _isDirectAccess=YES;
   _bytes=[data bytes];
   _length=[data length];
   return self;
}

-initWithBytes:(const void *)bytes length:(size_t)length {
   NSData *data=[NSData dataWithBytesNoCopy:(void *)bytes length:length freeWhenDone:NO];
   return [self initWithData:data];
}

-initWithFilename:(const char *)pathCString {
// why doesn't O2DataProvider use CFString's, ugh
   NSUInteger len=strlen(pathCString);
   _path=[[[NSFileManager defaultManager] stringWithFileSystemRepresentation:pathCString length:len] copy];
   _inputStream=[[NSInputStream inputStreamWithFileAtPath:_path] retain];
   [_inputStream open];
   _data=nil;
   _isDirectAccess=NO;
   _bytes=nil;
   _length=0;
   return self;
}

-initWithURL:(NSURL *)url {
   NSData *data=[[NSData alloc] initWithContentsOfURL:url];
   id      result=[self initWithData:data];
   
   [data release];
   
   return result;
}

-initWithDirectInfo:(void *)info size:(off_t)size callbacks:(const O2DataProviderDirectCallbacks *)callbacks {
   _info=info;
   _providerKind=1;
   _directCallbacks=*callbacks;
   _isDirectAccess=YES;
   _length=(size_t)size;
   _bytes=NULL;
   _data=nil;
   return self;
}

-initWithSequentialInfo:(void *)info callbacks:(const O2DataProviderSequentialCallbacks *)callbacks {
   _info=info;
   _providerKind=2;
   _sequentialCallbacks=*callbacks;
   _isDirectAccess=NO;
   _data=nil;
   return self;
}

O2DataProviderRef O2DataProviderCreateWithData(void *info,const void *data,size_t size,O2DataProviderReleaseDataCallback releaseCallback) {
   return [[O2DataProvider alloc] initWithBytes:data length:size];
}

O2DataProviderRef O2DataProviderCreateWithCFData(CFDataRef data) {
   return [[O2DataProvider alloc] initWithData:(NSData *)data];
}

O2DataProviderRef O2DataProviderCreateWithURL(NSURL *url) {
   return [[O2DataProvider alloc] initWithURL:url];
}

O2DataProviderRef O2DataProviderCreateWithFilename(const char *pathCString) {
   return [[O2DataProvider alloc] initWithFilename:pathCString];
}

O2DataProviderRef O2DataProviderCreateDirect(void *info, off_t size, const O2DataProviderDirectCallbacks *callbacks) {
   if(callbacks==NULL || callbacks->version!=0)
    return NULL;
   if(callbacks->getBytePointer==NULL && callbacks->getBytesAtPosition==NULL)
    return NULL;
   return [[O2DataProvider alloc] initWithDirectInfo:info size:size callbacks:callbacks];
}

O2DataProviderRef O2DataProviderCreateSequential(void *info, const O2DataProviderSequentialCallbacks *callbacks) {
   if(callbacks==NULL || callbacks->version!=0 || callbacks->getBytes==NULL)
    return NULL;
   return [[O2DataProvider alloc] initWithSequentialInfo:info callbacks:callbacks];
}

void *O2DataProviderGetInfo(O2DataProviderRef self) {
   if(self==NULL)
    return NULL;
   if(self->_providerKind!=0)
    return self->_info;
   return (void *)(self->_data!=nil?self->_data:self->_inputStream);
}

O2DataProviderRef O2DataProviderRetain(O2DataProviderRef self) {
   return (self!=NULL)?(O2DataProviderRef)CFRetain(self):NULL;
}

void O2DataProviderRelease(O2DataProviderRef self) {
   if(self!=NULL)
    CFRelease(self);
}

CFDataRef O2DataProviderCopyData(O2DataProviderRef self) {
   if(self->_providerKind==1){
    NSMutableData *result=[NSMutableData dataWithLength:self->_length];

    if(self->_directCallbacks.getBytePointer!=NULL){
     const void *bytes=self->_directCallbacks.getBytePointer(self->_info);

     if(bytes==NULL)
      return NULL;
     memcpy([result mutableBytes],bytes,self->_length);
     if(self->_directCallbacks.releaseBytePointer!=NULL)
      self->_directCallbacks.releaseBytePointer(self->_info,bytes);
     return (CFDataRef)[result copy];
    }
    if(self->_directCallbacks.getBytesAtPosition!=NULL){
     size_t position=0;

     while(position<self->_length){
      size_t used=self->_directCallbacks.getBytesAtPosition(self->_info,(unsigned char *)[result mutableBytes]+position,(off_t)position,self->_length-position);

      if(used==0)
       break;
      position+=used;
     }
     [result setLength:position];
     return (CFDataRef)[result copy];
    }
    return NULL;
   }
   if(self->_providerKind==2){
    NSMutableData *result=[NSMutableData data];
    size_t         offset=0,capacity=65536;

    if(self->_sequentialCallbacks.rewind!=NULL)
     self->_sequentialCallbacks.rewind(self->_info);
    [result setLength:capacity];
    for(;;){
     size_t used;

     if(offset==capacity){
      capacity+=65536;
      [result setLength:capacity];
     }
     used=self->_sequentialCallbacks.getBytes(self->_info,(unsigned char *)[result mutableBytes]+offset,capacity-offset);
     if(used==0)
      break;
     offset+=used;
    }
    if(self->_sequentialCallbacks.rewind!=NULL)
     self->_sequentialCallbacks.rewind(self->_info);
    [result setLength:offset];
    return (CFDataRef)[result copy];
   }
   if(self->_data!=nil)
    return (CFDataRef)[self->_data copy];
   else
    return (CFDataRef)[[NSData alloc] initWithContentsOfFile:self->_path]; 
}

-(void)dealloc {
   if(_providerKind==1 && _directCallbacks.releaseInfo!=NULL)
    _directCallbacks.releaseInfo(_info);
   else if(_providerKind==2 && _sequentialCallbacks.releaseInfo!=NULL)
    _sequentialCallbacks.releaseInfo(_info);
   [_inputStream close];
   [_inputStream release];
   [_data release];
   [_path release];
   [super dealloc];
}

-(NSString *)path {
   return _path;
}

-(NSInputStream *)inputStream {
   return _inputStream;
}

-(BOOL)isDirectAccess {
   return _isDirectAccess;
}

-(NSData *)data {
   return _data;
}

-(const void *)bytes {
   return _bytes;
}

-(size_t)length {
   return _length;
}

-(void)rewind {
   NSNumber *number=[[NSNumber alloc] initWithInt:0];
   
   [_inputStream setProperty:number forKey:NSStreamFileCurrentOffsetKey];

   [number release];
}

-(NSInteger)getBytes:(void *)bytes range:(NSRange)range {
   if(_data!=nil){
    NSUInteger length=[_data length];
    
    if(NSMaxRange(range)<=length){
     [_data getBytes:bytes range:range];
     return range.length;
    }
    else if(range.location<length){
     range.length=length-range.location;
     [_data getBytes:bytes range:range];
     return range.length;
    }
    else
     return -1;
   }
   else {
    NSInteger check=-1;
    NSNumber *number=[[NSNumber alloc] initWithInt:range.location];

   if([_inputStream setProperty:number forKey:NSStreamFileCurrentOffsetKey])
    check=[_inputStream read:bytes maxLength:range.length];

    [number release];
    
    return check;
   }
}

@end
