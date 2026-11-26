from common import *
import math
x,marks=melody()
y,s=run(x,analyze=1)
res=float(s.split('result=')[1]); print("analyze:",s.strip())
print(f"learned ceiling {res:.1f} (tilted dB)")
for follow in (1,):
  for ratio in (3.0,):
    y,_=run(x,ceiling=res,up=1.0,down=1.0,ratio=ratio,follow=follow,comp=0)
    print(f"\nfollow={follow} ratio={ratio} up=down=100%, comp off. Per note, steady part. Levels are sine-peak dBFS.")
    print(f"{'f0':>6} | in: f0   2f0   3f0   4f0 | out: f0   2f0   3f0   4f0 | gain: f0  2f0  3f0  4f0")
    for f0,lvl,t0 in marks:
        a=int((t0+0.5)*sr); b=int((t0+1.2)*sr)
        ii=[amp_db(x[a:b],f0*k) for k in (1,2,3,4)]
        oo=[amp_db(y[a:b],f0*k) for k in (1,2,3,4)]
        print(f"{f0:6.1f} | "+" ".join(f"{v:5.1f}" for v in ii)+" |     "+" ".join(f"{v:5.1f}" for v in oo)+" |     "+" ".join(f"{o-i:+4.1f}" for i,o in zip(ii,oo)))
