# Runs a program under the debug API and reports where it first faults
import ctypes,sys,struct
from ctypes import wintypes as w
k=ctypes.WinDLL('kernel32',use_last_error=True)
class SI(ctypes.Structure): _fields_=[('cb',w.DWORD),('a',w.LPWSTR*3),('b',w.DWORD*8),('c',w.WORD*2),('d',ctypes.c_void_p),('h',w.HANDLE*3)]
class PI(ctypes.Structure): _fields_=[('p',w.HANDLE),('t',w.HANDLE),('pid',w.DWORD),('tid',w.DWORD)]
class EV(ctypes.Structure): _fields_=[('code',w.DWORD),('pid',w.DWORD),('tid',w.DWORD),('pad',w.DWORD),('u',ctypes.c_ubyte*168)]
k.OpenThread.restype=w.HANDLE; k.ReadProcessMemory.argtypes=[w.HANDLE,ctypes.c_void_p,ctypes.c_void_p,ctypes.c_size_t,ctypes.c_void_p]
si=SI(); si.cb=ctypes.sizeof(si); pi=PI()
assert k.CreateProcessW(None,sys.argv[1]+' '+' '.join(sys.argv[2:]),None,None,False,2|0x08000000,None,None,ctypes.byref(si),ctypes.byref(pi)),ctypes.get_last_error()
base=0; ev=EV()
while k.WaitForDebugEvent(ctypes.byref(ev),15000):
    st=0x10002
    u=bytes(ev.u)
    if ev.code==3: base=struct.unpack_from('<Q',u,24)[0]
    if ev.code==5: print('exit',hex(struct.unpack_from('<I',u)[0])); break
    if ev.code==1:
        code=struct.unpack_from('<I',u)[0]; addr=struct.unpack_from('<Q',u,16)[0]
        if code!=0x80000003:
            st=0x80010001; info=struct.unpack_from('<QQ',u,32)
            print('exception',hex(code),'at',hex(addr),'rva',hex(addr-base),'access',info[0],hex(info[1]))
            h=k.OpenThread(0x1FFFFF,False,ev.tid); buf=ctypes.create_string_buffer(1232+16); off=(-ctypes.addressof(buf))%16
            struct.pack_into('<I',buf,off+48,0x10000B); k.GetThreadContext(w.HANDLE(h),ctypes.c_void_p(ctypes.addressof(buf)+off))
            rsp=struct.unpack_from('<Q',buf,off+152)[0]; st_=ctypes.create_string_buffer(2048)
            k.ReadProcessMemory(pi.p,rsp,st_,2048,None)
            print('stack rvas',[hex(v-base) for v in struct.unpack('<256Q',st_.raw) if 0x1000<v-base<0x8000000][:14]); break
    k.ContinueDebugEvent(ev.pid,ev.tid,st)
k.TerminateProcess(pi.p,1)
