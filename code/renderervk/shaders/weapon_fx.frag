#version 450
// SPDX-License-Identifier: GPL-2.0-or-later
layout(push_constant) uniform Weapon {
    vec4 startRadius, endType, tint, lensDepth, clock, right, forward, up;
} fx;
layout(set=0,binding=0) uniform sampler2D sceneColor;
layout(set=1,binding=0) uniform sampler2D sceneDepth;
layout(location=0) in vec2 uv;
layout(location=1) flat in vec4 particle;
layout(location=2) in float eyeZ;
layout(location=3) flat in float seed;
layout(location=0) out vec4 result;
float depthAt(vec2 st) {
    return abs(fx.lensDepth.w)/max(.000001,abs(textureLod(sceneDepth,st,0.).r+fx.lensDepth.z));
}
float noise(vec2 p) {
    vec2 f=fract(p);
    f=f*f*(3.-2.*f);
    // Adjacent cells must agree bit for bit at a shared lattice point.
    // A float hash with fract amplifies even one rounding error into a seam.
    uvec2 cell=uvec2(ivec2(floor(p)));
    uvec4 bits=cell.x+cell.y*157u+uvec4(0u,1u,157u,158u);
    bits*=0x9e3779b9u;
    bits=(bits^(bits>>16u))*0x85ebca6bu;
    vec4 v=vec4(bits>>8u)*(1./16777216.);
    return mix(mix(v.x,v.y,f.x),mix(v.z,v.w,f.x),f.y);
}
void main() {
    vec2 texel=1./vec2(textureSize(sceneDepth,0));
    vec2 st=gl_FragCoord.xy*texel;
    float z=depthAt(st);
    int type=int(particle.x);
    float w=particle.y;
    float opacity=clamp(fx.tint.a,0.,1.);
    float rr=dot(uv,uv);
    if(type==10) {
        if(rr>=1. || z<32.) discard;
        float shell=sqrt(1.-rr);
        float depth=smoothstep(0.,max(.5,w*.88),z-eyeZ+w*shell);
        float age=particle.z;
        vec2 q=uv*(1.6+age)+seed*42.+vec2(.44,-1.9)*age;
        float flow=noise(q+vec2(shell,.32*shell));
        float detail=noise(q*2.65+flow*1.35);
        float density=(.29+.68*flow+.3*detail)*shell*(1.-rr);
        float alpha=opacity*density*depth;
        vec3 colour=mix(fx.tint.rgb,vec3(.32,.31,.30),smoothstep(0.,.5,age));
        colour*=.78+.26*shell+.16*uv.y;
        result=vec4(colour*alpha,alpha);
        return;
    }
    if(type==9) {
        // Filled core and advected corona share the premultiplied owner tint.
        if(rr>=1. || z<32. || z<eyeZ) discard;
        float phase=fx.clock.x*24.543693;
        float eddy=noise(uv*4.+vec2(cos(phase),sin(phase)));
        float core=exp2(-12.*rr);
        float shell=sqrt(1.-rr);
        float filaments=noise(uv*6.+vec2(eddy*2.+phase*.032,2.4*shell));
        float rim=exp2(-48.*pow(abs(shell-.79+.15*(eddy-.5)),2.));
        float corona=exp2(-4.*rr)*(.48+.98*eddy)*(1.-smoothstep(.48,1.,rr));
        vec3 tint=fx.tint.rgb;
        vec3 hot=mix(tint,vec3(max(tint.r,max(tint.g,tint.b))),.64);
        result=vec4((hot*core*1.48+tint*(corona+.56*rim*filaments))*smoothstep(0.,.5*w,z-eyeZ+w*.42),0.);
        return;
    }
    if(type==8) {
        if(rr>=1. || z<32.) discard;
        float u=particle.z;
        float flow=noise(uv*2.5+seed*52.+vec2(sin(fx.clock.x*24.543693),cos(fx.clock.x*24.543693)));
        float soft=smoothstep(0.,max(.25,w*.72),z-eyeZ+w*sqrt(1.-rr));
        float hot=clamp(1.-rr-u*.92+(flow-.5)*.86,0.,1.);
        vec3 fire=mix(vec3(1.,.17,.012),vec3(1.,.89,.54),smoothstep(.18,.93,hot));
        float a=opacity*soft*(1.-rr)*(1.-rr)*(1.-.84*u)*(.32+.92*flow);
        result=vec4(fire*a*(.68+.8*hot),a*.37);
        if(fx.clock.y==1. && u>.42 && z>eyeZ+w && a>.018) {
            vec2 shift=clamp(st+texel*vec2(flow-.5,hot-.5)*2.2,.5*texel,1.-.5*texel);
            float weight=min(.18,a*.35)*(1.-smoothstep(.01,.08,abs(z-depthAt(shift))/z));
            result.rgb+=weight*(textureLod(sceneColor,shift,0.).rgb-textureLod(sceneColor,st,0.).rgb);
            result.rgb=max(vec3(0.),result.rgb);
        }
        return;
    }
    if(type>=4) {
        // Beam radiance is additive. Fade each strip into actual scene
        // depth and limit contact light to surfaces touching the bolt.
        float d=type==6?sqrt(rr):abs(uv.y);
        float gap=z-eyeZ;
        float visible=smoothstep(-.04*w,.15*w,gap);
        float localLight=fx.clock.z*(1.-smoothstep(w,3.*w,abs(gap)));
        float edge=type==6?1.:1.-smoothstep(1.-particle.z,1.,abs(uv.x));
        float width=max(.085,min(.38,fwidth(d)*.65));
        float center=exp2(-d*d/(width*width))*(.085/width);
        float halo=exp2(-9.*d*d)*(1.-smoothstep(.7,1.,d));
        float energy=type==6?.94:type==4?1.08:.54;
        if(fx.clock.y==6. && type==4)
            {
                // A connected core, a thin ionized sheath and a quiet halo.
                float pulse=.5+.5*sin(fx.clock.x*71.90535);
                energy*=1.12+.12*pulse;
                halo+=exp2(-62.*(d-.19)*(d-.19))*(.66+.26*pulse);
            }
        if(type>=6) {
            // Reaching the weapon's maximum range is not a surface hit.
            vec3 end=fx.endType.xyz;
            if(end.z<=fx.clock.w) discard;
            vec2 point=.5+.5*end.xy*fx.lensDepth.xy*vec2(1.,-1.)/end.z;
            if(any(lessThan(point,vec2(0.))) || any(greaterThan(point,vec2(1.)))) discard;
            float radius=max(2.,fx.startRadius.w);
            float contact=1.-smoothstep(radius*.55,radius*2.2,abs(depthAt(point)-end.z));
            if(type==6) contact*=1.-smoothstep(w*.32,w,abs(gap));
            energy*=contact;
            halo*=contact;
        }
        vec3 tint=fx.tint.rgb;
        vec3 core=mix(tint,vec3(max(tint.r,max(tint.g,tint.b))),.68);
        result=vec4((core*center*energy+tint*halo*(.092+.33*localLight))*visible*edge*particle.w*opacity,0.);
        return;
    }
    if(rr>=1. || z<32.) discard;
    float age=particle.z;
    float dist=sqrt(rr);
    float front=eyeZ-w*sqrt(max(0.,1.-rr));
    float soft=smoothstep(0.,max(1.,w*.71),z-front);
    float fade=opacity*soft*(1.-smoothstep(.66,1.,age));
    if(type==0) {
        // Read the original scene only inside the short-lived wavefront.
        float radius=1.-exp(-7.*age);
        float wave=exp2(-90.*(dist-radius)*(dist-radius))*(1.-smoothstep(.25,.49,age));
        float heat=wave*(1.-smoothstep(.85,1.,dist))*fade;
        if(heat<.002) discard;
        vec2 shifted=clamp(st+uv*(3.2*heat)*texel,.5*texel,1.-.5*texel);
        float safe=1.-smoothstep(.025,.10,abs(z-depthAt(shifted))/z);
        float a=heat*safe*.62;
        result=vec4(textureLod(sceneColor,shifted,0.).rgb*a+vec3(.038,.023,.009)*heat,a);
        return;
    }
    if(type==3) {
        float hot=exp2(-5.*rr)*(1.-smoothstep(.22,.72,age))*fade*(1.-rr);
        result=vec4(vec3(1.,.49,.12)*hot,0.);
        return;
    }
    // Advect a coarse billow and two octaves of detail through a spherical
    // density envelope. Stable event seeds keep frozen demos still.
    vec2 rot=normalize(vec2(seed-.46,.12+fract(seed*23.)));
    vec2 q=mat2(rot,vec2(-rot.y,rot.x))*uv*2.2+seed*73.+vec2(.42,-2.6)*age;
    float a=noise(q);
    float b=noise(mat2(1.6,1.2,-1.2,1.6)*q+a+age);
    float c=noise(q*4.7+b-age*1.6);
    float flow=.51*a+.32*b+.17*c;
    float density=clamp(1.-rr+(flow-.5)*1.1,0.,1.)*(1.-smoothstep(.55,1.,rr));
    bool grenade=fx.endType.w>.5;
    if(type==1) {
        float smoke=density*fade*smoothstep(.035,.29,age)*(.43+.20*seed);
        float rim=clamp(.5-.25*uv.y+.33*(flow-.5),0.,1.);
        vec3 soot=mix(vec3(.023,.019,.016),vec3(.19,.18,.17),rim);
        soot+=vec3(.52,.14,.026)*exp(-6.*age)*density;
        result=vec4(soot*smoke,smoke);
    } else {
        float hot=clamp(density*.55+flow*1.12-age*(grenade?1.58:1.33)-.04,0.,1.);
        vec3 flame=mix(vec3(.38,.042,.006),vec3(1.,.29,.012),smoothstep(.1,.62,hot));
        flame=mix(flame,vec3(1.,.91,.63),smoothstep(.52,.96,hot));
        float alpha=fade*density*(1.-smoothstep(.14,grenade?.55:.70,age));
        result=vec4(flame*alpha*(.34+.82*hot),alpha*.76);
    }
}
