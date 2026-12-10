/*
 * os/transaction_private.h — os_transaction, libxpc's object form of a
 * launchd transaction (EnableTransactions / sudden termination).  Creating
 * one begins a vproc transaction; releasing the last reference ends it.
 */
#ifndef __OS_TRANSACTION_PRIVATE_H__
#define __OS_TRANSACTION_PRIVATE_H__

#include <sys/cdefs.h>
#include <os/object.h>
#include <stdbool.h>
#include <stdint.h>

__BEGIN_DECLS

/* The userland <os/object.h> declares an OS object class; with the kernel's
 * libkern copy first on the include path, fall back to the C form. */
#if defined(OS_OBJECT_DECL_CLASS) && !defined(KERNEL)
OS_OBJECT_DECL_CLASS(os_transaction);
#else
typedef struct os_transaction_s *os_transaction_t;
#endif

extern os_transaction_t os_transaction_create(const char *description);
extern const char *os_transaction_get_description(os_transaction_t transaction);
extern uint64_t os_transaction_get_timestamp(os_transaction_t transaction);
extern bool os_transaction_needs_more_time(os_transaction_t transaction);

__END_DECLS

#endif /* __OS_TRANSACTION_PRIVATE_H__ */
