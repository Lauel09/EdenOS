# SPDX-License-Identifier: MPL-2.0
import struct, sys, shutil

def u32le(b,o): return struct.unpack_from("<I",b,o)[0]
def u32be(b,o): return struct.unpack_from(">I",b,o)[0]

def parse(b):
    ncmds=u32le(b,16); off=32; sig=None; segs=[]; sects=[]
    for _ in range(ncmds):
        cmd=u32le(b,off); cmdsize=u32le(b,off+4)
        if cmd==0x1d: sig=(off,u32le(b,off+8),u32le(b,off+12))
        if cmd==0x19:
            vmaddr,vmemsize,fileoff,filesize=struct.unpack_from("<QQQQ",b,off+32)
            nsects=u32le(b,off+64)
            segs.append((vmaddr,vmemsize,fileoff,filesize))
            so=off+72
            for _s in range(nsects):
                saddr,ssize=struct.unpack_from("<QQ",b,so+32)
                soff=u32le(b,so+48)
                sects.append((saddr,ssize,soff))
                so+=80
        off+=cmdsize
    return sig,segs,sects

def va2off(va,sects):
    for a,sz,o in sects:
        if a<=va<a+sz: return o+(va-a)
    raise SystemExit("va not in section")

def find_cd(b,sig):
    soff,ssize=sig[1],sig[2]
    assert u32be(b,soff)==0xfade0cc0, hex(u32be(b,soff))
    n=u32be(b,soff+8)
    for i in range(n):
        typ=u32be(b,soff+12+8*i); o=u32be(b,soff+16+8*i)
        if typ==0: return soff+o
    raise SystemExit("no cd")

base=sys.argv[1]; outdir=sys.argv[2]; symoff=int(sys.argv[3],16)
data=bytearray(open(base,"rb").read())
sig,segs,sects=parse(data)
assert sig, "no LC_CODE_SIGNATURE"
toff=va2off(symoff,sects)
print("target fileoff",toff,"sig",sig)

shutil.copy(base,outdir+"/signed")

t=bytearray(data); t[toff:toff+4]=b"\xff\xff\xff\xff"
open(outdir+"/tampered","wb").write(t)

cd=find_cd(data,sig)
cdlen=u32be(data,cd+4); hashoff=u32be(data,cd+16); codes=u32be(data,cd+28)
print("cd off",cd,"len",cdlen,"hashoff",hashoff,"ncode",codes)
br=bytearray(data); br[cd+hashoff]^=0xff
open(outdir+"/brokensig","wb").write(br)

un=bytearray(data); struct.pack_into("<I",un,sig[0],0); struct.pack_into("<I",un,sig[0]+12,0)
open(outdir+"/unsigned","wb").write(un)
print("variants done")
