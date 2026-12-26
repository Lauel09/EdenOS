// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
#ifndef _HOST_IOKIT_IODMACOMMAND_H
#define _HOST_IOKIT_IODMACOMMAND_H
#include <IOKit/IOMemoryDescriptor.h>
class IODMACommand : public OSObject {
  OSDeclareDefaultStructors(IODMACommand) public : struct Segment64 {
        UInt64 fIOVMAddr;
        UInt64 fLength;
    };
    typedef bool (*SegmentFunction)(IODMACommand *target, Segment64 segment, void *segments,
                                    UInt32 segmentIndex);
    static bool OutputHost64(IODMACommand *, Segment64, void *, UInt32) {
        return true;
    }
    static IODMACommand *withSpecification(SegmentFunction outSegFunc, UInt8 maxSegmentSize,
                                           UInt64 maxTransferSize, UInt32 mappingOptions = 0,
                                           UInt64 maxSegmentCount = 0, UInt32 alignment = 1,
                                           void *mapper = NULL, void *refCon = NULL) {
        (void)outSegFunc;
        (void)maxSegmentSize;
        (void)maxTransferSize;
        (void)mappingOptions;
        (void)maxSegmentCount;
        (void)alignment;
        (void)mapper;
        (void)refCon;
        return new IODMACommand();
    }
};
#define kIODMACommandOutputHost64 (&IODMACommand::OutputHost64)
#endif
