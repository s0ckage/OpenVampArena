# SPDX-License-Identifier: GPL-2.0-or-later
"""Recover offline articulated MD3 bindings from original motion samples.

Pure Python: the optional local QL preparer needs no Blender or numerical
runtime. Recovered rig/weight data belongs in the private source-keyed cache,
never in distributable authoring definitions.
"""
import math


def add(a,b):return tuple(x+y for x,y in zip(a,b))
def sub(a,b):return tuple(x-y for x,y in zip(a,b))
def scale(a,s):return tuple(x*s for x in a)
def dot(a,b):return sum(x*y for x,y in zip(a,b))
def cross(a,b):return (a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0])
def length(a):return math.sqrt(dot(a,a))
def unit(a):
 n=length(a)
 if n<1e-8:raise ValueError("Degenerate bind vector")
 return scale(a,1/n)
def mv(m,v):return tuple(dot(row,v) for row in m)
def transpose(m):return tuple(zip(*m))
def mm(a,b):return tuple(tuple(dot(row,col) for col in zip(*b)) for row in a)

def basis(points):
 a,b,c=points;u=unit(sub(b,a));normal=unit(cross(u,sub(c,a)));v=cross(normal,u)
 return transpose((u,v,normal))

def triangle_transform(rest,target):
 rotation=mm(basis(target),transpose(basis(rest)))
 return rotation,sub(target[0],mv(rotation,rest[0]))

def transform_error(a,b):
 return sum((a[0][i][j]-b[0][i][j])**2 for i in range(3) for j in range(3))+.01*sum((x-y)**2 for x,y in zip(a[1],b[1]))

def _observations(rest,samples):
 if not rest or not samples or len(rest)>8192 or len(samples)>256:
  raise ValueError("Source binding exceeds observation budget")
 if any(set(frame)!=set(rest) for frame in samples):
  raise ValueError("Inconsistent source vertex indices")
 if any(len(point)!=3 or not all(math.isfinite(v) for v in point)
        for frame in (rest,*samples) for point in frame.values()):
  raise ValueError("Invalid source binding coordinate")


def rigid_groups(rest,samples,triangles,edge_tolerance=.06,motion_tolerance=.10):
 """Find shape-preserving source triangles and group their observed motion.

 Large, nondegenerate triangles seed the groups first. Every accepted group
 is checked against its members; nonrigid joint-boundary triangles are left
 for smooth weight propagation, rather than forcibly treated as rigid shells.
 """
 _observations(rest,samples)
 if not (0<edge_tolerance<=1 and 0<motion_tolerance<=1):raise ValueError("Invalid fit tolerance")
 candidates=[]
 for face in triangles:
  if len(face)!=3 or len(set(face))!=3 or any(i not in rest for i in face):raise ValueError("Invalid source triangle")
  points=[rest[i] for i in face];area=length(cross(sub(points[1],points[0]),sub(points[2],points[0])))
  if area<.15:continue
  edges=[length(sub(points[a],points[b])) for a,b in ((0,1),(1,2),(2,0))]
  if min(edges)<.5:continue
  transforms=[];worst=0.
  for frame in samples:
   target=[frame[i] for i in face]
   worst=max(worst,max(abs(length(sub(target[a],target[b]))-d) for (a,b),d in zip(((0,1),(1,2),(2,0)),edges)))
   if worst>edge_tolerance:break
   try:transforms.append(triangle_transform(points,target))
   except ValueError:break
  if len(transforms)==len(samples):candidates.append((area,face,transforms,worst))
 groups=[]
 for area,face,transforms,error in sorted(candidates,reverse=True):
  best=None;distance=math.inf
  for index,group in enumerate(groups):
   value=sum(transform_error(a,b) for a,b in zip(transforms,group["transforms"]))/len(samples)
   if value<distance:best=index;distance=value
  if best is None or distance>motion_tolerance**2:
   groups.append({"vertices":set(face),"transforms":transforms,"area":area,"max_source_edge_error":error})
  else:
   groups[best]["vertices"].update(face);groups[best]["max_source_edge_error"]=max(groups[best]["max_source_edge_error"],error)
 return groups

