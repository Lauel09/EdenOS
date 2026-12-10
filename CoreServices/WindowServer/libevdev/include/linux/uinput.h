#ifdef __linux__
#include "linux/uinput.h"
#elif __FreeBSD__
#include "freebsd/uinput.h"
#elif __ravynos__
#include "linux/uinput.h"
#endif
