// x86_64 SysV ABI forwarding trampolines for NSObjCForward and
// NSObjCForward_stret (SSE2-only, zero AVX).
// Preserves all incoming argument registers (rdi, rsi, rdx, rcx, r8, r9, rax,
// xmm0..xmm7) and caller stack arguments across NSObjCGetFastForwardTarget,
// then either:
//   - tail-jumps to _objc_msgSend (or _objc_msgSend_stret) with the resolved
//     target substituted into self (rdi, or rsi for stret) and the caller's
//     frame/registers/stack intact (fast forwarding), or
//   - calls _NSObjCForwardSlow(&frame) and loads rax, rdx, xmm0, xmm1 from
//     the frame before returning (slow forwarding).
//
// Frame layout (256 bytes = 0x100, 16-byte aligned; mirrors NSForwardFrameX86_64
// in NSObject/forwarding.m):
//   0x00..0x7f : xmm0..xmm7 (8 * 16 bytes)
//   0x80       : rdi
//   0x88       : rsi
//   0x90       : rdx
//   0x98       : rcx
//   0xa0       : r8
//   0xa8       : r9
//   0xb0       : rax
//   0xb8       : isStret (0 = normal, 1 = stret)
//   0xc0       : stackArgs (caller RSP + 8 = rbp + 16)
//   0xc8..0xd7 : retInt[0..1] (rax, rdx)
//   0xd8..0xdf : padding
//   0xe0..0xff : retXmm[0..1] (xmm0, xmm1)

	.text
	.p2align	4, 0x90
	.globl	_NSObjCForward
_NSObjCForward:
	.cfi_startproc
	pushq	%rbp
	.cfi_def_cfa_offset 16
	.cfi_offset %rbp, -16
	movq	%rsp, %rbp
	.cfi_def_cfa_register %rbp
	subq	$0x100, %rsp

	movdqa	%xmm0, 0x00(%rsp)
	movdqa	%xmm1, 0x10(%rsp)
	movdqa	%xmm2, 0x20(%rsp)
	movdqa	%xmm3, 0x30(%rsp)
	movdqa	%xmm4, 0x40(%rsp)
	movdqa	%xmm5, 0x50(%rsp)
	movdqa	%xmm6, 0x60(%rsp)
	movdqa	%xmm7, 0x70(%rsp)
	movq	%rdi, 0x80(%rsp)
	movq	%rsi, 0x88(%rsp)
	movq	%rdx, 0x90(%rsp)
	movq	%rcx, 0x98(%rsp)
	movq	%r8,  0xa0(%rsp)
	movq	%r9,  0xa8(%rsp)
	movq	%rax, 0xb0(%rsp)
	movq	$0,   0xb8(%rsp)
	leaq	16(%rbp), %r10
	movq	%r10, 0xc0(%rsp)

	// rdi = self, rsi = _cmd already in place
	callq	_NSObjCGetFastForwardTarget
	testq	%rax, %rax
	jz	Lslow_forward_x86

	movq	%rax, %r11
	movdqa	0x00(%rsp), %xmm0
	movdqa	0x10(%rsp), %xmm1
	movdqa	0x20(%rsp), %xmm2
	movdqa	0x30(%rsp), %xmm3
	movdqa	0x40(%rsp), %xmm4
	movdqa	0x50(%rsp), %xmm5
	movdqa	0x60(%rsp), %xmm6
	movdqa	0x70(%rsp), %xmm7
	movq	0x88(%rsp), %rsi
	movq	0x90(%rsp), %rdx
	movq	0x98(%rsp), %rcx
	movq	0xa0(%rsp), %r8
	movq	0xa8(%rsp), %r9
	movq	0xb0(%rsp), %rax
	movq	%r11, %rdi

	movq	%rbp, %rsp
	popq	%rbp
	jmp	_objc_msgSend

Lslow_forward_x86:
	movq	%rsp, %rdi
	callq	_NSObjCForwardSlow

	movq	0xc8(%rsp), %rax
	movq	0xd0(%rsp), %rdx
	movdqa	0xe0(%rsp), %xmm0
	movdqa	0xf0(%rsp), %xmm1
	movq	%rbp, %rsp
	popq	%rbp
	retq
	.cfi_endproc

	.p2align	4, 0x90
	.globl	_NSObjCForward_stret
_NSObjCForward_stret:
	.cfi_startproc
	pushq	%rbp
	.cfi_def_cfa_offset 16
	.cfi_offset %rbp, -16
	movq	%rsp, %rbp
	.cfi_def_cfa_register %rbp
	subq	$0x100, %rsp

	movdqa	%xmm0, 0x00(%rsp)
	movdqa	%xmm1, 0x10(%rsp)
	movdqa	%xmm2, 0x20(%rsp)
	movdqa	%xmm3, 0x30(%rsp)
	movdqa	%xmm4, 0x40(%rsp)
	movdqa	%xmm5, 0x50(%rsp)
	movdqa	%xmm6, 0x60(%rsp)
	movdqa	%xmm7, 0x70(%rsp)
	movq	%rdi, 0x80(%rsp)
	movq	%rsi, 0x88(%rsp)
	movq	%rdx, 0x90(%rsp)
	movq	%rcx, 0x98(%rsp)
	movq	%r8,  0xa0(%rsp)
	movq	%r9,  0xa8(%rsp)
	movq	%rax, 0xb0(%rsp)
	movq	$1,   0xb8(%rsp)
	leaq	16(%rbp), %r10
	movq	%r10, 0xc0(%rsp)

	// stret entry: rdi = st_addr, rsi = self, rdx = _cmd
	movq	%rsi, %rdi
	movq	%rdx, %rsi
	callq	_NSObjCGetFastForwardTarget
	testq	%rax, %rax
	jz	Lslow_forward_stret_x86

	movq	%rax, %r11
	movdqa	0x00(%rsp), %xmm0
	movdqa	0x10(%rsp), %xmm1
	movdqa	0x20(%rsp), %xmm2
	movdqa	0x30(%rsp), %xmm3
	movdqa	0x40(%rsp), %xmm4
	movdqa	0x50(%rsp), %xmm5
	movdqa	0x60(%rsp), %xmm6
	movdqa	0x70(%rsp), %xmm7
	movq	0x80(%rsp), %rdi
	movq	0x90(%rsp), %rdx
	movq	0x98(%rsp), %rcx
	movq	0xa0(%rsp), %r8
	movq	0xa8(%rsp), %r9
	movq	0xb0(%rsp), %rax
	movq	%r11, %rsi

	movq	%rbp, %rsp
	popq	%rbp
	jmp	_objc_msgSend_stret

Lslow_forward_stret_x86:
	movq	%rsp, %rdi
	callq	_NSObjCForwardSlow

	movq	0xc8(%rsp), %rax
	movq	0xd0(%rsp), %rdx
	movdqa	0xe0(%rsp), %xmm0
	movdqa	0xf0(%rsp), %xmm1
	movq	%rbp, %rsp
	popq	%rbp
	retq
	.cfi_endproc
