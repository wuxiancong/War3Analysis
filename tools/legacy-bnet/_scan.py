import os, struct
root = r'D:\Qt\workspace\War3Launcher\versions'
sig = bytes.fromhex('b954454e42')  # mov ecx, 'BNET'
for ver in sorted(os.listdir(root)):
    p = os.path.join(root, ver, 'Game.dll')
    if not os.path.isfile(p):
        continue
    d = open(p, 'rb').read()
    i = 0
    hits = []
    while len(hits) < 6:
        j = d.find(sig, i)
        if j < 0:
            break
        rel = struct.unpack_from('<i', d, j+6)[0] if d[j+5] == 0xE8 else None
        dest = (j+10+rel) & 0xFFFFFFFF if rel is not None else None
        hits.append((j, dest))
        i = j+1
    print(ver, ' '.join('%X->%s' % (a, ('%X'%b) if b is not None else '?') for a,b in hits))
