import ctypes, ctypes.wintypes as W, struct, sys
sys.path.insert(0, r'D:\Qt\workspace\War3Analysis\tools\legacy-bnet')
from bptrace import k32, PROCESS_ALL_ACCESS, rd

path = r'C:\War3Run\iCCup Warcraft III\Game.dll'
d = open(path, 'rb').read()
pe = struct.unpack_from('<I', d, 0x3c)[0]
print('disk size', len(d), 'pe', hex(pe), 'magic', hex(struct.unpack_from('<H', d, pe+24)[0]))
base = struct.unpack_from('<I', d, pe+24+28)[0]
nsec = struct.unpack_from('<H', d, pe+6)[0]
opt = struct.unpack_from('<H', d, pe+20)[0]
print('imagebase', hex(base), 'nsec', nsec, 'opt', opt)
o = pe+24+opt
secs = []
for i in range(nsec):
    name = d[o:o+8].rstrip(b'\0')
    vs, va, rs, ra = struct.unpack_from('<IIII', d, o+8)
    secs.append((name, va, vs, ra, rs))
    print(name, 'va', hex(va), 'vs', hex(vs), 'raw', hex(ra), hex(rs))
    o += 40

def off(rva):
    for name, va, vs, ra, rs in secs:
        if va <= rva < va+max(vs, rs):
            return ra+rva-va
    return None

rva = 0x2483C3
print('off', hex(off(rva)), 'disk', d[off(rva):off(rva)+16].hex())
# search signature
sig = bytes.fromhex('b954454e42')
idx = 0
found = []
while len(found) < 8:
    i = d.find(sig, idx)
    if i < 0:
        break
    found.append(i)
    idx = i+1
print('sig file offs', [hex(i) for i in found])

h = k32.OpenProcess(PROCESS_ALL_ACCESS, False, 13708)
print('mz', rd(h, 0x6F000000, 16).hex() if h else None)
print('mem2483', rd(h, 0x6F000000+rva, 16).hex())
# scan first 8MB of module for sig in 1MB chunks
blob = b''
for chunk in range(0, 0x800000, 0x100000):
    blob += rd(h, 0x6F000000+chunk, 0x100000)
j = blob.find(sig)
print('sig in mem relative', hex(j) if j>=0 else None, 'scanned', hex(len(blob)))
# compare text start
to = off(0x1000)
print('disk text', d[to:to+16].hex())
print('mem text', rd(h, 0x6F001000, 16).hex())
