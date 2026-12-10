/* Y7-applebin.c — compiled with the HOST Apple toolchain/SDK, then run
 * unmodified in the guest.  Proves the ABI fix works for real Apple-built
 * binaries (not just probes rebuilt against the ravyn SDK). */
#include <stdio.h>
#include <malloc/malloc.h>
#include <os/log.h>

int main(void)
{
    void *p = malloc_type_malloc(64, 0);
    printf("applebin malloc_type nonnull=%d\n", p != NULL);
    free(p);
    os_log_error(OS_LOG_DEFAULT, "Y7 applebin os_log_error");
    os_log_debug(OS_LOG_DEFAULT, "Y7 applebin os_log_debug");
    printf("applebin LOG-OK\n");
    printf("Y7_APPLEBIN_DONE\n");
    return 0;
}
