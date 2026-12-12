import sys
sys.path.insert(0, r'D:\Qt\workspace\War3Analysis\tools\legacy-bnet')
from w3dis import PE
p = PE('1.20.4.6074')
off = p.off(0x723CBC)
blob = p.d[off:off+64]
print('at 723CBC', blob)
# print cstring
print(blob.split(b'\0')[0])
# search war3.exe strings
d = p.d
for s in (b'War3.exe', b'WAR3.EXE', b'war3.exe', b'bncache', b'bnserver', b'IX86', b'Blizzard', b'termsofservice'):
    idxs = []
    start = 0
    while len(idxs) < 6:
        i = d.find(s, start)
        if i < 0:
            break
        idxs.append(hex(i))
        start = i+1
    print(s, idxs)
