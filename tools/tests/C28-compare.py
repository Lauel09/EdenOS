#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
import difflib, re, sys
def norm(lines):
    out=[]
    skip_next=False
    for ln in lines:
        if not ln.strip(): continue
        ln=re.sub(r'[0-9]+ Killed','Killed',ln)
        if 'Killed: 9' in ln: ln='KILLED'
        m=re.match(r'(dlopen-(?:missing|dir)=.*err=dlopen\([^,]*, (0x[0-9a-fA-F]+|\d+)\): )(.*)',ln)
        if m:
            ln=m.group(1)+' <DLERR-BODY-VARIANT: dyld2 image-not-found/Did-find vs dyld3 tried-list incl Cryptex>'
        if re.match(r'\s+/(tmp|private/tmp): not a file',ln): continue
        if ln.strip()=='/tmp: not a file': continue
        ln=re.sub(r'count=\d+','count=N',ln)
        if 'dladdr-stack' in ln: ln=re.sub(r'sname=\S+','sname=S',ln)
        out.append(ln)
    return out
def main():
    h=norm(open(sys.argv[1]).read().splitlines())
    g=norm(open(sys.argv[2]).read().splitlines())
    sm=difflib.SequenceMatcher(a=h,b=g,autojunk=False)
    diffs=0; freedom=0
    for tag,i1,i2,j1,j2 in sm.get_opcodes():
        if tag=='equal': continue
        hs=h[i1:i2]; gs=g[j1:j2]
        if any('rc=137' in x or x=='KILLED' for x in hs) and any('MINOS-OK' in x or 'MINOS-OL' in x for x in gs) and len(hs)<=4:
            freedom+=1; print(f"FREEDOM host={hs} guest={gs}"); continue
        diffs+=max(len(hs),len(gs)); print(f"DIFF {tag} host={hs} guest={gs}")
    print(f"C28-COMPARE diffs={diffs} freedom={freedom} hostlines={len(h)} guestlines={len(g)}")
    print("C28-COMPARE: PASS" if diffs==0 else "C28-COMPARE: FAIL")
    return 0 if diffs==0 else 1
if __name__=='__main__': sys.exit(main())
