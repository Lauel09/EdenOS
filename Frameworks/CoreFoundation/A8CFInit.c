/*
 * A8CFInit.c -- ravyn-original CoreFoundation initializer shim.
 *
 * Apple's CoreFoundation Makefile initializes the library with
 * `-Wl,-init,___CFInitialize`, which ld64 turns into LC_ROUTINES_64.
 * ravyn's in-tree ld64 silently ignores `-init`, so any CoreFoundation
 * dylib relinked outside the main `world` build (see A8-build-cf.sh) is
 * left uninitialized: CF IS NULL / the runtime class table is empty and
 * every CF client SIGSEGVs.  Force __CFInitialize through the standard
 * __mod_init_func mechanism as well.  __CFInitialize is idempotent
 * (guarded by __CFInitialized/__CFInitializing), so the world build's
 * LC_ROUTINES call and this constructor are both safe.
 */
extern void __CFInitialize(void);

__attribute__((constructor))
static void a8_cf_init(void)
{
    __CFInitialize();
}
