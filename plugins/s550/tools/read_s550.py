# READ-ONLY SysEx capture from a Roland S-550 (phase 1 of the editor).
# Sends ONLY RQ1 messages (F0 41 dev 1E 11 ...) for the parameter areas: patches, function, MIDI, tones.
# Never DT1, never handshake, never wave data. Every message is checked against that whitelist before it goes out.
#
# Usage:  python3 read_s550.py "<destination name>" "<source name>" [listen SECONDS]
#   names are CoreMIDI display names (see list_ports.py), e.g. "S-550" "S-550".
#   "listen N" only listens N seconds (for the panel test: edit a tone on the unit and see what it sends).
import sys, os, time, threading, ctypes
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cm
from ctypes import byref, c_uint32

if len(sys.argv) < 3:
    print(__doc__ or 'usage: read_s550.py DEST SOURCE [listen N]'); sys.exit(1)
DEST, SRC = sys.argv[1], sys.argv[2]
LISTEN = float(sys.argv[4]) if len(sys.argv) >= 5 and sys.argv[3] == 'listen' else None

OUT = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'dumps')
os.makedirs(OUT, exist_ok=True)
stamp = time.strftime('%Y-%m-%d_%H-%M-%S')

def addr(a, b, c, d): return (a << 21) | (b << 14) | (c << 7) | d
def a4(v): return [(v >> 21) & 0x7f, (v >> 14) & 0x7f, (v >> 7) & 0x7f, v & 0x7f]
def csum(bs): return (128 - (sum(bs) & 0x7f)) & 0x7f
def rq1(dev, a, size):
    body = a4(a) + a4(size)
    return bytes([0xF0, 0x41, dev, 0x1E, 0x11] + body + [csum(body), 0xF7])

PATCH, FUNC, MIDI, TONE = addr(0, 0, 0, 0), addr(0, 1, 0, 0), addr(0, 2, 0, 0), addr(0, 3, 0, 0)
PATCH_SPAN, FUNC_SPAN, MIDI_SPAN, TONE_SPAN = 512, 1024, 512, 256

src = [s for s in cm.sources() if s[1] == SRC]
dst = [d for d in cm.dests() if d[1] == DEST]
if len(src) != 1 or len(dst) != 1:
    print('STOP: sources', src, 'dests', dst); sys.exit(1)
log = open(os.path.join(OUT, 'log-%s.txt' % stamp), 'w')
def L(s=''):
    print(s, flush=True); log.write(s + '\n'); log.flush()
L('S-550 read-only capture %s' % stamp)
L('Input  (source):      "%s" / "%s"' % (src[0][1], src[0][2]))
L('Output (destination): "%s" / "%s"' % (dst[0][1], dst[0][2]))

lock = threading.Lock()
st = {'buf': bytearray(), 'last': None}
def on_read(pl, refcon, srcref):
    n = ctypes.c_uint32.from_address(pl).value
    off = pl + 4; now = time.time()
    with lock:
        for _ in range(n):
            ln = ctypes.c_uint16.from_address(off + 8).value
            st['buf'] += ctypes.string_at(off + 10, ln); st['last'] = now
            off = (off + 10 + ln + 3) & ~3
cb = cm.READPROC(on_read)
client = c_uint32(); inp = c_uint32(); outp = c_uint32()
assert cm.CM.MIDIClientCreate(cm.cfs('s550read'), None, None, byref(client)) == 0
assert cm.CM.MIDIInputPortCreate(client.value, cm.cfs('in'), cb, None, byref(inp)) == 0
assert cm.CM.MIDIOutputPortCreate(client.value, cm.cfs('out'), byref(outp)) == 0
assert cm.CM.MIDIPortConnectSource(inp.value, src[0][0], None) == 0
time.sleep(0.5)
with lock:
    if st['buf']: L('Pre-existing incoming bytes discarded: %d (%s)' % (len(st['buf']), st['buf'][:32].hex(' ').upper()))
    st['buf'] = bytearray()

def split(b):
    msgs, cur = [], None
    for x in b:
        if x == 0xF0: cur = bytearray([x])
        elif cur is not None:
            cur.append(x)
            if x == 0xF7: msgs.append(bytes(cur)); cur = None
    return msgs

if LISTEN:
    L('Listening %.0f s, nothing is sent. Edit a tone parameter on the S-550 now.' % LISTEN)
    time.sleep(LISTEN)
    with lock: data = bytes(st['buf'])
    open(os.path.join(OUT, 'panel-%s.syx' % stamp), 'wb').write(data)
    for m in split(data): L('  %s' % m.hex(' ').upper())
    L('%d bytes, %d messages' % (len(data), len(split(data)))); log.close(); sys.exit(0)

