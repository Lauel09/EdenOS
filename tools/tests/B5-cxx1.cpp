#include <iostream>
#include <string>
#include <unistd.h>

static void say(const char *s)
{
	write(2, s, __builtin_strlen(s));
}

int
main()
{
	std::string s("CXX1");
	say("CXX1-main\n");
	std::cout << s << "-cout" << std::endl;
	say("CXX1-done\n");
	return 0;
}
