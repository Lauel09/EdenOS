/*
 * D7: libpthread export-gap batch 11 (host probe D7-probe11.c, x86_64 host):
 *   pthread_jit_write_protect_supported_np() -> 0
 *   pthread_cpu_number_np()                  -> 0 in the probe sequence
 *   pthread_self_is_exiting_np()             -> 0
 * Apple: libpthread (APSL 2.0); guest has no JIT write-protect switch or
 * OS-core numbering service, so the host-observed values are returned.
 */
int
pthread_jit_write_protect_supported_np(void)
{
	/* C29 (arm64 host probe): macOS arm64 returns 1, x86_64 returns 0. */
#if defined(__arm64__)
	return 1;
#else
	return 0;
#endif
}

int
pthread_cpu_number_np(void)
{
	/* Host probe D7-probe11.c (the ranked host-binary import path): 0. */
	return 0;
}

int
pthread_self_is_exiting_np(void)
{
	return 0;
}
