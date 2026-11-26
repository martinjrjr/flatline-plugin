import numpy as np, subprocess
from scipy import signal
sr=48000
NOTES=[(41.2,-8),(55.0,-16),(82.41,-10),(110.0,-18),(146.83,-12),(41.2,-20)]
def melody(rumble_db=-52, seed=1, dur=1.4, gap=0.25, expo=1.2, notes=NOTES, weak=False):
    rng=np.random.default_rng(seed); segs=[]; marks=[]; t0=0.0
    segs.append(np.zeros(int(0.3*sr))); t0=0.3
    for f0,lvl in notes:
        t=np.arange(int(dur*sr))/sr
        y=np.zeros_like(t)
        for k in range(1,9):
            a=k**(-expo)
            if weak and k==1: a*=0.35
            y+=a*np.sin(2*np.pi*f0*k*t+0.9*k)*np.exp(-t*(0.5+0.25*k))
        y/=np.max(np.abs(y)); y*=10**(lvl/20)
        # attack ramp 5 ms
        r=int(0.005*sr); y[:r]*=np.linspace(0,1,r)
        segs.append(y); marks.append((f0,lvl,t0)); t0+=dur
        segs.append(np.zeros(int(gap*sr))); t0+=gap
    x=np.concatenate(segs)
    if rumble_db is not None:
        n=rng.normal(0,1,len(x)); sos=signal.butter(4,60,fs=sr,output='sos'); n=signal.sosfilt(sos,n)
        n*=10**(rumble_db/20)/n.std(); x=x+n
    return x.astype(np.float32), marks
def run(x, **kw):
    x.astype(np.float32).tofile('in.f32')
    args=['./test_flat','in.f32','out.f32']+[f"{k}={v}" for k,v in kw.items()]
    s=subprocess.check_output(args).decode()
    return np.fromfile('out.f32',dtype=np.float32), s
def amp_db(seg, f, tol=0.04):
    w=np.hanning(len(seg)); N=1<<18
    X=np.abs(np.fft.rfft(seg*w,N))*2/np.sum(w); fr=np.fft.rfftfreq(N,1/sr)
    m=(fr>f*(1-tol))&(fr<f*(1+tol)); return 20*np.log10(X[m].max()+1e-12)
def band_rms_db(seg, lo, hi):
    sos=signal.butter(4,[lo,hi],btype='band',fs=sr,output='sos'); y=signal.sosfilt(sos,seg)
    return 20*np.log10(np.sqrt(np.mean(y[len(y)//4:]**2))+1e-12)
