import re,bisect
S=sorted((int(m[1],16),m[2]) for l in open('syms.txt',encoding='utf-8',errors='replace') if (m:=re.match(r'([0-9a-f]{16}) \w (.*)',l)))
A=[a for a,_ in S]; b=0x140000000; t=open('crash.txt').read()
for r in re.findall(r"rva (0x[0-9a-f]+)",t)+re.findall(r"'(0x[0-9a-f]+)'",t):
    v=b+int(r,16); i=bisect.bisect_right(A,v)-1; print(r,S[i][1][:120],'+',hex(v-S[i][0]))