def send(msg):
    # Whitelist: RQ1 to model 1E, 15 bytes, address inside the parameter areas, valid checksum.
    assert len(msg) == 15 and msg[:2] == b'\xF0\x41' and msg[3] == 0x1E and msg[4] == 0x11 and msg[-1] == 0xF7, 'not RQ1'
    a = (msg[5] << 21) | (msg[6] << 14) | (msg[7] << 7) | msg[8]
    assert a < addr(0, 4, 0, 0), 'not a parameter area'
    assert csum(list(msg[5:13])) == msg[13], 'checksum'
    buf = ctypes.create_string_buffer(64)
    p = ctypes.addressof(buf)
    ctypes.c_uint32.from_address(p).value = 1
    ctypes.c_uint64.from_address(p + 4).value = 0
    ctypes.c_uint16.from_address(p + 12).value = len(msg)
    ctypes.memmove(p + 14, msg, len(msg))
    r = cm.CM.MIDISend(outp.value, dst[0][0], buf)
    if r: L('MIDISend error %d' % r)

def transact(label, msg, first_wait=2.0, idle=0.6, maxw=10.0, verbose=True):
    with lock: st['buf'] = bytearray(); st['last'] = None
    if verbose: L(''); L('[%s] SEND %s' % (label, msg.hex(' ').upper()))
    t0 = time.time(); send(msg)
    while True:
        time.sleep(0.03); now = time.time()
        with lock: last = st['last']
        if last is None and now - t0 >= first_wait: break
        if last is not None and now - last >= idle: break
        if now - t0 >= maxw: break
    with lock: data = bytes(st['buf'])
    ms = split(data)
    if verbose:
        L('[%s] -> %d bytes, %d messages, %.2fs' % (label, len(data), len(ms), time.time() - t0))
        for i, m in enumerate(ms[:3]): L('    msg %d len %d: %s' % (i, len(m), m[:40].hex(' ').upper()))
    time.sleep(0.05)
    return data

# a) device ID: ask the MIDI block with dev 0..15 until one answers.
dev = None
# The manual says the unit answers RQ1 for tone parameters; try a tone too, in case other areas are not answered.
for d in range(16):
    data = transact('a dev%02X midi' % d, rq1(d, MIDI, MIDI_SPAN), first_wait=1.2)
    if data:
        dev = d; open(os.path.join(OUT, 'midi.syx'), 'wb').write(data); break
    data = transact('a dev%02X tone' % d, rq1(d, TONE, TONE_SPAN), first_wait=1.2)
    if data:
        dev = d; open(os.path.join(OUT, 'tone-00.syx'), 'wb').write(data)
        open(os.path.join(OUT, 'midi.syx'), 'wb').write(transact('a midi', rq1(d, MIDI, MIDI_SPAN))); break
if dev is None:
    L('NO ANSWER from any device ID 00-0F (Exclusive OFF? ports?). Stop.'); log.close(); sys.exit(2)
L('Device ID answering: %02X (display %d)' % (dev, dev + 1))

backup = bytearray()
data = transact('b function', rq1(dev, FUNC, FUNC_SPAN)); open(os.path.join(OUT, 'function.syx'), 'wb').write(data); backup += data
backup += open(os.path.join(OUT, 'midi.syx'), 'rb').read()
data = transact('c patch I-11', rq1(dev, PATCH, PATCH_SPAN)); open(os.path.join(OUT, 'patch-00.syx'), 'wb').write(data)
data = transact('d tone I-11', rq1(dev, TONE, TONE_SPAN)); open(os.path.join(OUT, 'tone-00.syx'), 'wb').write(data)
# e) does a bigger request work? all 32 patches in one RQ1 (it is ignored if the unit wants exact blocks).
data = transact('e all patches in one RQ1', rq1(dev, PATCH, 32 * PATCH_SPAN), first_wait=3, idle=1, maxw=30)
open(os.path.join(OUT, 'patches-one-request.syx'), 'wb').write(data)
# f) every block one by one: the backup.
L(''); L('[f] 32 patches + 64 tones, one RQ1 each')
missing = []
for n in range(32):
    d = transact('patch %d' % n, rq1(dev, PATCH + n * PATCH_SPAN, PATCH_SPAN), verbose=False)
    if not d: missing.append('P%d' % n)
    backup += d
for n in range(64):
    d = transact('tone %d' % n, rq1(dev, TONE + n * TONE_SPAN, TONE_SPAN), verbose=False)
    if not d: missing.append('T%d' % n)
    backup += d
name = 'BACKUP-PARAMS-%s.syx' % stamp
open(os.path.join(OUT, name), 'wb').write(backup)
L('[f] %s: %d bytes, %d messages, missing: %s' % (name, len(backup), len(split(bytes(backup))), missing or 'none'))
L(''); L('DONE'); log.close()
