#include <stdio.h>
#include <string.h>
#import <SpeechSynthesis/SpeechSynthesis.h>

int main(void) {
    NumVersion v = SpeechManagerVersion();
    uint32_t packed = 0;
    memcpy(&packed, &v, sizeof(packed));
    printf("SpeechManagerVersion packed 0x%08x major=0x%02x minorAndBug=0x%02x stage=0x%02x nonRel=0x%02x\n",
           packed, v.majorRev, v.minorAndBugRev, v.stage, v.nonRelRev);
    printf("SPEECHPROBE DONE\n");
    return 0;
}
