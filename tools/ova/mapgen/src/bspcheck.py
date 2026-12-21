"""Read IBSP46 directly: lump validation and independent compiled collision probes."""
import struct,math,re
from collections import Counter
from collections import defaultdict

SOLID=1
PLAYERCLIP=0x10000
class Bsp:
    def __init__(self,path):
        data=path.read_bytes();self.data=data
        if len(data)<144 or data[:4]!=b'IBSP' or struct.unpack_from('<i',data,4)[0]!=46:raise ValueError('Expected IBSP version 46')
        self.lumps=[]; regions=[]
        for i in range(17):
            start,size=struct.unpack_from('<ii',data,8+i*8)
            if start<0 or size<0 or start+size>len(data):raise ValueError('Invalid BSP lump '+str(i))
            if size: regions.append((start,start+size))
            self.lumps.append(data[start:start+size])
        regions.sort()
        if any(a<144 or a%4 for a,b in regions) or any(b>c for (_,b),(c,_) in zip(regions,regions[1:])):raise ValueError("Overlapping or misaligned BSP lumps")
        for i,stride in [(1,72),(2,16),(3,36),(4,48),(7,40),(8,12),(9,8),(10,44),(11,4),(13,104),(14,49152)]:
            if len(self.lumps[i])%stride:raise ValueError('BSP lump stride error '+str(i))
        if not self.lumps[7] or len(self.lumps[16])<8:raise ValueError('Missing world model/PVS')
        self.shaders=[]
        for p in range(0,len(self.lumps[1]),72):
            b=self.lumps[1];self.shaders.append((b[p:p+64].split(b'\0')[0].decode('utf-8','replace'),*struct.unpack_from('<ii',b,p+64)))
        self.planes=[struct.unpack_from('<ffff',self.lumps[2],p) for p in range(0,len(self.lumps[2]),16)]
        side_count=len(self.lumps[9])//8
        sides=[struct.unpack_from('<ii',self.lumps[9],p) for p in range(0,len(self.lumps[9]),8)]
        self.sides=sides
        self.models=list(struct.iter_unpack("<6f4i",self.lumps[7]))
        self.allbrush=list(struct.iter_unpack("<3i",self.lumps[8]))
        world=struct.unpack_from('<6f4i',self.lumps[7],0)
        first,count=world[8],world[9];self.brushes=[];self.grid=defaultdict(list);self.large=[]
        if first<0 or count<6 or first+count>len(self.lumps[8])//12:raise ValueError('Invalid world brush range')
        for bi in range(first,first+count):
            si,ns,shader=struct.unpack_from('<iii',self.lumps[8],bi*12)
            if not 0<=shader<len(self.shaders) or si<0 or ns<4 or si+ns>side_count:raise ValueError('Invalid BSP brush')
            if not (self.shaders[shader][2] & (SOLID|PLAYERCLIP)):continue
            planes=[];lo=[-32768.0]*3;hi=[32768.0]*3
            for pi,_ in sides[si:si+ns]:
                if not 0<=pi<len(self.planes):raise ValueError('Invalid brush plane index')
                p=self.planes[pi]
                if any(not math.isfinite(v) for v in p):raise ValueError('Nonfinite plane')
                planes.append(p)
                for axis in range(3):
                    if abs(abs(p[axis])-1)<1e-5 and sum(abs(p[j]) for j in range(3) if j!=axis)<1e-5:
                        if p[axis]>0:hi[axis]=min(hi[axis],p[3])
                        else:lo[axis]=max(lo[axis],-p[3])
            index=len(self.brushes);self.brushes.append((planes,lo,hi,self.shaders[shader][0],bi))
            if (hi[0]-lo[0])*(hi[1]-lo[1])>256*256*512:self.large.append(index)
            else:
                for x in range(math.floor(lo[0]/256),math.floor(hi[0]/256)+1):
                    for y in range(math.floor(lo[1]/256),math.floor(hi[1]/256)+1):self.grid[(x,y)].append(index)
        self.entities=self.lumps[0].decode('utf-8','replace')
        self.report={'format':'IBSP46','bytes':len(data),'world_brushes':count,'solid_player_brushes':len(self.brushes),
          'world_surfaces':world[7],'lightmap_count':len(self.lumps[14])//49152,'pvs_bytes':len(self.lumps[16]),
          'ova_gameplay_verified':False,'ova_timer_verified':False,'team_assignment_verified':False}
        if self.report['lightmap_count']<1:raise ValueError('No baked lightmaps in BSP')
        lm=self.lumps[14]
        self.report['lightmap_min']=min(lm);self.report['lightmap_max']=max(lm)
        self.report['lightmap_average']=round(sum(lm)/len(lm),2)
        self.report['lightmap_white_fraction']=round(lm.count(255)/len(lm),5)
        lightmapped=0
        for p in range(0,len(self.lumps[13]),104):
            surf=struct.unpack_from('<12i12f2i',self.lumps[13],p)
            if surf[7]>=len(lm)//49152:raise ValueError("Surface references nonexistent lightmap")
            if surf[7]>=0:lightmapped+=1
        self.report['lightmapped_surfaces']=lightmapped
        if world[6]<0 or world[7]<=0 or world[6]+world[7]>len(self.lumps[13])//104:raise ValueError('Invalid world surface range')
        if lightmapped<1:raise ValueError('Lightmap data exists but no surface uses it')
        nc,nb=struct.unpack_from('<ii',self.lumps[16],0)
        if nc<=0 or nb<=0 or nc*nb+8>len(self.lumps[16]):raise ValueError('Invalid visibility data')
        self.report['pvs_clusters']=nc

    def near(self,x,y,half=16):
        ids=set(self.large)
        for i in range(math.floor((x-half)/256),math.floor((x+half)/256)+1):
            for j in range(math.floor((y-half)/256),math.floor((y+half)/256)+1):ids.update(self.grid.get((i,j),()))
        return (self.brushes[i] for i in sorted(ids))

    def blocked(self,x,y,center_z,half=(15,15,28)):
        c=(x,y,center_z)
        for planes,lo,hi,mat,index in self.near(x,y):
            if any(c[j]+half[j]<=lo[j]+1e-4 or c[j]-half[j]>=hi[j]-1e-4 for j in range(3)):continue
            if all(sum(p[j]*c[j] for j in range(3))-sum(abs(p[j])*half[j] for j in range(3))<p[3]-1e-4 for p in planes):return {'brush':index,'shader':mat}
        return None

    def support(self,x,y,ceiling_z,drop=192):
        for planes,lo,hi,mat,index in self.near(x,y,0):
            if x<lo[0] or x>hi[0] or y<lo[1] or y>hi[1]:continue
            for p in planes:
                if p[2]<0.7:continue
                z=(p[3]-p[0]*x-p[1]*y)/p[2]
                if ceiling_z-drop<=z<=ceiling_z and all(q[0]*x+q[1]*y+q[2]*z<=q[3]+0.05 for q in planes):return True
        return False

    def verify(self,scene):
        failures=[]
        for i,(x,y,z) in enumerate(scene.spawns):
            collision=self.blocked(x,y,z+4)
            if collision:failures.append({'type':'spawn_collision','index':i,'point':[x,y,z],**collision})
            if not self.support(x,y,z,128):failures.append({'type':'spawn_no_support','index':i,'point':[x,y,z]})
        for i,(x,y,z) in enumerate(scene.probe_points):
            collision=self.blocked(x,y,z+29)
            if collision:failures.append({'type':'route_collision','index':i,'point':[x,y,z],**collision})
            if not self.support(x,y,z+20,64):failures.append({'type':'route_no_support','index':i,'point':[x,y,z]})
        self.report['spawns_tested']=len(scene.spawns);self.report['route_samples_tested']=len(scene.probe_points)
        if getattr(scene,'mode',None)=='race':
            self.race_checks(scene,failures)
        self.report['collision_failures']=failures;self.report['compiled_collision_samples_pass']=not failures
        return self.report

    def entity_records(self):
        # Generated Quake entity strings use quoted key/value pairs without escapes.
        return [dict(re.findall(r'"([^"\n]*)"\s*"([^"\n]*)"',body)) for body in re.findall(r'\{([^{}]*)\}',self.entities)]

    def model_contents_at(self,model_id,xyz,mask):
        if not 0<=model_id<len(self.models):return False
        start,n=self.models[model_id][8:10]
        if start<0 or n<=0 or start+n>len(self.allbrush):return False
        for first,count,shader in self.allbrush[start:start+n]:
            if not 0<=shader<len(self.shaders) or not self.shaders[shader][2]&mask:continue
            if first<0 or count<4 or first+count>len(self.sides):continue
            ids=[i for i,_ in self.sides[first:first+count]]
            if all(0<=i<len(self.planes) and sum(a*b for a,b in zip(self.planes[i][:3],xyz))<=self.planes[i][3]+.125 for i in ids):return True
        return False

    def rocket_contact(self,xyz,normal):
        # Q3 missiles trace against CONTENTS_SOLID; impact flags belong to the
        # contacted *brush side's shader*, which can differ from the brush shader.
        for planes,lo,hi,_,bi in self.near(*xyz[:2]):
            first,count,shader=self.allbrush[bi]
            if not self.shaders[shader][2]&SOLID:continue
            ds=[sum(a*b for a,b in zip(p[:3],xyz))-p[3] for p in planes]
            if max(ds)>.75:continue
            for side,(d,p) in enumerate(zip(ds,planes)):
                if abs(d)>.75 or sum(a*b for a,b in zip(p,normal))<.985:continue
                si=self.sides[first+side][1]
                if 0<=si<len(self.shaders) and not self.shaders[si][1]&(0x04|0x10):return True
        return False

    def race_checks(self,scene,failures):
        actual=self.entity_records();used=set();summary=Counter()
        def bad(kind,**data):failures.append(dict(type=kind,**data))
        def xyz(text):
            try:
                v=tuple(float(k) for k in text.split());return v if len(v)==3 and all(map(math.isfinite,v)) else None
            except (AttributeError,ValueError):return None
        for keys,brushes in scene.entities:
            cls=keys['classname']
            if cls=='light' or (cls=='info_null' and keys.get('targetname','').startswith('ova12_lamp_')):continue  # intentional q3map2 compile-only spotlight pair
            is_trigger=cls.startswith('trigger_');ref=keys.get('target');name=keys.get('targetname')
            if not (is_trigger or cls.startswith(('target_','misc_teleporter','info_player','info_notnull','target_position')) or ref or name):continue
            center=xyz(keys.get('origin'));cs=[]
            for i,e in enumerate(actual):
                if i in used or e.get('classname','').lower()!=cls.lower() or e.get('target')!=ref or e.get('targetname')!=name:continue
                if center and (xyz(e.get('origin')) is None or math.dist(xyz(e.get('origin')),center)>1):continue
                if any(e.get(k)!=v for k,v in keys.items() if k in ('speed','wait','dmg','spawnflags','gravity','angle','count','noise')):continue
                cs.append((i,e))
            if is_trigger and brushes:
                fits=[]
                for i,e in cs:
                    mm=re.fullmatch(r'\*([1-9][0-9]*)',e.get('model',''));off=xyz(e.get('origin')) or (0,0,0)
                    if not mm:continue
                    if int(mm[1])>=len(self.models):continue
                    model=self.models[int(mm[1])]
                    bounds=tuple(min(b.bounds[0][j] for b in brushes) for j in range(3))+tuple(max(b.bounds[1][j] for b in brushes) for j in range(3))
                    if any(abs(model[j]+off[j%3]-bounds[j])>2 for j in range(6)):continue
                    # Centre and near-corner probes must remain in trigger contents.
                    ok=True
                    for brush in brushes:
                        c=tuple(sum(v[j] for v in brush.vertices)/len(brush.vertices) for j in range(3))
                        for t in [c]+[tuple(.85*v[j]+.15*c[j] for j in range(3)) for v in brush.vertices]:
                            local=tuple(t[j]-off[j] for j in range(3))
                            if not self.model_contents_at(int(mm[1]),local,0x40000000) or self.model_contents_at(int(mm[1]),local,SOLID|PLAYERCLIP):ok=False;break
                        if not ok:break
                    if ok:fits.append((i,e))
                cs=fits;summary['trigger_models']+=1
            if not cs:bad('missing_or_changed_compiled_entity',classname=cls,target=ref,targetname=name,origin=center);continue
            i,e=cs[0];used.add(i);summary['entities']+=1
            if ref and not any(a.get('targetname')==ref for a in actual):bad('unresolved_compiled_target',classname=cls,target=ref)
            if center and cls in ('misc_teleporter_dest','info_teleport_destination') and (self.blocked(*center[:2],center[2]+4) or not self.support(*center,128)):bad('unsafe_teleport_destination',point=center)
        for i,e in enumerate(actual):
            if i not in used and e.get('classname','').startswith('trigger_'):bad('unplanned_compiled_trigger',classname=e['classname'],model=e.get('model'))
        if scene.metadata.get('timing',{}).get('return_mode') in ('exit_gate','off'):
            # Detect illicit extra target listeners even if all expected triggers
            # and the usual positive entity matches still survive compilation.
            finish=[e for e in actual if e.get('targetname')=='ova_finish']
            queued=[e for e in actual if e.get('classname','').lower() in ('target_delay','target_teleporter') or e.get('delay','0') not in ('0','0.0','')]
            source_finish=[e for e,_ in scene.entities if e.get('targetname')=='ova_finish']
            if len(source_finish)!=1 or len(finish)!=1 or finish[0].get('classname','').lower()!=source_finish[0].get('classname','').lower() or queued:
                bad('unsafe_compiled_delayed_finish',listeners=len(finish),queued=len(queued))
            count=scene.metadata['timing'].get('checkpoint_count',0)
            if count:
                expected=[f'ova_cp_{i:02}' for i in range(1,count+1)]
                ordered=[e.get('targetname') for e in actual if e.get('classname')=='target_checkpoint']
                if ordered!=expected or len(finish)!=1 or finish[0].get('ova_orderedCheckpoints')!=str(count):
                    bad('wrong_compiled_ordered_checkpoints',expected=expected,actual=ordered)
            exits=[e for e in actual if e.get('classname')=='trigger_teleport' and e.get('target')=='ova_finish_exit_spawn']
            if len(exits)!=int(scene.metadata['timing']['return_mode']=='exit_gate'):bad('wrong_compiled_finish_exit_count',actual=len(exits))
            summary['finish_exit_touch_gates']=len(exits);summary['queued_returns']=len(queued)
        self.race_device_checks(scene,actual,failures,summary)
        if any('visual' in r for r in scene.metadata.get('race_devices',[])):
            from race_pad_geometry import audit_compiled_pads
            audit_compiled_pads(self,scene,failures)
        if scene.metadata.get('scenery_bays'):
            from race_scenery import verify_scenery_bsp
            verify_scenery_bsp(self,scene,failures,summary)
        if scene.metadata.get('radar'):self.radar_panel_checks(scene,failures,summary)
        self.race_geometry_checks(scene,failures,summary)
        self.race_weapon_checks(scene,failures,summary)
        for link in scene.metadata.get('reboost_chain',{}).get('transitions',[]):
            for x,y,z in link['ground_samples']:
                summary['chain_ground_samples']+=1
                if self.blocked(x,y,z+28.2) or not all(self.support(x+dx,y+dy,z+.75,1.5)
                    for dx,dy in [(0,0),(-14.9,-14.9),(-14.9,14.9),(14.9,-14.9),(14.9,14.9)]):
                    bad('compiled_reboost_connection',from_leg=link['from_leg'],to_leg=link['to_leg'],point=[x,y,z]);break
        self.report['race_bsp_probes']=dict(summary)

    def radar_panel_checks(self,scene,failures,summary):
        # These signs are NONSOLID draw surfaces: collision traces alone cannot
        # prove that a panel actually survived compilation behind the digits.
        mat='textures/'+scene.prefix+'/radar_panel';tris=[];model=self.models[0]
        for j in range(model[6],model[6]+model[7]):
            si,_,typ,v0,nv,i0,ni=struct.unpack_from('<7i',self.lumps[13],j*104)
            if not 0<=si<len(self.shaders) or self.shaders[si][0]!=mat or typ not in (1,3):continue
            if min(v0,nv,i0,ni)<0 or v0+nv>len(self.lumps[10])//44 or i0+ni>len(self.lumps[11])//4 or ni%3:
                failures.append(dict(type='invalid_radar_drawmesh_range'));continue
            for k in range(i0,i0+ni,3):
                ids=struct.unpack_from('<3i',self.lumps[11],k*4)
                if any(i<0 or i>=nv for i in ids):failures.append(dict(type='invalid_radar_vertex'));continue
                tris.append(tuple(struct.unpack_from('<3f',self.lumps[10],(v0+i)*44) for i in ids))
        def sub(a,b):return [x-y for x,y in zip(a,b)]
        def dot(a,b):return sum(x*y for x,y in zip(a,b))
        def cross(a,b):return (a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0])
        def backed(q,n,tri):
            a,b,c=tri;u=sub(b,a);v=sub(c,a);flat=cross(u,v);den=dot(flat,n)
            if abs(den)<1e-6:return False
            t=dot(flat,sub(q,a))/den
            if not .15<=t<=5.5:return False
            w=[x-t*y-z for x,y,z in zip(q,n,a)];uv=dot(u,v);uu=dot(u,u);vv=dot(v,v);wu=dot(w,u);wv=dot(w,v);det=uu*vv-uv*uv
            if abs(det)<1e-8:return False
            x=(vv*wu-uv*wv)/det;y=(uu*wv-uv*wu)/det
            return min(x,y)>=-.001 and x+y<=1.001
        for rec in scene.metadata.get('radar',[]):
            p=rec['board'];r=rec['right'];n=(r[1],-r[0],0);h=rec['digit_height'];g=rec['gate']
            for sx,sz in [(0,0),(-1,-1),(-1,1),(1,-1),(1,1)]:
                q=(p[0]+r[0]*sx*1.35*h,p[1]+r[1]*sx*1.35*h,p[2]+sz*.5*h)
                summary['radar_world_panel_samples']+=1
                if not any(backed(q,n,tr) for tr in tris):failures.append(dict(type='compiled_radar_digits_have_no_glass',id=rec['id'],point=q));break
            # Clear line through world solids; static non-solid digits/glass do not block it.
            summary['radar_sightlines']+=1
            if self.shot((g[0],g[1],g[2]+50),p) is not None:failures.append(dict(type='compiled_radar_board_occluded',id=rec['id']))
            
    def race_device_checks(self,scene,actual,failures,summary):
        def bad(kind,d,**data):failures.append(dict(type=kind,id=d['id'],**data))
        def lands(p):return all(self.support(p[0]+dx,p[1]+dy,p[2]+1,2) for dx in (-14.9,14.9) for dy in (-14.9,14.9))
        for d in scene.metadata.get('race_devices',[]):
            if d['kind']=='teleport':
                a=math.radians(d['yaw']);p=d['destination_foot']
                for s in range(0,81,8):
                    q=(p[0]+s*math.cos(a),p[1]+s*math.sin(a),p[2]);summary['teleport_exit_samples']+=1
                    if not lands(q) or self.blocked(q[0],q[1],q[2]+28.1):bad('teleport_exit_blocked_or_unsupported',d,point=q);break
                continue
            tr=[e for e in actual if e.get('classname')=='trigger_push' and e.get('target')==d['target']];ap=[e for e in actual if e.get('targetname')==d['target']]
            if len(tr)!=1 or len(ap)!=1:bad('ambiguous_push_target',d);continue
            m=re.fullmatch(r'\*([1-9]\d*)',tr[0].get('model',''));p=ap[0].get('origin','').split()
            if not m or int(m[1])>=len(self.models) or len(p)!=3:bad('invalid_push_model_or_target',d);continue
            p=tuple(float(k) for k in p);mdl=self.models[int(m[1])];off=tuple(float(k) for k in tr[0].get('origin','0 0 0').split());c=tuple((mdl[i]+mdl[3+i])/2+off[i] for i in range(3));g=d['gravity'];h=p[2]-c[2]
            if h<=0:bad('nonpositive_push_rise',d);continue
            ta=math.sqrt(2*h/g);v=((p[0]-c[0])/ta,(p[1]-c[1])/ta,g*ta);z=d['landing_foot'][2]
            for start in [d['launch_foot']]+list(d['launch_variants']):
                disc=v[2]**2-2*g*(z-start[2]);summary['pad_arcs']+=1
                if disc<=0:bad('pad_cannot_reach_landing_height',d);break
                end=(v[2]+math.sqrt(disc))/g
                collider=self.arc_obstruction(start,v,g,end)
                if collider is not None:bad('compiled_pad_arc_blocked',d,brush=collider);break
                n=max(2,math.ceil(end*max(80,math.hypot(*v[:2])/12,abs(v[2])/12,math.sqrt(disc)/12)));hit=False
                for j in range(n+1):
                    t=end*j/n;q=tuple(start[k]+v[k]*t-(g*t*t/2 if k==2 else 0) for k in range(3));summary['pad_air_samples']+=1
                    if self.blocked(q[0],q[1],q[2]+28.1):bad('compiled_pad_arc_blocked',d,point=q);hit=True;break
                if hit:break
                if not lands(q):bad('compiled_pad_landing_no_support',d,point=q);break
                if start==d['launch_foot'] and math.dist(q,d['landing_foot'])>4:bad('compiled_pad_misses_landing',d,point=q);break

    def race_geometry_checks(self,scene,failures,summary):
        # Gaps are sampled inside the authored air space, not all the way down
        # to the sealing hull. Lava and rocket contacts use actual shader flags.
        for brush in scene.brushes:
            if any(f.material=='lava' for f in brush.faces):
                c=tuple(sum(v[j] for v in brush.vertices)/len(brush.vertices) for j in range(3));summary['lava_contents']+=1
                if not self.model_contents_at(0,c,0x8):failures.append(dict(type='missing_compiled_lava_contents',point=c))
        from geometry import Spatial
        spatial=Spatial(scene.brushes)
        for brush in scene.brushes:
            if not brush.solid:continue
            for face in brush.faces:
                if face.material!='impact':continue
                xyz=tuple(sum(brush.vertices[i][j] for i in face.ids)/len(face.ids) for j in range(3));n=face.normal
                q=tuple(xyz[i]+n[i]*2 for i in range(3))
                if spatial.blocked(q,(.1,.1,.1)):continue  # internal/back face
                summary['rocket_contact_faces']+=1
                if not self.rocket_contact(xyz,n):failures.append(dict(type='compiled_rocket_face_noimpact_or_missing',point=xyz,normal=n))
        for cp in scene.metadata.get('challenge_checks',[]):
            typ=cp['kind'];pt=tuple(cp['point']);x,y,z=pt;summary['challenge_'+typ]+=1;ok=True
            if typ=='void':
                # Continuous WORLD solid/playerclip intersection at the declared
                # witness x/y: unlike stepped samples, catches a one-unit shelf.
                floor=z-float(cp['depth']);ok=floor<z
                for planes,lo,hi,mat,bi in self.near(x,y,0):
                    low,high=floor,z+1
                    if x<lo[0]-.02 or x>hi[0]+.02 or y<lo[1]-.02 or y>hi[1]+.02:continue
                    for a,b,c,d in planes:
                        rhs=d-a*x-b*y
                        if abs(c)<1e-8:
                            if rhs<-.02:low,high=1,0;break
                        elif c>0:high=min(high,rhs/c)
                        else:low=max(low,rhs/c)
                    if low<=high+.005:ok=False;break
            elif typ=='floor':ok=self.support(x,y,z+.75,1.5) and self.blocked(x,y,z+28.25) is None
            elif typ=='hull':ok=self.blocked(x,y,z+28.25) is None
            elif typ=='shot' or (typ=='impact' and 'origin' in cp and 'end' in cp):
                hit=self.shot(cp['origin'],cp['end']);ok=bool(hit and math.dist(hit[0],pt)<=1 and not hit[1][1]&(4|16) and hit[1][0].rsplit('/',1)[-1]==cp['material'] and ('normal' not in cp or self.rocket_contact(pt,cp['normal'])))
            elif typ in ('impact','rocket'):ok=self.rocket_contact(pt,cp['normal'])
            else:ok=False
            if not ok:failures.append(dict(type='compiled_challenge_'+typ,point=pt,chapter=cp.get('chapter')))

    def shot(self,origin,end):
        delta=tuple(b-a for a,b in zip(origin,end));nearest=None
        for planes,lo,hi,_,bi in self.brushes:
            if any(max(a,b)<l-.05 or min(a,b)>h+.05 for a,b,l,h in zip(origin,end,lo,hi)):continue
            first,_,sh=self.allbrush[bi]
            if not self.shaders[sh][2]&SOLID:continue
            left,right,side=0.,1.,None
            for j,(a,b,c,d) in enumerate(planes):
                n=(a,b,c);s=sum(x*y for x,y in zip(n,origin))-d;v=sum(x*y for x,y in zip(n,delta))
                if abs(v)<1e-9:
                    if s>.005:left,right=1,0;break
                elif v<0:
                    if -s/v>left:left,side=-s/v,j
                else:right=min(right,-s/v)
                if left>right:break
            if left>right or (nearest and left>=nearest[0]):continue
            si=self.sides[first+side][1] if side is not None else -1
            nearest=(left,self.shaders[si] if 0<=si<len(self.shaders) else ('',0x10,0))
        if nearest:return tuple(a+b*nearest[0] for a,b in zip(origin,delta)),nearest[1]

    def arc_obstruction(self,start,v,g,duration):
        # A convex brush is inside only when ALL expanded plane inequalities hold
        # at once. Split time where any quadratic changes sign. No sampling gate.
        x,y,z=start;ex=x+v[0]*duration;ey=y+v[1]*duration;ez=z+v[2]*duration-.5*g*duration**2;t=max(0,min(duration,v[2]/g));peak=z+v[2]*t-.5*g*t*t
        mins=(min(x,ex)-15,min(y,ey)-15,min(z,ez));maxs=(max(x,ex)+15,max(y,ey)+15,peak+56)
        ids=set(self.large)
        for i in range(math.floor(mins[0]/256),math.floor(maxs[0]/256)+1):
            for j in range(math.floor(mins[1]/256),math.floor(maxs[1]/256)+1):ids.update(self.grid.get((i,j),()))
        for idx in ids:
            planes,lo,hi,_,bi=self.brushes[idx]
            if any(hi[j]<=mins[j]+.015 or lo[j]>=maxs[j]-.015 for j in range(3)):continue
            cuts={0.,duration};polys=[]
            for a,b,c,d in planes:
                A=-g*c/2;B=a*v[0]+b*v[1]+c*v[2];C=a*x+b*y+c*(z+28)-d-15*(abs(a)+abs(b))-28*abs(c)+.015;polys.append((A,B,C))
                if abs(A)<1e-12:roots=[] if abs(B)<1e-12 else [-C/B]
                else:
                    det=B*B-4*A*C;roots=[] if det<0 else [(-B-math.sqrt(det))/(2*A),(-B+math.sqrt(det))/(2*A)]
                cuts.update(r for r in roots if 0<r<duration)
            cuts=sorted(cuts)
            for l,r in zip(cuts,cuts[1:]):
                u=(l+r)*.5
                if all((A*u+B)*u+C<0 for A,B,C in polys):return bi
        return None

    def race_weapon_checks(self,scene,failures,summary):
        for d in scene.metadata.get('weapon_lines',[]):
            f,s=d['forward'],d['side'];a,b=d['launch_edge'],d['landing_edge'];g=d['gravity']
            def foot(p):return all(self.support(p[0]+i,p[1]+j,p[2]+.75,1.5) for i in (-14.9,14.9) for j in (-14.9,14.9))
            for edge,sg in [(a,-1),(b,1)]:
                state=[self.support(edge[0]+sg*k*f[0],edge[1]+sg*k*f[1],edge[2]+.75,1.5) for k in (2,-2)]
                if state!=[True,False]:failures.append(dict(type='weapon_gap_edge_mismatch',id=d['id'],point=edge))
            for u in d['usable_landing_depth_u']:
                for w in d['usable_landing_side_u']:
                    pt=(b[0]+u*f[0]+w*s[0],b[1]+u*f[1]+w*s[1],b[2]);summary['landing_corners']+=1
                    if not foot(pt):failures.append(dict(type='weapon_landing_domain_unsupported',id=d['id'],point=pt))
            for variant in d['variants']:
                p=variant['launch_foot'];q=variant['landing_foot'];v=variant['velocity'];t=variant['flight_seconds'];summary['weapon_compiled_arcs']+=1
                if not foot(p) or not foot(q):failures.append(dict(type='weapon_endpoint_unsupported',id=d['id'],variant=variant['label']))
                bi=self.arc_obstruction(p,v,g,t)
                if bi is not None:failures.append(dict(type='weapon_flight_obstructed',id=d['id'],variant=variant['label'],brush=bi))


