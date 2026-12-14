#include <sys/types.h>
#import <Foundation/NSFileHandle.h>

@class NSInputStream, NSOutputStream, NSSocket, NSMutableData;

@interface NSFileHandle_stream : NSFileHandle {
    NSInputStream *_inputStream;
    NSOutputStream *_outputStream;
    BOOL _closeOnDealloc;
    int _asyncState;
    NSArray *_modes;
    NSMutableData *_endOfFileBuffer;
    BOOL _monitorRead;
    BOOL _monitorWrite;
}

- initWithSocket:(NSSocket *)socket closeOnDealloc:(BOOL)closeOnDealloc;

- (void)_startReadabilityMonitoring;
- (void)_stopReadabilityMonitoring;
- (void)_startWriteabilityMonitoring;
- (void)_stopWriteabilityMonitoring;

@end
