import struct, os, sys

def load(path):
    d = open(path, 'rb').read()
    pe = struct.unpack_from('<I', d, 0x3c)[0]
    magic = struct.unpack_from('<H', d, pe+24)[0]
    base = struct.unpack_from('<I', d, pe+24+28)[0]
    dd = pe+24+96 if magic == 0x10b else pe+24+112
    exp_rva, exp_sz = struct.unpack_from('<II', d, dd)
    nsec = struct.unpack_from('<H', d, pe+6)[0]
    opt = struct.unpack_from('<H', d, pe+20)[0]
    secs = []
    o = pe+24+opt
    for i in range(nsec):
        name = d[o:o+8].rstrip(b'\0')
        vs, va, rs, ra = struct.unpack_from('<IIII', d, o+8)
        secs.append((name, va, vs, ra, rs))
        o += 40
    def off(rva):
        for name, va, vs, ra, rs in secs:
            if va <= rva < va+max(vs, rs):
                return ra+rva-va
        return None
    return d, base, exp_rva, secs, off

def exports(path):
    d, base, exp_rva, secs, off = load(path)
    print('FILE', path)
    print(' base', hex(base), 'exp', hex(exp_rva) if exp_rva else None)
    if not exp_rva:
        return
    o = off(exp_rva)
    flags, ts, maj, minv, name_rva, ord_base, nfunc, nnames, afuncs, anames, aords = struct.unpack_from('<IIHHIIIIIII', d, o)
    print(' ordBase', ord_base, 'nfunc', nfunc, 'nnames', nnames, 'name', d[off(name_rva):].split(b'\0')[0])
    # print named and also ordinals of interest
    names = {}
    for i in range(nnames):
        nrva = struct.unpack_from('<I', d, off(anames)+i*4)[0]
        ord_index = struct.unpack_from('<H', d, off(aords)+i*2)[0]
        nm = d[off(nrva):].split(b'\0')[0].decode('latin1', 'replace')
        names[ord_index] = nm
    interesting = []
    for i in range(nfunc):
        rva = struct.unpack_from('<I', d, off(afuncs)+i*4)[0]
        if rva == 0:
            continue
        ordinal = ord_base + i
        nm = names.get(i, '')
        if ordinal in (375, 458, 460) or (nm and any(k in nm.lower() for k in ('net', 'sock', 'host', 'wsa', 'snet', 'bnet'))):
            interesting.append((ordinal, nm, rva))
    print(' interesting', len(interesting))
    for ordinal, nm, rva in interesting[:80]:
        print('  ord', ordinal, nm, 'rva', hex(rva))
    # also dump first bytes of 460
    return d, base, off, {ord_base+i: struct.unpack_from('<I', d, off(afuncs)+i*4)[0] for i in range(nfunc)}

root = r'D:\Qt\workspace\War3Launcher\versions\1.20.4.6074'
for fn in ('War3.exe', 'War3.org'):
    p = os.path.join(root, fn)
    if os.path.exists(p):
        exports(p)
