"""Audit the actual C++ detector against independent PCM energy-rise estimates.

No hand-labelled ground truth is available. Reference coverage is not measured
drum-hit recall, and unpaired detector candidates are not proven false positives.
"""
import csv
import json
import subprocess
import wave
from pathlib import Path
import numpy as np

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / 'artifacts/onset-audit'
OUT.mkdir(parents=True, exist_ok=True)
processor = next((ROOT / folder / name
                  for folder in ('build-cpu', 'build', 'build-cuda', 'build-msvc')
                  for name in ('song_processor.exe', 'song_processor')
                  if (ROOT / folder / name).is_file()), None)
if processor is None:
    raise SystemExit('Build song_processor before running the audit')
with wave.open(str(ROOT / 'drums.wav'), 'rb') as wav:
    rate, channels, width = wav.getframerate(), wav.getnchannels(), wav.getsampwidth()
    assert width == 2, 'This audit expects the current 16-bit PCM stem'
    samples = np.frombuffer(wav.readframes(wav.getnframes()), '<i2')
mono = samples.reshape(-1, channels).mean(axis=1) / 32768.
duration = len(mono) / rate

events = {}
for margin in (0, 3, 5, 8):
    folder = OUT / f'margin-{margin}'
    folder.mkdir(exist_ok=True)
    run = subprocess.run([str(processor), 'flux', str(ROOT/'drums.wav'),
                          '--margin', str(margin)], cwd=folder, capture_output=True, text=True, check=True)
    (folder/'run.log').write_text(run.stdout)
    with (folder/'onsets.csv').open() as f:
        events[margin] = np.array([float(r['time_seconds']) for r in csv.DictReader(f)])
with (OUT/'margin-5/flux.csv').open() as f:
    rows = list(csv.DictReader(f))
flux = np.array([float(r['flux']) for r in rows])
flux_time = np.array([float(r['time_seconds']) for r in rows]) + 1024/rate
radius = int(np.ceil(.1*rate/512))
p = np.r_[0., np.cumsum(flux)]
i = np.arange(len(flux))
lo, hi = np.maximum(0,i-radius), np.minimum(len(flux),i+radius+1)
local_mean = (p[hi]-p[lo])/(hi-lo)
excess = flux-local_mean

# Independent full-song reference: roughly 1 ms mono RMS blocks. Select local
# increases from preceding 20 ms RMS to following 5 ms RMS, with >=1.8x contrast
# and >=.002 absolute RMS increase. Suppress energy-rise repeats within 40 ms.
block = round(rate*.001)
n = len(mono)//block
energy = (mono[:n*block].reshape(n,block)**2).mean(axis=1)
envelope = np.sqrt(energy)
times = (np.arange(n)+.5)*block/rate
ep = np.r_[0.,np.cumsum(energy)]
indices = np.arange(25,n-20)
before = np.sqrt((ep[indices]-ep[indices-20])/20)
after = np.sqrt((ep[indices+5]-ep[indices])/5)
novelty = np.zeros(n)
novelty[indices] = after-before
eligible = indices[(times[indices]>=39) & (after>1.8*before) &
                   (novelty[indices]>.002) & (novelty[indices]>novelty[indices-1]) &
                   (novelty[indices]>=novelty[indices+1])]
selected = np.zeros(n,dtype=bool)
chosen = []
deadzone = round(.04*rate/block)
for index in eligible[np.argsort(novelty[eligible])[::-1]]:
    if not selected[index]:
        chosen.append(int(index))
        selected[max(0,index-deadzone):index+deadzone+1] = True

references = []
for index in sorted(chosen):
    base = float(np.median(envelope[index-20:index-10]))
    peak_index = index+int(np.argmax(envelope[index:index+11]))
    crest = float(envelope[peak_index])
    def attack(fraction):
        threshold = base+fraction*(crest-base)
        prior = np.arange(index-20,peak_index)
        below = prior[envelope[prior]<threshold]
        return float(times[below[-1]+1]) if len(below) else None
    at, at20 = attack(.1), attack(.2)
    if at is None or at20 is None or abs(at20-at)>.005:
        continue
    references.append({'time_seconds': at,'reference_20pct_seconds': at20,
        'crest_rms': crest,'crest_dbfs': float(20*np.log10(crest)),
        'baseline_rms': base,'rise': float(novelty[index])})
ref_times = np.array([r['time_seconds'] for r in references])

def match(detections, tolerance=.020):
    pairs = []
    for ri,t in enumerate(ref_times):
        low, high = np.searchsorted(detections,[t-tolerance,t+tolerance])
        for di in range(low,high):
            pairs.append((abs(detections[di]-t),ri,di))
    result,used = {},set()
    for _,ri,di in sorted(pairs):
        if ri not in result and di not in used:
            result[ri] = di
            used.add(di)
    return result

matches = {m:match(v) for m,v in events.items()}
for ri,r in enumerate(references):
    r['strength'] = 'weaker' if r['crest_rms']<.03 else ('medium' if r['crest_rms']<.1 else 'stronger')
    for m in events:
        di = matches[m].get(ri)
        r[f'matched_margin_{m}'] = di is not None
    near = int(np.argmin(abs(events[5]-r['time_seconds'])))
    r['nearest_margin5_seconds'] = float(events[5][near])
    r['nearest_margin5_error_ms'] = float((events[5][near]-r['time_seconds'])*1000)
    candidate_frames = np.flatnonzero(abs(flux_time-r['time_seconds'])<=.025)
    peaks = [int(f) for f in candidate_frames if 0<f<len(flux)-1 and
             flux[f]>flux[f-1] and flux[f]>=flux[f+1]]
    r['best_nearby_flux_excess'] = float(max((excess[f] for f in peaks),default=0))
    if r['matched_margin_5']:
        r['status'] = 'paired within 20 ms'
    elif r['matched_margin_3']:
        r['status'] = 'margin-sensitive reference'
    elif not peaks:
        r['status'] = 'no nearby flux maximum; inspect window smearing or reference'
    elif r['best_nearby_flux_excess']<=5:
        r['status'] = 'nearby maximum below threshold'
    else:
        r['status'] = 'timing or minimum-separation ambiguity'

