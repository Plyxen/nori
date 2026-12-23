#!/usr/bin/env python3
"""Waits for any loaded osiris*.dll module to unload from csgo.exe, then injects Release\\Osiris.dll."""
import ctypes, ctypes.wintypes as wt, subprocess, sys, time, os

k32 = ctypes.windll.kernel32


class PE(ctypes.Structure):
    _fields_ = [("dwSize", wt.DWORD), ("cntUsage", wt.DWORD), ("th32ProcessID", wt.DWORD),
                ("th32DefaultHeapID", ctypes.c_void_p), ("th32ModuleID", wt.DWORD), ("cntThreads", wt.DWORD),
                ("th32ParentProcessID", wt.DWORD), ("pcPriClassBase", ctypes.c_long), ("dwFlags", wt.DWORD),
                ("szExeFile", ctypes.c_wchar * 260)]


class ME(ctypes.Structure):
    _fields_ = [("dwSize", wt.DWORD), ("th32ModuleID", wt.DWORD), ("th32ProcessID", wt.DWORD),
                ("GlblcntUsage", wt.DWORD), ("ProccntUsage", wt.DWORD), ("modBaseAddr", ctypes.c_void_p),
                ("modBaseSize", wt.DWORD), ("hModule", ctypes.c_void_p), ("szModule", ctypes.c_wchar * 256),
                ("szExePath", ctypes.c_wchar * 260)]


def find_csgo():
    snap = k32.CreateToolhelp32Snapshot(0x2, 0)
    pe = PE(); pe.dwSize = ctypes.sizeof(pe)
    pid = None
    if k32.Process32FirstW(snap, ctypes.byref(pe)):
        while True:
            if pe.szExeFile.lower() == "csgo.exe":
                pid = int(pe.th32ProcessID); break
            if not k32.Process32NextW(snap, ctypes.byref(pe)): break
    k32.CloseHandle(snap)
    return pid


def osiris_mods(pid):
    snap = k32.CreateToolhelp32Snapshot(0x18, pid)
    me = ME(); me.dwSize = ctypes.sizeof(me)
    out = []
    if k32.Module32FirstW(snap, ctypes.byref(me)):
        while True:
            if "osiris" in me.szModule.lower():
                out.append((me.szModule, hex(me.modBaseAddr or 0)))
            if not k32.Module32NextW(snap, ctypes.byref(me)): break
    k32.CloseHandle(snap)
    return out


here = os.path.dirname(os.path.abspath(__file__))
inject_py = os.path.join(here, "inject.py")
new_dll = os.path.join(here, "Release", "Osiris_l2.dll")

pid = find_csgo()
print("watching csgo pid", pid, flush=True)
if not pid:
    sys.exit("csgo not running")

saw_module = bool(osiris_mods(pid))
print("osiris module present now:", osiris_mods(pid), flush=True)
deadline = time.time() + 1800
while time.time() < deadline:
    if find_csgo() != pid:
        print("game closed / restarted", flush=True); sys.exit(2)
    mods = osiris_mods(pid)
    if mods:
        saw_module = True
    if saw_module and not mods:
        time.sleep(0.6)
        if osiris_mods(pid) or find_csgo() != pid:
            continue
        print("osiris unloaded -> injecting", new_dll, flush=True)
        r = subprocess.run([sys.executable, inject_py, new_dll], capture_output=True, text=True)
        print(r.stdout.strip(), r.stderr.strip(), flush=True)
        time.sleep(1.0)
        m2 = osiris_mods(pid)
        print("now loaded:", m2, flush=True)
        sys.exit(0 if m2 else 1)
    time.sleep(0.25)
print("timeout", flush=True)
sys.exit(3)
