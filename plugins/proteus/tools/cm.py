# Minimal CoreMIDI via ctypes (shared by Studio 400 read-only tools).
import ctypes, ctypes.util
from ctypes import c_void_p, c_uint32, c_int32, c_char_p, byref, c_long, c_ulong
CF = ctypes.cdll.LoadLibrary(ctypes.util.find_library('CoreFoundation'))
CM = ctypes.cdll.LoadLibrary(ctypes.util.find_library('CoreMIDI'))
CF.CFStringCreateWithCString.restype = c_void_p
CF.CFStringCreateWithCString.argtypes = [c_void_p, c_char_p, c_uint32]
CF.CFStringGetCString.restype = ctypes.c_bool
CF.CFStringGetCString.argtypes = [c_void_p, c_char_p, c_long, c_uint32]
CF.CFRelease.argtypes = [c_void_p]
UTF8 = 0x08000100
def cfs(s): return CF.CFStringCreateWithCString(None, s.encode(), UTF8)
def pystr(r):
    buf = ctypes.create_string_buffer(512)
    return buf.value.decode() if CF.CFStringGetCString(r, buf, 512, UTF8) else '?'
for f in ('MIDIGetNumberOfSources', 'MIDIGetNumberOfDestinations'):
    getattr(CM, f).restype = c_ulong
for f in ('MIDIGetSource', 'MIDIGetDestination'):
    getattr(CM, f).restype = c_uint32; getattr(CM, f).argtypes = [c_ulong]
CM.MIDIObjectGetStringProperty.restype = c_int32
CM.MIDIObjectGetStringProperty.argtypes = [c_uint32, c_void_p, ctypes.POINTER(c_void_p)]
CM.MIDIClientCreate.restype = c_int32
CM.MIDIClientCreate.argtypes = [c_void_p, c_void_p, c_void_p, ctypes.POINTER(c_uint32)]
READPROC = ctypes.CFUNCTYPE(None, c_void_p, c_void_p, c_void_p)
CM.MIDIInputPortCreate.restype = c_int32
CM.MIDIInputPortCreate.argtypes = [c_uint32, c_void_p, READPROC, c_void_p, ctypes.POINTER(c_uint32)]
CM.MIDIOutputPortCreate.restype = c_int32
CM.MIDIOutputPortCreate.argtypes = [c_uint32, c_void_p, ctypes.POINTER(c_uint32)]
CM.MIDIPortConnectSource.restype = c_int32
CM.MIDIPortConnectSource.argtypes = [c_uint32, c_uint32, c_void_p]
CM.MIDISend.restype = c_int32
CM.MIDISend.argtypes = [c_uint32, c_uint32, c_void_p]
kDisp = cfs('displayName'); kName = cfs('name')
def prop(e, k):
    r = c_void_p()
    if CM.MIDIObjectGetStringProperty(e, k, byref(r)) == 0 and r.value:
        s = pystr(r.value); CF.CFRelease(r.value); return s
    return None
def ename(e): return prop(e, kDisp) or prop(e, kName) or '?'
def sources(): return [(CM.MIDIGetSource(i), ename(CM.MIDIGetSource(i)), prop(CM.MIDIGetSource(i), kName)) for i in range(CM.MIDIGetNumberOfSources())]
def dests(): return [(CM.MIDIGetDestination(i), ename(CM.MIDIGetDestination(i)), prop(CM.MIDIGetDestination(i), kName)) for i in range(CM.MIDIGetNumberOfDestinations())]
