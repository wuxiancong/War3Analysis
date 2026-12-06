r"""Fast scan: CEventTimer ctor pattern across all versions/game.dll."""
from __future__ import annotations

import struct
from pathlib import Path

SIG = bytes.fromhex("8BC133C9894804C700")  # mov eax,ecx; xor ecx,ecx; mov [eax+4],ecx; mov dword [eax],??
SIG_TAIL = bytes.fromhex("894814C3")  # mov [eax+0x14],ecx; ret


def sections(data: bytes):
    e = struct.unpack_from("<I", data, 0x3C)[0]
    nsec = struct.unpack_from("<H", data, e + 6)[0]
    opt = struct.unpack_from("<H", data, e + 20)[0]
    sec0 = e + 24 + opt
    out = []
    for i in range(nsec):
        off = sec0 + i * 40
        name = data[off : off + 8].split(b"\0", 1)[0]
        vsize, va, rawsize, rawptr = struct.unpack_from("<IIII", data, off + 8)
        out.append((name, va, rawptr, rawsize, vsize))
    return out


def find_in_text(data: bytes, secs) -> list[int]:
    hits = []
    for name, va, rawptr, rawsize, vsize in secs:
        if name not in (b".text", b"CODE"):
            continue
        blob = data[rawptr : rawptr + rawsize]
        start = 0
        while True:
            i = blob.find(SIG, start)
            if i < 0:
                break
            # imm32 then tail
            if blob[i + 8 + 4 : i + 8 + 4 + 4] == SIG_TAIL:
                hits.append(va + i)
            start = i + 1
    return hits


def find_rtti(data: bytes, secs) -> int | None:
    needle = b".?AVCEventTimer@@"
    idx = data.find(needle)
    if idx < 0:
        return None
    for name, va, rawptr, rawsize, vsize in secs:
        if rawptr <= idx < rawptr + rawsize:
            return va + (idx - rawptr)
    return idx  # raw fallback


def main():
    root = Path(r"D:\Qt\workspace\War3Launcher\versions")
    print(f"{'version':18} {'ctor_rva':12} {'rtti_rva'}")
    for d in sorted(root.iterdir()):
        dll = d / "game.dll"
        if not dll.exists():
            continue
        data = dll.read_bytes()
        secs = sections(data)
        hits = find_in_text(data, secs)
        rtti = find_rtti(data, secs)
        ctor = f"0x{hits[0]:X}" if hits else "NONE"
        extra = f" (+{len(hits)-1})" if len(hits) > 1 else ""
        r = f"0x{rtti:X}" if rtti is not None else "-"
        print(f"{d.name:18} {ctor+extra:12} {r}")


if __name__ == "__main__":
    main()
