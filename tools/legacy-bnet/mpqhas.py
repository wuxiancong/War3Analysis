"""usage: python mpqhas.py <mpq> name1 name2 ...  -> reports which names exist in the MPQ hash table"""
import struct, sys
sys.path.insert(0, r'D:\Qt\workspace\War3Bot\tools')
from make_testmap import CRYPT, mpq_hash


def decrypt(data, key):
    seed = 0xEEEEEEEE
    out = bytearray()
    for i in range(0, len(data) - len(data) % 4, 4):
        seed = (seed + CRYPT[0x400 + (key & 0xFF)]) & 0xFFFFFFFF
        v = struct.unpack_from('<I', data, i)[0] ^ ((key + seed) & 0xFFFFFFFF)
        key = ((((~key) << 0x15) + 0x11111111) | (key >> 0x0B)) & 0xFFFFFFFF
        seed = (v + seed + (seed << 5) + 3) & 0xFFFFFFFF
        out += struct.pack('<I', v)
    return bytes(out)


d = open(sys.argv[1], 'rb').read()
off = 0
while off < len(d):
    if d[off:off + 4] == b'MPQ\x1a':
        break
    off += 0x200
hdr = struct.unpack_from('<4sIIHHIIII', d, off)
hoff, boff, hsize = hdr[5], hdr[6], hdr[7]
ht = decrypt(d[off + hoff:off + hoff + hsize * 16], mpq_hash('(hash table)', 3))
ents = [struct.unpack_from('<IIHHI', ht, i * 16) for i in range(hsize)]
for name in sys.argv[2:]:
    a, b, start = mpq_hash(name, 1), mpq_hash(name, 2), mpq_hash(name, 0)
    found = []
    i = start % hsize
    for _ in range(hsize):
        e = ents[i]
        if e[4] == 0xFFFFFFFF:
            break
        if e[0] == a and e[1] == b and e[4] != 0xFFFFFFFE:
            found.append('locale=%04X' % e[2])
        i = (i + 1) % hsize
    print('%-34s %s' % (name, found or '-'))
