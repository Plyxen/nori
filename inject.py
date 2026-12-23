#!/usr/bin/env python3
"""
inject.py - LoadLibrary injector for Osiris.dll into csgo.exe (32-bit target).

64-bit Python -> 32-bit target: resolves kernel32!LoadLibraryW inside the
target's own 32-bit kernel32.dll (PE export walk, forwarders included) and
starts a remote thread on it with the DLL path.
"""
import ctypes
import ctypes.wintypes as wt
import struct
import sys
import time

k32 = ctypes.windll.kernel32
k32.OpenProcess.restype = ctypes.c_void_p
k32.OpenProcess.argtypes = [wt.DWORD, wt.BOOL, wt.DWORD]
k32.CloseHandle.argtypes = [ctypes.c_void_p]
k32.CreateToolhelp32Snapshot.restype = ctypes.c_void_p
k32.CreateToolhelp32Snapshot.argtypes = [wt.DWORD, wt.DWORD]
k32.ReadProcessMemory.argtypes = [ctypes.c_void_p, ctypes.c_void_p, ctypes.c_void_p, ctypes.c_size_t, ctypes.POINTER(ctypes.c_size_t)]
k32.ReadProcessMemory.restype = wt.BOOL
k32.VirtualAllocEx.restype = ctypes.c_void_p
k32.VirtualAllocEx.argtypes = [ctypes.c_void_p, ctypes.c_void_p, ctypes.c_size_t, wt.DWORD, wt.DWORD]
k32.WriteProcessMemory.argtypes = [ctypes.c_void_p, ctypes.c_void_p, ctypes.c_void_p, ctypes.c_size_t, ctypes.POINTER(ctypes.c_size_t)]
k32.WriteProcessMemory.restype = wt.BOOL
k32.CreateRemoteThread.restype = ctypes.c_void_p
k32.CreateRemoteThread.argtypes = [ctypes.c_void_p, ctypes.c_void_p, ctypes.c_size_t, ctypes.c_void_p, ctypes.c_void_p, wt.DWORD, ctypes.POINTER(wt.DWORD)]
k32.WaitForSingleObject.argtypes = [ctypes.c_void_p, wt.DWORD]
k32.GetExitCodeThread.argtypes = [ctypes.c_void_p, ctypes.POINTER(wt.DWORD)]

PROCESS_ALL_ACCESS = 0x1F0FFF
TH32CS_SNAPPROCESS = 0x2
TH32CS_SNAPMODULE = 0x8
TH32CS_SNAPMODULE32 = 0x10
MEM_COMMIT_RESERVE = 0x3000
PAGE_READWRITE = 0x04


class PROCESSENTRY32W(ctypes.Structure):
    _fields_ = [
        ("dwSize", wt.DWORD), ("cntUsage", wt.DWORD), ("th32ProcessID", wt.DWORD),
        ("th32DefaultHeapID", ctypes.c_void_p), ("th32ModuleID", wt.DWORD), ("cntThreads", wt.DWORD),
        ("th32ParentProcessID", wt.DWORD), ("pcPriClassBase", ctypes.c_long), ("dwFlags", wt.DWORD),
        ("szExeFile", ctypes.c_wchar * 260),
    ]


class MODULEENTRY32W(ctypes.Structure):
    _fields_ = [
        ("dwSize", wt.DWORD), ("th32ModuleID", wt.DWORD), ("th32ProcessID", wt.DWORD),
        ("GlblcntUsage", wt.DWORD), ("ProccntUsage", wt.DWORD), ("modBaseAddr", ctypes.c_void_p),
        ("modBaseSize", wt.DWORD), ("hModule", ctypes.c_void_p), ("szModule", ctypes.c_wchar * 256),
        ("szExePath", ctypes.c_wchar * 260),
    ]


def find_pid(exe_name="csgo.exe"):
    snap = k32.CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0)
    pe = PROCESSENTRY32W()
    pe.dwSize = ctypes.sizeof(pe)
    pid = None
    ok = k32.Process32FirstW(snap, ctypes.byref(pe))
    while ok:
        if pe.szExeFile.lower() == exe_name.lower():
            pid = int(pe.th32ProcessID)
            break
        ok = k32.Process32NextW(snap, ctypes.byref(pe))
    k32.CloseHandle(snap)
    return pid


def list_modules(pid):
    snap = k32.CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, pid)
    me = MODULEENTRY32W()
    me.dwSize = ctypes.sizeof(me)
    out = {}
    if k32.Module32FirstW(snap, ctypes.byref(me)):
        while True:
            out[me.szModule.lower()] = (int(me.modBaseAddr or 0), int(me.modBaseSize))
            if not k32.Module32NextW(snap, ctypes.byref(me)):
                break
    k32.CloseHandle(snap)
    return out


