#version 450
// RKFG • GPL-3.0-or-later. Ritka mintavétel a teljes képpár változásához.
layout(location=0) out vec2 uv;
layout(location=1) flat out float change;
layout(binding=1) uniform sampler2D original;
layout(binding=2) uniform sampler2D following;
layout(push_constant) uniform Settings{float t, sharp, guard, reserved, cut, dynamicSharp;} f;
void main(){
    uv=vec2((gl_VertexIndex<<1)&2,gl_VertexIndex&2);
    gl_Position=vec4(uv*2.-1.,0.,1.);
    change=0.;
    if(f.t>0. && f.cut>0.){
        for(int i=0;i<48;i++){
            vec2 q=(vec2(i%8,i/8)+.5)/vec2(8,6);
            vec3 diff=abs(textureLod(original,q,0).rgb-textureLod(following,q,0).rgb);
            change+=smoothstep(.09,.29,dot(diff,vec3(.25,.5,.25)))/48.;
        }
    }
}
