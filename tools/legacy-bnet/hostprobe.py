"""spintrace plus C-string dump. usage: python hostprobe.py <seconds> <rva>[:label][:reg] ...
reg is edx/edi/eax/ecx (default edx) whose pointer is printed as a C string.
"""
import ctypes, ctypes.wintypes as W, sys, time
sys.path.insert(0, __file__.rsplit('\\', 1)[0])
from bptrace import (k32, find_war3, game_base, rd, wr, WOW64_CONTEXT, WOW64_CONTEXT_FULL,
                     PROCESS_ALL_ACCESS, THREAD_ALL)
from spintrace import threads


def cstr(h, addr):
    if not addr or addr < 0x10000:
        return ''
    b = rd(h, addr, 160)
    if not b:
        return ''
    raw = b.split(b'\x00')[0][:120]
    try:
        return raw.decode('gbk')
    except Exception:
        return raw.decode('latin1', 'replace')


def main():
    secs = float(sys.argv[1])
    specs = []
    for a in sys.argv[2:]:
        rva_s, _, rest = a.partition(':')
        label, _, reg = rest.partition(':')
        specs.append((int(rva_s, 16), label or rva_s, (reg or 'edx').lower()))
    t0 = time.time()
    pid = base = h = None
    while time.time() - t0 < 180:
        pid = find_war3()
        if pid:
            h = k32.OpenProcess(PROCESS_ALL_ACCESS, False, pid)
            base = h and game_base(h)
            if base:
                break
        time.sleep(0.3)
    if not base:
        print('no war3', flush=True)
        return
    buf = ctypes.create_unicode_buffer(520)
    n = W.DWORD(520)
    if hasattr(k32, 'QueryFullProcessImageNameW'):
        k32.QueryFullProcessImageNameW(h, 0, buf, ctypes.byref(n))
        print('image', buf.value, flush=True)
    k32.OpenThread.restype = W.HANDLE
    time.sleep(1.0)
    base = game_base(h)
    print(f'pid={pid} game.dll=0x{base:08X}', flush=True)
    probes = {}
    for rva, label, reg in specs:
        a = base + rva
        probes[a] = {'orig': rd(h, a, 2), 'label': label, 'reg': reg, 'armed_at': 0.0, 'armed': False, 'rva': rva}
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
                        'esi': ctx.Esi, 'edi': ctx.Edi}
                ptr = regs[p['reg']]
                hits += 1
                print(f'{time.strftime("%H:%M:%S")} HIT {p["label"]} eax={ctx.Eax:08X} ecx={ctx.Ecx:08X} '
                      f'edx={ctx.Edx:08X} edi={ctx.Edi:08X} esi={ctx.Esi:08X} {p["reg"]}="{cstr(h, ptr)}"',
                      flush=True)
                wr(h, ctx.Eip, p['orig'])
                p['armed'] = False
                p['armed_at'] = time.time() + 0.3
            k32.CloseHandle(th)
        time.sleep(0.002)
    for a, p in probes.items():
        wr(h, a, p['orig'])
    print(f'restored, hits={hits}', flush=True)


if __name__ == '__main__':
    main()
