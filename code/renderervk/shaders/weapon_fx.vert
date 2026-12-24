#version 450
// SPDX-License-Identifier: GPL-2.0-or-later
layout(push_constant) uniform Weapon {
    vec4 startRadius, endType, tint, lensDepth, clock, right, forward, up;
} fx;
layout(location=0) out vec2 uv;
layout(location=1) flat out vec4 particle;
layout(location=2) out float eyeZ;
layout(location=3) flat out float seed;

float hash(uint i) {
    i=i*747796405u+2891336453u;
    i=((i>>((i>>28u)+4u))^i)*277803737u;
    return float((i>>22u)^i)*(1./4294967296.);
}
vec3 view(vec3 d) { return vec3(dot(d,fx.right.xyz),dot(d,fx.up.xyz),dot(d,fx.forward.xyz)); }
vec3 random3(uint i) { return 2.*vec3(hash(i),hash(i+79u),hash(i+143u))-1.; }
vec3 animated(uint i,float t) {
    // 1024 knots per 65.536 seconds, continuous at the clock wrap.
    uint k=uint(t);
    return mix(random3(i+((k&1023u)*173u)),random3(i+(((k+1u)&1023u)*173u)),smoothstep(0.,1.,fract(t)));
}
vec3 node(int i,vec3 origin,vec3 path,float width,float t) {
    float u=float(i)/24.;
    float envelope=4.*u*(1.-u);
    vec3 arc=animated(uint(i),t)*.45+animated(uint(i/4+60),t)*.36;
    if(fx.clock.y==6.) arc*=.105;
    return origin+path*u+view(arc)*(envelope*width);
}
void main() {
    int i=gl_InstanceIndex;
    uv=vec2(gl_VertexIndex&1,gl_VertexIndex>>1)*2.-1.;
    vec3 p=fx.startRadius.xyz;
    float w=fx.startRadius.w,age=fx.clock.x;
    uint id=uint(i)+uint(abs(fx.clock.y))*37u;
    seed=hash(id+591u);
    if(fx.endType.w<2.) {
        bool gl=fx.endType.w>.5;
        float size=w;
        int type=0;
        if(i==0) {
            // Expanding thermal front.
            size*=1.15;
            if(age>.49) size=0.;
        } else {
            vec3 direction=random3(id);
            float travel=1.-exp(-6.*age);
            float buoyancy=age*(gl?.43:.97);
            if(i<=7) {
                type=1;
                direction*=gl?vec3(.78,.78,.30):vec3(.54,.54,.49);
                size*=mix(.32,.65,seed)*(.83+.4*age);
            } else if(i<=14) {
                type=2;
                direction*=gl?vec3(.69,.69,.35):vec3(.49,.49,.63);
                if(i==8) direction*=.12;
                size*=mix(.34,.64,seed)*(1.-smoothstep(.17,gl?.57:.72,age));
                // Keep the hot base attached while the soot rises.
                buoyancy*=gl?.73:(i==8?0.:.38);
            } else {
                type=3;
                direction.z=abs(direction.z)+.2;
                direction*=gl?1.18:.94;
                buoyancy=-age*age*2.8;
                size*=.022+.016*seed;
                if(age>.72) size=0.;
            }
            p+=w*view(direction*travel+vec3(0.,0.,buoyancy));
        }
        particle=vec4(float(type),size,age,1.);
        p.xy+=uv*size;
        if(size<.001 || p.z<=fx.clock.w) p.z=-1.;
    } else if(fx.endType.w>4.5) {
        particle=vec4(fx.endType.w>5.5?10.:9.,w,age,1.);
        p.xy+=uv*w;
        if(p.z<=fx.clock.w) p.z=-1.;
    } else if(fx.endType.w>3.5) {
        // The nozzle is attached to the interpolated projectile, even on
        // predicted frames. Turbulence increases towards the free end.
        float u=float(i)/7.;
        vec3 tail=fx.endType.xyz-p;
        p+=tail*(2.18*u)+view(animated(uint(i+200),age*15.625))*w*(.03+.20*u);
        w*=mix(.57,.18,u);
        particle=vec4(8.,w,u,1.);
        p.xy+=uv*w;
        if(p.z<=fx.clock.w) p.z=-1.;
    } else {
        float time=age*15.625;
        vec3 path=fx.endType.xyz-p;
        float width=w*(fx.endType.w<2.5?.53:.68);
        int type=4;
        float gain=1.;
        vec3 a,b;
        if(i<24) {
            a=node(i,p,path,width,time);
            b=node(i+1,p,path,width,time);
        } else if(i<44) {
            type=5;
            int branch=(i-24)/5, k=(i-24)%5;
            int start=4+branch*5;
            vec3 anchor=node(start,p,path,width,time);
            vec3 dir=animated(uint(300+branch),time);
            vec3 tip=fx.clock.y==6.?path*.038+view(dir)*width*1.14:path*.076+view(dir)*width*2.6;
            float t=float(k)*.2;
            a=anchor+t*tip+view(animated(uint(i),time))*width*t*.5;
            b=anchor+(t+.2)*tip+view(animated(uint(i+1),time))*width*(t+.2)*.5;
            gain=(1.-t*.85)*smoothstep(.18,.84,length(dir));
            width*=fx.clock.y==6.?.32:.38;
            if(fx.clock.y==6.) gain*=.72*smoothstep(.46,.88,length(dir));
        } else if(i<50) {
            type=7;
            int arc=(i-44)/2;
            vec3 spark=animated(uint(arc+500),time);
            vec3 end=fx.endType.xyz;
            vec3 tip=end+view(spark)*w*1.95;
            tip.z=min(end.z,tip.z);
            vec3 mid=mix(end,tip,.53)+view(animated(uint(arc+550),time))*w*.36;
            a=(i&1)==0?end:mid;
            b=(i&1)==0?mid:tip;
            width*=.29;
            gain=(i&1)==0?.83:.48;
        } else {
            type=6;
            a=b=fx.endType.xyz;
            width=w*3.6;
        }
        float nearZ=max(.5,fx.clock.w);
        if(max(a.z,b.z)<=nearZ) { gl_Position=vec4(2.,2.,2.,1.);return; }
        if(a.z<nearZ) a=mix(a,b,(nearZ-a.z)/(b.z-a.z));
        if(b.z<nearZ) b=mix(b,a,(nearZ-b.z)/(a.z-b.z));
        vec2 tangent=b.xy/b.z-a.xy/a.z;
        tangent=dot(tangent,tangent)>1e-12?normalize(tangent):vec2(1.,0.);
        vec2 normal=vec2(-tangent.y,tangent.x);
        float len=length(b.xy/b.z-a.xy/a.z)*min(a.z,b.z);
        if(type==4) gain*=mix(.48,1.,smoothstep(.25,2.,len/width));
        float pad=type==6?width:min(width*.31,len*.45);
        p=uv.x>0.?b:a;
        p.xy+=normal*(uv.y*width)+tangent*(uv.x*pad);
        particle=vec4(float(type),width,max(.001,pad/max(.001,.5*len+pad)),gain);
    }
    eyeZ=p.z;
    gl_Position=vec4(p.xy*fx.lensDepth.xy*vec2(1.,-1.),.5*p.z,p.z);
}
