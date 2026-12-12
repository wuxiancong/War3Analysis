import sys, struct, capstone
V='D:/Qt/workspace/War3Launcher/versions/%s/Game.dll'
class PE:
    def __init__(s, ver):
        s.d=open(V%ver,'rb').read(); d=s.d
        pe=struct.unpack_from('<I',d,0x3c)[0]; n=struct.unpack_from('<H',d,pe+6)[0]; opt=struct.unpack_from('<H',d,pe+20)[0]
        s.base=struct.unpack_from('<I',d,pe+24+28)[0]
        s.secs=[]
        o=pe+24+opt
        for i in range(n):
            name=d[o:o+8].rstrip(b'\0'); vs,va,rs,ra=struct.unpack_from('<IIII',d,o+8); s.secs.append((name,va,vs,ra,rs)); o+=40
        s.md=capstone.Cs(capstone.CS_ARCH_X86,capstone.CS_MODE_32)
    def off(s,rva):
        for n,va,vs,ra,rs in s.secs:
            if va<=rva<va+max(vs,rs): return ra+rva-va
    def text(s):
        for n,va,vs,ra,rs in s.secs:
            if n==b'.text': return va, s.d[ra:ra+rs]
    def dis(s,rva,n=30,back=0):
        rva-=back; o=s.off(rva); out=[]
        for i in s.md.disasm(s.d[o:o+n*8],rva):
            out.append('%08X  %-24s %s %s'%(i.address,i.bytes.hex(),i.mnemonic,i.op_str))
            if len(out)>=n: break
        return '\n'.join(out)
if __name__=='__main__':
    p=PE(sys.argv[1]); print(p.dis(int(sys.argv[2],16),int(sys.argv[3]) if len(sys.argv)>3 else 30,int(sys.argv[4],16) if len(sys.argv)>4 else 0))
