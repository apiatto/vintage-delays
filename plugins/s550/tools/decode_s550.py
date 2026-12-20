# Decodes S-550 DT1 dumps (.syx) into a readable summary: device, checksums, patch and tone names,
# main tone parameters, function/MIDI settings. Offline, sends nothing.
# Usage: python3 -I decode_s550.py FILE.syx [FILE2.syx ...]
import sys

def split(b):
    msgs, cur = [], None
    for x in b:
        if x == 0xF0: cur = bytearray([x])
        elif cur is not None:
            cur.append(x)
            if x == 0xF7: msgs.append(bytes(cur)); cur = None
    return msgs

def addr(a, b, c, d): return (a << 21) | (b << 14) | (c << 7) | d
mem = {}   # linear address -> nibble
bad = 0; n_dt1 = 0; devs = set()
for f in sys.argv[1:]:
    for m in split(open(f, 'rb').read()):
        if len(m) < 12 or m[1] != 0x41 or m[3] != 0x1E or m[4] != 0x12: continue
        n_dt1 += 1; devs.add(m[2])
        if (sum(m[5:-1]) & 0x7f) != 0: bad += 1
        a = addr(*m[5:9])
        for i, x in enumerate(m[9:-2]): mem[a + i] = x
print('DT1 messages: %d, checksum errors: %d, device IDs: %s' % (n_dt1, bad, sorted(devs)))

def block(base, nbytes):
    if base not in mem: return None
    return bytes(((mem.get(base + 2 * i, 0) & 15) << 4) | (mem.get(base + 2 * i + 1, 0) & 15) for i in range(nbytes))
def text(b, o, n): return ''.join(chr(c) if 32 <= c < 127 else '.' for c in b[o:o + n])
def s8(v): return v - 256 if v > 127 else v
def name(n, per):
    b, i = divmod(n, per); return ('II-' if b else 'I-') + str(1 + i // 8) + str(1 + i % 8)

fn = block(addr(0, 1, 0, 0), 512)
if fn:
    print('\nFUNCTION: master tune %d, voice mode %d, ext ctrl %d, kbd display %d' % (s8(fn[0]), fn[0x10], fn[0x73], fn[0x2a]))
    print('  multi ch  ', [c + 1 for c in fn[0x11:0x19]])
    print('  multi patch', [name(p, 16) if p < 32 else p for p in fn[0x19:0x21]])
    print('  multi level', list(fn[0x2b:0x33]))
    print('  label 1 "%s"' % text(fn, 0x33, 60).rstrip())
    print('  label 2 "%s"' % text(fn, 0x133, 60).rstrip())
mi = block(addr(0, 2, 0, 0), 256)
if mi:
    print('\nMIDI: sysex %d, device ID %d (display %d)' % (mi[0x61], mi[0x62], mi[0x62] + 1))
    print('  rx ch', [c + 1 if c < 16 else 'off' for c in mi[0x20:0x28]])
    for lab, o in (('pc', 0x28), ('bend', 0x30), ('mod', 0x38), ('hold', 0x40), ('at', 0x48), ('vol', 0x50), ('bendrange', 0x58)):
        print('  rx %-9s' % lab, list(mi[o:o + 8]))
    print('  pc map', list(mi[0x63:0x63 + 33]))

print('\nPATCHES')
for n in range(32):
    p = block(addr(0, 0, 4 * n, 0), 256)
    if not p: continue
    k1 = list(p[0x11:0x11 + 109]); k2 = list(p[0x7e:0x7e + 109])
    print('  %-6s "%s" keymode %d bend %d level %d out %d octave %d detune %d | key1 %s | key2 vals %s'
          % (name(n, 16), text(p, 0, 12), p[0x0f], p[0x0c], p[0xed], p[0xf3], s8(p[0xec]), s8(p[0xef]),
             sorted(set(k1)), sorted(set(k2))))

print('\nTONES')
for n in range(64):
    t = block(addr(0, 3, 2 * n, 0), 128)
    if not t: continue
    pt = lambda o: (t[o] << 16) | (t[o + 1] << 8) | t[o + 2]
    print('  %-6s "%s" %s src %d bank %s %s key %d seg %d+%d S/E/L %d/%d/%d loop %d cut %d res %d lvl %d fine %d tvaSus %d end %d'
          % (name(n, 32), text(t, 0, 8), 'Sub' if t[0x0a] else 'Org', t[0x09], 'AB'[t[0x0d] & 1], '15k' if t[0x0b] else '30k',
             t[0x0c], t[0x0e], t[0x0f], pt(0x10), pt(0x13), pt(0x16), t[0x19], t[0x26], t[0x27], t[0x47], s8(t[0x25]), t[0x33], t[0x34]))
