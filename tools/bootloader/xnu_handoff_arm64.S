/*
 * AArch64 handoff to the XNU entry (Docs/arm64/BOOT-CONTRACT.md §3).
 *
 * ravyn_handoff_arm64(boot_args_phys, entry_phys, stack_top):
 * called only after a successful ExitBootServices; never returns.
 * x0 already holds boot_args_phys per AAPCS64, which is exactly the
 * register start_first_cpu expects.
 */
	.text
	.globl	ravyn_handoff_arm64
ravyn_handoff_arm64:
	msr	daifset, #0xf
	mov	sp, x2
	br	x1
