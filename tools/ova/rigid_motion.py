# SPDX-License-Identifier: GPL-2.0-or-later
"""Rigid math for offline local MD3 preparation; no Blender/client dependency.

Only algorithms are distributed. Model-specific points, fitted bindings and
resulting meshes are read/created in the user's private provider/cache.
"""
import math
from md3_motion_bind import add,sub,scale,dot,cross,length,unit,mv,mm,transpose
IDENTITY=((1.,0.,0.),(0.,1.,0.),(0.,0.,1.))
REST=(IDENTITY,(0.,0.,0.))

def qmul(a,b):
 w,x,y,z=a;v,i,j,k=b
 return (w*v-x*i-y*j-z*k,w*i+x*v+y*k-z*j,w*j-x*k+y*v+z*i,w*k+x*j-y*i+z*v)

def qconjugate(q):return (q[0],-q[1],-q[2],-q[3])

def qnormalize(q):
 if len(q)!=4 or not all(math.isfinite(v) for v in q):raise ValueError("Invalid rotation quaternion")
 n=math.hypot(*q)
 if n<1e-12 or not math.isfinite(n):raise ValueError("Zero or unbounded rotation quaternion")
 return tuple(v/n for v in q)

def qslerp(a,b,t):
 """Shortest-arc unit rotation interpolation for offline joint key poses."""
 if not math.isfinite(t) or not 0<=t<=1:raise ValueError("Invalid rotation interpolation phase")
 a,b=qnormalize(a),qnormalize(b);cosine=dot(a,b)
 if cosine<0:b=scale(b,-1);cosine=-cosine
 cosine=min(1.,cosine)
 if cosine>.9995:return qnormalize(add(scale(a,1-t),scale(b,t)))
 theta=math.acos(cosine);denominator=math.sin(theta)
 return qnormalize(add(scale(a,math.sin((1-t)*theta)/denominator),scale(b,math.sin(t*theta)/denominator)))

def qaxis(axis,angle):
 if not math.isfinite(angle):raise ValueError("Invalid rotation angle")
 a=unit(axis);s=math.sin(angle/2)
 return (math.cos(angle/2),*(v*s for v in a))

def qmatrix(q):
 w,x,y,z=qnormalize(q)
 return ((1-2*(y*y+z*z),2*(x*y-z*w),2*(x*z+y*w)),(2*(x*y+z*w),1-2*(x*x+z*z),2*(y*z-x*w)),(2*(x*z-y*w),2*(y*z+x*w),1-2*(x*x+y*y)))

def matrixq(r):
 if len(r)!=3 or any(len(row)!=3 for row in r) or not all(math.isfinite(v) for row in r for v in row):raise ValueError("Invalid rotation matrix")
 error=max(abs(dot(row,col)-(1 if i==j else 0)) for i,row in enumerate(r) for j,col in enumerate(r))
 if error>1e-4 or dot(cross(r[0],r[1]),r[2])<.9999:raise ValueError("Non-rigid transform")
 trace=r[0][0]+r[1][1]+r[2][2]
 if trace>0:
  s=math.sqrt(trace+1)*2;q=(s/4,(r[2][1]-r[1][2])/s,(r[0][2]-r[2][0])/s,(r[1][0]-r[0][1])/s)
 else:
  i=max(range(3),key=lambda i:r[i][i]);j=(i+1)%3;k=(i+2)%3;s=math.sqrt(1+r[i][i]-r[j][j]-r[k][k])*2
  xyz=[0.,0.,0.];xyz[i]=s/4;xyz[j]=(r[j][i]+r[i][j])/s;xyz[k]=(r[k][i]+r[i][k])/s
  q=((r[k][j]-r[j][k])/s,*xyz)
 return qnormalize(q)

def between(a,b):
 a,b=unit(a),unit(b);d=max(-1.,min(1.,dot(a,b)))
 if d<-.999999:
  seed=min(((1.,0.,0.),(0.,1.,0.),(0.,0.,1.)),key=lambda axis:abs(dot(a,axis)))
  return qmatrix(qaxis(cross(a,seed),math.pi))
 return qmatrix(qnormalize((1+d,*cross(a,b))))

def around(rotation,source,target=None):return rotation,sub(source if target is None else target,mv(rotation,source))
def compose(a,b):return mm(a[0],b[0]),add(mv(a[0],b[1]),a[1])
def inverse(t):
 r=transpose(t[0]);return r,scale(mv(r,t[1]),-1)
def apply(t,p):return add(mv(t[0],p),t[1])

def blend_transforms(transforms,weights):
 """Normalized dual-quaternion skin blend for fixed-length temporary rigs."""
 if not weights or len(weights)>64 or any(name not in transforms or not math.isfinite(w) or w<0 for name,w in weights.items()):raise ValueError("Invalid rigid skin binding")
 mass=sum(weights.values())
 if not math.isfinite(mass) or mass<=0:raise ValueError("Invalid total rigid skin weight")
 real=[0.]*4;dual=[0.]*4;reference=None
 for name,w in sorted(weights.items(),key=lambda row:row[1],reverse=True):
  if not w:continue
  r,t=transforms[name]
  if len(t)!=3 or not all(math.isfinite(v) for v in t):raise ValueError("Invalid rigid translation")
  q=matrixq(r);d=scale(qmul((0.,*t),q),.5)
  if reference is None:reference=q
  sign=1 if dot(q,reference)>=0 else -1
  for i in range(4):real[i]+=q[i]*w/mass*sign;dual[i]+=d[i]*w/mass*sign
 n=math.hypot(*real)
 if n<1e-8:raise ValueError("Degenerate rigid skin blend")
 real=tuple(v/n for v in real);dual=tuple(v/n for v in dual);dual=sub(dual,scale(real,dot(real,dual)))
 translation=qmul(dual,qconjugate(real))
 return qmatrix(real),tuple(2*v for v in translation[1:])

def solve_two_bone(a,b,c,new_a,new_c,pole):
 upper=length(sub(b,a));lower=length(sub(c,b));delta=sub(new_c,new_a);distance=length(delta)
 if not abs(upper-lower)+1e-4<distance<upper+lower-1e-4:raise ValueError("Anatomically unreachable limb target")
 axis=scale(delta,1/distance);along=(upper*upper+distance*distance-lower*lower)/(2*distance)
 bend=unit(sub(pole,scale(axis,dot(axis,pole))))
 return add(add(new_a,scale(axis,along)),scale(bend,math.sqrt(max(0,upper*upper-along*along))))
