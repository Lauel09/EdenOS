/*
 * Stub arm64 Mach-O kernel for loader handoff proof (lane A2).
 * Entered by BOOTAA64.EFI with x0 = boot_args phys (BOOT-CONTRACT §3).
 * Writes a marker to the PL011 UART directly, reports whether x0 was
 * non-zero, then parks in wfi. Proves: Mach-O parse/copy, DT+boot_args
 * build, ExitBootServices, jump.
 *
 * Build: zig cc -target aarch64-macos -nostdlib -Wl,-e,_start \
 *          -o KERNEL stub_kernel_arm64.S
 */
	.text
	.globl	_start
_start:
	/* x0 = boot_args phys; keep it across the prints */
	mov	x19, x0
	adr	x20, msg
	bl	print_str
	cbnz	x19, 1f
	adr	x20, msg_banone
	bl	print_str
	b	park
1:	adr	x20, msg_baok
	bl	print_str
park:
	wfi
	b	park

/* x20 = NUL-terminated string; PL011 DR at 0x09000000, FR at +0x18, TXFF bit5 */
print_str:
	ldr	x21, =0x09000000
1:	ldrb	w22, [x20], #1
	cbz	w22, 2f
3:	ldr	w23, [x21, #0x18]
	tbz	w23, #5, 4f
	b	3b
4:	strb	w22, [x21]
	b	1b
2:	ret

msg:
	.asciz	"RAVYNOS-MACHO-OK64\n"
msg_baok:
	.asciz	"BAOK64\n"
msg_banone:
	.asciz	"BANONE64\n"
