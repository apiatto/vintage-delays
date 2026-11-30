#!/usr/bin/env python3
"""Regenerates tests/airwindows_totape9_original.h from the Airwindows sources.

    python3 tools/make_reference.py            # downloads from raw.githubusercontent.com
    python3 tools/make_reference.py <dir>      # uses <dir>/ToTape9/ToTape9.{h,cpp} and ToTape9Mono/...

Copies the member variables, Reset() and the processing loop of the original Audio Units
unchanged; only GetParameter(kParam_X) becomes P[kParam_X] and the AU types become stubs.
"""
import re, sys, urllib.request
from pathlib import Path

BASE = 'https://raw.githubusercontent.com/airwindows/airwindows/master/plugins/MacSignedAU/'

def load(name):
    if len(sys.argv) > 1:
        return (Path(sys.argv[1]) / name).read_bytes().decode('latin-1')
    with urllib.request.urlopen(BASE + name) as r:
        return r.read().decode('latin-1')

def body(lines, pattern):
    i = next(k for k, l in enumerate(lines) if re.search(pattern, l))
    while not lines[i].startswith('{'): i += 1
    j = i + 1
    while not lines[j].startswith('}'): j += 1
    return '\n'.join(lines[i + 1:j])

def members(lines, indent):
    i = next(k for k, l in enumerate(lines) if l.strip().startswith('private:'))
    j = i + 1
    while not lines[j].startswith(indent + '};'): j += 1
    return '\n'.join(lines[i + 1:j])

def params(t):
    return re.sub(r'GetParameter\(\s*kParam_([A-I])\s*\)', r'P[kParam_\1]', t)

s, sh = load('ToTape9/ToTape9.cpp').split('\n'), load('ToTape9/ToTape9.h').split('\n')
m, mh = load('ToTape9Mono/ToTape9Mono.cpp').split('\n'), load('ToTape9Mono/ToTape9Mono.h').split('\n')
mono_class = mh[next(k for k, l in enumerate(mh) if 'class ToTape9MonoKernel' in l):]

out = Path(__file__).resolve().parent.parent / 'tests' / 'airwindows_totape9_original.h'
head = out.read_text().split('#pragma once')[0] if out.exists() else ''
out.write_text(head + '''#pragma once
#include <cmath>
#include <cstdint>
#include <cstdlib>
typedef float Float32; typedef uint32_t UInt32; typedef int OSStatus; typedef int ComponentResult;
typedef int AudioUnitRenderActionFlags; typedef int AudioUnitScope; typedef int AudioUnitElement;
struct AudioBuffer { void* mData; }; struct AudioBufferList { AudioBuffer mBuffers[2]; };
enum { noErr = 0 }; enum { kParam_A, kParam_B, kParam_C, kParam_D, kParam_E, kParam_F, kParam_G, kParam_H, kParam_I };
struct OrigStereo {
 double sr=44100; double P[9];
 double GetSampleRate(){return sr;}
''' + members(sh, '') + '''
 ComponentResult Reset(AudioUnitScope inScope, AudioUnitElement inElement) {
''' + params(body(s, r'ToTape9::Reset\(')) + '''
 }
 OSStatus ProcessBufferLists(AudioUnitRenderActionFlags & ioActionFlags, const AudioBufferList & inBuffer, AudioBufferList & outBuffer, UInt32 inFramesToProcess) {
''' + params(body(s, r'ToTape9::ProcessBufferLists\(')) + '''
 }
};
struct OrigMono {
 double sr=44100; double P[9];
 double GetSampleRate(){return sr;}
''' + members(mono_class, '\t') + '''
 void Reset() {
''' + params(body(m, r'ToTape9MonoKernel::Reset\(')) + '''
 }
 void Process(const Float32 *inSourceP, Float32 *inDestP, UInt32 inFramesToProcess, UInt32 inNumChannels, bool &ioSilence) {
''' + params(body(m, r'ToTape9MonoKernel::Process\(')) + '''
 }
};
''')
print('wrote', out)
