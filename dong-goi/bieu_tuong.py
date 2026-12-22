"""Gives the program its icon and manifest (no administrator prompt, sharp on any screen)."""
import ctypes, struct, sys
from ctypes import wintypes as w
M = b'''<?xml version="1.0" encoding="UTF-8" standalone="yes"?><assembly xmlns="urn:schemas-microsoft-com:asm.v1" manifestVersion="1.0"><dependency><dependentAssembly><assemblyIdentity type="win32" name="Microsoft.Windows.Common-Controls" version="6.0.0.0" processorArchitecture="*" publicKeyToken="6595b64144ccf1df" language="*"/></dependentAssembly></dependency><compatibility xmlns="urn:schemas-microsoft-com:compatibility.v1"><application><supportedOS Id="{8e0f7a12-bfb3-4fe8-b9a5-48fd50a15a9a}"/></application></compatibility><application xmlns="urn:schemas-microsoft-com:asm.v3"><windowsSettings><dpiAwareness xmlns="http://schemas.microsoft.com/SMI/2016/WindowsSettings">PerMonitorV2</dpiAwareness></windowsSettings></application><trustInfo xmlns="urn:schemas-microsoft-com:asm.v3"><security><requestedPrivileges><requestedExecutionLevel level="asInvoker" uiAccess="false"/></requestedPrivileges></security></trustInfo></assembly>'''
k = ctypes.WinDLL("kernel32", use_last_error=True); k.BeginUpdateResourceW.restype = w.HANDLE; k.BeginUpdateResourceW.argtypes = [w.LPCWSTR, w.BOOL]
k.UpdateResourceW.argtypes = [w.HANDLE, ctypes.c_void_p, ctypes.c_void_p, w.WORD, ctypes.c_char_p, w.DWORD]; k.EndUpdateResourceW.argtypes = [w.HANDLE, w.BOOL]
b = open(r'E:\MacUI\Muelle\assets\brand\muelle.ico', 'rb').read(); n = struct.unpack_from('<H', b, 4)[0]; h = k.BeginUpdateResourceW(sys.argv[1], False); group = struct.pack('<HHH', 0, 1, n)
for i in range(n):
    head, size, at = b[6 + 16 * i:14 + 16 * i], *struct.unpack_from('<II', b, 14 + 16 * i); group += head + struct.pack('<IH', size, i + 1); assert k.UpdateResourceW(h, 3, i + 1, 1033, b[at:at + size], size)
assert k.UpdateResourceW(h, 14, 1, 1033, group, len(group)) and k.UpdateResourceW(h, 24, 1, 1033, M, len(M)) and k.EndUpdateResourceW(h, False)
