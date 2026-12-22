#include <locale.h>
#include <pthread.h>
#include <stdint.h>
#include <unistd.h>
#include <xlocale.h>

int __cxa_atexit(void (*)(void *), void *, void *);

static unsigned long seq;
#define CAP 4000

static long
raw_write(int fd, const void *buf, unsigned long n)
{
#if defined(__arm64__)
	register long x16 __asm__("x16") = 4;
	register long x0 __asm__("x0") = fd;
	register long x1 __asm__("x1") = (long)buf;
	register long x2 __asm__("x2") = (long)n;

	__asm__ volatile("svc #0x80" : "+r"(x0) : "r"(x16), "r"(x1), "r"(x2) : "memory");
	return x0;
#elif defined(__x86_64__)
	long ret;

	__asm__ volatile("syscall" : "=a"(ret) : "a"(0x2000004), "D"(fd), "S"(buf), "d"(n)
	    : "rcx", "r11", "memory");
	return ret;
#else
	return write(fd, buf, n);
#endif
}

static void
log2(const char *tag, const void *p)
{
	char buf[128], tmp[18];
	int n = 0, k = 0;
	unsigned long v = (unsigned long)p;

	if (++seq > CAP)
		return;
	while (*tag)
		buf[n++] = *tag++;
	buf[n++] = ' ';
	if (!v)
		tmp[k++] = '0';
	while (v) {
		tmp[k++] = "0123456789abcdef"[v & 15];
		v >>= 4;
	}
	buf[n++] = '0';
	buf[n++] = 'x';
	while (k)
		buf[n++] = tmp[--k];
	buf[n++] = '\n';
	raw_write(2, buf, (unsigned long)n);
}

int
my_mutex_lock(pthread_mutex_t *m)
{
	log2("ML", m);
	int r = pthread_mutex_lock(m);
	log2("ml", m);
	return r;
}

int
my_mutex_unlock(pthread_mutex_t *m)
{
	log2("MU", m);
	int r = pthread_mutex_unlock(m);
	log2("mu", m);
	return r;
}

int
my_once(pthread_once_t *o, void (*f)(void))
{
	log2("ONCE", o);
	int r = pthread_once(o, f);
	log2("once", o);
	return r;
}

locale_t
my_newlocale(int mask, const char *name, locale_t base)
{
	log2("NEWLOCALE", name);
	locale_t r = newlocale(mask, name, base);
	log2("newlocale", r);
	return r;
}

int
my_atexit(void (*f)(void *), void *a, void *d)
{
	log2("ATEXIT", (const void *)f);
	return __cxa_atexit(f, a, d);
}

__attribute__((used)) static struct {
	const void *replacement;
	const void *replacee;
} interposers[] __attribute__((section("__DATA,__interpose"))) = {
	{ (const void *)my_mutex_lock, (const void *)pthread_mutex_lock },
	{ (const void *)my_mutex_unlock, (const void *)pthread_mutex_unlock },
	{ (const void *)my_once, (const void *)pthread_once },
	{ (const void *)my_newlocale, (const void *)newlocale },
	{ (const void *)my_atexit, (const void *)__cxa_atexit },
};
