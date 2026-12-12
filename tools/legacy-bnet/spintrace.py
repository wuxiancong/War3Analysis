"""Debugger-free probe for 32-bit war3.exe: patch EB FE (jmp $) at game.dll RVAs, poll thread
contexts, log the thread that spins there, restore the bytes, re-arm after a short delay.

usage: python spintrace.py <seconds> <rva_hex>[:label] ...
Each probe address must start an instruction of >= 2 bytes.
"""
import ctypes, ctypes.wintypes as W, sys, time
sys.path.insert(0, __file__.rsplit('\\', 1)[0])
from bptrace import k32, find_war3, game_base, rd, wr, WOW64_CONTEXT, WOW64_CONTEXT_FULL, PROCESS_ALL_ACCESS, THREAD_ALL


class THREADENTRY32(ctypes.Structure):
    _fields_ = [('dwSize', W.DWORD), ('cntUsage', W.DWORD), ('th32ThreadID', W.DWORD), ('th32OwnerProcessID', W.DWORD),
                ('tpBasePri', W.LONG), ('tpDeltaPri', W.LONG), ('dwFlags', W.DWORD)]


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


def main():
    secs = float(sys.argv[1])
    specs = [(int(a.partition(':')[0], 16), a.partition(':')[2] or a) for a in sys.argv[2:]]
    t0 = time.time(); pid = base = h = None
    while time.time() - t0 < 180:
        pid = find_war3()
        if pid:
            h = k32.OpenProcess(PROCESS_ALL_ACCESS, False, pid)
            base = h and game_base(h)
            if base:
                break
        time.sleep(0.3)
    if not base:
        print('no war3'); return
    k32.OpenThread.restype = W.HANDLE
    time.sleep(2.0)
    base = game_base(h)
    print(f'pid={pid} game.dll=0x{base:08X} first={rd(h, base + specs[0][0], 6).hex()}', flush=True)
    probes = {}
    for rva, label in specs:
        a = base + rva
        probes[a] = {'orig': rd(h, a, 2), 'label': label, 'armed_at': 0.0, 'armed': False}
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
                stk = rd(h, ctx.Esp, 20)
                sd = ' '.join(f'{int.from_bytes(stk[i:i+4], "little"):08X}' for i in range(0, len(stk), 4))
                hits += 1
                print(f'{time.strftime("%H:%M:%S")} HIT {p["label"]} tid={tid} eax={ctx.Eax:08X} ecx={ctx.Ecx:08X} '
                      f'edx={ctx.Edx:08X} ebx={ctx.Ebx:08X} esi={ctx.Esi:08X} edi={ctx.Edi:08X} ebp={ctx.Ebp:08X} '
                      f'esp={ctx.Esp:08X} [{sd}]', flush=True)
                wr(h, ctx.Eip, p['orig']); p['armed'] = False; p['armed_at'] = time.time() + 0.3
            k32.CloseHandle(th)
        time.sleep(0.002)
    for a, p in probes.items():
        wr(h, a, p['orig'])
    print(f'restored, hits={hits}', flush=True)


if __name__ == '__main__':
    main()
