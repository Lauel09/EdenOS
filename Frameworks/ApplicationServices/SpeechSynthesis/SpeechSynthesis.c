#include "SpeechSynthesis.h"

struct NumVersion {
    unsigned char nonRelRev;
    unsigned char stage;
    unsigned char minorAndBugRev;
    unsigned char majorRev;
};

/* Deprecated speech subsystem reports a zeroed version on current macOS (host probe). */
struct NumVersion SpeechManagerVersion(void) {
    struct NumVersion v = {0, 0, 0, 0};
    return v;
}
