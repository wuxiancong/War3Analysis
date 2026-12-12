"""spintrace inside a named module of war3.exe.
usage: python w3probe.py <seconds> <module> <rva>[:label][:reg]
reg defaults to edx. label hostbuf reads [ebp-0x428] as a C string.
"""
import ctypes, ctypes.wintypes as W, sys, time
sys.path.insert(0, __file__.rsplit('\\', 1)[0])
from bptrace import (k32, psapi, find_war3, rd, wr, WOW64_CONTEXT, WOW64_CONTEXT_FULL,
                     PROCESS_ALL_ACCESS, THREAD_ALL)
from spintrace import threads


def mod_base(h, mod):
    mods = (ctypes.c_void_p * 1024)()
    need = W.DWORD()
    if not psapi.EnumProcessModulesEx(h, mods, ctypes.sizeof(mods), ctypes.byref(need), 1):
        return None
    name = ctypes.create_unicode_buffer(260)
    for m in mods[:need.value // ctypes.sizeof(ctypes.c_void_p)]:
        if m and psapi.GetModuleBaseNameW(h, ctypes.c_void_p(m), name, 260) and name.value.lower() == mod.lower():
            return m
    return None


def cstr(h, addr):
    if not addr or addr < 0x10000:
        return ''
    b = rd(h, addr, 180)
    if not b:
        return ''
    return b.split(b'\x00')[0][:140].decode('latin1', 'replace')


def main():
    secs = float(sys.argv[1])
    mod = sys.argv[2]
    specs = []
    for a in sys.argv[3:]:
        rva_s, _, rest = a.partition(':')
        label, _, reg = rest.partition(':')
        specs.append((int(rva_s, 16), label or rva_s, (reg or 'edx').lower()))
    t0 = time.time()
    pid = base = h = None
    while time.time() - t0 < 120:
        pid = find_war3()
        if pid:
            h = k32.OpenProcess(PROCESS_ALL_ACCESS, False, pid)
            base = h and mod_base(h, mod)
            if base:
                break
        time.sleep(0.2)
    if not base:
        print('no module', mod, flush=True)
        return
    print(f'pid={pid} {mod}=0x{base:08X}', flush=True)
    k32.OpenThread.restype = W.HANDLE
    time.sleep(0.5)
    base = mod_base(h, mod)
    probes = {}
    for rva, label, reg in specs:
        a = base + rva
        probes[a] = {'orig': rd(h, a, 2), 'label': label, 'reg': reg, 'armed_at': 0.0, 'armed': False}
        print(f'arm {label} {probes[a]["orig"].hex()}', flush=True)
    end = time.time() + secs
    hits = 0
    while time.time() < end:
        now = time.time()
        for a, p in probes.items():
            if not p['armed'] and now >= p['armed_at']:
                wr(h, a, b'\xEB\xFE')
                p['armed'] = True
        for tid in threads(pid):
            th = k32.OpenThread(THREAD_ALL, False, tid)
            if not th:
                continue
            ctx = WOW64_CONTEXT()
            ctx.ContextFlags = WOW64_CONTEXT_FULL
            if k32.Wow64GetThreadContext(th, ctypes.byref(ctx)) and ctx.Eip in probes:
                p = probes[ctx.Eip]
                regs = {'eax': ctx.Eax, 'ecx': ctx.Ecx, 'edx': ctx.Edx, 'ebx': ctx.Ebx,
                        'esi': ctx.Esi, 'edi': ctx.Edi, 'ebp': ctx.Ebp}
                extra = ''
                if p['label'] == 'hostbuf':
                    extra = f' buf="{cstr(h, (ctx.Ebp - 0x428) & 0xFFFFFFFF)}"'
                else:
                    ptr = regs.get(p['reg'], 0)
                    extra = f' {p["reg"]}="{cstr(h, ptr)}"'
                hits += 1
                print(f'{time.strftime("%H:%M:%S")} HIT {p["label"]} eax={ctx.Eax:08X} ecx={ctx.Ecx:08X} '
                      f'edx={ctx.Edx:08X} ebx={ctx.Ebx:08X}{extra}', flush=True)
                wr(h, ctx.Eip, p['orig'])
                p['armed'] = False
                p['armed_at'] = time.time() + 0.3
            k32.CloseHandle(th)
        time.sleep(0.002)
    for a, p in probes.items():
        wr(h, a, p['orig'])
    print(f'restored hits={hits}', flush=True)


if __name__ == '__main__':
    main()
