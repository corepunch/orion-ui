#!/usr/bin/env python3
"""Timelocked narration using local Piper 1.8. No TTS network requests."""
import argparse,hashlib,importlib.metadata,json,math,re,wave
from pathlib import Path
import numpy as np
from piper import PiperVoice,SynthesisConfig

P=argparse.ArgumentParser()
P.add_argument('--model',type=Path,required=True)
P.add_argument('--timeline',type=Path,default=Path(__file__).with_name('three-minute-timeline.json'))
P.add_argument('--output',type=Path,default=Path(__file__).with_name('voice.wav'))
P.add_argument('--speaker',type=int,default=104)
P.add_argument('--preview',action='store_true')
args=P.parse_args()
data=json.loads(args.timeline.read_text())
voice=PiperVoice.load(args.model)
RATE=48000

# Phonetically transparent substitutions are synthesis hints, not new text.
HINTS={'BASIC':'basic','DOS':'Doss','PARC':'park','NeXT':'Next',
       'VisiCalc':'Vizzy Calc','Wozniak':'Woznee-ak','PC':'P C','IBM':'I B M'}

def synth(line,speaker,scale):
    line=re.sub(r'\b(BASIC|DOS|PARC|NeXT|VisiCalc|Wozniak|PC|IBM)\b',
                lambda m:HINTS[m.group(0)],line)
    cfg=SynthesisConfig(speaker_id=speaker,length_scale=scale,
                        noise_scale=.50,noise_w_scale=.40,
                        normalize_audio=False)
    chunks=list(voice.synthesize(line,syn_config=cfg))
    sr=chunks[0].sample_rate
    pcm=[]
    for c in chunks:
        s=c.audio_float_array
        hits=np.flatnonzero(abs(s)>.005)
        if not len(hits):
            raise ValueError(f'Silent chunk for {line}')
        a=max(0,int(hits[0]) - round(.025*sr))
        b=min(len(s),int(hits[-1]) + round(.075*sr))
        s=s[a:b].copy()
        n=min(len(s)//2,round(.008*sr))
        s[:n]*=np.linspace(0,1,n)
        s[-n:]*=np.linspace(1,0,n)
        if pcm:
            pcm.append(np.zeros(round(.18*sr),dtype=np.float32))
        pcm.append(s)
    full=np.concatenate(pcm)
    return full,sr

def save(path,samples,sr):
    with wave.open(str(path),'wb') as f:
        f.setparams((1,2,sr,len(samples),'NONE','not compressed'))
        f.writeframes(np.rint(samples*32767).clip(-32767,32767).astype('<i2').tobytes())

def fund(pcm,sr):
    lags=[]
    win=round(sr*.045)
    for i in range(0,len(pcm)-win,win//2):
        a=pcm[i:i+win]
        if np.sqrt(np.mean(a*a))<.035:
            continue
        a=a*np.hanning(win)
        cc=np.correlate(a,a,mode='full')[win-1:]
        peaks=np.where((cc[1:-1]>=cc[:-2]) & (cc[1:-1]>cc[2:]))[0]+1
        peaks=[j for j in peaks if sr/310<=j<=sr/68 and cc[j]/cc[0]>.64]
        if peaks: lags.append(sr/peaks[0])
    return np.percentile(lags,[10,50,90]).round().astype(int).tolist() if lags else []

if args.preview:
    for speaker in [0,31,61,83,104,163,276,432,619,725,812]:
        a,sr=synth(data['beats'][0]['narration'],speaker,1)
        save(args.output.with_name(f'speaker-{speaker}.wav'),a*(.8/np.max(abs(a))),sr)
        print(speaker,round(len(a)/sr,2),fund(a,sr),flush=True)
    raise SystemExit(0)

assert len(data['beats'])==16 and data['duration']==180
master=np.zeros(round(data['duration']*RATE),dtype='float32')
report=[]
for i,b in enumerate(data['beats']):
    start=b['start']; end=b['end']
    limit=(178.0 if i==len(data['beats'])-1 else end-.27)-start
    scale=1.02
    for attempt in range(6):
        take,sr=synth(b['narration'],args.speaker,scale)
        source_seconds=len(take)/sr
        if source_seconds<=limit:
            break
        scale*=min(.975,limit/source_seconds*.985)
        if scale<.79:
            raise RuntimeError(f'Cue {start} cannot fit naturally; need {source_seconds:.2f} seconds vs {limit:.2f}')
    else:
        raise RuntimeError(f'Cue {start} cannot fit naturally')
    x=np.arange(round(source_seconds*RATE))*sr/RATE
    take=np.interp(x,np.arange(len(take)),take).astype(np.float32)
    assert np.isfinite(take).all()
    # Keep peaks under control while preserving the original phrase dynamics.
    # Mild nonlinearity only on peaks, with one shared final normalization.
    gain=min(2.0,.29/max(.08,np.quantile(abs(take),.96)))
    take=np.tanh(take*gain)
    k=round(start*RATE); clip_end=(k+len(take))/RATE
    master[k:k+len(take)]=take
    report.append(dict(cue_start=start,cue_end=end,clip_end=round(clip_end,4),
                       clip_seconds=round(len(take)/RATE,4),tts_length_scale=round(scale,4)))
    print(report[-1],flush=True)

master*=10**(-3/20)/np.max(abs(master))
save(args.output,master,RATE)
with wave.open(str(args.output),'rb') as f:
    assert f.getframerate()==RATE and f.getsampwidth()==2 and f.getnchannels()==1
    assert f.getnframes()==180*RATE
    samples=np.frombuffer(f.readframes(f.getnframes()),dtype='<i2')
for b in report:
    cu=round(b['cue_start']*RATE); e=round(b['clip_end']*RATE); hasta=round(b['cue_end']*RATE)
    assert np.any(samples[cu:e]) and not np.any(samples[e+3:hasta])
assert report[-1]['clip_end']<=178
md=dict(model=args.model.name,model_sha256=hashlib.sha256(args.model.read_bytes()).hexdigest(),
        source_timeline_sha256=hashlib.sha256(args.timeline.read_bytes()).hexdigest(),
        speaker_id=args.speaker,
        implementation_version=importlib.metadata.version('piper_tts'),
        frames=len(master),rate=RATE,duration=180,channels=1,bit_depth=16,peak_dbfs=-3,
        last_clip_end=report[-1]['clip_end'],cues=report)
args.output.with_name('voice-timing.json').write_text(json.dumps(md,indent=2)+'\n')
