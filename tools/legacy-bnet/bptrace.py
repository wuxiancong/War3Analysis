"""Minimal int3 tracer for 32-bit war3.exe (WOW64) from 64-bit Python.

usage: python bptrace.py <seconds> <rva_hex>[:label] ...   (RVAs relative to game.dll)
Waits for war3.exe with game.dll loaded, attaches, logs every breakpoint hit with
registers and the top stack dwords, re-arms via single-step, detaches cleanly.
"""
import ctypes, ctypes.wintypes as W, sys, time, subprocess

k32 = ctypes.WinDLL('kernel32', use_last_error=True)
psapi = ctypes.WinDLL('psapi', use_last_error=True)

PROCESS_ALL_ACCESS = 0x1F0FFF
THREAD_ALL = 0x1F03FF
DBG_CONTINUE = 0x00010002
DBG_EXCEPTION_NOT_HANDLED = 0x80010001
EXCEPTION_DEBUG_EVENT = 1
EXIT_PROCESS_DEBUG_EVENT = 5
BP_CODES = (0x80000003, 0x4000001F)
SS_CODES = (0x80000004, 0x4000001E)
WOW64_CONTEXT_FULL = 0x00010007


class EXCEPTION_RECORD(ctypes.Structure):
    _fields_ = [('ExceptionCode', W.DWORD), ('ExceptionFlags', W.DWORD), ('ExceptionRecord', ctypes.c_void_p),
                ('ExceptionAddress', ctypes.c_void_p), ('NumberParameters', W.DWORD),
                ('ExceptionInformation', ctypes.c_size_t * 15)]


class EXCEPTION_DEBUG_INFO(ctypes.Structure):
    _fields_ = [('ExceptionRecord', EXCEPTION_RECORD), ('dwFirstChance', W.DWORD)]


class DEBUG_EVENT(ctypes.Structure):
    _fields_ = [('dwDebugEventCode', W.DWORD), ('dwProcessId', W.DWORD), ('dwThreadId', W.DWORD),
                ('u', ctypes.c_byte * 160)]


class WOW64_FLOATING_SAVE_AREA(ctypes.Structure):
    _fields_ = [('ControlWord', W.DWORD), ('StatusWord', W.DWORD), ('TagWord', W.DWORD), ('ErrorOffset', W.DWORD),
                ('ErrorSelector', W.DWORD), ('DataOffset', W.DWORD), ('DataSelector', W.DWORD),
                ('RegisterArea', ctypes.c_byte * 80), ('Cr0NpxState', W.DWORD)]


class WOW64_CONTEXT(ctypes.Structure):
    _fields_ = [('ContextFlags', W.DWORD), ('Dr0', W.DWORD), ('Dr1', W.DWORD), ('Dr2', W.DWORD), ('Dr3', W.DWORD),
                ('Dr6', W.DWORD), ('Dr7', W.DWORD), ('FloatSave', WOW64_FLOATING_SAVE_AREA),
                ('SegGs', W.DWORD), ('SegFs', W.DWORD), ('SegEs', W.DWORD), ('SegDs', W.DWORD),
                ('Edi', W.DWORD), ('Esi', W.DWORD), ('Ebx', W.DWORD), ('Edx', W.DWORD), ('Ecx', W.DWORD),
                ('Eax', W.DWORD), ('Ebp', W.DWORD), ('Eip', W.DWORD), ('SegCs', W.DWORD), ('EFlags', W.DWORD),
                ('Esp', W.DWORD), ('SegSs', W.DWORD), ('ExtendedRegisters', ctypes.c_byte * 512)]


def find_war3():
    out = subprocess.run(['tasklist', '/FI', 'IMAGENAME eq war3.exe', '/FO', 'CSV', '/NH'],
                         capture_output=True, text=True).stdout
    for line in out.splitlines():
        parts = [p.strip('"') for p in line.split('","')]
        if len(parts) > 1 and parts[0].lower() == 'war3.exe':
            return int(parts[1])
    return None


