import struct,sys
d=open(sys.argv[1],'rb').read()
sig,ver,n,rva=struct.unpack_from('<4sIII',d,0)
streams={}
for i in range(n):
    t,sz,r=struct.unpack_from('<III',d,rva+i*12); streams[t]=(sz,r)
def mods():
    sz,r=streams[4]; cnt=struct.unpack_from('<I',d,r)[0]; out=[]
    for i in range(cnt):
        o=r+4+i*108; base,size=struct.unpack_from('<QI',d,o); nrva=struct.unpack_from('<I',d,o+20)[0]
        ln=struct.unpack_from('<I',d,nrva)[0]; name=d[nrva+4:nrva+4+ln].decode('utf-16le')
        out.append((base,size,name.split('\\')[-1]))
    return out
M=mods()
def where(a):
    for b,s,nm in M:
        if b<=a<b+s: return f'{nm}+0x{a-b:X}'
    return '?'
sz,r=streams[6]; tid=struct.unpack_from('<I',d,r)[0]
code,flags,rec,addr,np=struct.unpack_from('<IIQQI',d,r+8)
params=struct.unpack_from('<15Q',d,r+8+32)
print(f'thread {tid} code 0x{code:08X} addr 0x{addr:X} -> {where(addr)}')
if code==0xC0000005: print(f'  access {"write" if params[0]==1 else "read" if params[0]==0 else params[0]} at 0x{params[1]:X} -> {where(params[1])}')
# context: x86 CONTEXT at rva in exception stream
csz,crva=struct.unpack_from('<II',d,r+8+152)
ctx=d[crva:crva+csz]
eip,=struct.unpack_from('<I',ctx,0xB8); esp,=struct.unpack_from('<I',ctx,0xC4); ebp,=struct.unpack_from('<I',ctx,0xB4)
print(f'  eip {where(eip)} esp 0x{esp:X}')
# scan stack memory for return addresses into modules
if 5 in streams:
    msz,mr=streams[5]; cnt=struct.unpack_from('<I',d,mr)[0]
    for i in range(cnt):
        st,dsz,drva=struct.unpack_from('<QII',d,mr+4+i*16)
        if st<=esp<st+dsz:
            off=esp-st; hits=[]
            for k in range(off,min(dsz,off+0x800),4):
                v=struct.unpack_from('<I',d,drva+k)[0]; w=where(v)
                if w!='?' and not w.startswith(('ntdll','KERNEL','kernel')): hits.append(w)
            print('  stack refs:', hits[:25])
for b,s,nm in M:
    if nm.lower() in ('hook.dll','game.dll','war3.exe','load.dll'): print(f'  {nm} 0x{b:X} size 0x{s:X}')