def solve_pivot(parent,child,prior):
 """Least-squares common pivot, retaining prior only in unobserved axes."""
 if len(parent)!=len(child) or not 3<=len(parent)<=256:raise ValueError("Missing pivot observations")
 if len(prior)!=3 or not all(math.isfinite(v) for v in prior):raise ValueError("Invalid pivot prior")
 for rotation,translation in (*parent,*child):
  if len(rotation)!=3 or any(len(row)!=3 for row in rotation) or len(translation)!=3 or not all(math.isfinite(v) for row in rotation for v in row) or not all(math.isfinite(v) for v in translation):raise ValueError("Invalid observed transform")
 rows=[];values=[]
 for (pr,pt),(cr,ct) in zip(parent,child):
  for i in range(3):rows.append(tuple(pr[i][j]-cr[i][j] for j in range(3)));values.append(ct[i]-pt[i])
 normal=[[sum(row[i]*row[j] for row in rows) for j in range(3)] for i in range(3)]
 rhs=[sum(row[i]*(value-dot(row,prior)) for row,value in zip(rows,values)) for i in range(3)]
 probe=[row[:] for row in normal];rank=0;largest=max(abs(x) for row in probe for x in row)
 for col in range(3):
  pivot=max(range(rank,3),key=lambda r:abs(probe[r][col]))
  if abs(probe[pivot][col])<max(1e-9,largest*1e-5):continue
  probe[rank],probe[pivot]=probe[pivot],probe[rank];divisor=probe[rank][col]
  for i in range(rank+1,3):
   factor=probe[i][col]/divisor
   for j in range(col,3):probe[i][j]-=factor*probe[rank][j]
  rank+=1
 regularization=max(1e-8,largest*1e-7)
 augmented=[row[:]+[rhs[i]] for i,row in enumerate(normal)]
 for i in range(3):augmented[i][i]+=regularization
 for col in range(3):
  pivot=max(range(col,3),key=lambda i:abs(augmented[i][col]));augmented[col],augmented[pivot]=augmented[pivot],augmented[col]
  divisor=augmented[col][col]
  for j in range(col,4):augmented[col][j]/=divisor
  for i in range(3):
   if i==col:continue
   factor=augmented[i][col]
   for j in range(col,4):augmented[i][j]-=factor*augmented[col][j]
 result=add(prior,tuple(augmented[i][3] for i in range(3)))
 residual=math.sqrt(sum((dot(row,result)-value)**2 for row,value in zip(rows,values))/len(rows))
 return result,residual,rank


def fit_skin_weights(rest,samples,groups):
 """Fit nonnegative two-bone source weights to observed MD3 trajectories.

 This uses original movement, not proximity to another limb. Joint seams can
 share weights, while rigid original armour remains rigid. Source fitting
 residuals are returned so an unsupported source cannot silently pass.
 """
 _observations(rest,samples)
 if not 1<=len(groups)<=64 or any(len(g["transforms"])!=len(samples) for g in groups):raise ValueError("Invalid skin observations")
 transforms=[group["transforms"] for group in groups];result={};errors={}
 for index,point in rest.items():
  targets=[sample[index] for sample in samples]
  predictions=[[add(mv(rotation,point),translation) for rotation,translation in rows] for rows in transforms]
  best=math.inf;weights=None
  for a in range(len(groups)):
   for b in range(a,len(groups)):
    delta=[sub(x,y) for x,y in zip(predictions[a],predictions[b])];denominator=sum(dot(d,d) for d in delta)
    weight=max(0.,min(1.,sum(dot(sub(t,p),d) for t,p,d in zip(targets,predictions[b],delta))/denominator)) if denominator>1e-12 else 1.
    error=sum(dot(v,v) for v in (sub(t,add(p,scale(d,weight))) for t,p,d in zip(targets,predictions[b],delta)))/len(samples)
    if error<best:
     best=error;weights={a:weight,b:1-weight} if a!=b else {a:1.}
  result[index]={bone:weight for bone,weight in weights.items() if weight>1e-6};errors[index]=math.sqrt(best)
 return result,errors


