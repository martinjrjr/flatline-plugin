from common import *
print("== Rumble gain (20-30 Hz) with a wide range setting (60 dB) so the floor alone would not protect it")
x,marks=melody(rumble_db=-36)
for follow in (0,1):
    y,_=run(x,ceiling=-29.25,up=1.0,down=1.0,follow=follow,comp=0,range=60,maxboost=12,gate=-80)
    row=[]
    for f0,lvl,t0 in marks:
        a=int((t0+0.6)*sr); b=int((t0+1.3)*sr)
        row.append(band_rms_db(y[a:b],20,30)-band_rms_db(x[a:b],20,30))
    print(f"follow={follow}: "+"  ".join(f"{f0:.0f}Hz {r:+.1f}" for (f0,_,_),r in zip(marks,row)))
print("\n== window leakage check: same residue measure on the INPUT sine")
t=np.arange(sr*4)/sr; s=(10**(-24/20)*np.sin(2*np.pi*41.2*t)).astype(np.float32)
seg=s[sr:sr*3]; w=np.hanning(len(seg)); N=1<<19; fr=np.fft.rfftfreq(N,1/sr); X=np.abs(np.fft.rfft(seg*w,N))
fund=X[(fr>40.2)&(fr<42.2)].max(); mask=~((fr>41.2-1.5)&(fr<41.2+1.5))&(fr>5)&(fr<500)
i=np.argmax(np.where(mask,X,0)); print(f"input: worst residue {20*np.log10(X[i]/fund):.1f} dB at {fr[i]:.1f} Hz")
