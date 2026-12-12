import struct
d = open(r'C:\War3Run\bnet120\War3.exe', 'rb').read()
# find E8 rel32 targets
targets = {0x15280, 0x1B4F0, 0x15FD0, 0x16120, 0x15F60, 0x15ED0}
hits = {t: [] for t in targets}
for i in range(len(d) - 5):
    if d[i] != 0xE8:
        continue
    rel = struct.unpack_from('<i', d, i+1)[0]
    dest = (i + 5 + rel) & 0xFFFFFFFF
    if dest in targets:
        hits[dest].append(i)
for t, hs in hits.items():
    print(hex(t), [hex(h) for h in hs[:30]], 'n', len(hs))
