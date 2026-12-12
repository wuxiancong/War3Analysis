import struct, sys
sys.path.insert(0, r'D:\Qt\workspace\War3Analysis\tools\legacy-bnet')
from w3dis import PE
p = PE('1.20.4.6074')
d = p.d
# calls to 0x637A80
target = 0x637A80
hits = []
# scan .text
va, raw = None, None
for n, v, vs, ra, rs in p.secs:
    if n == b'.text':
        blob = d[ra:ra+rs]
        base = v
        for i in range(len(blob)-5):
            if blob[i] != 0xE8:
                continue
            rel = struct.unpack_from('<i', blob, i+1)[0]
            src = base + i
            dest = (src + 5 + rel) & 0xFFFFFFFF
            if dest == target:
                hits.append(src)
print('calls', len(hits))
for src in hits:
    # print 12 bytes before
    off = p.off(src)
    pre = d[off-8:off]
    print(hex(src), 'pre', pre.hex())
    print(p.dis(src-8, 6))
    print('---')
