"""Embeds the compatibility manifest: without it Windows refuses layered child windows."""
import ctypes, sys
from ctypes import wintypes as w
M = b'''<?xml version="1.0" encoding="UTF-8" standalone="yes"?><assembly xmlns="urn:schemas-microsoft-com:asm.v1" manifestVersion="1.0"><compatibility xmlns="urn:schemas-microsoft-com:compatibility.v1"><application><supportedOS Id="{8e0f7a12-bfb3-4fe8-b9a5-48fd50a15a9a}"/></application></compatibility><trustInfo xmlns="urn:schemas-microsoft-com:asm.v3"><security><requestedPrivileges><requestedExecutionLevel level="asInvoker" uiAccess="false"/></requestedPrivileges></security></trustInfo></assembly>'''
k = ctypes.WinDLL("kernel32", use_last_error=True)
k.BeginUpdateResourceW.restype = w.HANDLE; k.BeginUpdateResourceW.argtypes = [w.LPCWSTR, w.BOOL]
k.UpdateResourceW.argtypes = [w.HANDLE, ctypes.c_void_p, ctypes.c_void_p, w.WORD, ctypes.c_char_p, w.DWORD]; k.EndUpdateResourceW.argtypes = [w.HANDLE, w.BOOL]
h = k.BeginUpdateResourceW(sys.argv[1], False)
assert h and k.UpdateResourceW(h, 24, 1, 1033, M, len(M)) and k.EndUpdateResourceW(h, False), ctypes.get_last_error()
