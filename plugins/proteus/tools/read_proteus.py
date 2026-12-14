# READ-ONLY SysEx capture from E-mu Proteus/1 XR via ESI M8U eX (out Porta 14 -> Proteus IN, Proteus OUT -> in Porta 13).
# Sends ONLY the whitelisted REQUEST messages below (00 preset req, 04, 06, 08, 0A, 0C, 0E, 12). Nothing else.
import sys, os, time, threading, ctypes
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cm
from ctypes import byref, c_uint32

def req(dd, body): return bytes([0xF0, 0x18, 0x04, dd] + body + [0xF7])
OUT = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'dumps')
os.makedirs(OUT, exist_ok=True)
stamp = time.strftime('%Y-%m-%d_%H-%M-%S')

src = [s for s in cm.sources() if s[1] == 'Proteus' and s[2] == 'Porta 13']
dst = [d for d in cm.dests() if d[1] == 'Proteus' and d[2] == 'Porta 14']
if len(src) != 1 or len(dst) != 1:
    print('STOP: sources', src, 'dests', dst); sys.exit(1)
log = open(os.path.join(OUT, 'log-%s.txt' % stamp), 'w')
def L(s=''):
    print(s, flush=True); log.write(s + '\n'); log.flush()
L('Proteus read-only capture %s' % stamp)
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
assert cm.CM.MIDIClientCreate(cm.cfs('proteusread'), None, None, byref(client)) == 0
assert cm.CM.MIDIInputPortCreate(client.value, cm.cfs('in'), cb, None, byref(inp)) == 0
assert cm.CM.MIDIOutputPortCreate(client.value, cm.cfs('out'), byref(outp)) == 0
assert cm.CM.MIDIPortConnectSource(inp.value, src[0][0], None) == 0
time.sleep(0.5)
with lock:
    if st['buf']: L('Pre-existing incoming bytes discarded: %d (%s)' % (len(st['buf']), st['buf'][:32].hex(' ').upper()))
    st['buf'] = bytearray()

ALLOWED_CMDS = {0x00, 0x04, 0x06, 0x08, 0x0A, 0x0C, 0x0E, 0x12}
def send(msg):
    assert msg[:3] == b'\xF0\x18\x04' and msg[-1] == 0xF7 and msg[4] in ALLOWED_CMDS and len(msg) <= 8, 'not whitelisted'
    if msg[4] == 0x00: assert len(msg) == 8
    else: assert len(msg) == 6
    buf = ctypes.create_string_buffer(64)
    a = ctypes.addressof(buf)
    ctypes.c_uint32.from_address(a).value = 1
    ctypes.c_uint64.from_address(a + 4).value = 0
    ctypes.c_uint16.from_address(a + 12).value = len(msg)
    ctypes.memmove(a + 14, msg, len(msg))
    r = cm.CM.MIDISend(outp.value, dst[0][0], buf)
    if r: L('MIDISend error %d' % r)

def split(b):
    msgs, cur = [], None
    for x in b:
        if x == 0xF0: cur = bytearray([x])
        elif cur is not None:
            cur.append(x)
            if x == 0xF7: msgs.append(bytes(cur)); cur = None
    return msgs

def transact(label, fname, msg, first_wait=3.0, idle=1.0, maxw=10.0):
    with lock: st['buf'] = bytearray(); st['last'] = None
    L(''); L('[%s] SEND %s' % (label, msg.hex(' ').upper()))
    t0 = time.time(); send(msg)
    while True:
        time.sleep(0.05); now = time.time()
        with lock: last = st['last']
        if last is None and now - t0 >= first_wait: break
        if last is not None and now - last >= idle: break
        if now - t0 >= maxw: break
    with lock: data = bytes(st['buf'])
    if fname and data: open(os.path.join(OUT, fname), 'wb').write(data)
    ms = split(data)
    L('[%s] -> %s: %d bytes, %d messages, %.2fs' % (label, fname if data else '(nothing)', len(data), len(ms), time.time() - t0))
    for i, m in enumerate(ms[:3]): L('    msg %d len %d: %s' % (i, len(m), m[:48].hex(' ').upper()))
    if len(ms) > 3: L('    ... last msg len %d' % len(ms[-1]))
    time.sleep(0.1)
    return data

dd = 0
if not transact('a', 'version.syx', req(0, [0x0A])):
    dd = None
    for d in range(1, 16):
        if transact('a dev%02X' % d, 'version.syx', req(d, [0x0A]), first_wait=1.5):
            dd = d; break
if dd is None:
    L('NO ANSWER from any device ID 00-0F. Stop.'); sys.exit(2)
L('Device ID answering: %02X' % dd)
transact('b', 'config.syx', req(dd, [0x0C]))
transact('c', 'preset-list.syx', req(dd, [0x12]), first_wait=5, idle=2, maxw=30)
transact('d', 'instrument-list.syx', req(dd, [0x0E]), first_wait=5, idle=2, maxw=30)
transact('e', 'master-settings.syx', req(dd, [0x08]))
transact('f', 'preset-256.syx', req(dd, [0x00, 0x00, 0x02]))
transact('g', 'BACKUP-RAM-%s.syx' % stamp, req(dd, [0x00, 0x7D, 0x7F]), first_wait=10, idle=3, maxw=120)
transact('h1', 'program-map.syx', req(dd, [0x06]))
transact('h2', 'tuning-table.syx', req(dd, [0x04]))
L(''); L('DONE'); log.close()
