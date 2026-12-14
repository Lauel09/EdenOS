/* SPDX-License-Identifier: MPL-2.0 */
/* libkeymgr: processwide-pointer registry per SDK libkeymgr.tbd (current 31).
 * Host probe (tools/tests/C66-probe.c): get_and_lock returns the value and
 * locks (NULL while already locked), set_and_unlock stores + unlocks,
 * unlock floors the count at 0, set_lockmode(ptr,mode) is pointer-first.
 * The _2 variant locks its first-pointer entry and returns NULL in every
 * probed shape; exact semantics INFO_NEEDED (see Docs/compat/C66.md). */
#include <stddef.h>
#include <stdlib.h>

double keymgrVersionNumber = 31.0;
char keymgrVersionString[] = "@(#)PROGRAM:keymgr  PROJECT:keymgr-31\n";

struct km_entry {
	struct km_entry *next;
	void *key;
	void *val;
	int lockcount;
	int lockmode;
};
static struct km_entry *km_head;

static struct km_entry *km_find(void *key, int create)
{
	struct km_entry *e;
	for (e = km_head; e; e = e->next)
		if (e->key == key)
			return e;
	if (!create)
		return NULL;
	e = calloc(1, sizeof(*e));
	if (!e)
		return NULL;
	e->key = key;
	e->next = km_head;
	km_head = e;
	return e;
}

void *_keymgr_get_and_lock_processwide_ptr(void *key)
{
	struct km_entry *e = km_find(key, 1);
	if (!e || e->lockcount > 0)
		return NULL;
	e->lockcount = 1;
	return e->val;
}

void *_keymgr_get_and_lock_processwide_ptr_2(void *key, void *arg)
{
	struct km_entry *e;
	(void)arg;
	e = km_find(key, 1);
	if (e && e->lockcount == 0)
		e->lockcount = 1;
	return NULL;
}

void _keymgr_set_and_unlock_processwide_ptr(void *key, void *val)
{
	struct km_entry *e = km_find(key, 1);
	if (!e)
		return;
	e->val = val;
	e->lockcount = 0;
}

void _keymgr_unlock_processwide_ptr(void *key)
{
	struct km_entry *e = km_find(key, 0);
	if (e && e->lockcount > 0)
		e->lockcount--;
}

int _keymgr_get_lock_count_processwide_ptr(void *key)
{
	struct km_entry *e = km_find(key, 0);
	return e ? e->lockcount : 0;
}

int _keymgr_get_lockmode_processwide_ptr(void *key)
{
	struct km_entry *e = km_find(key, 0);
	return e ? e->lockmode : 0;
}

void _keymgr_set_lockmode_processwide_ptr(void *key, int mode)
{
	struct km_entry *e = km_find(key, 1);
	if (e)
		e->lockmode = mode;
}

void __keymgr_initializer(void)
{
}

void __keymgr_dwarf2_register_sections(void *begin, void *end)
{
	(void)begin;
	(void)end;
}
