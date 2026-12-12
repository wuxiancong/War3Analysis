import os, struct
root = r'D:\Qt\workspace\War3Launcher\versions'
sig = bytes.fromhex('5A494C4236385849')  # ZILB68XI
sig2 = struct.pack('<II', 0x424C495A, 0x49583836)
print('sig', sig, sig2)
for ver in os.listdir(root):
    p = os.path.join(root, ver, 'Game.dll')
    if not os.path.isfile(p):
        continue
    d = open(p, 'rb').read()
    idxs = []
    start = 0
    while True:
        i = d.find(sig2, start)
        if i < 0:
            break
        idxs.append(i)
        start = i+1
    print(ver, 'hits', len(idxs), ' '.join(hex(x) for x in idxs[:8]))
