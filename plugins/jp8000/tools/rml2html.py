import re,sys,os,random
skin=sys.argv[1]; out=sys.argv[2]
random.seed(4)
# Converts the JE-8086 'jeTrancy' RmlUi skin (Gearmulator, GPLv3) into plain HTML so that Chromium can
# render the static panel and report where every control sits. Used by build_skin.js.
css_txt=''
for f in ['knob.rcss','jeTrancy.rcss']: css_txt+=open(os.path.join(skin,f)).read()+'\n'
# spritesheets
sprites={}
for m in re.finditer(r'@spritesheet\s+(\w+)\s*\{([^}]*)\}',css_txt):
    body=m.group(2); src=re.search(r'src:\s*([^;]+);',body).group(1).strip()
    for s in re.finditer(r'(\w+):\s*(-?[\d.]+)px\s+(-?[\d.]+)px\s+([\d.]+)px\s+([\d.]+)px',body):
        sprites[s.group(1)]=(src,*map(float,s.group(2,3,4,5)))
css=re.sub(r'@spritesheet\s+\w+\s*\{[^}]*\}','',css_txt)
css=re.sub(r'@keyframes[^{]*\{(?:[^{}]*\{[^}]*\})*[^}]*\}','',css)
def deco(m):
    arg=m.group(1).split()
    name=arg[0]; mode=arg[1] if len(arg)>1 else ''
    if name in sprites:
        src,x,y,w,h=sprites[name]
        if mode=='fill':
            return f'background:url({src}) -{x}px -{y}px no-repeat;--sw:{w};'
        return f'background:url({src}) -{x}px -{y}px no-repeat;background-origin:border-box;'
    return f'background:url({name}) center/contain no-repeat;'
css=re.sub(r'decorator:\s*image\(([^)]*)\)\s*;',deco,css)
css=css.replace('dp','px')
# keep only static state (drop :hover/:checked/:active rules)
css=re.sub(r'[^{}]*:(hover|checked|active|chcked|assign\w+)[^{}]*\{[^}]*\}','',css)
rml=open(os.path.join(skin,'jeTrancy.rml')).read()
body=re.search(r'<body[^>]*>(.*)</body>',rml,re.S).group(1)
body=body.replace('dp','px')
body=re.sub(r'<(div|span|p)([^>]*?)/>',r'<\1\2></\1>',body)
# hide non-main tab pages
body=re.sub(r'(<div[^>]*tabpage="[12]")',r'\1 hidden',body)
body=re.sub(r'<template[^>]*/>','',body)
# hide rack-only

ST=dict(Osc1Waveform_value=0,Osc2Waveform_value=0,Osc2Range_value=25,AutoPanManualPanSwitch_value=0,KeyMode_value=1,page=0,today='x',deviceModel='keyboard')
import json as _j
ST.update(_j.loads(os.environ.get('SKIN_STATE','{}')))
def cond(m):
    c=m.group(1).replace('&&',' and ').replace('||',' or ').replace('!(',' not (').replace('!=','__NE__')
    c=c.replace('__NE__','!=')
    try: dis=eval(c,{},ST)
    except Exception as e: print('ERR',m.group(1),e); dis=False
    return m.group(0)+(' hidden' if dis else '')
body=re.sub(r'data-class-juceConditionDisabled="([^"]*)"',cond,body)
body=re.sub(r'(<img[^>]*id="split")',r'\1 hidden',body)
def knob(m):
    f=random.randint(20,108); a=m.group(1); st=''
    mm=re.search(r'style="([^"]*)"',a)
    if mm: st=mm.group(1); a=a.replace(mm.group(0),'')
    return f'<div {a} style="{st};background:url(knob_page0.png) -{(f%16)*160}px -{(f//16)*160}px no-repeat;background-size:2560px 1280px;width:160px;height:160px;display:block"></div>'
body=re.sub(r'<knob ([^>]*?)/?>',knob,body)
def slider(m):
    a=m.group(1); t=random.randint(10,200)
    return f'<div {a} data-s="1"><div class="bar" style="top:{t}px"></div></div>'
body=re.sub(r'<input ([^>]*?type="range"[^>]*?)/>',slider,body)
body=re.sub(r'<input ([^>]*?)/>',r'<div \1></div>',body)
body=re.sub(r'<button ([^>]*?)/>',r'<div data-b="1" \1></div>',body)
vals={'Lfo1Waveform':'TRIANGLE','LFO1Sync':'OFF','OscShift':'0','DelayType':'PANNING L->R','DelaySync':'OFF','ChorusType':'SUPER CHORUS CLR','ChorusSync':'OFF','VoiceAssign':'6-2'}
def combo(m):
    a=m.group(1); p=re.search(r'param="(\w+)"',a); v=vals.get(p.group(1) if p else '', '')
    return f'<div data-c="1" {a}>{v}'
body=re.sub(r'<combo ([^>]*)>',combo,body).replace('</combo>','</div>').replace('<combotext></combotext>','')
# checked LEDs: first of each param group
seen=set()
def led(m):
    a=m.group(0); p=re.search(r'param="(\w+)"',a)
    if p and 'valueOn' in a and p.group(1) not in seen:
        seen.add(p.group(1)); return a.replace('class="','class="on ',1)
    return a
body=re.sub(r'<div data-b="1"[^>]*>',led,body)
on_rules=''
for cls,spr in [('ledRed','led_red_on'),('ledRed2','led2_red_on'),('btBlackLed','button_black_led_on'),('btRedLed','button_red_led_on'),('btWhiteLed','button_white_led_on'),('btTabMain','tab_main_on')]:
    src,x,y,w,h=sprites[spr]; on_rules+=f'.on.{cls}{{background:url({src}) -{x}px -{y}px no-repeat}}\n'
html=f'''<!DOCTYPE html><html><head><meta charset="utf-8"><style>
@font-face{{font-family:Metropolis;src:url("Metropolis-SemiBold.ttf")}}
@font-face{{font-family:Vipnagorgialla;src:url("Vipnagorgialla Rg.ttf")}}
*{{box-sizing:border-box}}
body{{margin:0;width:2772px;height:1460px;position:relative;overflow:hidden;font-family:Metropolis;color:#fff;font-size:32px}}
div,img{{display:block;position:relative}} [hidden]{{display:none!important}}
.jucePos{{position:absolute}} .abs{{position:absolute}}
[data-s] .bar{{position:absolute;left:-28px;width:130px;height:165px;margin-top:-38px;background:url(slider.png) center/contain no-repeat}}
[data-s]{{position:relative}}
[data-c]{{position:absolute;padding:1px 30px 2px 1px;white-space:nowrap;overflow:hidden}}
{css}
{on_rules}
</style></head><body>{body}</body></html>'''
open(out,'w').write(html)
print(len(html))
