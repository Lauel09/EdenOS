/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

// Original - Christopher Lloyd <cjwl@objc.net>
#import <Foundation/NSInputStream_file.h>
#import <Foundation/NSString.h>
#import <Foundation/NSError.h>
#import <Foundation/NSFileHandle.h>
#import <Foundation/NSData.h>
#include <errno.h>
#include <fcntl.h>
#include <sys/select.h>
#include <unistd.h>

@implementation NSInputStream_file

-initWithFileAtPath:(NSString *)path {
   _delegate=self;
   _error=nil;
   _status=NSStreamStatusNotOpen;
   _path=[path copy];
   _fileHandle=nil;
   return self;
}

-(void)dealloc {
   [_error release];
   [_path release];
   [_fileHandle release];
   [super dealloc];
}

-delegate {
   return _delegate;
}

-(void)setDelegate:delegate {
   _delegate=delegate;
   if(_delegate==nil)
    _delegate=self;
}

-(NSError *)streamError {
   return _error;
}

-(NSStreamStatus)streamStatus {
   return _status;
}

-(void)open {
   if(_status==NSStreamStatusNotOpen){
    int fd=open([_path fileSystemRepresentation],O_RDONLY);

    if(fd==-1){
     int savedErrno=errno;

     [_error release];
     _error=[[NSError errorWithDomain:NSPOSIXErrorDomain code:savedErrno userInfo:nil] retain];
     _status=NSStreamStatusError;
     return;
    }
    close(fd);

    _fileHandle=[[NSFileHandle fileHandleForReadingAtPath:_path] retain];
    if(_fileHandle==nil){
     [_error release];
     _error=[[NSError errorWithDomain:NSPOSIXErrorDomain code:EIO userInfo:nil] retain];
     _status=NSStreamStatusError;
     return;
    }
    _status=NSStreamStatusOpen;
   }
}

-(void)close {
   [self _edenInvalidateStreamTimer];
   if(_status!=NSStreamStatusError)
    _status=NSStreamStatusClosed;
   [_fileHandle closeFile];
}

-propertyForKey:(NSString *)key {
   return nil;
}

-(BOOL)getBuffer:(uint8_t **)buffer length:(NSUInteger *)length {
   if(buffer!=NULL)
    *buffer=NULL;
   if(length!=NULL)
    *length=0;
   return NO;
}

-(BOOL)hasBytesAvailable {
   int fd;
   fd_set readSet;
   struct timeval timeout;

   if(_status!=NSStreamStatusOpen||_fileHandle==nil)
    return NO;

   fd=[_fileHandle fileDescriptor];
   if(fd<0)
    return NO;

   FD_ZERO(&readSet);
   FD_SET(fd,&readSet);
   timeout.tv_sec=0;
   timeout.tv_usec=0;

   return (select(fd+1,&readSet,NULL,NULL,&timeout)>0)?YES:NO;
}

-(NSInteger)read:(uint8_t *)buffer maxLength:(NSUInteger)length {
   NSData *data;

   if(_status==NSStreamStatusAtEnd)
    return 0;
   if(_status!=NSStreamStatusOpen||_fileHandle==nil)
    return -1;

   data=[_fileHandle readDataOfLength:length];
   if(data==nil){
    _status=NSStreamStatusError;
    return -1;
   }
   if([data length]==0){
    _status=NSStreamStatusAtEnd;
    return 0;
   }

   memcpy(buffer,[data bytes],[data length]);
   return [data length];
}

@end
