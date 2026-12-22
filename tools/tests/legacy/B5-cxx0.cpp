#include <unistd.h>

static void say(const char *s)
{
	write(2, s, __builtin_strlen(s));
}

struct Probe {
	Probe() { say("CXX0-ctor\n"); }
	~Probe() { say("CXX0-dtor\n"); }
};

static Probe probe;

int
main()
{
	say("CXX0-main\n");
	return 0;
}
