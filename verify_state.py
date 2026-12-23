import ctypes, ctypes.wintypes as wt, time, sys
k32 = ctypes.windll.kernel32
u32 = ctypes.windll.user32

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

snap = k32.CreateToolhelp32Snapshot(0x2, 0)
pe = PE(); pe.dwSize = ctypes.sizeof(pe)
pid = None
if k32.Process32FirstW(snap, ctypes.byref(pe)):
    while True:
        if pe.szExeFile.lower() == "csgo.exe":
            pid = int(pe.th32ProcessID); break
        if not k32.Process32NextW(snap, ctypes.byref(pe)): break
k32.CloseHandle(snap)
print("csgo pid:", pid)
if pid:
    snap = k32.CreateToolhelp32Snapshot(0x8 | 0x10, pid)
    me = ME(); me.dwSize = ctypes.sizeof(me)
    found = {}
    if k32.Module32FirstW(snap, ctypes.byref(me)):
        while True:
            if me.szModule.lower() in ("osiris.dll", "client.dll", "gameoverlayrenderer.dll"):
                found[me.szModule.lower()] = (hex(me.modBaseAddr or 0), me.szExePath)
            if not k32.Module32NextW(snap, ctypes.byref(me)): break
    k32.CloseHandle(snap)
    for k, v in found.items():
        print(k, v)
    h = k32.OpenProcess(0x1000, False, pid)  # QUERY_LIMITED_INFORMATION
    code = wt.DWORD(0)
    k32.GetExitCodeProcess(ctypes.c_void_p(h) if h else None, ctypes.byref(code)) if h else None
    print("still active:", code.value == 259)
u32.FindWindowW.restype = ctypes.c_void_p
u32.FindWindowW.argtypes = [ctypes.c_wchar_p, ctypes.c_wchar_p]
w = u32.FindWindowW("Valve001", None)
b = ctypes.create_unicode_buffer(160)
if w:
    u32.GetWindowTextW(ctypes.c_void_p(w), b, 160)
print("fn window:", hex(w or 0), repr(b.value))
print("time:", time.strftime("%H:%M:%S"))
