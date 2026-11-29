# Third-octave levels of each file against a bed (first argument): how far the hum stands over it, per band.
# usage: uv run --with numpy python Tools/audio/hum_bands.py BED.wav HUM.wav [...]
import sys, wave, numpy as np
def rd(p):
    w=wave.open(p); x=np.frombuffer(w.readframes(w.getnframes()),np.int16).astype(np.float64)/32768
    return x.reshape(-1,w.getnchannels()).mean(1)
def spec(x):
    f=np.fft.rfftfreq(len(x),1/48000); P=np.abs(np.fft.rfft(x*np.hanning(len(x))))**2
    cs=[125*2**(i/3) for i in range(22)]  # 125 Hz .. 10 kHz
    return cs,np.array([10*np.log10(P[(f>=c*2**-(1/6))&(f<c*2**(1/6))].sum()+1e-20) for c in cs])
bed=rd(sys.argv[1]); cs,B=spec(bed)
for p in sys.argv[2:]:
    cs,H=spec(rd(p)); d=H-B; i=d.argmax()
    top=sorted(range(len(cs)),key=lambda k:-d[k])[:3]
    print(f"{p.split('/')[-1]:14s} max hum-bed {d[i]:+5.1f} dB at {cs[i]:.0f} Hz; bands above bed: {int((d>0).sum())}; top {[(round(cs[k]),round(d[k],1)) for k in top]}")
