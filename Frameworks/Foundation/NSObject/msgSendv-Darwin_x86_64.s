
                .globl  _NSobjc_msgSendv
                .text
_NSobjc_msgSendv:
                pushq	%rbp
                movq	%rsp, %rbp
                subq    $32, %rsp
                movq    %rdi, (%rbp)            // id target
                movq    %rsi, -8(%rbp)          // SEL selector
                movq    %rdx, -16(%rbp)         // arg frame size
                movq    %rcx, -24(%rbp)         // arg frame pointer

// IMP lookUpImpOrForward(struct objc_object, struct objc_selector,
//      struct objc_class, int flags)

                movq    (%rbp), %rdi            // target
                movq    -8(%rbp), %rsi          // sel
                movq    (%rdi), %rdx            // isa, objc_class
                movq    $11, %rcx               // LOOKUP_{INIT|RESOLVER|NIL}
                call	_lookUpImpOrForward

// on return, rax contains the IMP to call. return early if it's nil.
// otherwise, keep it there for the call

                cmpq    $0, %rax                // check if imp lookup was nil
                jz      Lmarshal
                jmp     Lexit

// object & selector are still in rdi, rsi but we're going to trash them
// and use the values from the argument frame.
// marshal the arg frame into registers for the call.
// if there are more than 6 args, the excess are put on the stack.

Lmarshal:       movq    -16(%rbp), %r10         // arg frame size
                movq    -24(%rbp), %r11         // arg frame ptr
                movq    %r11, %r12
                addq    %r10, %r12              // ptr + size = end of frame

                movq    (%r10), %rdi
                addq    $8, %r10
                cmpq    %r10, %r12
                jle     Lcall

                movq    (%r10), %rsi
                addq    $8, %r10
                cmpq    %r10, %r12
                jle     Lcall

                movq    (%r10), %rdx
                addq    $8, %r10
                cmpq    %r10, %r12
                jle     Lcall

                movq    (%r10), %rcx
                addq    $8, %r10
                cmpq    %r10, %r12
                jle     Lcall

                movq    (%r10), %r8
                addq    $8, %r10
                cmpq    %r10, %r12
                jle     Lcall

                movq    (%r10), %r9
                addq    $8, %r10
                cmpq    %r10, %r12
                jle     Lcall

                subq    %r10, %r12              // end of frame - ptr == 0?
                cmpq    $0, %r12
                jz      Lcall

                subq    %r12, %rsp              // nope, reserve space to push
L0:             pushq   (%r10)                  // seventh and beyond
                addq    $8, %r10
                cmpq    %r10, %r12
                jl      L0

Lcall:          
                pushq   %rax
                pushq   %rdi
                leaq    msg3(%rip), %rdi
                call    _printf
                popq    %rdi
                popq    %rax

                pushq   %rax
                pushq   %rdi
                leaq    msg1(%rip), %rdi
                call    _printf
                popq    %rdi
                popq    %rax

                call    *%rax                   // all good - call the IMP!

Lexit:          addq    $32, %rsp
                addq    %r12, %rsp
                popq    %rbp
                ret

                .data
format1:        .asciz  "[%s %s] size %lx frame %lx\n"
msg1:           .asciz  "rsi %lx rdx %lx rcx %lx r8 %lx r9 %lx\n"
msg2:           .asciz  "pushing args 7+\n"
msg3:           .asciz  "making call\n"

// NSobjc_msgSendvStret(result, target, sel, argSize, frame): System V AMD64
// passes the indirect result address as the first integer argument, shifting
// self, sel and all method arguments one register/stack slot to the right.
	.text
	.p2align	4
	.globl	_NSobjc_msgSendvStret
_NSobjc_msgSendvStret:
	.cfi_startproc
	pushq	%rbp
	.cfi_def_cfa_offset 16
	.cfi_offset %rbp, -16
	movq	%rsp, %rbp
	.cfi_def_cfa_register %rbp
	subq	$80, %rsp
	movq	%rdi, -8(%rbp)		// result
	movq	%rsi, -16(%rbp)		// target
	movq	%rdx, -24(%rbp)		// sel
	movq	%rcx, -32(%rbp)		// argSize
	movq	%r8, -40(%rbp)		// frame
	movq	-16(%rbp), %rdi
	callq	_object_getClass
	movq	%rax, %rdx
	movq	-16(%rbp), %rdi
	movq	-24(%rbp), %rsi
	movl	$11, %ecx
	callq	_lookUpImpOrForward
	movq	%rax, -48(%rbp)
	movq	-32(%rbp), %rax
	cmpq	$40, %rax
	jbe	Lstret_precall
	subq	$40, %rax
	movq	%rax, -56(%rbp)
	addq	$15, %rax
	andq	$-16, %rax
	subq	%rax, %rsp
	movq	-40(%rbp), %rsi
	addq	$40, %rsi
	movq	%rsp, %rdi
	movq	-56(%rbp), %rcx
	cld
	rep movsb
Lstret_precall:
	movq	-40(%rbp), %r11
	movq	-32(%rbp), %r10
	movq	-8(%rbp), %rdi		// result
	movq	(%r11), %rsi		// self
	movq	8(%r11), %rdx		// sel
	xorl	%ecx, %ecx
	xorl	%r8d, %r8d
	xorl	%r9d, %r9d
	cmpq	$24, %r10
	jb	Lstret_call
	movq	16(%r11), %rcx
	cmpq	$32, %r10
	jb	Lstret_call
	movq	24(%r11), %r8
	cmpq	$40, %r10
	jb	Lstret_call
	movq	32(%r11), %r9
Lstret_call:
	movq	-48(%rbp), %r10
	testq	%r10, %r10
	jz	Lstret_forward
	xorl	%eax, %eax
	callq	*%r10
	jmp	Lstret_done
Lstret_forward:
	// nil IMP (missing or forwarded selector): use the x86_64 stret
	// forwarder, which expects the hidden result pointer in rdi.
	xorl	%eax, %eax
	callq	__objc_msgForward_stret
Lstret_done:
	leave
	.cfi_def_cfa %rsp, 8
	ret
	.cfi_endproc
