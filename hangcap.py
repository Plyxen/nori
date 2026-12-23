#!/usr/bin/env python3
"""Watches csgo.exe after Osiris injection; on an unresponsive window, prints all thread EIPs and EBP stacks,
resolving osiris.dll addresses via PDB (dbghelp)."""
import ctypes, ctypes.wintypes as wt, time, struct, sys, os

k32 = ctypes.windll.kernel32
u32 = ctypes.windll.user32
dbghelp = ctypes.windll.dbghelp

OSIRIS_DLL = r"C:\Users\Pota\Documents\osiris-csgo\Release\Osiris.dll"
OSIRIS_DIR = os.path.dirname(OSIRIS_DLL)

SMTO_ABORTIFHUNG = 0x0002
THREAD_GET_CONTEXT = 0x0008
THREAD_SUSPEND_RESUME = 0x0002
THREAD_QUERY_INFORMATION = 0x0040


class PROCESSENTRY32W(ctypes.Structure):
    _fields_ = [("dwSize", wt.DWORD), ("cntUsage", wt.DWORD), ("th32ProcessID", wt.DWORD),
                ("th32DefaultHeapID", ctypes.c_void_p), ("th32ModuleID", wt.DWORD), ("cntThreads", wt.DWORD),
                ("th32ParentProcessID", wt.DWORD), ("pcPriClassBase", wt.LONG), ("dwFlags", wt.DWORD),
                ("szExeFile", ctypes.c_wchar * 260)]


class MODULEENTRY32W(ctypes.Structure):
    _fields_ = [("dwSize", wt.DWORD), ("th32ModuleID", wt.DWORD), ("th32ProcessID", wt.DWORD),
                ("GlblcntUsage", wt.DWORD), ("ProccntUsage", wt.DWORD), ("modBaseAddr", ctypes.c_void_p),
                ("modBaseSize", wt.DWORD), ("hModule", ctypes.c_void_p), ("szModule", ctypes.c_wchar * 256),
                ("szExePath", ctypes.c_wchar * 260)]


class THREADENTRY32(ctypes.Structure):
    _fields_ = [("dwSize", wt.DWORD), ("cntUsage", wt.DWORD), ("th32ThreadID", wt.DWORD),
                ("th32OwnerProcessID", wt.DWORD), ("tpBasePri", wt.LONG), ("tpDeltaPri", wt.LONG),
                ("dwFlags", wt.DWORD)]


class CONTEXT32(ctypes.Structure):
    _fields_ = [("ContextFlags", wt.DWORD),
                ("Dr0", wt.DWORD), ("Dr1", wt.DWORD), ("Dr2", wt.DWORD), ("Dr3", wt.DWORD),
                ("Dr6", wt.DWORD), ("Dr7", wt.DWORD),
                ("FloatSave", ctypes.c_byte * 112),
                ("SegGs", wt.DWORD), ("SegFs", wt.DWORD), ("SegEs", wt.DWORD), ("SegDs", wt.DWORD),
                ("Edi", wt.DWORD), ("Esi", wt.DWORD), ("Ebx", wt.DWORD), ("Edx", wt.DWORD),
                ("Ecx", wt.DWORD), ("Eax", wt.DWORD), ("Ebp", wt.DWORD), ("Eip", wt.DWORD),
                ("SegCs", wt.DWORD), ("EFlags", wt.DWORD), ("Esp", wt.DWORD), ("SegSs", wt.DWORD),
                ("ExtendedRegisters", ctypes.c_byte * 512)]


class SYMBOL_INFOW(ctypes.Structure):
    _fields_ = [("SizeOfStruct", wt.ULONG), ("TypeIndex", wt.ULONG),
                ("Reserved", ctypes.c_ulonglong * 2),
                ("Index", wt.ULONG), ("Size", wt.ULONG),
                ("ModBase", ctypes.c_ulonglong), ("Flags", wt.ULONG),
                ("Value", ctypes.c_ulonglong), ("Address", ctypes.c_ulonglong),
                ("Register", wt.ULONG), ("Scope", wt.ULONG), ("Tag", wt.ULONG),
                ("NameLen", wt.ULONG), ("MaxNameLen", wt.ULONG),
                ("Name", ctypes.c_wchar * 512)]


def find_csgo():
    snap = k32.CreateToolhelp32Snapshot(0x2, 0)
    pe = PROCESSENTRY32W(); pe.dwSize = ctypes.sizeof(pe)
    pid = None
    if k32.Process32FirstW(snap, ctypes.byref(pe)):
        while True:
            if pe.szExeFile.lower() == "csgo.exe":
                pid = int(pe.th32ProcessID); break
            if not k32.Process32NextW(snap, ctypes.byref(pe)): break
    k32.CloseHandle(snap)
    return pid


def modules(pid):
    snap = k32.CreateToolhelp32Snapshot(0x8 | 0x10, pid)
    out = []
    me = MODULEENTRY32W(); me.dwSize = ctypes.sizeof(me)
    if k32.Module32FirstW(snap, ctypes.byref(me)):
        while True:
            out.append((int(me.modBaseAddr or 0), int(me.modBaseSize), me.szModule))
            if not k32.Module32NextW(snap, ctypes.byref(me)): break
    k32.CloseHandle(snap)
    return out


