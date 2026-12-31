/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * FreeBSD kernel compatibility layer for the ported VirtIO drivers.
 */
#include "IOVirtIOCompat.h"
#include "IOVirtIOBridge.h"
#include "IOVirtIOFreeBSD.h"

#include <dev/virtio/virtio.h>
#include <dev/virtio/virtqueue.h>
#include <dev/virtio/virtio_config.h>
#include <dev/virtio/pci/virtio_pci.h>

#include "virtio_bus_if.h"
#include "virtio_pci_if.h"

int bootverbose = 0;
int maxphys = 128 * 1024;

extern driver_t *__eden_driver_virtio_pci_modern_pci;

/* ------------------------------------------------------------------ */
/* Logging and formatting                                             */
/* ------------------------------------------------------------------ */

#define EDEN_LOG_BUF 512

struct eden_fmt_out {
	char *buf;
	size_t size;
	size_t len;
};

static void
eden_fmt_putc(struct eden_fmt_out *o, char c)
{
	if (o->len + 1 < o->size)
		o->buf[o->len] = c;
	o->len++;
}

static void
eden_fmt_puts(struct eden_fmt_out *o, const char *s, int len)
{
	if (len < 0) {
		if (s == NULL)
			s = "(null)";
		len = (int)strlen(s);
	}
	for (int i = 0; i < len; i++)
		eden_fmt_putc(o, s[i]);
}

static void
eden_fmt_uint(struct eden_fmt_out *o, uint64_t v, int base, int upper,
    int width, int zero, int alt, int neg, int plus, int space,
    int left)
{
	char tmp[80];
	const char *digits = upper ? "0123456789ABCDEF" : "0123456789abcdef";
	int n = 0;
	char sign = 0;

	if (neg)
		sign = '-';
	else if (plus)
		sign = '+';
	else if (space)
		sign = ' ';

	if (v == 0) {
		tmp[n++] = '0';
	} else {
		while (v != 0) {
			tmp[n++] = digits[v % base];
			v /= base;
		}
	}
	if (alt && base == 16) {
		if (upper) {
			sign = sign; /* prefix handled below */
		}
	}
	/* The sign/prefix sequence. */
	char prefix[4];
	int plen = 0;
	if (sign)
		prefix[plen++] = sign;
	if (alt && base == 16 && !(n == 1 && tmp[0] == '0')) {
		prefix[plen++] = '0';
		prefix[plen++] = upper ? 'X' : 'x';
	} else if (alt && base == 8 && tmp[n - 1] != '0') {
		prefix[plen++] = '0';
	}
	int content = n + plen;
	int pad = width > content ? width - content : 0;
	if (!left && !zero) {
		for (int i = 0; i < pad; i++)
			eden_fmt_putc(o, ' ');
	}
	for (int i = 0; i < plen; i++)
		eden_fmt_putc(o, prefix[i]);
	if (!left && zero) {
		for (int i = 0; i < pad; i++)
			eden_fmt_putc(o, '0');
	}
	for (int i = n - 1; i >= 0; i--)
		eden_fmt_putc(o, tmp[i]);
	if (left) {
		for (int i = 0; i < pad; i++)
			eden_fmt_putc(o, ' ');
	}
}

static int
eden_vsnprintf(char *buf, size_t size, const char *fmt, va_list ap)
{
	struct eden_fmt_out o = { buf, size, 0 };
	const char *p = fmt;

	while (*p != '\0') {
		if (*p != '%') {
			eden_fmt_putc(&o, *p++);
			continue;
		}
		p++;
		int left = 0, zero = 0, alt = 0, plus = 0, space = 0;
		int lng = 0; /* 0 int, 1 long/long long/j/z/t, 2 short */
		for (;;) {
			if (*p == '-') { left = 1; p++; }
			else if (*p == '0') { zero = 1; p++; }
			else if (*p == '#') { alt = 1; p++; }
			else if (*p == '+') { plus = 1; p++; }
			else if (*p == ' ') { space = 1; p++; }
			else break;
		}
		int width = 0;
		if (*p == '*') {
			width = va_arg(ap, int);
			if (width < 0) {
				left = 1;
				width = -width;
			}
			p++;
		} else {
			while (*p >= '0' && *p <= '9') {
				width = width * 10 + (*p - '0');
				p++;
			}
		}
		int prec = -1;
		if (*p == '.') {
			p++;
			prec = 0;
			if (*p == '*') {
				prec = va_arg(ap, int);
				p++;
			} else {
				while (*p >= '0' && *p <= '9') {
					prec = prec * 10 + (*p - '0');
					p++;
				}
			}
		}
		if (*p == 'l') {
			lng = 1;
			p++;
			if (*p == 'l') {
				lng = 1;
				p++;
			}
		} else if (*p == 'h') {
			lng = 2;
			p++;
			if (*p == 'h')
				p++;
		} else if (*p == 'j' || *p == 'z' || *p == 't' || *p == 'q' ||
		    *p == 'L') {
			lng = 1;
			p++;
		}
		char spec = *p++;
		switch (spec) {
		case '%':
			eden_fmt_putc(&o, '%');
			break;
		case 'c': {
			char c = (char)va_arg(ap, int);
			eden_fmt_putc(&o, c);
			break;
		}
		case 's': {
			const char *s = va_arg(ap, const char *);
			if (s == NULL)
				s = "(null)";
			int len = (int)strlen(s);
			if (prec >= 0 && prec < len)
				len = prec;
			int pad = width > len ? width - len : 0;
			if (!left)
				for (int i = 0; i < pad; i++)
					eden_fmt_putc(&o, ' ');
			eden_fmt_puts(&o, s, len);
			if (left)
				for (int i = 0; i < pad; i++)
					eden_fmt_putc(&o, ' ');
			break;
		}
		case 'd':
		case 'i': {
			int64_t sv;
			if (lng == 1)
				sv = va_arg(ap, long long);
			else
				sv = va_arg(ap, int);
			if (lng == 2)
				sv = (short)sv;
			uint64_t uv;
			int neg = sv < 0;
			if (neg)
				uv = (uint64_t)(-(sv + 1)) + 1;
			else
				uv = (uint64_t)sv;
			eden_fmt_uint(&o, uv, 10, 0, width, zero, 0, neg,
			    plus, space, left);
			break;
		}
		case 'u':
		case 'x':
		case 'X':
		case 'o': {
			uint64_t uv;
			if (lng == 1)
				uv = va_arg(ap, unsigned long long);
			else
				uv = va_arg(ap, unsigned int);
			if (lng == 2)
				uv = (unsigned short)uv;
			int base = spec == 'u' ? 10 : (spec == 'o' ? 8 : 16);
			eden_fmt_uint(&o, uv, base, spec == 'X', width, zero,
			    alt, 0, 0, 0, left);
			break;
		}
		case 'p': {
			uintptr_t v = (uintptr_t)va_arg(ap, void *);
			if (v == 0) {
				eden_fmt_puts(&o, "(null)", 6);
			} else {
				eden_fmt_puts(&o, "0x", 2);
				eden_fmt_uint(&o, v, 16, 0, 0, 0, 0, 0, 0, 0, 0);
			}
			break;
		}
		default:
			eden_fmt_putc(&o, '%');
			eden_fmt_putc(&o, spec);
			break;
		}
	}
	if (o.size > 0) {
		size_t end = o.len < o.size - 1 ? o.len : o.size - 1;
		o.buf[end] = '\0';
	}
	return (int)o.len;
}

