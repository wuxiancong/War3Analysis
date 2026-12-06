r"""Minimal x86 disasm around crash RVAs (no capstone)."""
from __future__ import annotations

import struct
from pathlib import Path


def pe_rva_to_off(data: bytes, rva: int):
    e = struct.unpack_from("<I", data, 0x3C)[0]
    nsec = struct.unpack_from("<H", data, e + 6)[0]
    opt = struct.unpack_from("<H", data, e + 20)[0]
    sec0 = e + 24 + opt
    for i in range(nsec):
        off = sec0 + i * 40
        vsize, va, rawsize, rawptr = struct.unpack_from("<IIII", data, off + 8)
        if va <= rva < va + max(vsize, rawsize):
            return rawptr + (rva - va)
    return None


def u32(b, o=0):
    return struct.unpack_from("<I", b, o)[0]


def disasm_block(blob: bytes, base: int, limit=48):
    """Very small decoder covering mov/call/jmp/push/lea/ret/cmp common in WC3."""
    i = 0
    lines = []
    while i < len(blob) and len(lines) < limit:
        ea = base + i
        b0 = blob[i]

        def emit(n, text):
            nonlocal i
            raw = blob[i : i + n].hex()
            lines.append(f"  0x{ea:08X}: {text:<40} ; {raw}")
            i += n

        # prefixes
        if b0 == 0xCC:
            emit(1, "int3")
            continue
        if b0 == 0x90:
            emit(1, "nop")
            continue
        if b0 == 0xC3:
            emit(1, "ret")
            continue
        if b0 == 0xC2 and i + 2 < len(blob):
            emit(3, f"ret 0x{u32(blob, i+1) & 0xFFFF:X}")
            continue
        if b0 == 0xC9:
            emit(1, "leave")
            continue
        if b0 == 0x55:
            emit(1, "push ebp")
            continue
        if b0 == 0x56:
            emit(1, "push esi")
            continue
        if b0 == 0x57:
            emit(1, "push edi")
            continue
        if b0 == 0x53:
            emit(1, "push ebx")
            continue
        if b0 == 0x51:
            emit(1, "push ecx")
            continue
        if b0 == 0x50:
            emit(1, "push eax")
            continue
        if b0 == 0x52:
            emit(1, "push edx")
            continue
        if b0 == 0x5E:
            emit(1, "pop esi")
            continue
        if b0 == 0x5F:
            emit(1, "pop edi")
            continue
        if b0 == 0x5D:
            emit(1, "pop ebp")
            continue
        if b0 == 0x5B:
            emit(1, "pop ebx")
            continue
        if b0 == 0x33 and i + 1 < len(blob) and blob[i + 1] == 0xC0:
            emit(2, "xor eax, eax")
            continue
        if b0 == 0x33 and i + 1 < len(blob) and blob[i + 1] == 0xC9:
            emit(2, "xor ecx, ecx")
            continue
        if b0 == 0x33 and i + 1 < len(blob) and blob[i + 1] == 0xCC:
            emit(2, "xor ecx, esp  ; cookie?")
            continue
        if b0 == 0x6A and i + 1 < len(blob):
            emit(2, f"push 0x{blob[i+1]:02X}")
            continue
        if b0 == 0x68 and i + 4 < len(blob):
            emit(5, f"push 0x{u32(blob, i+1):08X}")
            continue
        if b0 == 0xE8 and i + 4 < len(blob):
            rel = struct.unpack_from("<i", blob, i + 1)[0]
            tgt = ea + 5 + rel
            emit(5, f"call 0x{tgt:08X}")
            continue
        if b0 == 0xE9 and i + 4 < len(blob):
            rel = struct.unpack_from("<i", blob, i + 1)[0]
            tgt = ea + 5 + rel
            emit(5, f"jmp 0x{tgt:08X}")
            continue
        if b0 == 0xEB and i + 1 < len(blob):
            rel = struct.unpack_from("<b", blob, i + 1)[0]
            tgt = ea + 2 + rel
            emit(2, f"jmp short 0x{tgt:08X}")
            continue
        if b0 == 0x74 and i + 1 < len(blob):
            rel = struct.unpack_from("<b", blob, i + 1)[0]
            emit(2, f"je 0x{ea+2+rel:08X}")
            continue
        if b0 == 0x75 and i + 1 < len(blob):
            rel = struct.unpack_from("<b", blob, i + 1)[0]
            emit(2, f"jne 0x{ea+2+rel:08X}")
            continue
        if b0 == 0x85 and i + 1 < len(blob) and blob[i + 1] == 0xC0:
            emit(2, "test eax, eax")
            continue
        if b0 == 0x3B and i + 1 < len(blob) and blob[i + 1] == 0xC3:
            emit(2, "cmp eax, ebx")
            continue
        # mov [eax+4], ecx
        if b0 == 0x89 and i + 2 < len(blob) and blob[i + 1] == 0x48 and blob[i + 2] == 0x04:
            emit(3, "mov [eax+4], ecx")
            continue
        if b0 == 0x89 and i + 2 < len(blob) and blob[i + 1] == 0x48 and blob[i + 2] == 0x14:
            emit(3, "mov [eax+0x14], ecx")
            continue
        if b0 == 0x89 and i + 2 < len(blob) and blob[i + 1] == 0x01:
            emit(2, "mov [ecx], eax")
            continue
        if b0 == 0x89 and i + 2 < len(blob) and blob[i + 1] == 0x06:
            emit(2, "mov [esi], eax")
            continue
        if b0 == 0x89 and i + 3 < len(blob) and blob[i + 1] == 0x7C and blob[i + 2] == 0x24:
            emit(4, f"mov [esp+0x{blob[i+3]:02X}], edi")
            continue
        if b0 == 0x89 and i + 3 < len(blob) and blob[i + 1] == 0x44 and blob[i + 2] == 0x24:
            emit(4, f"mov [esp+0x{blob[i+3]:02X}], eax")
            continue
        if b0 == 0x89 and i + 6 < len(blob) and blob[i + 1] == 0x86:
            disp = u32(blob, i + 2)
            emit(6, f"mov [esi+0x{disp:X}], eax")
            continue
        if b0 == 0x8B and i + 6 < len(blob) and blob[i + 1] == 0x86:
            disp = u32(blob, i + 2)
            emit(6, f"mov eax, [esi+0x{disp:X}]")
            continue
        if b0 == 0x8B and i + 7 < len(blob) and blob[i + 1] == 0x8C and blob[i + 2] == 0x24:
            disp = u32(blob, i + 3)
            emit(7, f"mov ecx, [esp+0x{disp:X}]")
            continue
        if b0 == 0x8B and i + 1 < len(blob) and blob[i + 1] == 0xF1:
            emit(2, "mov esi, ecx")
            continue
        if b0 == 0x8B and i + 1 < len(blob) and blob[i + 1] == 0xCE:
            emit(2, "mov ecx, esi")
            continue
        if b0 == 0x8D and i + 6 < len(blob) and blob[i + 1] == 0x8E:
            disp = u32(blob, i + 2)
            emit(6, f"lea ecx, [esi+0x{disp:X}]")
            continue
        if b0 == 0x8D and i + 3 < len(blob) and blob[i + 1] == 0x54 and blob[i + 2] == 0x24:
            emit(4, f"lea edx, [esp+0x{blob[i+3]:02X}]")
            continue
        if b0 == 0xC6 and i + 4 < len(blob) and blob[i + 1] == 0x44 and blob[i + 2] == 0x24:
            emit(5, f"mov byte [esp+0x{blob[i+3]:02X}], 0x{blob[i+4]:02X}")
            continue
        if b0 == 0xC7 and i + 5 < len(blob) and blob[i + 1] == 0x00:
            emit(6, f"mov dword [eax], 0x{u32(blob, i+2):08X}")
            continue
        if b0 == 0xC7 and i + 5 < len(blob) and blob[i + 1] == 0x01:
            emit(6, f"mov dword [ecx], 0x{u32(blob, i+2):08X}")
            continue
        if b0 == 0xC7 and i + 9 < len(blob) and blob[i + 1] == 0x86:
            disp = u32(blob, i + 2)
            imm = u32(blob, i + 6)
            emit(10, f"mov dword [esi+0x{disp:X}], 0x{imm:08X}")
            continue
        if b0 == 0xC7 and i + 6 < len(blob) and blob[i + 1] == 0x06:
            emit(6, f"mov dword [esi], 0x{u32(blob, i+2):08X}")
            continue
        if b0 == 0xB9 and i + 4 < len(blob):
            emit(5, f"mov ecx, 0x{u32(blob, i+1):08X}")
            continue
        if b0 == 0xB8 and i + 4 < len(blob):
            emit(5, f"mov eax, 0x{u32(blob, i+1):08X}")
            continue
        if b0 == 0x81 and i + 5 < len(blob) and blob[i + 1] == 0xC4:
            emit(6, f"add esp, 0x{u32(blob, i+2):X}")
            continue
        if b0 == 0x83 and i + 2 < len(blob) and blob[i + 1] == 0xC4:
            emit(3, f"add esp, 0x{blob[i+2]:02X}")
            continue
        if b0 == 0x83 and i + 2 < len(blob) and blob[i + 1] == 0xEC:
            emit(3, f"sub esp, 0x{blob[i+2]:02X}")
            continue
        # fallback
        emit(1, f"db 0x{b0:02X}")
    return lines


def main():
    path = Path(r"D:\Qt\workspace\War3Launcher\versions\1.26.0.6401\game.dll")
    data = path.read_bytes()
    ranges = [
        (0x62BB90, 0x40, "fault_fn"),
        (0x577470, 0x60, "caller_stack_ret"),
        (0x575ED0, 0x40, "stack_plus_0C"),
        (0x5BAC20, 0x40, "JoinMyRoom_hook_site"),
        (0x5B4FB0, 0x30, "JoinMyRoom_fn"),
    ]
    for rva, size, name in ranges:
        off = pe_rva_to_off(data, rva)
        print(f"\n===== {name} RVA=0x{rva:X} file=0x{off:X} =====")
        if off is None:
            print("missing")
            continue
        blob = data[off : off + size]
        for line in disasm_block(blob, rva):
            print(line)


if __name__ == "__main__":
    main()