def game_base(h):
    mods = (ctypes.c_void_p * 1024)()
    need = W.DWORD()
    LIST_MODULES_32BIT = 1
    if not psapi.EnumProcessModulesEx(h, mods, ctypes.sizeof(mods), ctypes.byref(need), LIST_MODULES_32BIT):
        return None
    name = ctypes.create_unicode_buffer(260)
    for m in mods[:need.value // ctypes.sizeof(ctypes.c_void_p)]:
        if m and psapi.GetModuleBaseNameW(h, ctypes.c_void_p(m), name, 260) and name.value.lower() == 'game.dll':
            return m
    return None


def rd(h, addr, n):
    buf = ctypes.create_string_buffer(n)
    got = ctypes.c_size_t()
    k32.ReadProcessMemory(h, ctypes.c_void_p(addr), buf, n, ctypes.byref(got))
    return buf.raw[:got.value]


def wr(h, addr, data):
    old = W.DWORD()
    k32.VirtualProtectEx(h, ctypes.c_void_p(addr), len(data), 0x40, ctypes.byref(old))
    k32.WriteProcessMemory(h, ctypes.c_void_p(addr), data, len(data), None)
    k32.VirtualProtectEx(h, ctypes.c_void_p(addr), len(data), old.value, ctypes.byref(old))
    k32.FlushInstructionCache(h, ctypes.c_void_p(addr), len(data))


def main():
    secs = float(sys.argv[1])
    specs = []
    for a in sys.argv[2:]:
        rva, _, label = a.partition(':')
        specs.append((int(rva, 16), label or rva))
    t0 = time.time()
    pid = base = h = None
    while time.time() - t0 < 180:
        pid = find_war3()
        if pid:
            h = k32.OpenProcess(PROCESS_ALL_ACCESS, False, pid)
            if h:
                base = game_base(h)
                if base:
                    break
        time.sleep(0.2)
    if not base:
        print('no war3/game.dll'); return
    time.sleep(1.0)
    print(f'pid={pid} game.dll=0x{base:08X}', flush=True)
    ok = False
    for _ in range(40):
        p2 = find_war3()
        if p2 and p2 != pid:
            pid = p2; h = k32.OpenProcess(PROCESS_ALL_ACCESS, False, pid); base = None
        if h:
            base = game_base(h) or base
        if base and k32.DebugActiveProcess(pid):
            ok = True; break
        print(f'attach retry pid={pid} base={base and hex(base)} err={ctypes.get_last_error()}', flush=True)
        time.sleep(0.5)
    if not ok:
        return
    print(f'attached pid={pid} game.dll=0x{base:08X}', flush=True)
    k32.DebugSetProcessKillOnExit(False)
    bps = {}
    armed = False
    pending_rearm = {}  # tid -> addr
    ev = DEBUG_EVENT()
    end = time.time() + secs
    hits = 0
    while time.time() < end:
        if not k32.WaitForDebugEvent(ctypes.byref(ev), 100):
            continue
        cont = DBG_CONTINUE
        if ev.dwDebugEventCode == EXIT_PROCESS_DEBUG_EVENT:
            print('process exited'); break
        if ev.dwDebugEventCode == EXCEPTION_DEBUG_EVENT:
            info = EXCEPTION_DEBUG_INFO.from_buffer_copy(bytes(ev.u)[:ctypes.sizeof(EXCEPTION_DEBUG_INFO)])
            code = info.ExceptionRecord.ExceptionCode
            addr = info.ExceptionRecord.ExceptionAddress or 0
            if code in BP_CODES and not armed:
                for rva, label in specs:
                    a = base + rva
                    bps[a] = (rd(h, a, 1), label)
                    wr(h, a, b'\xCC')
                armed = True
                print(f'armed {len(bps)} bps', flush=True)
            elif code in BP_CODES and addr in bps:
                th = k32.OpenThread(THREAD_ALL, False, ev.dwThreadId)
                ctx = WOW64_CONTEXT(); ctx.ContextFlags = WOW64_CONTEXT_FULL
                k32.Wow64GetThreadContext(th, ctypes.byref(ctx))
                stk = rd(h, ctx.Esp, 16)
                sd = ' '.join(f'{int.from_bytes(stk[i:i+4], "little"):08X}' for i in range(0, len(stk), 4))
                orig, label = bps[addr]
                hits += 1
                print(f'{time.strftime("%H:%M:%S")} HIT {label} tid={ev.dwThreadId} eax={ctx.Eax:08X} ecx={ctx.Ecx:08X} '
                      f'edx={ctx.Edx:08X} ebx={ctx.Ebx:08X} esi={ctx.Esi:08X} edi={ctx.Edi:08X} ebp={ctx.Ebp:08X} '
                      f'esp={ctx.Esp:08X} [{sd}]', flush=True)
                wr(h, addr, orig)
                ctx.Eip = addr
                ctx.EFlags |= 0x100
                k32.Wow64SetThreadContext(th, ctypes.byref(ctx))
                k32.CloseHandle(th)
                pending_rearm[ev.dwThreadId] = addr
            elif code in SS_CODES and ev.dwThreadId in pending_rearm:
                a = pending_rearm.pop(ev.dwThreadId)
                if time.time() < end:
                    wr(h, a, b'\xCC')
            elif code in BP_CODES:
                cont = DBG_CONTINUE
            else:
                cont = DBG_EXCEPTION_NOT_HANDLED
        k32.ContinueDebugEvent(ev.dwProcessId, ev.dwThreadId, cont)
    for a, (orig, _) in bps.items():
        wr(h, a, orig)
    # drain pending single-steps briefly
    t1 = time.time() + 0.5
    while time.time() < t1 and k32.WaitForDebugEvent(ctypes.byref(ev), 50):
        k32.ContinueDebugEvent(ev.dwProcessId, ev.dwThreadId, DBG_CONTINUE)
    k32.DebugActiveProcessStop(pid)
    print(f'detached, hits={hits}', flush=True)


if __name__ == '__main__':
    main()
