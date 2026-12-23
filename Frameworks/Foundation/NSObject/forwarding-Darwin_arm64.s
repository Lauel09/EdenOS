// AAPCS64 forwarding trampolines for NSObjCForward / NSObjCForward_stret.
// Preserves all incoming argument registers (x0..x8, q0..q7) and caller stack
// arguments across NSObjCGetFastForwardTarget(self, _cmd), then either:
//   - tail-branches to _objc_msgSend with the resolved target in x0 and the
//     original caller frame/registers/stack intact (fast forwarding), or
//   - calls _NSObjCForwardSlow(&frame) and loads integer/FP return registers
//     (x0..x1, q0..q3) from the frame before returning (slow forwarding).
//
// Frame layout (288 bytes = 0x120, 16-byte aligned; mirrors NSForwardFrameArm64
// in NSObject/forwarding.m):
//   0x000..0x07f : q0..q7 (8 * 16 bytes)
//   0x080..0x0bf : x0..x7 (8 * 8 bytes)
//   0x0c0..0x0c7 : x8     (indirect struct return pointer)
//   0x0c8..0x0cf : stackArgs (caller SP at entry)
//   0x0d0..0x0df : retX[0..1] (x0, x1 return values)
//   0x0e0..0x11f : retQ[0..3] (q0..q3 return values, e.g. float/double/CGRect)

	.text
	.p2align	4
	.globl	_NSObjCForward
	.globl	_NSObjCForward_stret
_NSObjCForward:
_NSObjCForward_stret:
	.cfi_startproc
	stp	x29, x30, [sp, #-16]!
	.cfi_def_cfa_offset 16
	.cfi_offset x30, -8
	.cfi_offset x29, -16
	mov	x29, sp
	.cfi_def_cfa_register x29
	sub	sp, sp, #288

	stp	q0, q1, [sp, #0]
	stp	q2, q3, [sp, #32]
	stp	q4, q5, [sp, #64]
	stp	q6, q7, [sp, #96]
	stp	x0, x1, [sp, #128]
	stp	x2, x3, [sp, #144]
	stp	x4, x5, [sp, #160]
	stp	x6, x7, [sp, #176]
	add	x9, x29, #16
	stp	x8, x9, [sp, #192]

	// x0 = self, x1 = _cmd already in place
	bl	_NSObjCGetFastForwardTarget
	cbz	x0, Lslow_forward

	// Fast forwarding succeeded: x0 = target.
	mov	x16, x0
	ldp	q0, q1, [sp, #0]
	ldp	q2, q3, [sp, #32]
	ldp	q4, q5, [sp, #64]
	ldp	q6, q7, [sp, #96]
	ldr	x1,     [sp, #136]
	ldp	x2, x3, [sp, #144]
	ldp	x4, x5, [sp, #160]
	ldp	x6, x7, [sp, #176]
	ldr	x8,     [sp, #192]

	mov	sp, x29
	ldp	x29, x30, [sp], #16
	mov	x0, x16
	b	_objc_msgSend

Lslow_forward:
	mov	x0, sp
	bl	_NSObjCForwardSlow

	ldp	x0, x1, [sp, #208]
	ldp	q0, q1, [sp, #224]
	ldp	q2, q3, [sp, #256]
	mov	sp, x29
	ldp	x29, x30, [sp], #16
	ret
	.cfi_endproc
