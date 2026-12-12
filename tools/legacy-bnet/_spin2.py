"""EB FE probe for game.dll and war3.exe. Prints registers plus a short C string at edx/edi.

usage: python _spin2.py <seconds> <mod:rva:label> ...
mod is game or war3. Address must be an instruction of >= 2 bytes.
"""
import ctypes, ctypes.wintypes as W, subprocess, sys, time
sys.path.insert(0, r'D:\Qt\workspace\War3Analysis\tools\legacy-bnet')
from bptrace import (k32, psapi, find_war3, rd, wr, WOW64_CONTEXT, WOW64_CONTEXT_FULL,
                     PROCESS_ALL_ACCESS, THREAD_ALL)

class THREADENTRY32(ctypes.Structure):
    _fields_ = [('dwSize', W.DWORD), ('cntUsage', W.DWORD), ('th32ThreadID', W.DWORD),
                ('th32OwnerProcessID', W.DWORD), ('tpBasePri', W.LONG), ('tpDeltaPri', W.LONG),
                ('dwFlags', W.DWORD)]

def threads(pid):
    snap = k32.CreateToolhelp32Snapshot(4, 0)
    te = THREADENTRY32(); te.dwSize = ctypes.sizeof(te)
    out = []
    ok = k32.Thread32First(snap, ctypes.byref(te))
    while ok:
        if te.th32OwnerProcessID == pid:
            out.append(te.th32ThreadID)
        ok = k32.Thread32Next(snap, ctypes.byref(te))
    k32.CloseHandle(snap)
    return out

def mod_base(h, want):
    mods = (ctypes.c_void_p * 1024)()
    need = W.DWORD()
    if not psapi.EnumProcessModulesEx(h, mods, ctypes.sizeof(mods), ctypes.byref(need), 1):
        return None
    name = ctypes.create_unicode_buffer(260)
    for m in mods[:need.value // ctypes.sizeof(ctypes.c_void_p)]:
        if m and psapi.GetModuleBaseNameW(h, ctypes.c_void_p(m), name, 260) and name.value.lower() == want:
            return m
    return None

def cstr(h, addr, n=80):
    if not addr or addr < 0x10000 or addr >= 0x80000000:
        return ''
    b = rd(h, addr, n)
    if not b:
        return ''
    s = b.split(b'\0', 1)[0]
    if not s or any(c < 32 or c > 126 for c in s[:1]):
        return ''
    try:
        t = s.decode('ascii')
    except Exception:
        return ''
    if sum(1 for c in t if c.isalnum() or c in '.:/-_') < max(1, len(t)//2):
        return ''
    return t

class PROCESSENTRY32(ctypes.Structure):
    _fields_ = [('dwSize', W.DWORD), ('cntUsage', W.DWORD), ('th32ProcessID', W.DWORD),
                ('th32DefaultHeapID', ctypes.POINTER(ctypes.c_ulong)), ('th32ModuleID', W.DWORD),
                ('cntThreads', W.DWORD), ('th32ParentProcessID', W.DWORD), ('pcPriClassBase', W.LONG),
                ('dwFlags', W.DWORD), ('szExeFile', ctypes.c_char * 260)]


def find_war3_path(substr):
    k32.QueryFullProcessImageNameW.argtypes = [W.HANDLE, W.DWORD, W.LPWSTR, ctypes.POINTER(W.DWORD)]
    k32.QueryFullProcessImageNameW.restype = W.BOOL
    snap = k32.CreateToolhelp32Snapshot(2, 0)
    pe = PROCESSENTRY32(); pe.dwSize = ctypes.sizeof(pe)
    ok = k32.Process32First(snap, ctypes.byref(pe))
    found = None
    while ok:
        if pe.szExeFile.lower() == b'war3.exe':
            h = k32.OpenProcess(0x1000, False, pe.th32ProcessID)
            if h:
                buf = ctypes.create_unicode_buffer(520)
                n = W.DWORD(520)
                if k32.QueryFullProcessImageNameW(h, 0, buf, ctypes.byref(n)) and substr.lower() in buf.value.lower():
                    found = pe.th32ProcessID
                k32.CloseHandle(h)
                if found:
                    break
        ok = k32.Process32Next(snap, ctypes.byref(pe))
    k32.CloseHandle(snap)
    return found


def main():
    secs = float(sys.argv[1])
    path_filter = sys.argv[2]
    specs = []
    for a in sys.argv[3:]:
        mod, rva, label = a.split(':', 2)
        specs.append((mod, int(rva, 16), label))
    t0 = time.time()
    pid = h = None
    while time.time() - t0 < 180:
        pid = find_war3_path(path_filter)
        if pid:
            h = k32.OpenProcess(PROCESS_ALL_ACCESS, False, pid)
            if h and mod_base(h, 'game.dll'):
                break
        time.sleep(0.2)
    if not h:
        print('no war3'); return
    k32.OpenThread.restype = W.HANDLE
    bases = {}
    for mod, _, _ in specs:
        bases[mod] = mod_base(h, 'game.dll' if mod == 'game' else 'war3.exe')
    print('pid=%d ' % pid + ' '.join('%s=0x%08X' % (m, b or 0) for m, b in bases.items()), flush=True)
    if any(b is None for b in bases.values()):
        print('missing module', bases); return
    probes = {}
    for mod, rva, label in specs:
        a = bases[mod] + rva
        probes[a] = {'orig': rd(h, a, 2), 'label': label, 'armed_at': 0.0, 'armed': False, 'mod': mod, 'rva': rva}
        print('arm %s %s bytes %s' % (label, hex(rva), probes[a]['orig'].hex()), flush=True)
    end = time.time() + secs
    hits = 0
    while time.time() < end:
        now = time.time()
        for a, p in probes.items():
            if not p['armed'] and now >= p['armed_at']:
                wr(h, a, b'\xEB\xFE'); p['armed'] = True
        for tid in threads(pid):
            th = k32.OpenThread(THREAD_ALL, False, tid)
            if not th:
                continue
            ctx = WOW64_CONTEXT(); ctx.ContextFlags = WOW64_CONTEXT_FULL
            if k32.Wow64GetThreadContext(th, ctypes.byref(ctx)) and ctx.Eip in probes:
                p = probes[ctx.Eip]
                stk = rd(h, ctx.Esp, 16)
                sd = ' '.join('%08X' % int.from_bytes(stk[i:i+4], 'little') for i in range(0, len(stk), 4)) if len(stk) >= 16 else ''
                ds = cstr(h, ctx.Edx)
                es = cstr(h, ctx.Edi)
                extra = ''
                cs = cstr(h, ctx.Ecx)
                if ds:
                    extra += ' edx:"%s"' % ds
                if es and es != ds:
                    extra += ' edi:"%s"' % es
                if cs and cs not in (ds, es):
                    extra += ' ecx:"%s"' % cs
                hits += 1
                print('%s HIT %s eax=%08X ecx=%08X edx=%08X ebx=%08X esi=%08X edi=%08X ebp=%08X [%s]%s' % (
                    time.strftime('%H:%M:%S'), p['label'], ctx.Eax, ctx.Ecx, ctx.Edx, ctx.Ebx, ctx.Esi, ctx.Edi, ctx.Ebp, sd, extra), flush=True)
                wr(h, ctx.Eip, p['orig']); p['armed'] = False; p['armed_at'] = time.time() + 0.3
            k32.CloseHandle(th)
        time.sleep(0.002)
    for a, p in probes.items():
        if p['armed']:
            wr(h, a, p['orig'])
    print('restored hits=%d' % hits, flush=True)

if __name__ == '__main__':
    main()