summary = {'duration_seconds':duration, 'sample_rate':rate,
    'method':'Independent PCM energy-rise proxies across 39-246 s, >=40 ms between rise peaks; 10%/20% attack estimates must agree within 5 ms. One-to-one nearest matching within 20 ms. Not annotated hits.',
    'references':len(references),'strength_groups':{},'margins':{}}
for strength in ('weaker','medium','stronger'):
    ids = [i for i,r in enumerate(references) if r['strength']==strength]
    summary['strength_groups'][strength] = {'references':len(ids),
        'paired':{str(m):sum(i in matches[m] for i in ids) for m in events}}
for m in events:
    summary['margins'][str(m)] = {'candidates':len(events[m]),
        'before_39':int(np.sum(events[m]<39)), 'paired_references_20ms':len(matches[m]),
        'paired_references_30ms':len(match(events[m],.030))}

sections = []
for start in np.arange(39,duration-7,1):
    end = start+8
    ids = [i for i,t in enumerate(ref_times) if start<=t<end]
    weak = [i for i in ids if references[i]['strength']=='weaker']
    sections.append({'start_seconds':float(start),'end_seconds':float(end),
        'references':len(ids),'weak_references':len(weak),
        'paired_margin5':sum(i in matches[5] for i in ids),
        'paired_margin3':sum(i in matches[3] for i in ids),
        'weak_paired_margin5':sum(i in matches[5] for i in weak),
        'candidates_margin5':int(np.sum((events[5]>=start)&(events[5]<end)))})
busy=[]
for s in sorted(sections,key=lambda s:s['references'],reverse=True):
    if all(abs(s['start_seconds']-t['start_seconds'])>=8 for t in busy):
        busy.append(s)
    if len(busy)==3:break
weak_sections=[]
for s in sorted(sections,key=lambda s:s['weak_references'],reverse=True):
    if all(abs(s['start_seconds']-t['start_seconds'])>=8 for t in weak_sections):
        weak_sections.append(s)
    if len(weak_sections)==2:break
summary['busiest_reference_sections']=busy
summary['weak_reference_sections']=weak_sections
summary['margin_sensitive_examples']=[r for r in references if r['status']=='margin-sensitive reference'][:12]
summary['status_counts']={s:sum(r['status']==s for r in references) for s in sorted(set(r['status'] for r in references))}
paired_candidate_ids=set(matches[5].values())
close_pairs=[]
for j,gap in enumerate(np.diff(events[5])):
    if gap<.05:
        close_pairs.append({'first_seconds':float(events[5][j]),
            'second_seconds':float(events[5][j+1]),'gap_ms':float(gap*1000),
            'first_has_energy_reference':j in paired_candidate_ids,
            'second_has_energy_reference':j+1 in paired_candidate_ids})
summary['close_candidate_pairs_under_50ms']=len(close_pairs)
summary['close_pairs_note']='Review flags only: rapid real hits can be this close, and energy references do not cover every drum type.'
with (OUT/'close-pairs.csv').open('w',newline='') as f:
    writer=csv.DictWriter(f,fieldnames=list(close_pairs[0]))
    writer.writeheader();writer.writerows(close_pairs)
(OUT/'summary.json').write_text(json.dumps(summary,indent=2))
with (OUT/'reference-checks.csv').open('w',newline='') as f:
    writer=csv.DictWriter(f,fieldnames=list(references[0]))
    writer.writeheader();writer.writerows(references)
with (OUT/'sections.csv').open('w',newline='') as f:
    writer=csv.DictWriter(f,fieldnames=list(sections[0]))
    writer.writeheader();writer.writerows(sections)
print(json.dumps(summary,indent=2))

# Audition clips: mono drums left, candidate marker tones right. Identical gain
# for both margins, no alignment shift (the C++ export is already centered).
phase=np.arange(round(.012*rate))/rate
marker=.15*np.sin(2*np.pi*1200*phase)*np.exp(-phase*300)
for label,section in [('busy',busy[0]),('weak',weak_sections[0])]:
    start,end=section['start_seconds'],section['end_seconds']
    left=mono[round(start*rate):round(end*rate)]
    gain=min(4.,.8/max(float(np.max(abs(left))),1e-10))
    left=left*gain
    for margin in (3,5):
        right=np.zeros(len(left))
        for at in events[margin][(events[margin]>=start)&(events[margin]<end)]:
            offset=round((at-start)*rate)
            size=min(len(marker),len(right)-offset)
            right[offset:offset+size]+=marker[:size]
        stereo=np.clip(np.column_stack([left,right]),-1,1)
        with wave.open(str(OUT/f'{label}-{int(start)}-{int(end)}-margin-{margin}.wav'),'wb') as f:
            f.setnchannels(2);f.setsampwidth(2);f.setframerate(rate)
            f.writeframes((stereo*32767).astype('<i2').tobytes())
