"""copy_resources.py <official exe> <built exe>: copies icon, version and manifest."""
import ctypes,sys
from ctypes import wintypes as w
k=ctypes.WinDLL('kernel32',use_last_error=True); P=ctypes.c_void_p
for n,r,a in(('LoadLibraryExW',P,[w.LPCWSTR,P,w.DWORD]),('FindResourceExW',P,[P,P,P,w.WORD]),('LoadResource',P,[P,P]),('LockResource',P,[P]),('SizeofResource',w.DWORD,[P,P]),('BeginUpdateResourceW',P,[w.LPCWSTR,w.BOOL]),('UpdateResourceW',w.BOOL,[P,P,P,w.WORD,P,w.DWORD]),('EndUpdateResourceW',w.BOOL,[P,w.BOOL])):
    f=getattr(k,n); f.restype=r; f.argtypes=a
T=ctypes.WINFUNCTYPE(w.BOOL,P,P,P); N=ctypes.WINFUNCTYPE(w.BOOL,P,P,P,P); L=ctypes.WINFUNCTYPE(w.BOOL,P,P,P,w.WORD,P)
k.EnumResourceTypesW.argtypes=[P,T,P]; k.EnumResourceNamesW.argtypes=[P,P,N,P]; k.EnumResourceLanguagesW.argtypes=[P,P,P,L,P]
m=k.LoadLibraryExW(sys.argv[1],None,2); assert m
ident=lambda v: v if v<65536 else ctypes.wstring_at(v)
found=[]
def lang(_,t,n,l,p): found.append((ident(t),ident(n),l)); return True
def name(_,t,n,p): k.EnumResourceLanguagesW(m,t,n,lc,None); return True
def typ(_,t,p): k.EnumResourceNamesW(m,t,nc,None); return True
lc,nc,tc=L(lang),N(name),T(typ); k.EnumResourceTypesW(m,tc,None)
ptr=lambda v: P(v) if isinstance(v,int) else ctypes.cast(ctypes.c_wchar_p(v),P)
u=k.BeginUpdateResourceW(sys.argv[2],True); assert u,ctypes.get_last_error()
for t,n,l in found:
    r=k.FindResourceExW(m,ptr(t),ptr(n),l); assert k.UpdateResourceW(u,ptr(t),ptr(n),l,k.LockResource(k.LoadResource(m,r)),k.SizeofResource(m,r)),ctypes.get_last_error()
assert k.EndUpdateResourceW(u,False),ctypes.get_last_error(); print('copied',found)