class Syms:
    def __init__(self):
        self.h = k32.GetCurrentProcess()
        dbghelp.SymSetOptions(0x2 | 0x1 | 0x10)  # UNDNAME | DEFERRED_LOADS | LOAD_LINES? (0x10 = SYMOPT_LOAD_LINES)
        ok = dbghelp.SymInitializeW(ctypes.c_void_p(self.h), OSIRIS_DIR, False)
        self.ok = bool(ok)
        self.loaded = {}

    def load(self, base, size):
        if base in self.loaded:
            return
        r = dbghelp.SymLoadModuleExW(ctypes.c_void_p(self.h), None, OSIRIS_DLL, None,
                                     ctypes.c_ulonglong(base), wt.DWORD(size), None, 0)
        self.loaded[base] = r
        print(f"  [syms] SymLoadModuleEx base={base:#x} size={size:#x} -> {r:#x}", flush=True)

    def resolve(self, addr):
        if not self.ok:
            return None
        sym = SYMBOL_INFOW()
        sym.SizeOfStruct = 88
        sym.MaxNameLen = 511
        disp = ctypes.c_ulonglong(0)
        r = dbghelp.SymFromAddrW(ctypes.c_void_p(self.h), ctypes.c_ulonglong(addr), ctypes.byref(disp), ctypes.byref(sym))
        if r:
            return f"{sym.Name}+0x{disp.value:x}"
        return None


def read32(pid, addr):
    h = k32.OpenProcess(0x0410, False, pid)
    if not h:
        return None
    buf = ctypes.c_uint32(0)
    n = ctypes.c_size_t(0)
    ok = k32.ReadProcessMemory(h, ctypes.c_void_p(addr), ctypes.byref(buf), 4, ctypes.byref(n))
    k32.CloseHandle(h)
    return buf.value if ok else None


def describe(addr, mods, syms):
    for base, size, name in mods:
        if base <= addr < base + size:
            if name.lower() == "osiris.dll":
                syms.load(base, size)
                s = syms.resolve(addr)
                if s:
                    return f"osiris.dll!{s} (rva 0x{addr - base:x})"
                return f"osiris.dll+0x{addr - base:x}"
            return f"{name}+0x{addr - base:x}"
    return f"0x{addr:x}"


def sample(pid, mods, syms):
    snap = k32.CreateToolhelp32Snapshot(0x4, 0)
    te = THREADENTRY32(); te.dwSize = ctypes.sizeof(te)
    threads = []
    if k32.Thread32First(snap, ctypes.byref(te)):
        while True:
            if te.th32OwnerProcessID == pid:
                threads.append(te.th32ThreadID)
            if not k32.Thread32Next(snap, ctypes.byref(te)): break
    k32.CloseHandle(snap)
    print(f"  threads: {len(threads)}", flush=True)
    for tid in threads:
        h = k32.OpenThread(THREAD_GET_CONTEXT | THREAD_SUSPEND_RESUME | THREAD_QUERY_INFORMATION, False, tid)
        if not h:
            continue
        k32.SuspendThread(h)
        ctx = CONTEXT32(); ctx.ContextFlags = 0x10007
        gotctx = False
        if hasattr(k32, 'Wow64GetThreadContext'):
            gotctx = bool(k32.Wow64GetThreadContext(h, ctypes.byref(ctx)))
        if not gotctx:
            gotctx = bool(k32.GetThreadContext(h, ctypes.byref(ctx)))
        if gotctx and ctx.Eip:
            hproc = k32.OpenProcess(0x0410, False, pid)
            eip = ctx.Eip
            print(f"tid {tid:5d} eip={describe(eip, mods, syms)}", flush=True)
            # walk ebp chain for interesting threads (osiris in eip) or all with valid ebp
            ebp = ctx.Ebp
            esp = ctx.Esp
            chain = []
            cur = ebp
            for _ in range(14):
                if cur < esp or cur > esp + 0x10000 or cur % 4:
                    break
                buf = (ctypes.c_uint32 * 2)()
                n = ctypes.c_size_t(0)
                if not k32.ReadProcessMemory(hproc, ctypes.c_void_p(cur), buf, 8, ctypes.byref(n)):
                    break
                nxt, ret = buf[0], buf[1]
                chain.append(ret)
                if nxt <= cur:
                    break
                cur = nxt
            for ret in chain:
                print(f"        ret {describe(ret, mods, syms)}", flush=True)
            k32.CloseHandle(hproc)
        k32.ResumeThread(h)
        k32.CloseHandle(h)


def main():
    dur = float(sys.argv[1]) if len(sys.argv) > 1 else 600.0
    end = time.time() + dur
    print("hangcap watching", time.strftime("%H:%M:%S"), flush=True)
    syms = Syms()
    print("SymInitialize:", syms.ok, flush=True)
    armed = False
    while time.time() < end:
        pid = find_csgo()
        if not pid:
            armed = False
            time.sleep(0.5)
            continue
        mods = modules(pid)
        if not any(n.lower() == "osiris.dll" for _, _, n in mods):
            armed = False
            time.sleep(0.5)
            continue
        if not armed:
            armed = True
            print(time.strftime("%H:%M:%S"), "osiris loaded, arming", flush=True)
        h = u32.FindWindowW("Valve001", None)
        if not h:
            time.sleep(0.3)
            continue
        r = ctypes.c_size_t(0)
        ok = u32.SendMessageTimeoutW(ctypes.c_void_p(h), 0, 0, 0, SMTO_ABORTIFHUNG, 1000, ctypes.byref(r))
        if not ok:
            print(time.strftime("%H:%M:%S"), "HUNG detected", flush=True)
            for i in range(3):
                time.sleep(1.0)
                mods = modules(pid)
                print(f"--- sample {i} ---", flush=True)
                sample(pid, mods, syms)
            return
        time.sleep(0.25)
    print("hangcap timeout", flush=True)


main()