int
eden_printf(const char *fmt, ...)
{
	char buf[EDEN_LOG_BUF];
	va_list ap;
	va_start(ap, fmt);
	int n = eden_vsnprintf(buf, sizeof(buf), fmt, ap);
	va_end(ap);
	eden_io_puts(buf);
	return n;
}

void
eden_panic(const char *fmt, ...)
{
	char buf[EDEN_LOG_BUF];
	va_list ap;
	va_start(ap, fmt);
	eden_vsnprintf(buf, sizeof(buf), fmt, ap);
	va_end(ap);
	eden_io_puts("PANIC: ");
	eden_io_puts(buf);
	eden_io_panic(buf);
}

void
eden_kassert_fail(const char *file, int line, const char *expr)
{
	eden_panic("assertion failed: %s at %s:%d", expr, file, line);
}

void
device_printf(device_t dev, const char *fmt, ...)
{
	char buf[EDEN_LOG_BUF];
	const char *name = dev != NULL ? device_get_nameunit(dev) : "virtio";
	int off = 0;
	size_t nl = strlen(name);
	if (nl > 60)
		nl = 60;
	memcpy(buf, name, nl);
	off = (int)nl;
	if (off + 2 < (int)sizeof(buf)) {
		buf[off++] = ':';
		buf[off++] = ' ';
	}
	va_list ap;
	va_start(ap, fmt);
	eden_vsnprintf(buf + off, sizeof(buf) - off, fmt, ap);
	va_end(ap);
	eden_io_puts(buf);
}

/* ------------------------------------------------------------------ */
/* sbuf / sysctl minimal implementations                               */
/* ------------------------------------------------------------------ */

struct sbuf *
sbuf_new(struct sbuf *s, char *buf, int length, int flags)
{
	if (s == NULL)
		return NULL;
	s->s_buf = buf;
	s->s_size = length > 0 ? (size_t)length : 0;
	s->s_len = 0;
	s->s_flags = flags;
	if (s->s_buf != NULL && s->s_size > 0)
		s->s_buf[0] = '\0';
	return s;
}

void
sbuf_delete(struct sbuf *s)
{
	(void)s;
}

int
sbuf_printf(struct sbuf *s, const char *fmt, ...)
{
	if (s == NULL)
		return -1;
	char tmp[EDEN_LOG_BUF];
	va_list ap;
	va_start(ap, fmt);
	int n = eden_vsnprintf(tmp, sizeof(tmp), fmt, ap);
	va_end(ap);
	if (n < 0)
		return -1;
	if (s->s_buf != NULL && s->s_len < s->s_size) {
		size_t avail = s->s_size - s->s_len;
		if (avail > 0) {
			size_t copy = (size_t)n;
			if (copy >= avail)
				copy = avail - 1;
			memcpy(s->s_buf + s->s_len, tmp, copy);
			s->s_len += copy;
			s->s_buf[s->s_len] = '\0';
		}
	}
	return n;
}

int
sbuf_cat(struct sbuf *s, const char *str)
{
	if (s == NULL || str == NULL)
		return -1;
	return sbuf_printf(s, "%s", str);
}

int
sbuf_finish(struct sbuf *s)
{
	if (s != NULL && s->s_buf != NULL && s->s_size > 0)
		s->s_buf[s->s_len < s->s_size ? s->s_len : s->s_size - 1] = '\0';
	return 0;
}

char *
sbuf_data(struct sbuf *s)
{
	return s != NULL ? s->s_buf : NULL;
}

struct sbuf *
sbuf_new_for_sysctl(struct sbuf *s, char *buf, int length,
    struct sysctl_req *req)
{
	(void)req;
	return sbuf_new(s, buf, length, SBUF_FIXEDLEN);
}

int
sysctl_handle_int(struct sysctl_oid *oidp, void *arg, int flag,
    struct sysctl_req *req)
{
	(void)oidp; (void)arg; (void)flag; (void)req;
	return 0;
}

int
eden_sysctl_dummy(int a, int b, int c, int d, int e, int f, int g, int h,
    int i, int j)
{
	(void)a; (void)b; (void)c; (void)d; (void)e;
	(void)f; (void)g; (void)h; (void)i; (void)j;
	return 0;
}

/* ------------------------------------------------------------------ */
/* Memory, locks                                                      */
/* ------------------------------------------------------------------ */

struct eden_alloc_hdr {
	uint64_t size;
	uint64_t pad;
};

void *
eden_malloc(size_t size, int flags)
{
	if (size == 0)
		size = 1;
	struct eden_alloc_hdr *h = (struct eden_alloc_hdr *)
	    eden_io_alloc(size + sizeof(*h), 0);
	if (h == NULL)
		return NULL;
	h->size = size;
	h->pad = 0;
	void *p = (uint8_t *)h + sizeof(*h);
	if (flags & M_ZERO)
		bzero(p, size);
	return p;
}

void
eden_free(void *ptr)
{
	if (ptr == NULL)
		return;
	struct eden_alloc_hdr *h = (struct eden_alloc_hdr *)
	    ((uint8_t *)ptr - sizeof(*h));
	eden_io_free_mem(h, (size_t)h->size + sizeof(*h));
}

void
mtx_init(struct mtx *m, const char *name, const char *type, int opt)
{
	(void)name; (void)type; (void)opt;
	m->lock = eden_io_lock_alloc();
	m->initialized = (m->lock != NULL);
}

void
mtx_destroy(struct mtx *m)
{
	if (m->lock != NULL) {
		eden_io_lock_free(m->lock);
		m->lock = NULL;
	}
	m->initialized = 0;
}

void
mtx_lock(struct mtx *m)
{
	if (m->lock == NULL) {
		m->lock = eden_io_lock_alloc();
		m->initialized = 1;
	}
	eden_io_lock_lock(m->lock);
}

void
mtx_unlock(struct mtx *m)
{
	if (m->lock != NULL)
		eden_io_lock_unlock(m->lock);
}

void
mtx_assert(struct mtx *m, int what)
{
	(void)m; (void)what;
}

