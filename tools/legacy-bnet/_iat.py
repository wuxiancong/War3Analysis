import struct, os

def parse(path, want_iat_rvas=None):
    d = open(path, 'rb').read()
    pe = struct.unpack_from('<I', d, 0x3c)[0]
    magic = struct.unpack_from('<H', d, pe+24)[0]
    dd = pe+24+96 if magic == 0x10b else pe+24+112
    imp_rva, imp_sz = struct.unpack_from('<II', d, dd+8)
    n = struct.unpack_from('<H', d, pe+6)[0]
    opt = struct.unpack_from('<H', d, pe+20)[0]
    secs = []
    o = pe+24+opt
    for i in range(n):
        vs, va, rs, ra = struct.unpack_from('<IIII', d, o+8)
        secs.append((va, vs, ra, rs))
        o += 40
    def off(rva):
        for va, vs, ra, rs in secs:
            if va <= rva < va+max(vs, rs):
                return ra+rva-va
        raise KeyError(hex(rva))
    print('FILE', os.path.basename(path), 'import', hex(imp_rva))
    p = off(imp_rva)
    iat_map = {}
    while True:
        ilt, tds, fwd, name_rva, iat = struct.unpack_from('<IIIII', d, p)
        if name_rva == 0:
            break
        dll = d[off(name_rva):].split(b'\0', 1)[0].decode('ascii', 'replace')
        q = off(ilt or iat)
        idx = 0
        while True:
            e = struct.unpack_from('<I', d, q)[0]
            if e == 0:
                break
            slot = iat + idx*4
            if e & 0x80000000:
                nm = '#%d' % (e & 0xFFFF)
            else:
                nm = d[off(e & 0x7fffffff)+2:].split(b'\0', 1)[0].decode('ascii', 'replace')
            iat_map[slot] = (dll, nm)
            idx += 1
            q += 4
        print(' ', dll, 'count', idx, 'iat', hex(iat))
        p += 20
    if want_iat_rvas:
        for r in want_iat_rvas:
            print('  LOOK', hex(r), iat_map.get(r))
    return iat_map

root = r'D:\Qt\workspace\War3Launcher\versions\1.20.4.6074'
parse(os.path.join(root, 'Game.dll'), [0x7058EC, 0x7058F0, 0x705900])
print('--- storm dlls ---')
parse(os.path.join(root, 'Storm.dll'))
