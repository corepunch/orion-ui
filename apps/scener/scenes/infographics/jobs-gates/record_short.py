#!/usr/bin/env python3
"""Offline macOS scratch read. No sound is sent to the speakers."""
import argparse, array, json, math, re, subprocess, sys, tempfile, wave
from pathlib import Path
HZ = 48000
cli = argparse.ArgumentParser(description=__doc__)
cli.add_argument('output', type=Path)
cli.add_argument('--voice', default='Samantha')
args = cli.parse_args()
voice = args.voice
project = Path(__file__).resolve().parent
timeline = json.loads((project/'three-minute-timeline.json').read_text())
args.output.parent.mkdir(parents=True, exist_ok=True)
master = array.array('h', [0]) * (timeline['duration']*HZ)
report=[]
with tempfile.TemporaryDirectory(prefix='jobs-gates-voice.') as tmp:
    temp=Path(tmp)
    for i, b in enumerate(timeline['beats']):
        limit=(178 if i==len(timeline['beats'])-1 else b['end']-.28)-b['start']
        rate=157
        line=b['narration']
        subs={'BASIC':'basic','DOS':'doss','PARC':'park','NeXT':'Next','PC':'P.C.'}
        line=re.sub(r'\b(BASIC|DOS|PARC|NeXT|PC)\b',lambda m: subs[m[0]],line)
        (temp/'take.txt').write_text(line)
        for attempt in range(5):
            src=temp/'take.aiff'; converted=temp/'take.wav'
            src.unlink(missing_ok=True); converted.unlink(missing_ok=True)
            subprocess.run(['/usr/bin/say','-v',voice,'-r',str(rate),'-f',str(temp/'take.txt'),'-o',str(src)],check=True)
            subprocess.run(['/usr/bin/afconvert','-f','WAVE','-d','LEI16@48000',str(src),str(converted)],check=True)
            with wave.open(str(converted),'rb') as f:
                assert f.getframerate()==HZ and f.getsampwidth()==2 and f.getnchannels()==1
                clip=array.array('h'); clip.frombytes(f.readframes(f.getnframes()))
            if not clip or max(abs(v) for v in clip)<500:
                raise RuntimeError(f"No speech generated for cue {b['start']}. The macOS speech backend returned an empty take.")
            # Keep leading speech and preserve each natural pause, but shave trailing
            # digital padding after retaining 120 ms beyond the last voiced sample.
            last = next(j for j in range(len(clip)-1,-1,-1) if abs(clip[j])>=16)
            clip=clip[:min(len(clip),last+5761)]
            sec=len(clip)/HZ
            if sec<=limit: break
            rate=min(190,max(rate+3,math.ceil(rate*(sec/limit)*1.012)))
        else:
            raise RuntimeError(f"Cue {b['start']} needs {sec:.2f}s of {limit:.2f}s at {rate} wpm; edit the read rather than compress the take.")
        offset=b['start']*HZ
        master[offset:offset+len(clip)]=clip
        report.append({'cue_start':b['start'],'cue_end':b['end'], 'words':len(b['narration'].split()),'rate_setting':rate,'clip_seconds':round(sec,4),'clip_end':round(b['start']+sec,4)})
        print(report[-1],flush=True)
peak=max(abs(s) for s in master)
normal=10**(-3/20)*32767/peak
master=array.array('h',(round(s*normal) for s in master))
if sys.byteorder!='little': master.byteswap()
out=args.output
with wave.open(str(out),'wb') as f:
    f.setparams((1,2,HZ,len(master),'NONE','not compressed'))
    f.writeframes(master.tobytes())
with wave.open(str(out),'rb') as f:
    assert f.getframerate()==HZ and f.getnchannels()==1 and f.getnframes()==180*HZ
report=dict(voice=voice, duration=180, sample_rate=HZ,channels=1,bit_depth=16,peak_dbfs=-3,last_clip_end=report[-1]['clip_end'],cues=report)
out.with_suffix('.timing.json').write_text(json.dumps(report,indent=2)+'\n')
print(out,flush=True)
