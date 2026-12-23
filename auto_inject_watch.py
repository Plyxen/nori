#!/usr/bin/env python3
"""Waits until csgo is out of a match (entity list empty for 8s), injects Release\\Osiris.dll,
then watches responsiveness for 60s with hangwatch.py to catch freezes."""
import ctypes, ctypes.wintypes as wt, struct, subprocess, sys, time, os

k32 = ctypes.windll.kernel32
u32 = ctypes.windll.user32

HERE = os.path.dirname(os.path.abspath(__file__))
INJECT = os.path.join(HERE, "inject.py")
DLL = os.path.join(HERE, "Release", "Osiris.dll")
HANGWATCH = r"C:\Users\Pota\AppData\Local\hermes\cache\scratch\osiris-csgo\hangwatch.py"
DW_ENTITY_LIST = 0x4E051DC
DEADLINE_S = 2400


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
    out = {}
    me = MODULEENTRY32W(); me.dwSize = ctypes.sizeof(me)
    if k32.Module32FirstW(snap, ctypes.byref(me)):
        while True:
            out[me.szModule.lower()] = int(me.modBaseAddr or 0)
            if not k32.Module32NextW(snap, ctypes.byref(me)): break
    k32.CloseHandle(snap)
    return out


def entity_list_count(pid):
    try:
        mods = modules(pid)
        cb = mods.get("client.dll")
        if not cb:
            return None
        h = k32.OpenProcess(0x0410, False, pid)  # VM_READ | QUERY_INFORMATION
        if not h:
            return None
        buf = ctypes.create_string_buffer(0x400)
        n = ctypes.c_size_t(0)
        ok = k32.ReadProcessMemory(h, ctypes.c_void_p(cb + DW_ENTITY_LIST), buf, 0x400, ctypes.byref(n))
        k32.CloseHandle(h)
        if not ok:
            return None
        cnt = 0
        for i in range(1, 64):
            if struct.unpack_from("<I", buf.raw, i * 0x10)[0]:
                cnt += 1
        return cnt
    except Exception as e:
        print("entity probe error:", e, flush=True)
        return None


def main():
    print("auto_inject_watch started", time.strftime("%H:%M:%S"), flush=True)
    deadline = time.time() + DEADLINE_S
    zero_since = None
    seen_pid = None
    while time.time() < deadline:
        pid = find_csgo()
        if not pid:
            zero_since = None
            seen_pid = None
            time.sleep(1.0)
            continue
        if pid != seen_pid:
            seen_pid = pid
            zero_since = None
            print(f"{time.strftime('%H:%M:%S')} csgo pid {pid}", flush=True)
        mods = modules(pid)
        if "osiris.dll" in mods:
            print(f"{time.strftime('%H:%M:%S')} osiris.dll already loaded – exiting", flush=True)
            return
        cnt = entity_list_count(pid)
        if cnt == 0:
            if zero_since is None:
                zero_since = time.time()
            elif time.time() - zero_since >= 8.0:
                print(f"{time.strftime('%H:%M:%S')} out of match for 8s -> injecting {DLL}", flush=True)
                r = subprocess.run([sys.executable, INJECT, DLL], capture_output=True, text=True, timeout=60)
                print(r.stdout.strip(), flush=True)
                if r.stderr.strip():
                    print("stderr:", r.stderr.strip(), flush=True)
                time.sleep(1.0)
                loaded = "osiris.dll" in modules(pid)
                print(f"{time.strftime('%H:%M:%S')} osiris.dll loaded: {loaded}", flush=True)
                if loaded:
                    w = subprocess.run([sys.executable, HANGWATCH, "45"], capture_output=True, text=True, timeout=80)
                    out = w.stdout.strip()
                    print(out[-4000:], flush=True)
                    print(f"{time.strftime('%H:%M:%S')} watch finished", flush=True)
                return
        else:
            zero_since = None
        time.sleep(1.0)
    print("deadline reached without injecting", flush=True)


main()
