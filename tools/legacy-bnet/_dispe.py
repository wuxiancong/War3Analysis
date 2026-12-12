import sys, struct, capstone
path, rva, n = sys.argv[1], int(sys.argv[2], 16), int(sys.argv[3])
d = open(path, 'rb').read()
pe = struct.unpack_from('<I', d, 0x3c)[0]
nsec = struct.unpack_from('<H', d, pe+6)[0]
opt = struct.unpack_from('<H', d, pe+20)[0]
o = pe+24+opt
secs = []
for i in range(nsec):
    vs, va, rs, ra = struct.unpack_from('<IIII', d, o+8)
    secs.append((va, vs, ra, rs)); o += 40
def off(rva):
    for va, vs, ra, rs in secs:
        if va <= rva < va+max(vs, rs):
            return ra+rva-va
    raise SystemExit('no section '+hex(rva))
md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
fo = off(rva)
for i in md.disasm(d[fo:fo+n*12], rva):
    print('%08X  %-24s %s %s' % (i.address, i.bytes.hex(), i.mnemonic, i.op_str))
    n -= 1
    if n <= 0:
        break
