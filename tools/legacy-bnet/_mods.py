import ctypes, ctypes.wintypes as W, subprocess, sys
sys.path.insert(0, r'D:\Qt\workspace\War3Analysis\tools\legacy-bnet')
from bptrace import k32, psapi, PROCESS_ALL_ACCESS, rd

def pids():
    out = subprocess.run(['tasklist', '/FI', 'IMAGENAME eq war3.exe', '/FO', 'CSV', '/NH'], capture_output=True, text=True).stdout
    ids = []
    for line in out.splitlines():
        parts = [p.strip('"') for p in line.split('","')]
        if len(parts) > 1 and parts[0].lower() == 'war3.exe':
            ids.append(int(parts[1]))
    return ids

psapi.GetModuleFileNameExW.argtypes = [W.HANDLE, ctypes.c_void_p, W.LPWSTR, W.DWORD]
psapi.GetModuleFileNameExW.restype = W.DWORD
for pid in pids():
    h = k32.OpenProcess(PROCESS_ALL_ACCESS, False, pid)
    mods = (ctypes.c_void_p * 256)()
    need = W.DWORD()
    psapi.EnumProcessModulesEx(h, mods, ctypes.sizeof(mods), ctypes.byref(need), 1)
    print('pid', pid)
    name = ctypes.create_unicode_buffer(520)
    for m in mods[:need.value // ctypes.sizeof(ctypes.c_void_p)]:
        if not m:
            continue
        psapi.GetModuleFileNameExW(h, ctypes.c_void_p(m), name, 520)
        low = name.value.lower()
        if low.endswith('game.dll') or low.endswith('war3.exe') or low.endswith('storm.dll'):
            b = rd(h, m + 0x2483C3, 8) if low.endswith('game.dll') else rd(h, m + 0x15280, 4)
            print(' ', hex(m), name.value, b.hex() if b else None)
