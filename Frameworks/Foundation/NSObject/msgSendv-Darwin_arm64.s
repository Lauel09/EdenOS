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

// NSobjc_msgSendvStret(result, target, sel, argSize, frame): invoke a method
// returning a structure larger than 16 bytes. AAPCS64 passes the indirect
// result address in x8; self/sel/args remain x0..x7 and the stack.
	.text
	.p2align	2
	.globl	_NSobjc_msgSendvStret
_NSobjc_msgSendvStret:
	.cfi_startproc
	stp	x29, x30, [sp, #-96]!
	.cfi_def_cfa_offset 96
	.cfi_offset x30, -88
	.cfi_offset x29, -96
	mov	x29, sp
	.cfi_def_cfa_register x29
	str	x0, [sp, #16]		// result
	str	x1, [sp, #24]		// target
	str	x2, [sp, #32]		// sel
	str	x3, [sp, #40]		// argSize
	str	x4, [sp, #48]		// frame
	mov	x0, x1
	bl	_object_getClass
	mov	x2, x0
	ldr	x0, [sp, #24]
	ldr	x1, [sp, #32]
	mov	w3, #11
	bl	_lookUpImpOrForward
	str	x0, [sp, #56]
	ldr	x9, [sp, #48]
	ldr	x10, [sp, #40]
	ldp	x0, x1, [x9]
	mov	x2, #0
	mov	x3, #0
	mov	x4, #0
	mov	x5, #0
	mov	x6, #0
	mov	x7, #0
	cmp	x10, #24
	b.ls	Lstret_loaded
	ldr	x2, [x9, #16]
	cmp	x10, #32
	b.ls	Lstret_loaded
	ldr	x3, [x9, #24]
	cmp	x10, #40
	b.ls	Lstret_loaded
	ldr	x4, [x9, #32]
	cmp	x10, #48
	b.ls	Lstret_loaded
	ldr	x5, [x9, #40]
	cmp	x10, #56
	b.ls	Lstret_loaded
	ldr	x6, [x9, #48]
	cmp	x10, #64
	b.ls	Lstret_loaded
	ldr	x7, [x9, #56]
Lstret_loaded:
	ldr	x8, [x29, #16]		// indirect result register
	cmp	x10, #64
	b.ls	Lstret_call
	sub	x11, x10, #64
	add	x12, x11, #15
	and	x12, x12, #-16
	sub	sp, sp, x12
	add	x13, x9, #64
	mov	x14, sp
Lstret_copy:
	cmp	x11, #0
	b.eq	Lstret_call
	ldr	x15, [x13], #8
	str	x15, [x14], #8
	sub	x11, x11, #8
	b	Lstret_copy
Lstret_call:
	ldr	x16, [x29, #56]
	cbz	x16, Lstret_forward
	blr	x16
	b	Lstret_done
Lstret_forward:
	// nil IMP (missing or forwarded selector): invoke the forwarding
	// handler with the marshalled args and x8 result pointer, as
	// NSobjc_msgSendv does. Call so the normal return path can restore
	// this frame; CFI lets exceptions unwind through it.
	bl	__objc_msgForward
Lstret_done:
	mov	sp, x29
	ldp	x29, x30, [sp], #96
	ret
	.cfi_endproc

// NSobjc_msgSendvHFA4D(result, target, sel, argSize, frame): invoke a method
// returning one to four doubles (the AAPCS64 HFA case, including NSRect).
// The result arrives in d0..d3 instead of through the x8 indirect pointer.
// The caller allocates at least 32 bytes at result.
	.text
	.p2align	2
	.globl	_NSobjc_msgSendvHFA4D
_NSobjc_msgSendvHFA4D:
	.cfi_startproc
	stp	x29, x30, [sp, #-96]!
	.cfi_def_cfa_offset 96
	.cfi_offset x30, -88
	.cfi_offset x29, -96
	mov	x29, sp
	.cfi_def_cfa_register x29
	str	x0, [sp, #16]
	str	x1, [sp, #24]
	str	x2, [sp, #32]
	str	x3, [sp, #40]
	str	x4, [sp, #48]
	mov	x0, x1
	bl	_object_getClass
	mov	x2, x0
	ldr	x0, [sp, #24]
	ldr	x1, [sp, #32]
	mov	w3, #11
	bl	_lookUpImpOrForward
	str	x0, [sp, #56]
	ldr	x9, [sp, #48]
	ldr	x10, [sp, #40]
	ldp	x0, x1, [x9]
	mov	x2, #0
	mov	x3, #0
	mov	x4, #0
	mov	x5, #0
	mov	x6, #0
	mov	x7, #0
	cmp	x10, #24
	b.ls	Lhfa_loaded
	ldr	x2, [x9, #16]
	cmp	x10, #32
	b.ls	Lhfa_loaded
	ldr	x3, [x9, #24]
	cmp	x10, #40
	b.ls	Lhfa_loaded
	ldr	x4, [x9, #32]
	cmp	x10, #48
	b.ls	Lhfa_loaded
	ldr	x5, [x9, #40]
	cmp	x10, #56
	b.ls	Lhfa_loaded
	ldr	x6, [x9, #48]
	cmp	x10, #64
	b.ls	Lhfa_loaded
	ldr	x7, [x9, #56]
Lhfa_loaded:
	cmp	x10, #64
	b.ls	Lhfa_call
	sub	x11, x10, #64
	add	x12, x11, #15
	and	x12, x12, #-16
	sub	sp, sp, x12
	add	x13, x9, #64
	mov	x14, sp
Lhfa_copy:
	cmp	x11, #0
	b.eq	Lhfa_call
	ldr	x15, [x13], #8
	str	x15, [x14], #8
	sub	x11, x11, #8
	b	Lhfa_copy
Lhfa_call:
	ldr	x16, [x29, #56]
	cbz	x16, Lhfa_forward
	blr	x16
	b	Lhfa_store
Lhfa_forward:
	// nil IMP (missing or forwarded selector): forward with the marshalled
	// args. The slow forwarder fills d0..d3 (NSObjCForwardSlow HFA path),
	// just like a real HFA-returning method; fall through to store them.
	ldr	x8, [x29, #16]
	bl	__objc_msgForward
Lhfa_store:
	ldr	x9, [x29, #16]
	stp	d0, d1, [x9]
	stp	d2, d3, [x9, #16]
	mov	sp, x29
	ldp	x29, x30, [sp], #96
	ret
	.cfi_endproc
