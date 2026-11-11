"""lldb script: print every guest process, its threads, and their kernel stacks.

XNU's own lldbmacros in Kernel/xnu/tools/lldbmacros are Python 2 and do not
load in the host's lldb, so this walks the structures directly:
allproc -> proc.task -> task.threads -> thread.kernel_stack -> STACK_IKS
(osfmk/i386/thread.h:192) -> saved k_rip/k_rbp -> frame-pointer chain.

Boot with `tools/xnu-boot.sh --gdbstub ...`; when the guest is where you want
it, send `gdbserver tcp:127.0.0.1:1234` to out/arena/boot/monitor.sock, then:

    lldb -b <kernel> -o 'gdb-remote localhost:1234' -o 'br set -H -n interrupt' \
        -o continue -o 'br delete -f' \
        -o 'command script import tools/kstacks.py' -o kstacks -o 'process detach'

The kernel is loaded unslid by our UEFI loader, so file addresses are load
addresses.  Stop in kernel mode (the hardware breakpoint on interrupt()): XNU
keeps the kernel unmapped while user code runs, so a stop in user mode reads
zeros.  The on-CPU thread has a stale saved frame.
"""
import lldb

MAXFRAMES = 24


def _sym(target, addr):
    a = target.ResolveLoadAddress(addr)
    s = a.GetSymbol()
    if not s.IsValid():
        return "0x%x" % addr
    off = addr - s.GetStartAddress().GetLoadAddress(target)
    return "%s+0x%x" % (s.GetName(), off)


def _u64(process, addr):
    err = lldb.SBError()
    v = process.ReadUnsignedFromMemory(addr, 8, err)
    return v if err.Success() else None


def kstacks(debugger, command, result, internal_dict):
    target = debugger.GetSelectedTarget()
    process = target.GetProcess()
    out = []

    tks_type = target.FindFirstType("struct thread_kernel_state")
    ks_type = target.FindFirstType("struct x86_kernel_state")
    thread_type = None
    tl = target.FindTypes("thread")
    for i in range(tl.GetSize()):
        t = tl.GetTypeAtIndex(i)
        names = [t.GetFieldAtIndex(j).GetName() for j in range(t.GetNumberOfFields())]
        if "task_threads" in names and "kernel_stack" in names:
            thread_type = t
            break
    if thread_type is None:
        result.AppendMessage("kstacks: no struct thread with task_threads in the symbols")
        return
    task_ptr_type = None
    tl = target.FindTypes("task")
    for i in range(tl.GetSize()):
        t = tl.GetTypeAtIndex(i)
        if "threads" in [t.GetFieldAtIndex(j).GetName() for j in range(t.GetNumberOfFields())]:
            task_ptr_type = t.GetPointerType()
            break
    thread_ptr_type = thread_type.GetPointerType()
    tt_off = None
    for i in range(thread_type.GetNumberOfFields()):
        f = thread_type.GetFieldAtIndex(i)
        if f.GetName() == "task_threads":
            tt_off = f.GetOffsetInBytes()
    kss = target.FindFirstGlobalVariable("kernel_stack_size").GetValueAsUnsigned()
    machine_off = 0
    for i in range(tks_type.GetNumberOfFields()):
        f = tks_type.GetFieldAtIndex(i)
        if f.GetName() == "machine":
            machine_off = f.GetOffsetInBytes()

    allproc = target.FindFirstGlobalVariable("allproc")
    p = allproc.GetChildMemberWithName("lh_first")
    nproc = 0
    while p.GetValueAsUnsigned() and nproc < 200:
        nproc += 1
        pd = p.Dereference()
        pid = pd.GetChildMemberWithName("p_pid").GetValueAsSigned()
        comm = pd.GetChildMemberWithName("p_comm").GetSummary()
        stat = pd.GetChildMemberWithName("p_stat").GetValueAsUnsigned()
        out.append("== pid %d %s p_stat=%d" % (pid, comm, stat))
        task = pd.GetChildMemberWithName("task").Cast(task_ptr_type)
        if task.GetValueAsUnsigned():
            task_t = task.GetType().GetPointeeType()
            th_off = [task_t.GetFieldAtIndex(k).GetOffsetInBytes()
                      for k in range(task_t.GetNumberOfFields())
                      if task_t.GetFieldAtIndex(k).GetName() == "threads"][0]
            head_addr = task.GetValueAsUnsigned() + th_off
            nxt = _u64(process, head_addr)
            nthr = 0
            while nxt and nxt != head_addr and nthr < 64:
                nthr += 1
                th = target.CreateValueFromAddress("t", lldb.SBAddress(nxt, target), thread_type)
                state = th.GetChildMemberWithName("state").GetValueAsUnsigned()
                wev = th.GetChildMemberWithName("wait_event").GetValueAsUnsigned()
                ks = th.GetChildMemberWithName("kernel_stack").GetValueAsUnsigned()
                out.append("  thread 0x%x state=0x%x wait_event=%s" % (nxt, state, _sym(target, wev) if wev else "0"))
                if ks:
                    iks = ks + kss - tks_type.GetByteSize() + machine_off
                    kv = target.CreateValueFromAddress("k", lldb.SBAddress(iks, target), ks_type)
                    rip = kv.GetChildMemberWithName("k_rip").GetValueAsUnsigned()
                    rbp = kv.GetChildMemberWithName("k_rbp").GetValueAsUnsigned()
                    out.append("    " + _sym(target, rip))
                    for _ in range(MAXFRAMES):
                        if not rbp or rbp < ks or rbp >= ks + kss:
                            break
                        ret = _u64(process, rbp + 8)
                        rbp = _u64(process, rbp)
                        if not ret:
                            break
                        out.append("    " + _sym(target, ret))
                # XNU queue_enter() links element pointers, not chain fields.
                nxt = _u64(process, nxt + tt_off)
        p = pd.GetChildMemberWithName("p_list").GetChildMemberWithName("le_next")
    result.AppendMessage("\n".join(out))


def __lldb_init_module(debugger, internal_dict):
    debugger.HandleCommand("command script add -f kstacks.kstacks kstacks")
