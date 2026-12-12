import sys, struct
sys.path.insert(0, r'D:\Qt\workspace\War3Analysis\tools\legacy-bnet')
from w3dis import PE
p = PE('1.20.4.6074')
base = 0x6F000000
off = p.off(0x7DEF60)
raw = p.d[off:off+0xC0]
for i in range(0, 0xB0, 4):
    v = struct.unpack_from('<I', raw, i)[0]
    rva = v - base
    tag = 'CODE' if 0x1000 <= rva < 0x704BB0 else ''
    print('+%03X %08X rva=%08X %s' % (i, v, rva & 0xFFFFFFFF, tag))