class Target:
    def __init__(self, pid):
        self.h = k32.OpenProcess(PROCESS_ALL_ACCESS, False, pid)
        if not self.h:
            raise RuntimeError("OpenProcess failed: %d" % ctypes.GetLastError())

    def read(self, addr, n):
        buf = ctypes.create_string_buffer(n)
        got = ctypes.c_size_t(0)
        if not k32.ReadProcessMemory(self.h, ctypes.c_void_p(addr), buf, n, ctypes.byref(got)) or got.value != n:
            return None
        return buf.raw

    def u16(self, a):
        b = self.read(a, 2)
        return struct.unpack("<H", b)[0] if b else None

    def u32(self, a):
        b = self.read(a, 4)
        return struct.unpack("<I", b)[0] if b else None

    def cstr(self, a, maxlen=64):
        b = self.read(a, maxlen)
        if not b:
            return None
        return b.split(b"\0", 1)[0].decode("ascii", "replace")


def get_export(t, mods, module, func_name, depth=0):
    """Resolve export address inside the target (handles forwarders)."""
    base = mods.get(module.lower(), (0, 0))[0]
    if not base:
        raise RuntimeError("module not found: %s" % module)
    ehdr = t.read(base, 0x40)
    e_lfanew = struct.unpack_from("<I", ehdr, 0x3C)[0]
    nt = t.read(base + e_lfanew, 0x18 + 96 + 8)
    magic = struct.unpack_from("<H", nt, 0x18)[0]
    if magic != 0x10B:
        raise RuntimeError("not a PE32 image: %s" % module)
    exp_rva = struct.unpack_from("<I", nt, 0x18 + 96)[0]
    exp_size = struct.unpack_from("<I", nt, 0x18 + 100)[0]
    exp = t.read(base + exp_rva, 40)
    num_names = struct.unpack_from("<I", exp, 24)[0]
    addr_funcs = struct.unpack_from("<I", exp, 28)[0]
    addr_names = struct.unpack_from("<I", exp, 32)[0]
    addr_ords = struct.unpack_from("<I", exp, 36)[0]
    names_rva = t.read(base + addr_names, 4 * num_names)
    ords = t.read(base + addr_ords, 2 * num_names)
    for i in range(num_names):
        name_rva = struct.unpack_from("<I", names_rva, 4 * i)[0]
        nm = t.cstr(base + name_rva)
        if nm == func_name:
            ord_idx = struct.unpack_from("<H", ords, 2 * i)[0]
            func_rva = t.u32(base + addr_funcs + 4 * ord_idx)
            if exp_rva <= func_rva < exp_rva + exp_size:
                # forwarder string "DLL.Func"
                fwd = t.cstr(base + func_rva, 128)
                if depth > 4:
                    raise RuntimeError("forwarder loop: %s" % fwd)
                fwd_dll, fwd_fn = fwd.split(".", 1)
                return get_export(t, mods, fwd_dll if fwd_dll.lower().endswith(".dll") else fwd_dll + ".dll", fwd_fn, depth + 1)
            return base + func_rva
    raise RuntimeError("export %s!%s not found" % (module, func_name))


def main():
    if len(sys.argv) < 2:
        print("usage: inject.py <path-to-dll>")
        return 2
    dll_path = sys.argv[1]
    import os
    dll_path = os.path.abspath(dll_path)

    pid = find_pid()
    if not pid:
        print("csgo.exe not running")
        return 1
    print("csgo.exe pid", pid)
    t = Target(pid)
    mods = list_modules(pid)
    print("kernel32 base:", hex(mods.get("kernel32.dll", (0, 0))[0]))
    load_lib = get_export(t, mods, "kernel32.dll", "LoadLibraryW")
    print("LoadLibraryW in target:", hex(load_lib))

    data = (dll_path + "\0").encode("utf-16-le")
    mem = k32.VirtualAllocEx(t.h, None, len(data), MEM_COMMIT_RESERVE, PAGE_READWRITE)
    if not mem:
        print("VirtualAllocEx failed:", ctypes.GetLastError())
        return 1
    written = ctypes.c_size_t(0)
    if not k32.WriteProcessMemory(t.h, ctypes.c_void_p(mem), data, len(data), ctypes.byref(written)):
        print("WriteProcessMemory failed:", ctypes.GetLastError())
        return 1
    tid = wt.DWORD(0)
    thr = k32.CreateRemoteThread(t.h, None, 0, ctypes.c_void_p(load_lib), ctypes.c_void_p(mem), 0, ctypes.byref(tid))
    if not thr:
        print("CreateRemoteThread failed:", ctypes.GetLastError())
        return 1
    k32.WaitForSingleObject(thr, 8000)
    code = wt.DWORD(0)
    k32.GetExitCodeThread(thr, ctypes.byref(code))
    print("remote thread exit code (HMODULE low bits):", hex(code.value))
    time.sleep(0.5)
    mods2 = list_modules(pid)
    print("osiris.dll loaded at:", hex(mods2.get("osiris.dll", (0, 0))[0]) if "osiris.dll" in mods2 else "NOT FOUND")
    return 0


if __name__ == "__main__":
    sys.exit(main())
