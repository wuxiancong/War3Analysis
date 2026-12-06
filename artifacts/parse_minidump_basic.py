r"""Parse MiniDumpNormal header: exception code, address, modules, thread context EIP."""
from __future__ import annotations

import struct
import sys
from pathlib import Path


def u16(b, o):
    return struct.unpack_from("<H", b, o)[0]


def u32(b, o):
    return struct.unpack_from("<I", b, o)[0]


def u64(b, o):
    return struct.unpack_from("<Q", b, o)[0]


def read_rva_string(data: bytes, rva: int, max_len=260) -> str:
    if rva <= 0 or rva >= len(data):
        return ""
    # MiniDump strings are often UTF-16LE length-prefixed or C strings
    # Directory ModuleList uses MINIDUMP_STRING at RVA: ULONG Length; WCHAR Buffer[]
    if rva + 4 > len(data):
        return ""
    length = u32(data, rva)  # bytes of string excluding null
    end = rva + 4 + length
    if end > len(data):
        end = min(len(data), rva + 4 + max_len * 2)
    raw = data[rva + 4 : end]
    try:
        return raw.decode("utf-16-le", errors="replace").rstrip("\x00")
    except Exception:
        return raw[:80].decode("latin1", errors="replace")


def main():
    path = Path(sys.argv[1] if len(sys.argv) > 1 else r"D:\War3Run\War3Launcher\crash_20261205_122950_220.dmp")
    data = path.read_bytes()
    print(f"file={path} size={len(data)}")
    if data[:4] != b"MDMP":
        print("not a minidump")
        return
    # MINIDUMP_HEADER
    ver = u16(data, 4)
    impl = u16(data, 6)
    nstreams = u32(data, 8)
    stream_dir_rva = u32(data, 12)
    checksum = u32(data, 16)
    timestamp = u32(data, 20)
    flags = u64(data, 24)
    print(f"header ver={ver} impl={impl} streams={nstreams} dir_rva=0x{stream_dir_rva:X} ts={timestamp} flags=0x{flags:X}")

    # Stream types of interest
    ExceptionStream = 6
    SystemInfoStream = 7
    ModuleListStream = 4
    ThreadListStream = 3
    MemoryListStream = 5
    ThreadExListStream = 8
    Memory64ListStream = 9

    streams = []
    for i in range(nstreams):
        off = stream_dir_rva + i * 12
        if off + 12 > len(data):
            break
        stype = u32(data, off)
        data_size = u32(data, off + 4)
        rva = u32(data, off + 8)
        streams.append((stype, data_size, rva))
        print(f"  stream[{i}] type={stype} size={data_size} rva=0x{rva:X}")

    for stype, size, rva in streams:
        if stype == ExceptionStream and size >= 4 + 4 + 4 + 32:
            # MINIDUMP_EXCEPTION_STREAM
            thread_id = u32(data, rva)
            # align pad
            # EXCEPTION_RECORD32/64 follows at +8? Actually:
            # ULONG ThreadId; ULONG __alignment; MINIDUMP_EXCEPTION ExceptionRecord; MINIDUMP_LOCATION_DESCRIPTOR ThreadContext;
            exc_off = rva + 8
            code = u32(data, exc_off + 0)
            flags = u32(data, exc_off + 4)
            record = u64(data, exc_off + 8) if False else u32(data, exc_off + 8)
            # For 32-bit dump, MINIDUMP_EXCEPTION uses ULONG64 fields anyway in modern dbghelp
            # Layout (from winnt/minidumpapiset):
            # ULONG32 ExceptionCode;
            # ULONG32 ExceptionFlags;
            # ULONG64 ExceptionRecord;
            # ULONG64 ExceptionAddress;
            # ULONG32 NumberParameters;
            # ULONG32 __unusedAlignment;
            # ULONG64 ExceptionInformation[15];
            code = u32(data, exc_off)
            eflags = u32(data, exc_off + 4)
            erec = u64(data, exc_off + 8)
            eaddr = u64(data, exc_off + 16)
            nparam = u32(data, exc_off + 24)
            info = [u64(data, exc_off + 32 + i * 8) for i in range(min(nparam, 15))]
            ctx_data_size = u32(data, rva + 8 + 152) if size > 160 else 0
            # ThreadContext is MINIDUMP_LOCATION_DESCRIPTOR at end of exception stream after EXCEPTION (168 bytes for EXCEPTION with 15*8 info)
            # MINIDUMP_EXCEPTION size = 4+4+8+8+4+4+15*8 = 152
            loc_off = rva + 8 + 152
            ctx_size = u32(data, loc_off) if loc_off + 8 <= rva + size else 0
            ctx_rva = u32(data, loc_off + 4) if loc_off + 8 <= rva + size else 0
            print("--- EXCEPTION ---")
            print(f"thread_id={thread_id}")
            print(f"ExceptionCode=0x{code:08X} flags=0x{eflags:X}")
            print(f"ExceptionAddress=0x{eaddr:X}")
            print(f"NumberParameters={nparam} info={[hex(x) for x in info]}")
            if code == 0xC0000005 and len(info) >= 2:
                print(f"AV: {'write' if info[0] else 'read'} at 0x{info[1]:X}")
            print(f"ThreadContext size={ctx_size} rva=0x{ctx_rva:X}")
            if ctx_rva and ctx_size >= 0x1CC:  # CONTEXT for x86
                # Win32 CONTEXT: ContextFlags@0, Dr0.., FloatSave, SegGs@0x8C? 
                # Actually x86 CONTEXT:
                # 0x00 ContextFlags
                # ... Eip at offset 0xB8
                eip = u32(data, ctx_rva + 0xB8)
                esp = u32(data, ctx_rva + 0xC4)
                ebp = u32(data, ctx_rva + 0xB4)
                eax = u32(data, ctx_rva + 0xB0)
                ebx = u32(data, ctx_rva + 0xA4)
                ecx = u32(data, ctx_rva + 0xAC)
                edx = u32(data, ctx_rva + 0xA8)
                esi = u32(data, ctx_rva + 0xA0)
                edi = u32(data, ctx_rva + 0x9C)
                print(f"Eip=0x{eip:08X} Esp=0x{esp:08X} Ebp=0x{ebp:08X}")
                print(f"Eax=0x{eax:08X} Ebx=0x{ebx:08X} Ecx=0x{ecx:08X} Edx=0x{edx:08X} Esi=0x{esi:08X} Edi=0x{edi:08X}")

        if stype == ModuleListStream:
            nmod = u32(data, rva)
            print(f"--- MODULES ({nmod}) ---")
            # each MINIDUMP_MODULE is 108 bytes on 32-bit? Actually:
            # ULONG64 BaseOfImage; ULONG32 SizeOfImage; ULONG32 CheckSum; ULONG32 TimeDateStamp;
            # RVA ModuleNameRva; VS_FIXEDFILEINFO VersionInfo (52 bytes);
            # MINIDUMP_LOCATION_DESCRIPTOR CvRecord; MiscRecord; ULONG64 Reserved0/1;
            # Size = 8+4+4+4+4+52+8+8+8+8 = 108
            entry = 108
            interesting = []
            for m in range(nmod):
                base = rva + 4 + m * entry
                if base + entry > len(data):
                    break
                img_base = u64(data, base)
                img_size = u32(data, base + 8)
                name_rva = u32(data, base + 20)
                name = read_rva_string(data, name_rva)
                low = name.lower()
                if any(x in low for x in ("war3", "game.dll", "storm", "hook", "d3d", "ws2")):
                    interesting.append((name, img_base, img_size))
                if m < 8:
                    print(f"  [{m}] base=0x{img_base:X} size=0x{img_size:X} {name}")
            print("interesting:")
            for name, b, s in interesting:
                print(f"  {name} base=0x{b:X} size=0x{s:X} end=0x{b+s:X}")


if __name__ == "__main__":
    main()