int
mtx_sleep(void *chan, struct mtx *m, int pri, const char *wmsg, int timo)
{
	(void)pri; (void)wmsg;
	void *gl = eden_io_global_lock();
	eden_io_lock_lock(gl);
	mtx_unlock(m);
	uint64_t ms = timo > 0 ? (uint64_t)timo : ~0ULL;
	int r = eden_io_lock_sleep_ms(gl, chan, ms);
	eden_io_lock_unlock(gl);
	mtx_lock(m);
	return (r == 0 ? 0 : EWOULDBLOCK);
}

void
eden_wakeup(void *chan)
{
	void *gl = eden_io_global_lock();
	eden_io_lock_lock(gl);
	eden_io_lock_wakeup(gl, chan);
	eden_io_lock_unlock(gl);
}

/* ------------------------------------------------------------------ */
/* Newbus-style device model                                          */
/* ------------------------------------------------------------------ */

#define EDEN_MAX_CHILDREN 8
#define EDEN_MAX_DRIVERS 4

struct device {
	driver_t *driver;
	void *softc;
	device_t parent;
	device_t children[EDEN_MAX_CHILDREN];
	int nchildren;
	int unit;
	int state;
	int irq_polling;
	void *pci; /* IOPCIDevice * */
	char nameunit[48];
	char desc[128];
	struct sysctl_ctx_list sysctl_ctx;
	struct sysctl_oid *sysctl_tree;
};

struct eden_driver_reg {
	const char *busname;
	void *driver;
};
static struct eden_driver_reg eden_drivers[EDEN_MAX_DRIVERS];
static int eden_ndrivers;

struct eden_unit_reg {
	char name[32];
	int next;
};
static struct eden_unit_reg eden_units[8];
static int eden_nunits;

static void *
eden_dev_method_driver(driver_t *drv, const char *name)
{
	if (drv == NULL || drv->methods == NULL)
		return NULL;
	for (device_method_t *m = drv->methods; m->name != NULL; m++) {
		if (strcmp(m->name, name) == 0)
			return m->func;
	}
	return NULL;
}

void *
eden_dev_method(device_t dev, const char *name)
{
	if (dev == NULL || dev->driver == NULL ||
	    dev->driver->methods == NULL)
		return NULL;
	for (device_method_t *m = dev->driver->methods;
	    m->name != NULL; m++) {
		if (strcmp(m->name, name) == 0)
			return m->func;
	}
	return NULL;
}

static int
eden_take_unit(const char *name)
{
	for (int i = 0; i < eden_nunits; i++) {
		if (strcmp(eden_units[i].name, name) == 0)
			return eden_units[i].next++;
	}
	if (eden_nunits < (int)(sizeof(eden_units) / sizeof(eden_units[0]))) {
		int idx = eden_nunits++;
		memset(&eden_units[idx], 0, sizeof(eden_units[idx]));
		strlcpy(eden_units[idx].name, name, sizeof(eden_units[idx].name));
		eden_units[idx].next = 1;
		return 0;
	}
	return 0;
}

static void
eden_build_nameunit(device_t dev)
{
	const char *name = dev->driver != NULL ? dev->driver->name : "virtio";
	if (dev->unit < 0)
		dev->unit = eden_take_unit(name);
	int unit = dev->unit;
	char num[16];
	int ni = 0;
	unsigned u = unit < 0 ? 0u : (unsigned)unit;
	do {
		num[ni++] = (char)('0' + (u % 10));
		u /= 10;
	} while (u != 0 && ni < (int)sizeof(num) - 1);
	strlcpy(dev->nameunit, name, sizeof(dev->nameunit));
	size_t l = strlen(dev->nameunit);
	for (int i = ni - 1; i >= 0 && l + 1 < sizeof(dev->nameunit); i--)
		dev->nameunit[l++] = num[i];
	dev->nameunit[l] = '\0';
}

static device_t
eden_device_new(driver_t *driver, device_t parent, void *pci, int unit)
{
	device_t dev = (device_t)eden_malloc(sizeof(*dev), M_WAITOK | M_ZERO);
	if (dev == NULL)
		return NULL;
	dev->driver = driver;
	dev->parent = parent;
	dev->pci = pci;
	dev->unit = unit;
	if (driver != NULL) {
		if (driver->size > 0) {
			dev->softc = eden_malloc((size_t)driver->size,
			    M_WAITOK | M_ZERO);
			if (dev->softc == NULL) {
				eden_free(dev);
				return NULL;
			}
		}
		if (unit < 0)
			dev->unit = eden_take_unit(driver->name);
		eden_build_nameunit(dev);
	}
	return dev;
}

void
eden_vio_register_driver(const char *busname, void *driver)
{
	if (busname == NULL || driver == NULL)
		return;
	for (int i = 0; i < eden_ndrivers; i++) {
		if (eden_drivers[i].driver == driver)
			return;
	}
	if (eden_ndrivers < EDEN_MAX_DRIVERS) {
		eden_drivers[eden_ndrivers].busname = busname;
		eden_drivers[eden_ndrivers].driver = driver;
		eden_ndrivers++;
	}
}

void *
device_get_softc(device_t dev)
{
	return dev != NULL ? dev->softc : NULL;
}

device_t
device_get_parent(device_t dev)
{
	return dev != NULL ? dev->parent : NULL;
}

int
device_get_unit(device_t dev)
{
	return dev != NULL ? dev->unit : -1;
}

const char *
device_get_nameunit(device_t dev)
{
	if (dev == NULL)
		return "virtio";
	if (dev->nameunit[0] == '\0')
		eden_build_nameunit(dev);
	return dev->nameunit;
}

const char *
device_get_name(device_t dev)
{
	if (dev == NULL)
		return NULL;
	return dev->driver != NULL ? dev->driver->name : "virtio";
}

void
device_set_desc(device_t dev, const char *desc)
{
	if (dev == NULL || desc == NULL)
		return;
	strlcpy(dev->desc, desc, sizeof(dev->desc));
}

void
device_set_descf(device_t dev, const char *fmt, ...)
{
	if (dev == NULL)
		return;
	va_list ap;
	va_start(ap, fmt);
	eden_vsnprintf(dev->desc, sizeof(dev->desc), fmt, ap);
	va_end(ap);
}

struct sysctl_ctx_list *
device_get_sysctl_ctx(device_t dev)
{
	return dev != NULL ? &dev->sysctl_ctx : NULL;
}

struct sysctl_oid *
device_get_sysctl_tree(device_t dev)
{
	return dev != NULL ? dev->sysctl_tree : NULL;
}

int
device_get_state(device_t dev)
{
	return dev != NULL ? dev->state : DS_NOTPRESENT;
}

