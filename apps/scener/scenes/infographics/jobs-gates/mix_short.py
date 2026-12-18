#!/usr/bin/env python3
"""Mix the original low electronic bed beneath the 180-second narration."""
import argparse
from array import array
import math
import sys
import wave

from design_short import BEATS, DURATION

RATE=48000
TAU=math.tau
CHORDS=((110,164.81,220), (98,146.83,196), (87.31,130.81,174.61),
        (73.42,110,146.83), (82.41,123.47,164.81))

def smooth(x):
    x=max(0.0,min(1.0,x))
    return x*x*(3-2*x)

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("voice")
    p.add_argument("output")
    args=p.parse_args()
    with wave.open(args.voice,"rb") as src:
        assert src.getnchannels()==1 and src.getframerate()==RATE and src.getsampwidth()==2
        voice=array("h",src.readframes(src.getnframes()))
    if sys.byteorder!="little":
        voice.byteswap()
    assert len(voice)==RATE*DURATION
    voice_gain=min(1.35,25000/max(abs(v) for v in voice))
    boundary=[row[0] for row in BEATS]+[DURATION]
    with wave.open(args.output,"wb") as out:
        out.setparams((2,2,RATE,0,"NONE","not compressed"))
        env=0.0
        for n,start in enumerate(boundary[:-1]):
            end=boundary[n+1]
            chord=CHORDS[n%len(CHORDS)]
            buf=array("h")
            for f in range(start*RATE,end*RATE):
                t=f/RATE
                x=t-start
                v=voice[f]*voice_gain
                env+=(abs(v)-env)*(.002 if abs(v)>env else .0002)
                duck=.70+.30/(1+env/1300)
                pad=smooth(x/1.6)*smooth((end-t)/1.8)*duck
                a,b,c=(math.sin(TAU*hz*t) for hz in chord)
                tick=190*math.exp(-x*7.5)*math.sin(TAU*415.3*x) if x<.85 else 0
                end_fade=smooth((DURATION-t)/2)
                left=v+end_fade*(pad*(280*a+180*b+105*c)+tick)
                right=v+end_fade*(pad*(280*a+105*b+180*c)+tick)
                buf.append(round(max(-32768,min(32767,left))))
                buf.append(round(max(-32768,min(32767,right))))
            if sys.byteorder!="little":
                buf.byteswap()
            out.writeframesraw(buf.tobytes())

if __name__=="__main__":
    main()
