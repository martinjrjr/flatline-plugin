import numpy as np, subprocess
from scipy import signal
sr=48000
rng=np.random.default_rng(0)
x=(rng.normal(0,0.05,sr*20)).astype(np.float32)
x.tofile('in.f32')
for force in (6.0,-6.0,3.0):
    out=subprocess.check_output(['./test_flat','in.f32','out.f32','force=%g'%force,'gate=-90','comp=0']).decode()
    y=np.fromfile('out.f32',dtype=np.float32)
    f,Pxy=signal.csd(x[sr:],y[sr:],fs=sr,nperseg=1<<16)
    f,Pxx=signal.welch(x[sr:],fs=sr,nperseg=1<<16)
    H=20*np.log10(np.abs(Pxy/Pxx)+1e-12)
    m=(f>=30)&(f<=420)
    print(f"force {force:+.0f} dB: response {H[m].min():+.2f}..{H[m].max():+.2f} dB over 30-420 Hz; at 15 Hz {H[np.argmin(abs(f-15))]:+.2f}, 20 Hz {H[np.argmin(abs(f-20))]:+.2f}, 700 Hz {H[np.argmin(abs(f-700))]:+.2f}, 2 kHz {H[np.argmin(abs(f-2000))]:+.2f}")