device_t
device_add_child(device_t parent, const char *name, int unit)
{
	if (parent == NULL ||
	    parent->nchildren >= EDEN_MAX_CHILDREN)
		return NULL;
	device_t child = eden_device_new(NULL, parent, NULL, unit);
	if (child == NULL)
		return NULL;
	(void)name;
	parent->children[parent->nchildren++] = child;
	return child;
}

int
device_delete_child(device_t parent, device_t child)
{
	(void)parent; (void)child;
	return 0;
}

int
device_probe(device_t dev)
{
	if (dev == NULL)
		return EINVAL;
	if (dev->driver != NULL)
		return 0;
	const char *busname = (dev->parent != NULL &&
	    dev->parent->driver != NULL) ? dev->parent->driver->name : NULL;
	if (busname == NULL)
		return ENXIO;
	for (int i = 0; i < eden_ndrivers; i++) {
		if (strcmp(eden_drivers[i].busname, busname) != 0)
			continue;
		driver_t *drv = (driver_t *)eden_drivers[i].driver;
		int (*probe_fn)(device_t) = (int (*)(device_t))
		    eden_dev_method_driver(drv, "device_probe");
		if (probe_fn == NULL)
			continue;
		if (probe_fn(dev) == 0) {
			dev->driver = drv;
			if (drv->size > 0) {
				dev->softc = eden_malloc((size_t)drv->size,
				    M_WAITOK | M_ZERO);
				if (dev->softc == NULL)
					return ENOMEM;
			}
			if (dev->unit < 0)
				dev->unit = eden_take_unit(drv->name);
			eden_build_nameunit(dev);
			return 0;
		}
	}
	return ENXIO;
}

int
device_attach(device_t dev)
{
	if (dev == NULL || dev->driver == NULL)
		return ENXIO;
	if (dev->state == DS_ATTACHED)
		return 0;
	int (*fn)(device_t) = (int (*)(device_t))
	    eden_dev_method(dev, "device_attach");
	if (fn == NULL)
		return ENXIO;
	int err = fn(dev);
	if (err == 0)
		dev->state = DS_ATTACHED;
	return err;
}

int
device_detach(device_t dev)
{
	if (dev == NULL)
		return 0;
	if (dev->state != DS_ATTACHED)
		return 0;
	int (*fn)(device_t) = (int (*)(device_t))
	    eden_dev_method(dev, "device_detach");
	int err = 0;
	if (fn != NULL)
		err = fn(dev);
	dev->state = DS_NOTPRESENT;
	return err;
}

int
device_suspend(device_t dev)
{
	int (*fn)(device_t) = (int (*)(device_t))
	    eden_dev_method(dev, "device_suspend");
	return fn != NULL ? fn(dev) : 0;
}

int
device_resume(device_t dev)
{
	int (*fn)(device_t) = (int (*)(device_t))
	    eden_dev_method(dev, "device_resume");
	return fn != NULL ? fn(dev) : 0;
}

int
device_shutdown(device_t dev)
{
	int (*fn)(device_t) = (int (*)(device_t))
	    eden_dev_method(dev, "device_shutdown");
	return fn != NULL ? fn(dev) : 0;
}

int
bus_generic_detach(device_t dev)
{
	if (dev == NULL)
		return 0;
	for (int i = 0; i < dev->nchildren; i++) {
		device_t child = dev->children[i];
		(void)device_detach(child);
		void (*detached)(device_t, device_t) =
		    (void (*)(device_t, device_t))
		    eden_dev_method(dev, "bus_child_detached");
		if (detached != NULL)
			detached(dev, child);
	}
	return 0;
}

int
bus_generic_suspend(device_t dev)
{
	for (int i = 0; i < dev->nchildren; i++)
		(void)device_suspend(dev->children[i]);
	return 0;
}

int
bus_generic_resume(device_t dev)
{
	for (int i = 0; i < dev->nchildren; i++)
		(void)device_resume(dev->children[i]);
	return 0;
}

int
bus_generic_shutdown(device_t dev)
{
	for (int i = 0; i < dev->nchildren; i++)
		(void)device_shutdown(dev->children[i]);
	return 0;
}

int
bus_child_detached(device_t dev, device_t child)
{
	void (*detached)(device_t, device_t) =
	    (void (*)(device_t, device_t))
	    eden_dev_method(dev, "bus_child_detached");
	if (detached != NULL)
		detached(dev, child);
	return 0;
}

/* ------------------------------------------------------------------ */
/* PCI                                                                */
/* ------------------------------------------------------------------ */

static void *
eden_dev_pci(device_t dev)
{
	while (dev != NULL) {
		if (dev->pci != NULL)
			return dev->pci;
		dev = dev->parent;
	}
	return NULL;
}

void
pci_enable_busmaster(device_t dev)
{
	void *pci = eden_dev_pci(dev);
	if (pci != NULL)
		eden_io_pci_enable(pci);
}

int
pci_get_vendor(device_t dev)
{
	void *pci = eden_dev_pci(dev);
	return pci != NULL ? (int)eden_io_pci_read16(pci, 0x00) : 0xffff;
}

int
pci_get_device(device_t dev)
{
	void *pci = eden_dev_pci(dev);
	return pci != NULL ? (int)eden_io_pci_read16(pci, 0x02) : 0xffff;
}

int
pci_get_subvendor(device_t dev)
{
	void *pci = eden_dev_pci(dev);
	return pci != NULL ? (int)eden_io_pci_read16(pci, 0x2c) : 0;
}

int
pci_get_subdevice(device_t dev)
{
	void *pci = eden_dev_pci(dev);
	return pci != NULL ? (int)eden_io_pci_read16(pci, 0x2e) : 0;
}

uint32_t
pci_read_config(device_t dev, int reg, int width)
{
	void *pci = eden_dev_pci(dev);
	if (pci == NULL)
		return 0xffffffffu;
	uint32_t off = (uint32_t)reg;
	if (width == 1)
		return eden_io_pci_read8(pci, off);
	if (width == 2)
		return eden_io_pci_read16(pci, off);
	return eden_io_pci_read32(pci, off);
}

int
pci_find_cap(device_t dev, int capid, int *capreg)
{
	int status = (int)pci_read_config(dev, 0x06, 2);
	if ((status & 0x10) == 0)
		return ENOENT;
	int ptr = (int)(pci_read_config(dev, 0x34, 1) & 0xfc);
	int guard = 0;
	while (ptr >= 0x40 && ptr < 0x100 && guard++ < 48) {
		int id = (int)pci_read_config(dev, ptr, 1);
		int next = (int)(pci_read_config(dev, ptr + 1, 1) & 0xfc);
		if (id == capid) {
			if (capreg != NULL)
				*capreg = ptr;
			return 0;
		}
		if (next == ptr)
			break;
		ptr = next;
	}
	return ENOENT;
}

