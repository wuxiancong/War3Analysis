import struct
path = r'D:\Qt\workspace\War3Launcher\versions\1.20.4.6074\War3.exe'
d = open(path, 'rb').read()
pe = struct.unpack_from('<I', d, 0x3c)[0]
magic = struct.unpack_from('<H', d, pe+24)[0]
dd = pe+24+96
imp_rva = struct.unpack_from('<I', d, dd+8)[0]
nsec = struct.unpack_from('<H', d, pe+6)[0]
opt = struct.unpack_from('<H', d, pe+20)[0]
o = pe+24+opt
secs = []
for i in range(nsec):
    vs, va, rs, ra = struct.unpack_from('<IIII', d, o+8)
    secs.append((va, max(vs, rs), ra)); o += 40
def off(rva):
    for va, span, ra in secs:
        if va <= rva < va+span:
            return ra+rva-va
    raise KeyError(hex(rva))
# wsock32 ordinal names (classic)
WSOCK = {
1:'accept',2:'bind',3:'closesocket',4:'connect',5:'getpeername',6:'getsockname',
7:'getsockopt',8:'htonl',9:'htons',10:'inet_addr',11:'inet_ntoa',12:'ioctlsocket',
13:'listen',14:'ntohl',15:'ntohs',16:'recv',17:'recvfrom',18:'select',19:'send',
20:'sendto',21:'setsockopt',22:'shutdown',23:'socket',51:'gethostbyaddr',52:'gethostbyname',
55:'gethostname',56:'getservbyname',57:'getservbyport',101:'WSAAsyncSelect',
108:'WSACancelBlockingCall',111:'WSAGetLastError',115:'WSAStartup',116:'WSACleanup',
}
want = {0x44a15c, 0x44a1c8, 0x44a0f0, 0x44a0e0, 0x44a0e8, 0x44a0ec, 0x44a160, 0x44a138, 0x44a5bc, 0x44a0f8}
p = off(imp_rva)
while True:
    ilt, tds, fwd, name_rva, iat = struct.unpack_from('<IIIII', d, p)
    if name_rva == 0:
        break
    dll = d[off(name_rva):].split(b'\0',1)[0].decode()
    q = off(ilt or iat)
    idx = 0
    while True:
        e = struct.unpack_from('<I', d, q)[0]
        if e == 0:
            break
        slot_va = 0x400000 + iat + idx*4
        on = None
        if e & 0x80000000:
            on = e & 0xFFFF
            nm = WSOCK.get(on, '#%d'%on) if dll.lower().startswith('wsock') else '#%d'%on
        else:
            nm = d[off(e & 0x7fffffff)+2:].split(b'\0',1)[0].decode('latin1','replace')
        if slot_va in want or (on in (4,23,52,115,111,10)):
            print('%08X %s %s' % (slot_va, dll, nm))
        idx += 1
        q += 4
    p += 20
