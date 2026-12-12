a = open(r'D:\Qt\workspace\War3Launcher\versions\1.20.4.6074\Game.dll','rb').read()
b = open(r'C:\War3Run\iCCup Warcraft III\Game.dll','rb').read()
print('len', len(a), len(b))
n = min(len(a), len(b))
diffs = []
i = 0
while i < n:
    if a[i] != b[i]:
        j = i
        while j < n and a[j] != b[j]:
            j += 1
        diffs.append((i, j-i))
        i = j
    else:
        i += 1
print('regions', len(diffs), 'bytes', sum(x[1] for x in diffs))
for off, ln in diffs[:40]:
    print('%08X +%d A %s B %s' % (off, ln, a[off:off+min(ln,12)].hex(), b[off:off+min(ln,12)].hex()))