int
pci_find_next_cap(device_t dev, int capid, int start, int *capreg)
{
	int ptr = (int)(pci_read_config(dev, start + 1, 1) & 0xfc);
	int guard = 0;
	while (ptr >= 0x40 && ptr < 0x100 && guard++ < 48) {
		int id = (int)pci_read_config(dev, ptr, 1);
		int next = (int)(pci_read_config(dev, ptr + 1, 1) & 0xfc);
		if (id == capid) {
			if (capreg != NULL)
				*capreg = ptr;
			return 0;
		}
		if (next == ptr)
			break;
		ptr = next;
	}
	return ENOENT;
}

int
pci_msix_table_bar(device_t dev)
{
	void *pci = eden_dev_pci(dev);
	return pci != NULL ? eden_io_pci_msix_table_bar(pci) : -1;
}

int
pci_msi_count(device_t dev)
{
	(void)dev;
	return 0;
}

int
pci_msix_count(device_t dev)
{
	(void)dev;
	return 0;
}

int
pci_alloc_msi(device_t dev, int *count)
{
	(void)dev; (void)count;
	return ENXIO;
}

int
pci_alloc_msix(device_t dev, int *count)
{
	(void)dev; (void)count;
	return ENXIO;
}

void
pci_release_msi(device_t dev)
{
	(void)dev;
}

/* ------------------------------------------------------------------ */
/* Resource / MMIO                                                    */
/* ------------------------------------------------------------------ */

struct resource {
	int type;
	int rid;
	void *barmap;
	uint8_t *base;
	uint64_t paddr;
	uint64_t length;
	void *intr;
	device_t dev;
};

struct resource *
bus_alloc_resource(device_t dev, int type, int *rid, bus_addr_t start,
    bus_addr_t end, bus_size_t count, int flags)
{
	(void)start; (void)end; (void)count;
	if (dev == NULL || rid == NULL)
		return NULL;
	if (type == SYS_RES_IRQ) {
		struct resource *res = (struct resource *)eden_malloc(
		    sizeof(*res), M_WAITOK | M_ZERO);
		if (res == NULL)
			return NULL;
		res->type = type;
		res->rid = *rid;
		res->dev = dev;
		return res;
	}
	if (type != SYS_RES_MEMORY)
		return NULL;
	void *pci = eden_dev_pci(dev);
	if (pci == NULL)
		return NULL;
	int bar = -1;
	if (*rid >= 0x10 && *rid <= 0x24 && ((*rid - 0x10) % 4) == 0)
		bar = (*rid - 0x10) / 4;
	else if (*rid >= 0 && *rid < 6)
		bar = *rid;
	if (bar < 0)
		return NULL;
	uint8_t *base = NULL;
	uint64_t len = 0, paddr = 0;
	void *map = eden_io_barmap_create(pci, bar, &base, &len, &paddr);
	if (map == NULL)
		return NULL;
	struct resource *res = (struct resource *)eden_malloc(sizeof(*res),
	    M_WAITOK | M_ZERO);
	if (res == NULL) {
		eden_io_barmap_destroy(map);
		return NULL;
	}
	res->type = type;
	res->rid = *rid;
	res->barmap = map;
	res->base = base;
	res->paddr = paddr;
	res->length = len;
	res->dev = dev;
	(void)flags;
	return res;
}

int
bus_release_resource(device_t dev, int type, int rid, struct resource *res)
{
	(void)dev; (void)type; (void)rid;
	if (res == NULL)
		return 0;
	if (res->intr != NULL) {
		eden_io_intr_destroy(res->intr);
		res->intr = NULL;
	}
	if (res->barmap != NULL)
		eden_io_barmap_destroy(res->barmap);
	eden_free(res);
	return 0;
}

int
bus_map_resource(device_t dev, int type, struct resource *res,
    struct resource_map_request *req, struct resource_map *map)
{
	(void)dev; (void)type;
	if (res == NULL || req == NULL || map == NULL)
		return EINVAL;
	uint64_t off = req->offset;
	uint64_t len = req->length;
	if (off > res->length || len > res->length - off)
		return EINVAL;
	map->r_bushandle = (bus_addr_t)(res->base + off);
	map->r_busaddr = res->paddr + off;
	map->r_size = len;
	return 0;
}

int
bus_unmap_resource(device_t dev, int type, struct resource *res,
    struct resource_map *map)
{
	(void)dev; (void)type; (void)res;
	if (map != NULL)
		bzero(map, sizeof(*map));
	return 0;
}

uint8_t
eden_bus_read_1(struct resource_map *map, bus_size_t off)
{
	return eden_io_mmio_read1((uint8_t *)map->r_bushandle + off);
}

uint16_t
eden_bus_read_2(struct resource_map *map, bus_size_t off)
{
	return eden_io_mmio_read2((uint8_t *)map->r_bushandle + off);
}

uint32_t
eden_bus_read_4(struct resource_map *map, bus_size_t off)
{
	return eden_io_mmio_read4((uint8_t *)map->r_bushandle + off);
}

void
eden_bus_write_1(struct resource_map *map, bus_size_t off, uint8_t val)
{
	eden_io_mmio_write1((uint8_t *)map->r_bushandle + off, val);
}

void
eden_bus_write_2(struct resource_map *map, bus_size_t off, uint16_t val)
{
	eden_io_mmio_write2((uint8_t *)map->r_bushandle + off, val);
}

void
eden_bus_write_4(struct resource_map *map, bus_size_t off, uint32_t val)
{
	eden_io_mmio_write4((uint8_t *)map->r_bushandle + off, val);
}

int
bus_setup_intr(device_t dev, struct resource *res, int flags,
    driver_filter_t filter, driver_intr_t handler, void *arg, void **cookie)
{
	(void)flags;
	if (res == NULL || dev == NULL)
		return EINVAL;
	void *pci = eden_dev_pci(dev);
	if (pci == NULL)
		return ENXIO;
	if (res->intr == NULL) {
		int polled = 0;
		res->intr = eden_io_intr_create(pci,
		    (eden_io_intr_filter)filter,
		    (eden_io_intr_cb)handler, arg, &polled);
		if (res->intr != NULL && polled == -1)
			dev->irq_polling = 1;
	}
	if (res->intr == NULL)
		return ENXIO;
	if (cookie != NULL)
		*cookie = res->intr;
	return 0;
}

int
bus_teardown_intr(device_t dev, struct resource *res, void *cookie)
{
	(void)dev; (void)cookie;
	if (res != NULL && res->intr != NULL) {
		eden_io_intr_destroy(res->intr);
		res->intr = NULL;
	}
	return 0;
}

/* ------------------------------------------------------------------ */
/* busdma                                                             */
/* ------------------------------------------------------------------ */

bus_dma_tag_t
bus_get_dma_tag(device_t dev)
{
	(void)dev;
	return NULL;
}

