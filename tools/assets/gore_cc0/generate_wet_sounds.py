#!/usr/bin/env python3
"""Original deterministic wet Gore effects; no recordings/external sound samples.
Dedicated CC0 runtime source assets, not human audio acceptance.
"""
import argparse,hashlib,json,math,random,struct,wave
from pathlib import Path
RATE=22050
PROFILES={'explode':(.65,72,.075),'secondary':(.32,108,.055),'heavy':(.42,62,.045),
          'light':(.22,140,.030),'stick':(.29,92,.070),'detach':(.38,120,.120)}
def generate(output):
    files=[]
    for pool,(duration,pitch,cluster) in PROFILES.items():
        for variant in range(3):
            rng=random.Random(7919+list(PROFILES).index(pool)*104729+variant*31337)
            count=round(duration*RATE);low=slow=0;phase=0;signal=[]
            for i in range(count):
                t=i/RATE;progress=t/duration;noise=rng.uniform(-1,1)
                low+=.32*(noise-low);slow+=.045*(noise-slow)
                phase+=2*math.pi*(pitch*(1+.05*variant)*(1.5-.9*progress))/RATE
                # Several rounded, uneven liquid transients plus a short dark
                # body resonance. Detach stretches the envelope before release.
                attack=1-math.exp(-t/0.0025)
                envelope=attack*math.exp(-t/(duration*.32))*(1-progress)**2
                pulse=.35+.65*(.5+.5*math.sin(2*math.pi*t/cluster+variant))**3
                x=(.72*low+.28*slow)*pulse+.13*math.sin(phase)*math.exp(-t/.075)
                signal.append(x*envelope)
            # Secondary surface cues sit below the main combat effects in both mixers.
            target_peak=.22 if pool=='detach' else .28 if pool in ('light','heavy','stick') else .70
            peak=max(abs(x) for x in signal);scale=target_peak/peak
            samples=[max(-32768,min(32767,round(x*scale*32767))) for x in signal]
            # Exact zero endpoints avoid clicks in the engine's PCM mixer.
            samples[0]=samples[-1]=0
            relative=f'sound/ova_gore/{pool}_{variant+1:02}.wav';p=output/relative;p.parent.mkdir(parents=True,exist_ok=True)
            with wave.open(str(p),'wb') as w:w.setparams((1,2,RATE,len(samples),'NONE','not compressed'));w.writeframes(struct.pack('<'+str(len(samples))+'h',*samples))
            files.append({'path':relative,'bytes':p.stat().st_size,'sha256':hashlib.sha256(p.read_bytes()).hexdigest(),'pool':pool,'variant':variant,'durationSeconds':len(samples)/RATE})
    provenance={'version':1,'license':'CC0-1.0','licenseUrl':'https://creativecommons.org/publicdomain/zero/1.0/',
       'author':'OpenVampArena project; original procedural synthesis for the authorized development task',
       'source':'tools/assets/gore_cc0/generate_wet_sounds.py','sourceSha256':hashlib.sha256(Path(__file__).read_bytes()).hexdigest(),
       'declaration':'Original synthesized waveforms with no recordings, copyrighted samples or external audio. Dedicated to the public domain under CC0-1.0.',
       'format':'mono PCM16 WAV22050Hz; eighteen variants across six pools','files':files,
       'acceptance':'Structural/reproducibility checks only. Hardware/audio-quality/human acceptance NOT TESTED.'}
    p=output/'licenses/ova_gore/WET_SOUND_SOURCE.json';p.parent.mkdir(parents=True,exist_ok=True);p.write_text(json.dumps(provenance,indent=2)+'\n',encoding='utf-8',newline='\n')
    rows=[{k:e[k] for k in ('path','bytes','sha256')} for e in files];rows.append({'path':p.relative_to(output).as_posix(),'bytes':p.stat().st_size,'sha256':hashlib.sha256(p.read_bytes()).hexdigest()})
    return {'version':1,'files':rows}
if __name__=='__main__':
    ap=argparse.ArgumentParser();ap.add_argument('output',type=Path);ap.add_argument('--manifest',type=Path);a=ap.parse_args();m=generate(a.output)
    if a.manifest:a.manifest.write_text(json.dumps(m,indent=2)+'\n',encoding='utf-8',newline='\n')
