import sys, struct
sys.path.insert(0, r'D:\Qt\workspace\War3Analysis\tools\legacy-bnet')
from w3dis import PE

def imports(path):
    d = open(path, 'rb').read()
    pe = struct.unpack_from('<I', d, 0x3c)[0]
    # import directory RVA at optional header + 104 for PE32 (data dir index 1)
    magic = struct.unpack_from('<H', d, pe+24)[0]
    dd = pe+24+96 if magic == 0x10b else pe+24+112
    imp_rva, imp_sz = struct.unpack_from('<II', d, dd+8)
    # sections
    n = struct.unpack_from('<H', d, pe+6)[0]
    opt = struct.unpack_from('<H', d, pe+20)[0]
    secs = []
    o = pe+24+opt
    for i in range(n):
        va, vs, ra, rs = struct.unpack_from('<IIII', d, o+8)
        # wait: VirtualSize, VirtualAddress, SizeOfRawData, PointerToRawData
        vs, va, rs, ra = struct.unpack_from('<IIII', d, o+8)
        secs.append((va, vs, ra, rs))
        o += 40
    def off(rva):
        for va, vs, ra, rs in secs:
            if va <= rva < va+max(vs, rs):
                return ra+rva-va
        return None
    print('===', path)
    if not imp_rva:
        print('no imports'); return
    p = off(imp_rva)
    while True:
        ilt, tds, fwd, name_rva, iat = struct.unpack_from('<IIIII', d, p)
        if name_rva == 0:
            break
        name = d[off(name_rva):].split(b'\0', 1)[0].decode('ascii', 'replace')
        names = []
        q = off(ilt or iat)
        while True:
            e = struct.unpack_from('<I', d, q)[0]
            if e == 0:
                break
            if e & 0x80000000:
                names.append('#%d' % (e & 0xFFFF))
            else:
                no = off(e & 0x7fffffff)
                nm = d[no+2:].split(b'\0', 1)[0].decode('ascii', 'replace')
                names.append(nm)
            q += 4
        interesting = [n for n in names if isinstance(n, str) and any(k in n.lower() for k in (
            'connect', 'wsa', 'host', 'socket', 'send', 'recv', 'inet', 'dns', 'getaddr', 'select', 'ioctlsocket'))]
        if interesting or name.lower() in ('ws2_32.dll', 'wsock32.dll', 'storm.dll'):
            print(name, interesting if interesting else names[:40])
        p += 20

import os
root = r'D:\Qt\workspace\War3Launcher\versions\1.20.4.6074'
for fn in ('Game.dll', 'Storm.dll', 'War3.exe'):
    imports(os.path.join(root, fn))