int
bus_dma_tag_create(bus_dma_tag_t parent, bus_size_t alignment,
    bus_size_t boundary, bus_addr_t lowaddr, bus_addr_t highaddr,
    void *filter, void *filterarg, bus_size_t maxsize, int nsegments,
    bus_size_t maxsegsize, int flags, bus_dma_lock_cb lockfunc,
    void *lockarg, bus_dma_tag_t *dmat)
{
	(void)parent; (void)boundary; (void)lowaddr; (void)highaddr;
	(void)filter; (void)filterarg; (void)lockfunc; (void)lockarg;
	if (dmat == NULL)
		return EINVAL;
	struct bus_dma_tag *tag = (struct bus_dma_tag *)eden_malloc(
	    sizeof(*tag), M_WAITOK | M_ZERO);
	if (tag == NULL)
		return ENOMEM;
	tag->alignment = alignment;
	tag->maxsize = maxsize;
	tag->nsegments = nsegments;
	tag->maxsegsize = maxsegsize;
	tag->flags = flags;
	*dmat = tag;
	return 0;
}

int
bus_dma_tag_destroy(bus_dma_tag_t dmat)
{
	if (dmat != NULL)
		eden_free(dmat);
	return 0;
}

static bus_dmamap_t
eden_map_alloc(bus_dma_tag_t dmat, int maxsegs)
{
	bus_dmamap_t map = (bus_dmamap_t)eden_malloc(sizeof(*map),
	    M_WAITOK | M_ZERO);
	if (map == NULL)
		return NULL;
	if (maxsegs < 1)
		maxsegs = 1;
	map->tag = dmat;
	map->maxsegs = maxsegs;
	map->segs = (bus_dma_segment_t *)eden_malloc(
	    sizeof(bus_dma_segment_t) * (size_t)maxsegs,
	    M_WAITOK | M_ZERO);
	if (map->segs == NULL) {
		eden_free(map);
		return NULL;
	}
	return map;
}

static void
eden_map_free(bus_dmamap_t map)
{
	if (map == NULL)
		return;
	if (map->segs != NULL)
		eden_free(map->segs);
	eden_free(map);
}

int
bus_dmamap_create(bus_dma_tag_t dmat, int flags, bus_dmamap_t *mapp)
{
	(void)flags;
	if (dmat == NULL || mapp == NULL)
		return EINVAL;
	int maxsegs = dmat->nsegments > 0 ? dmat->nsegments : 64;
	bus_dmamap_t map = eden_map_alloc(dmat, maxsegs);
	if (map == NULL)
		return ENOMEM;
	*mapp = map;
	return 0;
}

int
bus_dmamap_destroy(bus_dma_tag_t dmat, bus_dmamap_t map)
{
	(void)dmat;
	if (map != NULL && map->dma_handle != NULL) {
		eden_io_dma_free(map->dma_handle);
		map->dma_handle = NULL;
	}
	eden_map_free(map);
	return 0;
}

int
bus_dmamem_alloc(bus_dma_tag_t dmat, void **vaddr, int flags,
    bus_dmamap_t *mapp)
{
	if (dmat == NULL || vaddr == NULL || mapp == NULL)
		return EINVAL;
	size_t len = dmat->maxsize > 0 ? (size_t)dmat->maxsize : PAGE_SIZE;
	size_t align = dmat->alignment > 0 ? (size_t)dmat->alignment : 1;
	uint64_t paddr = 0;
	void *va = NULL;
	size_t got = 0;
	void *handle = eden_io_dma_alloc(len, align, &paddr, &va, &got);
	if (handle == NULL)
		return ENOMEM;
	bus_dmamap_t map = eden_map_alloc(dmat, 1);
	if (map == NULL) {
		eden_io_dma_free(handle);
		return ENOMEM;
	}
	map->dma_handle = handle;
	map->mem_va = va;
	map->mem_paddr = paddr;
	map->mem_size = got;
	if (flags & BUS_DMA_ZERO)
		bzero(va, len);
	*vaddr = va;
	*mapp = map;
	return 0;
}

void
bus_dmamem_free(bus_dma_tag_t dmat, void *vaddr, bus_dmamap_t map)
{
	(void)dmat; (void)vaddr;
	if (map == NULL)
		return;
	if (map->dma_handle != NULL) {
		eden_io_dma_free(map->dma_handle);
		map->dma_handle = NULL;
	}
	eden_map_free(map);
}

int
bus_dmamap_load(bus_dma_tag_t dmat, bus_dmamap_t map, void *buf,
    bus_size_t buflen, bus_dma_segment_cb callback, void *callback_arg,
    int flags)
{
	(void)dmat; (void)flags;
	if (map == NULL) {
		if (callback != NULL)
			callback(callback_arg, NULL, 0, EINVAL);
		return EINVAL;
	}
	int err = 0;
	int n = 0;
	if (map->dma_handle != NULL && map->mem_va == buf) {
		map->segs[0].ds_addr = map->mem_paddr;
		map->segs[0].ds_len = buflen > 0 ? buflen : map->mem_size;
		n = 1;
	} else {
		struct eden_io_seg *tmp = (struct eden_io_seg *)
		    eden_malloc(sizeof(*tmp) * (size_t)map->maxsegs,
		    M_NOWAIT);
		if (tmp == NULL)
			err = ENOMEM;
		else {
			err = eden_io_va_segments(buf, (size_t)buflen, tmp,
			    map->maxsegs, &n);
			if (err == 0) {
				for (int i = 0; i < n; i++) {
					map->segs[i].ds_addr = tmp[i].addr;
					map->segs[i].ds_len = tmp[i].len;
				}
			}
			eden_free(tmp);
		}
	}
	if (err != 0)
		n = 0;
	map->nsegs = n;
	if (callback != NULL)
		callback(callback_arg, map->segs, n, err);
	return err;
}

int
bus_dmamap_load_bio(bus_dma_tag_t dmat, bus_dmamap_t map, struct bio *bp,
    bus_dma_segment_cb callback, void *callback_arg, int flags)
{
	(void)dmat; (void)flags;
	if (map == NULL || bp == NULL) {
		if (callback != NULL)
			callback(callback_arg, NULL, 0, EINVAL);
		return EINVAL;
	}
	struct eden_io_seg *tmp = (struct eden_io_seg *)
	    eden_malloc(sizeof(*tmp) * (size_t)map->maxsegs, M_NOWAIT);
	if (tmp == NULL) {
		if (callback != NULL)
			callback(callback_arg, NULL, 0, ENOMEM);
		return ENOMEM;
	}
	int n = 0;
	int err;
	if (bp->bio_mem != NULL)
		err = eden_io_mem_segments(bp->bio_mem, 0,
		    (size_t)bp->bio_bcount, tmp, map->maxsegs, &n);
	else
		err = eden_io_va_segments(bp->bio_data,
		    (size_t)bp->bio_bcount, tmp, map->maxsegs, &n);
	if (err == 0 && n == 0 && bp->bio_bcount > 0)
		err = EIO;
	if (err == 0) {
		for (int i = 0; i < n; i++) {
			map->segs[i].ds_addr = tmp[i].addr;
			map->segs[i].ds_len = tmp[i].len;
		}
	}
	eden_free(tmp);
	if (err != 0)
		n = 0;
	map->nsegs = n;
	if (callback != NULL)
		callback(callback_arg, map->segs, n, err);
	return err;
}

