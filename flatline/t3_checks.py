from common import *
x,marks=melody(rumble_db=-48)
ceil=-29.25
print("== Rumble (20-30 Hz band) gain during each note: output level minus input level, dB")
for follow in (0,1):
    y,_=run(x,ceiling=ceil,up=1.0,down=1.0,follow=follow,comp=0)
    row=[]
    for f0,lvl,t0 in marks:
        a=int((t0+0.6)*sr); b=int((t0+1.3)*sr)
        row.append(band_rms_db(y[a:b],20,30)-band_rms_db(x[a:b],20,30))
    print(f"follow={follow}: "+"  ".join(f"{f0:.0f}Hz {r:+.1f}" for (f0,_,_),r in zip(marks,row)))
print("\n== Output compensation: low-band (<250 Hz) level over the whole line, input vs output, dB")
x2,_=melody(rumble_db=None)
for comp in (0.0,1.0):
    y,_=run(x2,ceiling=ceil,up=1.0,down=1.0,comp=comp)
    segs=[]
    for f0,lvl,t0 in marks:
        a=int((t0+0.8)*sr); b=int((t0+1.3)*sr)
        segs.append(band_rms_db(y[a:b],20,250)-band_rms_db(x2[a:b],20,250))
    print(f"comp={comp:.0f}: net gain per note "+" ".join(f"{s:+.1f}" for s in segs)+f"  | mean {np.mean(segs):+.1f}")
print("\n== Distortion: steady 41.2 Hz sine at -24 dBFS and a 3 Hz tremolo version; harmonic levels rel. fundamental")
t=np.arange(sr*6)/sr
for name,env in (("steady",np.ones_like(t)),("tremolo 3 Hz, 12 dB deep",10**((-12*(0.5-0.5*np.cos(2*np.pi*3*t)))/20))):
    s=(10**(-24/20)*env*np.sin(2*np.pi*41.2*t)).astype(np.float32)
    y,_=run(s,ceiling=-20,up=1.0,down=1.0,comp=0)
    seg=y[sr*3:sr*5]; seg0=s[sr*3:sr*5]
    w=np.hanning(len(seg)); N=1<<19; fr=np.fft.rfftfreq(N,1/sr)
    X=np.abs(np.fft.rfft(seg*w,N))
    def pk(f): m=(fr>f-1.0)&(fr<f+1.0); return 20*np.log10(X[m].max()+1e-12)
    fund=pk(41.2); 
    # everything not within +-1.5 Hz of 41.2 +- k*3 Hz sidebands counts as distortion for steady; for tremolo exclude sidebands
    mask=np.ones_like(fr,bool)
    for k in range(-6,7):
        mask&=~((fr>41.2+3*k-1.5)&(fr<41.2+3*k+1.5)) if name!="steady" else mask
    if name=="steady": mask=~((fr>41.2-1.5)&(fr<41.2+1.5))
    sel=mask&(fr>20)&(fr<500)
    resid=20*np.log10(X[sel].max()+1e-12)-fund
    print(f"{name:26s}: 2f {pk(82.4)-fund:6.1f} dB, 3f {pk(123.6)-fund:6.1f} dB, worst non-sideband residue {resid:6.1f} dB; gain on fundamental {20*np.log10(np.abs(seg).max()/np.abs(seg0).max()):+.1f} dB")