def propagate_skin_weights(points,triangles,anchors,*,prior=None,iterations=240):
 """Keep proven rigid regions fixed; diffuse only their actual mesh seams.

 Spatial proximity to another limb never creates an edge. Every connected
 component needs an observed anchor; unsupported islands fail explicitly.
 """
 _observations(points,[points])
 if not 1<=iterations<=1000 or not anchors:raise ValueError("Missing or unbounded skin anchors")
 adjacency={i:set() for i in points}
 for face in triangles:
  if len(face)!=3 or len(set(face))!=3 or any(i not in points for i in face):raise ValueError("Invalid source triangle")
  for index in face:adjacency[index].update(other for other in face if other!=index)
 bones={bone for row in anchors.values() for bone in row}
 if not 1<=len(bones)<=64 or any(i not in points for i in anchors):raise ValueError("Invalid anchor indices")
 def normalized(row):
  if not row or any(b not in bones or not math.isfinite(w) or w<0 for b,w in row.items()):raise ValueError("Invalid skin weights")
  mass=sum(row.values())
  if not math.isfinite(mass) or mass<=0:raise ValueError("Invalid total skin weight")
  return {b:w/mass for b,w in row.items() if w>0}
 weights={i:normalized(row) for i,row in anchors.items()};pending=set(points)
 while pending:
  component={pending.pop()};queue=list(component)
  while queue:
   for other in adjacency[queue.pop()]&pending:pending.remove(other);component.add(other);queue.append(other)
  seeds=component&anchors.keys()
  if not seeds:raise ValueError("Unobserved disconnected mesh component")
  fallback={b:sum(weights[i].get(b,0) for i in seeds)/len(seeds) for b in bones};fallback=normalized(fallback)
  for index in component-seeds:weights[index]=normalized(prior[index]) if prior and index in prior else fallback.copy()
 fixed={i:normalized(row) for i,row in anchors.items()};unknown=points.keys()-fixed.keys()
 edges={i:[(j,1/max(length(sub(points[i],points[j])),.1)) for j in sorted(adjacency[i])] for i in unknown}
 for step in range(iterations):
  changed={};delta=0.
  for index,neighbors in edges.items():
   row={};mass=0.
   for other,weight in neighbors:
    mass+=weight
    for bone,w in weights[other].items():row[bone]=row.get(bone,0)+weight*w
   row=normalized({b:w/mass for b,w in row.items()});delta=max(delta,max(abs(row.get(b,0)-weights[index].get(b,0)) for b in bones));changed[index]=row
  weights.update(changed)
  if delta<1e-9:break
 return weights,{"iterations":step+1,"last_weight_delta":delta,"anchored_vertices":len(fixed),"seam_vertices":len(unknown)}


def rigid_component_bindings(points,triangles,groups,bones):
 """Preserve fully observed rigid shells before anatomical seam reweighting.

 A limb-axis split must not attach half a shoulder plate to a forearm.
 Only complete topological components covered by one observed source group
 are bound rigidly. Unobserved skin seams remain for the regular weight fit.
 """
 _observations(points,[points])
 if len(groups)!=len(bones) or not 1<=len(groups)<=64 or any(not isinstance(b,str) or not b for b in bones):raise ValueError("Invalid source shell groups")
 sets=[set(group) for group in groups]
 if any(not group<=points.keys() for group in sets):raise ValueError("Invalid source shell vertices")
 adjacency={i:set() for i in points}
 for face in triangles:
  if len(face)!=3 or len(set(face))!=3 or any(i not in points for i in face):raise ValueError("Invalid source triangle")
  for index in face:adjacency[index].update(other for other in face if other!=index)
 pending=set(points);bindings={};shells=[]
 while pending:
  component={pending.pop()};queue=list(component)
  while queue:
   for other in adjacency[queue.pop()]&pending:pending.remove(other);component.add(other);queue.append(other)
  if len(component)<3:continue
  matches={bone for group,bone in zip(sets,bones) if component<=group}
  if len(matches)>1:raise ValueError("Ambiguous anatomical source shell")
  if matches:
   bone=matches.pop()
   bindings.update({i:{bone:1.} for i in component})
   shells.append({"vertices":sorted(component),"bone":bone})
 return bindings,shells


def trusted_rigid_anchors(weights,errors,*,dominance=.99,tolerance=.06):
 """Preserve measured, anatomically mapped rigid trajectories at thin faces.

 A triangle-size cutoff must not turn an observed rigid armour vertex into
 an unconstrained joint seam. Ambiguous or inaccurate fits remain unanchored.
 """
 if set(weights)!=set(errors) or not .5<dominance<=1 or not 0<tolerance<=1:raise ValueError("Invalid rigid confidence inputs")
 result={}
 for i,row in weights.items():
  if not row or any(not math.isfinite(w) or w<0 for w in row.values()) or abs(sum(row.values())-1)>1e-4 or not math.isfinite(errors[i]) or errors[i]<0:raise ValueError("Invalid fitted rigid confidence")
  bone,weight=max(row.items(),key=lambda pair:pair[1])
  if weight>dominance and errors[i]<tolerance:result[i]={bone:1.}
 return result