void
bus_dmamap_unload(bus_dma_tag_t dmat, bus_dmamap_t map)
{
	(void)dmat;
	if (map != NULL)
		map->nsegs = 0;
}

void
bus_dmamap_sync(bus_dma_tag_t dmat, bus_dmamap_t map, int op)
{
	(void)dmat; (void)map; (void)op;
	eden_io_barrier();
}

/* ------------------------------------------------------------------ */
/* sglist                                                             */
/* ------------------------------------------------------------------ */

struct sglist *
sglist_alloc(int nseg, int mflags)
{
	(void)mflags;
	if (nseg < 1)
		nseg = 1;
	struct sglist *sg = (struct sglist *)eden_malloc(
	    sizeof(*sg) + sizeof(struct sglist_seg) * (size_t)nseg,
	    M_WAITOK | M_ZERO);
	if (sg == NULL)
		return NULL;
	sg->sg_segs = (struct sglist_seg *)(sg + 1);
	sg->sg_nseg = 0;
	/* One spare slot so the driver's "== sg_maxseg" overflow check is not
	 * mistaken for a full list. */
	sg->sg_maxseg = nseg + 1;
	return sg;
}

void
sglist_free(struct sglist *sg)
{
	if (sg != NULL)
		eden_free(sg);
}

void
sglist_reset(struct sglist *sg)
{
	if (sg != NULL)
		sg->sg_nseg = 0;
}

/*
 * Unlike FreeBSD's sglist(9), adjacent ranges are not joined. virtio_blk counts
 * on the status byte keeping its own descriptor, and here it starts a page of
 * its own, so data that ends on the previous page would swallow it.
 */
int
sglist_append_phys(struct sglist *sg, vm_paddr_t addr, size_t len)
{
	if (sg == NULL)
		return EINVAL;
	if (len == 0)
		return 0;
	if (sg->sg_nseg >= sg->sg_maxseg)
		return E2BIG;
	sg->sg_segs[sg->sg_nseg].ss_paddr = addr;
	sg->sg_segs[sg->sg_nseg].ss_len = len;
	sg->sg_nseg++;
	return 0;
}

int
sglist_count(void *buf, size_t size)
{
	struct eden_io_seg segs[2];
	int n = 0;
	int err = eden_io_va_segments(buf, size, segs, 2, &n);
	if (err == EMSGSIZE)
		return 3;
	if (err != 0)
		return 0;
	return n;
}

int
sglist_append(struct sglist *sg, void *buf, size_t len)
{
	if (sg == NULL)
		return EINVAL;
	if (len == 0)
		return 0;
	struct eden_io_seg *tmp = (struct eden_io_seg *)
	    eden_malloc(sizeof(*tmp) * (size_t)sg->sg_maxseg, M_NOWAIT);
	if (tmp == NULL)
		return ENOMEM;
	int n = 0;
	int err = eden_io_va_segments(buf, len, tmp, sg->sg_maxseg, &n);
	if (err == 0) {
		for (int i = 0; i < n; i++) {
			err = sglist_append_phys(sg, tmp[i].addr,
			    (size_t)tmp[i].len);
			if (err != 0)
				break;
		}
	}
	eden_free(tmp);
	return err;
}

int
sglist_append_bio(struct sglist *sg, struct bio *bp)
{
	if (sg == NULL || bp == NULL)
		return EINVAL;
	if (bp->bio_bcount == 0)
		return 0;
	struct eden_io_seg *tmp = (struct eden_io_seg *)
	    eden_malloc(sizeof(*tmp) * (size_t)sg->sg_maxseg, M_NOWAIT);
	if (tmp == NULL)
		return ENOMEM;
	int n = 0;
	int err;
	if (bp->bio_mem != NULL)
		err = eden_io_mem_segments(bp->bio_mem, 0,
		    (size_t)bp->bio_bcount, tmp, sg->sg_maxseg, &n);
	else
		err = eden_io_va_segments(bp->bio_data,
		    (size_t)bp->bio_bcount, tmp, sg->sg_maxseg, &n);
	if (err == 0) {
		for (int i = 0; i < n; i++) {
			err = sglist_append_phys(sg, tmp[i].addr,
			    (size_t)tmp[i].len);
			if (err != 0)
				break;
		}
	}
	eden_free(tmp);
	return err;
}

/* ------------------------------------------------------------------ */
/* VirtIO transport/queue API for the C++ wrapper                     */
/* ------------------------------------------------------------------ */

void *
eden_vio_pci_attach(void *iopci)
{
	if (iopci == NULL)
		return NULL;
	driver_t *drv = __eden_driver_virtio_pci_modern_pci;
	if (drv == NULL)
		return NULL;
	device_t dev = eden_device_new(drv, NULL, iopci, -1);
	if (dev == NULL)
		return NULL;
	int (*probe_fn)(device_t) = (int (*)(device_t))
	    eden_dev_method(dev, "device_probe");
	if (probe_fn != NULL) {
		int err = probe_fn(dev);
		if (err != 0) {
			device_printf(dev, "probe failed: %d\n", err);
			return NULL;
		}
	}
	int err = device_attach(dev);
	if (err != 0) {
		device_printf(dev, "attach failed: %d\n", err);
		return NULL;
	}
	return dev;
}

int
eden_vio_pci_detach(void *pci_dev)
{
	device_t dev = (device_t)pci_dev;
	if (dev == NULL)
		return 0;
	return device_detach(dev);
}

void *
eden_vio_child(void *pci_dev)
{
	device_t dev = (device_t)pci_dev;
	if (dev == NULL || dev->nchildren == 0)
		return NULL;
	return dev->children[0];
}

int
eden_vio_device_features(void *child, uint32_t *lo, uint32_t *hi)
{
	device_t cdev = (device_t)child;
	if (cdev == NULL)
		return EINVAL;
	device_t parent = device_get_parent(cdev);
	if (parent == NULL)
		return ENXIO;
	uint64_t features = VIRTIO_BUS_NEGOTIATE_FEATURES(parent, ~0ULL);
	if (lo != NULL)
		*lo = (uint32_t)features;
	if (hi != NULL)
		*hi = (uint32_t)(features >> 32);
	return 0;
}

