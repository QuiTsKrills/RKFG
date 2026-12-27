#version 450
// RKFG • GPL-3.0-or-later
layout(binding=3) uniform sampler2D velocity;
layout(binding=0) uniform sampler2D picture;
layout(binding=1) uniform sampler2D original;
layout(binding=2) uniform sampler2D following;
layout(push_constant) uniform Settings{float t, sharp, guard, reserved, cut, dynamicSharp;} f;
layout(location=0) in vec2 uv;
layout(location=1) flat in float change;
layout(location=0) out vec4 result;
void main(){
    vec3 col=texture(picture,uv).rgb;
    if(f.t>0. && change>.54)col=texture(original,uv).rgb;
    else if(f.sharp>0. || (f.t>0. && f.guard>0.)){
        vec3 n=textureOffset(picture,uv,ivec2(0,-1)).rgb;
        vec3 s=textureOffset(picture,uv,ivec2(0,1)).rgb;
        vec3 w=textureOffset(picture,uv,ivec2(-1,0)).rgb;
        vec3 e=textureOffset(picture,uv,ivec2(1,0)).rgb;
        vec3 lo=min(min(n,s),min(w,e)),hi=max(max(n,s),max(w,e));
        vec3 detail=col-.25*(n+s+w+e);
        // A kézi érték a felső határ. Mozgáskor ugyanaz a szűrő gyengül.
        float strength=f.sharp;
        if(f.dynamicSharp>0.)strength*=1.-.8*smoothstep(.001,.035,length(texture(velocity,uv).xy));
        vec3 filtered=clamp(col+detail*strength,min(lo,col),max(hi,col));
        if(f.guard>0. && f.t>0.){
            vec3 a=texture(original,uv).rgb,b=texture(following,uv).rgb;
            float motion=smoothstep(.04,.40,length(a-b));
            // Szokatlan színtúllövés vagy erős keveredés mozgó élen.
            float spike=length(col-clamp(col,min(a,b),max(a,b)));
            float mixed=smoothstep(.03,.25,min(length(col-a),length(col-b)));
            float edge=smoothstep(.06,.32,length(hi-lo));
            float risk=max(smoothstep(.16,.60,spike),motion*mixed*edge*.6);
            filtered=mix(filtered,f.t<=.5?a:b,risk*f.guard);
        }
        col=filtered;
    }
    result=vec4(col,1.);
}
