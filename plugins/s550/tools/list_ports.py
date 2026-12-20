import sys, os, ctypes
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cm
from ctypes import c_uint32, byref
cm.CM.MIDIEndpointGetEntity.argtypes=[c_uint32, ctypes.POINTER(c_uint32)]
cm.CM.MIDIEntityGetDevice.argtypes=[c_uint32, ctypes.POINTER(c_uint32)]
def ed(e):
    ent=c_uint32(); dev=c_uint32()
    cm.CM.MIDIEndpointGetEntity(e, byref(ent))
    if ent.value: cm.CM.MIDIEntityGetDevice(ent.value, byref(dev))
    return cm.prop(ent.value, cm.kName) if ent.value else None, cm.prop(dev.value, cm.kName) if dev.value else None
for lab, lst in (('SOURCES', cm.sources()), ('DESTINATIONS', cm.dests())):
    print(lab)
    for i,(r,d,n) in enumerate(lst):
        print(' %2d display=%r name=%r entity=%r device=%r' % ((i,d,n)+ed(r)))
