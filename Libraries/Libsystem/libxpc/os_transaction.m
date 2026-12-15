/*
 * os_transaction: an OS_object subclass (libdispatch is built with ObjC
 * objects, so os_release() is objc_release()).  The object holds one vproc
 * transaction from creation until -dealloc.
 */
#include <stdlib.h>
#include <string.h>
#include <mach/mach_time.h>
#include <objc/runtime.h>
#include <vproc.h>
#include "os/transaction_private.h"
#import <objc/NSObject.h>

/* Defined by libdispatch (object_objc.m); declared as os/object.h does with
 * OS_OBJECT_DECL_BASE(object, NSObject). */
@interface OS_object : NSObject
@end

@interface OS_os_transaction : OS_object {
@public
	char *_description;
	uint64_t _timestamp;
	vproc_transaction_t _vt;
	void *_ra;
}
@end

@implementation OS_os_transaction
- (void)dealloc
{
	if (_vt != NULL)
		vproc_transaction_end(NULL, _vt);
	free(_description);
	[super dealloc];
}
@end

extern void *_os_object_alloc(const void *cls, size_t size);

os_transaction_t
os_transaction_create(const char *description)
{
	Class cls = [OS_os_transaction class];
	OS_os_transaction *t = (OS_os_transaction *)_os_object_alloc(cls,
	    class_getInstanceSize(cls));
	if (t == nil)
		return NULL;
	if (description != NULL) {
		size_t n = strlen(description) + 1;
		if ((t->_description = malloc(n)) != NULL)
			memcpy(t->_description, description, n);
	}
	t->_timestamp = mach_absolute_time();
	t->_ra = __builtin_return_address(0);
	t->_vt = vproc_transaction_begin(NULL);
	return (os_transaction_t)t;
}

const char *
os_transaction_get_description(os_transaction_t transaction)
{
	return transaction ? ((OS_os_transaction *)transaction)->_description : NULL;
}

/* Host probe (C117): a copy of the creation description. */
char *
os_transaction_copy_description(os_transaction_t transaction)
{
	const char *d = os_transaction_get_description(transaction);
	char *copy;
	size_t n;

	if (d == NULL)
		return (NULL);
	n = strlen(d) + 1;
	copy = malloc(n);
	if (copy != NULL)
		memcpy(copy, d, n);
	return (copy);
}

void *
os_transaction_get_ra(os_transaction_t transaction)
{
	return (transaction != NULL ?
	    ((OS_os_transaction *)transaction)->_ra : NULL);
}

uint64_t
os_transaction_get_timestamp(os_transaction_t transaction)
{
	return transaction ? ((OS_os_transaction *)transaction)->_timestamp : 0;
}

bool
os_transaction_needs_more_time(os_transaction_t transaction)
{
	(void)transaction;
	return false;	/* launchd never asks a ravynOS job for more time */
}
