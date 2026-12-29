# Renders the app menu's own wave shader (tides() in environment.frag) at 4K.
import re,sys,base64
from pathlib import Path
from playwright.sync_api import sync_playwright
src=Path(sys.argv[1]).read_text(); out=Path(sys.argv[2])
i=src.index('float dust('); j=src.index('void main(){'); body=src[i:j]
body=body.replace('gl_FragCoord.xy','(gl_FragCoord.xy)')
frag='''#version 300 es
precision highp float;uniform vec2 off;uniform float time;out vec4 o;
'''+body+'''void main(){vec2 uv=(vec2(gl_FragCoord.x,2160.-gl_FragCoord.y)+off)/vec2(3840.,2160.);o=vec4(tides(uv,time),1.);}'''
html='<canvas id=c width=3840 height=2160></canvas>'
js='''async ([frag,time])=>{const c=document.getElementById('c'),g=c.getContext('webgl2',{preserveDrawingBuffer:true});
const sh=(t,s)=>{const x=g.createShader(t);g.shaderSource(x,s);g.compileShader(x);if(!g.getShaderParameter(x,g.COMPILE_STATUS))throw g.getShaderInfoLog(x);return x};
const p=g.createProgram();g.attachShader(p,sh(g.VERTEX_SHADER,'#version 300 es\\nvoid main(){vec2 v=vec2(gl_VertexID&1,gl_VertexID>>1)*4.-1.;gl_Position=vec4(v,0,1);}'));g.attachShader(p,sh(g.FRAGMENT_SHADER,frag));g.linkProgram(p);g.useProgram(p);g.viewport(0,0,3840,2160);
const sum=new Float32Array(3840*2160*3),px=new Uint8Array(3840*2160*4);let n=0;
for(const o of [[-.375,-.125],[.125,-.375],[.375,.125],[-.125,.375]]){g.uniform2f(g.getUniformLocation(p,'off'),...o);g.uniform1f(g.getUniformLocation(p,'time'),time);g.drawArrays(g.TRIANGLES,0,3);g.readPixels(0,0,3840,2160,g.RGBA,g.UNSIGNED_BYTE,px);for(let i=0,k=0;i<px.length;i+=4){sum[k++]+=px[i];sum[k++]+=px[i+1];sum[k++]+=px[i+2]}n++}
const d=document.createElement('canvas');d.width=3840;d.height=2160;const x=d.getContext('2d'),im=x.createImageData(3840,2160);
for(let y=0;y<2160;y++)for(let q=0;q<3840;q++){const a=((2159-y)*3840+q)*3,b=(y*3840+q)*4;for(let k=0;k<3;k++)im.data[b+k]=sum[a+k]/n+Math.random();im.data[b+3]=255}
x.putImageData(im,0,0);return d.toDataURL('image/png').split(',')[1]}'''
with sync_playwright() as pw:
    b=pw.chromium.launch(args=['--no-sandbox','--use-gl=angle','--use-angle=swiftshader','--enable-unsafe-swiftshader','--ignore-gpu-blocklist'])
    p=b.new_page();p.set_content(html);p.set_default_timeout(200000)
    for t in map(float,sys.argv[3:]):
        (out/f'waves_{t:g}.png').write_bytes(base64.b64decode(p.evaluate(js,[frag,t])))
    b.close()
