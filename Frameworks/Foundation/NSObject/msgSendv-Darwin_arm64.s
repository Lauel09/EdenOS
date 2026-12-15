// AAPCS64 mirror of msgSendv-Darwin_x86_64.s (lane A12, DarwinBoot D12).
// NSobjc_msgSendv(self, sel, argSize, frame): frame[0]=self, frame[1]=sel,
// frame[2..]=method args. The class comes from object_getClass(self), never
// from the raw isa word: with packed isa the raw word carries flag/magic bits
// and is not a Class (F145: lookUpImpOrForward crashed on it). Look up the
// IMP (LOOKUP_INIT|RESOLVER|NIL = 11, matching the x86_64 file), marshal
// frame[0..7] into x0..x7 and frame[8..]
// onto the stack, then call the IMP (blr, so the copied stack args and this
// frame can be reclaimed before returning), or branch to __objc_msgForward
// when the lookup returned nil (forwarding needs the same register/stack
// layout the objc_msgSend stubs present). The x86_64 file's marshal path
// carries debug printfs and a broken nil path; neither is reproduced here.
// FP/SIMD arguments ride in the frame as raw slots; the AAPCS64
// vector-register placement is not modelled (NSInvocation limitation,
// noted in Docs/arm64/A12.md).
	.text
	.p2align	2
	.globl	_NSobjc_msgSendv
_NSobjc_msgSendv:
	stp	x29, x30, [sp, #-64]!
	mov	x29, sp
	str	x2, [sp, #32]		// arg frame size
	str	x3, [sp, #40]		// arg frame pointer
	bl	_object_getClass	// x0 = Class (masks packed isa)
	mov	x2, x0			// cls
	ldr	x9, [sp, #40]		// frame
	ldr	x0, [x9]		// inst
	ldr	x1, [x9, #8]		// sel
	mov	w3, #11
	bl	_lookUpImpOrForward	// x0 = IMP (or nil)
	str	x0, [sp, #48]		// save IMP across the marshal loads
	ldr	x9, [sp, #40]		// frame
	ldr	x10, [sp, #32]		// argSize
	ldp	x0, x1, [x9]		// self, sel
	ldp	x2, x3, [x9, #16]
	ldp	x4, x5, [x9, #32]
	ldp	x6, x7, [x9, #48]
	cmp	x10, #64
	b.ls	Lbranch
	sub	x11, x10, #64		// stack bytes = argSize - 64
	add	x12, x11, #15
	and	x12, x12, #-16		// round up to 16 (AAPCS64 sp alignment)
	sub	sp, sp, x12
	add	x13, x9, #64		// source cursor (frame[8])
	mov	x14, sp			// destination cursor
Lcopy:
	cmp	x11, #0
	b.eq	Lbranch
	ldr	x15, [x13], #8
	str	x15, [x14], #8
	sub	x11, x11, #8
	b	Lcopy
Lbranch:
	ldr	x16, [x29, #48]		// IMP (saved slot)
	cbnz	x16, LcallIMP
	// nil IMP: forward with the marshalled args still in place; restore
	// the frame registers only (forwarding does not return normally)
	ldp	x17, x18, [x29]
	mov	x29, x17
	mov	x30, x18
	b	__objc_msgForward
LcallIMP:
	blr	x16			// real call, not br: we must reclaim the
					// stack args and our frame afterwards
	mov	sp, x29
	ldp	x29, x30, [sp], #64
	ret
