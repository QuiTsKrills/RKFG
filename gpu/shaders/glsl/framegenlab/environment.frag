#version 450
// FrameGen Lab - the background: a patterned sphere at infinity, so the
// camera's turns move it across the screen. Its motion vector comes from
// projecting the same direction with the previous step's rotation (at
// infinity only rotation moves a point).
//
// Copyright (C) 2026 Mihawk
// SPDX-License-Identifier: GPL-3.0-or-later
#extension GL_GOOGLE_include_directive : require
#include "scene.glsl"

layout (location = 0) in vec2 inUV;
layout (location = 1) in vec2 inNDC;

layout (location = 0) out vec4 outColor;
layout (location = 1) out vec2 outMotion;

const float PI = 3.14159265358979;

// Sodródó fényfátylak. A szálak sűrűségét a pixelmérethez igazítjuk.
float dust(vec2 p){
    vec3 a=fract(vec3(p.xyx)*vec3(.1031,.103,.0973));
    a+=dot(a,a.yzx+33.33);
    return fract((a.x+a.y)*a.z);
}
vec3 silk(float y,float a,float b,float phase,float threads,vec3 ink){
    float w=b-a;
    float h=max(.009,abs(w));
    float u=clamp((y-a)*sign(w)/h,0.,1.);
    float d=abs(y-a);
    float edge=abs(y-b);
    float core=exp(-d*430.)+.39*exp(-d*80.)+.12*exp(-d*18.);
    float s=threads*u+.54*sin(6.28*u+phase)+phase;
    float line=pow(max(0.,cos(s*6.283185)),12.)*(1.-smoothstep(.2,.52,fwidth(s)));
    float fade=smoothstep(.0,.015,h);
    float sheen=(.18+.36*line)*pow(1.-u,2.)+.07*pow(u,5.);
    float cover=smoothstep(0.,.012,d)*smoothstep(0.,.012,edge)*step(min(a,b),y)*step(y,max(a,b));
    return ink*(core+.24*exp(-edge*310.)+cover*fade*sheen);
}
vec3 tides(vec2 uv,float time){
    float t=.29*time,x=uv.x,y=uv.y;
    float lit=smoothstep(.06,.78,x);
    vec3 sea=mix(vec3(.015,.028,.058),vec3(.032,.086,.146),lit);
    float crest=.54+.115*sin(5.2*x+t)+.052*cos(8.*x-.51*t);
    float span=.205*sin(4.2*x-.59*t+.30)+.048;
    float lower=.64-.17*sin(4.9*x-.72*t-2.85);
    float rise=.48+.097*sin(6.7*x-.38*t+1.9)-.18*x*x;
    vec2 p=uv-vec2(.73+.12*sin(t),crest);
    sea+=vec3(.017,.14,.15)*exp(-dot(p,p)*9.);
    sea+=vec3(.065,.055,.16)*exp(-abs(y-lower)*6.)*lit;
    sea+=silk(y,lower,lower-.26*cos(4.5*x+t*.38),2.*x-.19*t,24.,vec3(.30,.34,.81))*.57;
    sea+=silk(y,rise,rise+.155*cos(4.*x-.5*t),.75*x+.2*t,17.,vec3(.16,.71,.97))*.45;
    sea+=silk(y,crest,crest+span,2.4*x-.17*t,28.,vec3(.27,1.,.79))*.88;
    sea+=silk(y,crest+.012,crest-.053*sin(6.*x+t*.43),x+.25*t,8.,vec3(.66,.97,1.))*.27;
    vec2 grid=uv*vec2(54.,30.)+vec2(-.37,.19)*t;
    float seed=dust(floor(grid));
    vec2 delta=fract(grid)-vec2(.19+.62*seed,.2+.6*fract(seed*72.));
    sea+=vec3(.6,.9,1.)*smoothstep(.94,1.,seed)*exp(-dot(delta,delta)*570.)*(.44+.28*sin(seed*322.+t));
    sea*=.32+.68*smoothstep(.05,.70,x+.31*y);
    sea*=1.-.44*smoothstep(.32,.75,length(uv-.5));
    return sea+vec3(.008,.015,.029)+(dust(floor(gl_FragCoord.xy))-.5)/255.;
}

void main(){
    if(scene.jitter.z>0.5){
        outColor=vec4(tides(inUV,scene.lightDirection.z),1.);
        outMotion=vec2(0.);
        return;
    }
	vec4 far = scene.skyInverse * vec4(inNDC-scene.jitter.xy, 1.0, 1.0);
	vec3 dir = normalize(far.xyz / far.w);
	// Longitude and latitude cells, with thin lines between them; the world's Y
	// is down, so the sky (lighter) is at -Y
	vec2 cell = vec2(atan(dir.z, dir.x), asin(clamp(dir.y, -1.0, 1.0))) * (12.0 / PI);
	float checker = mod(floor(cell.x) + floor(cell.y), 2.0);
	vec2 edge = abs(fract(cell) - 0.5);
	float line = smoothstep(0.47, 0.49, max(edge.x, edge.y));
	vec3 ground = mix(vec3(0.20, 0.17, 0.14), vec3(0.36, 0.31, 0.25), checker);
	vec3 sky = mix(vec3(0.30, 0.38, 0.52), vec3(0.52, 0.60, 0.72), checker);
	vec3 color = mix(ground, sky, 1.0-smoothstep(-0.05, 0.05, dir.y));
	color = mix(color, vec3(0.85, 0.82, 0.70), line * 0.6);
	outColor = vec4(color, 1.0);
	vec4 prev = scene.prevSky * vec4(dir, 0.0);
	outMotion = (inNDC-scene.jitter.xy - prev.xy / prev.w) * 0.5;
}
