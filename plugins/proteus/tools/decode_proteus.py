# Offline decoder for E-mu Proteus/1 preset dumps (cmd 01). No MIDI.
import sys, os, glob, csv
LAYER = ['instrument','sample_start','coarse','fine','volume','pan','delay','low_key','high_key',
         'altA','altH','altD','altS','altR','alt_env_on','solo','chorus','reverse']
NAMES = ['name%d' % i for i in range(12)] + ['link1','link2','link3'] + \
  ['lowkey_preset','lowkey_link1','lowkey_link2','lowkey_link3'] + \
  ['highkey_preset','highkey_link1','highkey_link2','highkey_link3'] + \
  ['pri_'+x for x in LAYER] + ['sec_'+x for x in LAYER] + \
  ['xfade_mode','xfade_dir','xfade_balance','xfade_amount','xfade_switch_point'] + \
  ['lfo1_shape','lfo1_rate','lfo1_delay','lfo1_var','lfo1_amount','lfo2_shape','lfo2_rate','lfo2_delay','lfo2_var','lfo2_amount'] + \
  ['aux_delay','auxA','auxH','auxD','auxS','auxR','aux_amount'] + \
  ['kv_src%d'%i for i in range(1,7)] + ['kv_dst%d'%i for i in range(1,7)] + ['kv_amt%d'%i for i in range(1,7)] + \
  ['rt_src%d'%i for i in range(1,9)] + ['rt_dst%d'%i for i in range(1,9)] + \
  ['fs_dst1','fs_dst2','fs_dst3','ctrlA_amt','ctrlB_amt','ctrlC_amt','ctrlD_amt','pressure_amt','bend_range',
   'vel_curve','key_center','submix','kbd_tuning']
assert len(NAMES) == 128, len(NAMES)

def split(b):
    out=[];cur=None
    for x in b:
        if x==0xF0: cur=bytearray([x])
        elif cur is not None:
            cur.append(x)
            if x==0xF7: out.append(bytes(cur)); cur=None
    return out

def decode(m):
    assert len(m)==265 and m[:3]==b'\xF0\x18\x04' and m[4]==0x01
    num=m[5]|(m[6]<<7); data=m[7:263]
    vals=[]
    for i in range(0,256,2):
        v=data[i]|(data[i+1]<<7)
        if v & 0x2000: v-=0x4000
        vals.append(v)
    name=''.join(chr(v) if 32<=v<127 else '?' for v in vals[:12])
    return {'preset':num,'name':name,'checksum_ok':(sum(data)&0x7F)==m[263],'vals':vals}

def load(path): return [decode(m) for m in split(open(path,'rb').read()) if len(m)==265]

if __name__=='__main__':
    d = sys.argv[1] if len(sys.argv)>1 else os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))),'dumps')
    ram = load(sorted(glob.glob(os.path.join(d,'BACKUP-RAM-*.syx')))[-1])
    fac = load(os.path.join(d,'preset-256.syx'))
    for fname, ps in (('ram-decoded.csv', ram), ('preset-256-decoded.csv', fac)):
        with open(os.path.join(d,fname),'w',newline='') as f:
            w=csv.writer(f); w.writerow(['preset','name','checksum_ok']+NAMES[12:])
            for p in ps: w.writerow([p['preset'],p['name'],p['checksum_ok']]+p['vals'][12:])
    allp = ram+fac
    print('presets', len(allp), 'checksum bad', sum(not p['checksum_ok'] for p in allp))
    for i in range(12,128):
        vs=[p['vals'][i] for p in allp]
        print('%3d %-20s min %6d max %6d distinct %d' % (i, NAMES[i], min(vs), max(vs), len(set(vs))))
