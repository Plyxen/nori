#!/usr/bin/env python3
"""Wait for osiris.dll to be unloaded from csgo.exe (Unhook button), then inject the new build."""
import ctypes, ctypes.wintypes as wt, subprocess, sys, time, os

k32 = ctypes.windll.kernel32

class ME(ctypes.Structure):
    _fields_ = [("dwSize", wt.DWORD), ("th32ModuleID", wt.DWORD), ("th32ProcessID", wt.DWORD),
                ("GlblcntUsage", wt.DWORD), ("ProccntUsage", wt.DWORD), ("modBaseAddr", ctypes.c_void_p),
                ("modBaseSize", wt.DWORD), ("hModule", ctypes.c_void_p), ("szModule", ctypes.c_wchar * 256),
                ("szExePath", ctypes.c_wchar * 260)]

class PE(ctypes.Structure):
    _fields_ = [("dwSize", wt.DWORD), ("cntUsage", wt.DWORD), ("th32ProcessID", wt.DWORD),
                ("th32DefaultHeapID", ctypes.c_void_p), ("th32ModuleID", wt.DWORD), ("cntThreads", wt.DWORD),
                ("th32ParentProcessID", wt.DWORD), ("pcPriClassBase", ctypes.c_long), ("dwFlags", wt.DWORD),
                ("szExeFile", ctypes.c_wchar * 260)]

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

def has_module(pid, name):
    snap = k32.CreateToolhelp32Snapshot(0x8 | 0x10, pid)
    me = ME(); me.dwSize = ctypes.sizeof(me)
    found = False
    if k32.Module32FirstW(snap, ctypes.byref(me)):
        while True:
            if me.szModule.lower() == name:
                found = True; break
            if not k32.Module32NextW(snap, ctypes.byref(me)): break
    k32.CloseHandle(snap)
    return found

here = os.path.dirname(os.path.abspath(__file__))
new_dll = os.path.join(here, "Release", "Osiris_nl.dll")
inject_py = os.path.join(here, "inject.py")

pid = find_csgo()
print("watching csgo pid", pid, flush=True)
if not pid:
    sys.exit("csgo not running")
deadline = time.time() + 900
while time.time() < deadline:
    if find_csgo() != pid:
        print("game closed", flush=True); sys.exit(2)
    if not has_module(pid, "osiris.dll"):
        time.sleep(0.6)
        if not has_module(pid, "osiris.dll") and find_csgo() == pid:
            print("osiris unloaded -> injecting", new_dll, flush=True)
            r = subprocess.run([sys.executable, inject_py, new_dll], capture_output=True, text=True)
            print(r.stdout, r.stderr, flush=True)
            time.sleep(1.0)
            print("osiris.dll loaded again:", has_module(pid, "osiris.dll"), flush=True)
            sys.exit(0)
    time.sleep(0.25)
print("timeout", flush=True); sys.exit(3)