int
eden_vio_negotiate(void *child, uint32_t lo, uint32_t hi)
{
	device_t cdev = (device_t)child;
	if (cdev == NULL)
		return EINVAL;
	uint64_t features = ((uint64_t)hi << 32) | (uint64_t)lo;
	(void)virtio_negotiate_features(cdev, features);
	int err = virtio_finalize_features(cdev);
	return err;
}

void
eden_vio_set_driver_ok(void *child)
{
	device_t cdev = (device_t)child;
	if (cdev == NULL)
		return;
	device_t parent = device_get_parent(cdev);
	if (parent != NULL)
		VIRTIO_BUS_REINIT_COMPLETE(parent);
}

int
eden_vio_alloc_virtqueues(void *child, int nvqs, void **out_vqs,
    uint16_t *out_sizes)
{
	device_t cdev = (device_t)child;
	if (cdev == NULL || nvqs <= 0 || out_vqs == NULL)
		return EINVAL;
	struct vq_alloc_info *info = (struct vq_alloc_info *)eden_malloc(
	    sizeof(*info) * (size_t)nvqs, M_WAITOK | M_ZERO);
	if (info == NULL)
		return ENOMEM;
	for (int i = 0; i < nvqs; i++) {
		snprintf(info[i].vqai_name, VIRTQUEUE_MAX_NAME_SZ,
		    "virtio vq%d", i);
		info[i].vqai_maxindirsz = VIRTIO_MAX_INDIRECT;
		info[i].vqai_intr = NULL;
		info[i].vqai_intr_arg = NULL;
		info[i].vqai_vq = (struct virtqueue **)&out_vqs[i];
	}
	int err = virtio_alloc_virtqueues(cdev, nvqs, info);
	if (err == 0) {
		for (int i = 0; i < nvqs; i++) {
			struct virtqueue *vq = (struct virtqueue *)out_vqs[i];
			if (out_sizes != NULL && vq != NULL)
				out_sizes[i] = (uint16_t)virtqueue_size(vq);
		}
	}
	eden_free(info);
	return err;
}

int
eden_vio_register_msix(void *child, uint32_t queue_index,
    uint16_t queue_vector, uint16_t config_vector)
{
	device_t cdev = (device_t)child;
	if (cdev == NULL)
		return EINVAL;
	device_t parent = device_get_parent(cdev);
	if (parent == NULL)
		return ENXIO;
	struct vtpci_interrupt cfg;
	struct vtpci_interrupt vq;
	bzero(&cfg, sizeof(cfg));
	bzero(&vq, sizeof(vq));
	cfg.vti_rid = config_vector == 0xffff ? 0 :
	    (int)config_vector + 1;
	vq.vti_rid = queue_vector == 0xffff ? 0 :
	    (int)queue_vector + 1;
	int err = VIRTIO_PCI_REGISTER_CFG_MSIX(parent,
	    config_vector == 0xffff ? NULL : &cfg);
	if (err != 0)
		return err;
	err = VIRTIO_PCI_REGISTER_VQ_MSIX(parent, (int)queue_index,
	    queue_vector == 0xffff ? NULL : &vq);
	return err;
}

uint8_t
eden_vio_read_isr(void *child)
{
	device_t cdev = (device_t)child;
	if (cdev == NULL)
		return 0;
	device_t parent = device_get_parent(cdev);
	if (parent == NULL)
		return 0;
	return VIRTIO_PCI_READ_ISR(parent);
}

void
eden_vio_vq_notify(void *vq)
{
	if (vq != NULL)
		virtqueue_notify((struct virtqueue *)vq);
}

void *
eden_vio_vq_dequeue(void *vq, uint32_t *len)
{
	if (vq == NULL)
		return NULL;
	return virtqueue_dequeue((struct virtqueue *)vq, len);
}

int
eden_vio_vq_nused(void *vq)
{
	if (vq == NULL)
		return 0;
	return virtqueue_nused((struct virtqueue *)vq);
}

int
eden_vio_vq_size(void *vq)
{
	if (vq == NULL)
		return 0;
	return virtqueue_size((struct virtqueue *)vq);
}

int
eden_vio_vq_enable_intr(void *vq)
{
	if (vq == NULL)
		return 0;
	return virtqueue_enable_intr((struct virtqueue *)vq);
}

void
eden_vio_vq_disable_intr(void *vq)
{
	if (vq != NULL)
		virtqueue_disable_intr((struct virtqueue *)vq);
}

int
eden_vio_irq_polling(void *child)
{
	device_t cdev = (device_t)child;
	if (cdev == NULL)
		return 1;
	device_t parent = device_get_parent(cdev);
	return (parent != NULL ? parent->irq_polling : 1);
}

uint16_t
eden_vio_max_vq_size(void *child, uint16_t index)
{
	device_t cdev = (device_t)child;
	if (cdev == NULL)
		return 0;
	device_t parent = device_get_parent(cdev);
	if (parent == NULL)
		return 0;
	return VIRTIO_PCI_GET_VQ_SIZE(parent, (int)index);
}

int
eden_vio_enqueue_chain(void *vqptr, const uint64_t *addrs,
    const uint32_t *lens, const uint8_t *writes, unsigned count, void *cookie)
{
	struct virtqueue *vq = (struct virtqueue *)vqptr;
	if (vq == NULL || addrs == NULL || lens == NULL || count == 0 ||
	    count > 4096)
		return -1;
	if (count > VIRTIO_MAX_INDIRECT) {
		/* Only direct descriptors can carry more than the indirect max,
		 * and only if the ring itself is large enough. */
		if ((int)count > virtqueue_size(vq))
			return -1;
	}
	int readable = 0;
	int seen_write = 0;
	for (unsigned i = 0; i < count; i++) {
		int wr = writes != NULL ? (writes[i] != 0) : 0;
		if (wr)
			seen_write = 1;
		else if (seen_write)
			return -1;
		else
			readable++;
	}
	/* Sound submits short chains under a spinlock: no allocation there. */
	struct sglist_seg segs[8];
	struct sglist local = { segs, 0, 9 };
	struct sglist *sg = &local;
	if (count > 8) {
		sg = sglist_alloc((int)count, M_NOWAIT);
		if (sg == NULL)
			return -1;
	}
	for (unsigned i = 0; i < count; i++) {
		sg->sg_segs[i].ss_paddr = (vm_paddr_t)addrs[i];
		sg->sg_segs[i].ss_len = (size_t)lens[i];
	}
	sg->sg_nseg = (int)count;
	int err = virtqueue_enqueue(vq, cookie, sg,
	    readable, (int)count - readable);
	if (sg != &local)
		sglist_free(sg);
	return (err == 0 ? 0 : -1);
}

void
eden_vio_freebsd_init(void)
{
}
