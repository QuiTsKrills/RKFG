# AMD FidelityFX SDK 1.1.4. SDR, normál mélység, renderfelbontású mozgásvektorok.
from pathlib import Path
import subprocess as sp,json,re,struct
passes={
'fsr3upscaler':'prepare_inputs luma_pyramid shading_change_pyramid shading_change prepare_reactivity luma_instability accumulate accumulate rcas debug_view autogen_reactive',
'opticalflow':'prepare_luma compute_luminance_pyramid generate_scd_histogram compute_scd_divergence compute_optical_flow_advanced_pass_v5 filter_optical_flow_pass_v5 scale_optical_flow_advanced_pass_v5',
'frameinterpolation':'reconstruct_and_dilate setup reconstruct_previous_depth game_motion_vector_field optical_flow_vector_field disocclusion_mask MAIN compute_inpainting_pyramid inpainting compute_game_vector_field_inpainting_pyramid debug_view'}
out=['#include "ffx_shader_blobs.h"','#include <cstring>']
lookup=[]
for effect,names in passes.items():
 opts=['-DFFX_GPU=1','-DFFX_GLSL=1','-DFFX_HALF=0']
 for opt in sorted(set(re.findall(r'-D(FFX_\w+)=(\{0,1\}|[012])',(next(Path('include/FidelityFX/gpu',effect).glob('CMakeCompile*')).read_text())))):
    k,v=opt
    if v.startswith('{'):v='1' if 'LOW_RES' in k else '0'
    opts.append('-D'+k+'='+v)
 for i,name in enumerate(names.split()):
    path=Path('src/backends/vk/shaders',effect,'ffx_'+effect+('_'+name if name!='MAIN' else '')+('' if name.endswith('_v5') else '_pass')+'.glsl')
    p='/tmp/rkfg15-'+effect+str(i)+'.spv'
    sp.run(['glslangValidator','-V','--target-env','vulkan1.2','-S','comp','-Os','-Iinclude/FidelityFX/gpu',*opts,str(path),'-o',p],check=True)
    sp.run(['spirv-val','--target-env','vulkan1.2',p],check=True)
    data=Path(p).read_bytes()
    info=json.loads(sp.check_output(['spirv-cross',p,'--reflect']))
    sym='s'+str(len(lookup))
    out.append('static const uint32_t '+sym+'[]={'+','.join(map(str,struct.unpack('<%dI'%(len(data)//4),data)))+'};')
    counts=[];params=[]
    for group in ['ubos','separate_images','images','read','write','separate_samplers','accel']:
        items=info.get(group,[]) if group not in ('read','write') else [r for r in info.get('ssbos',[]) if bool(r.get('readonly'))==(group=='read')]
        for r in items:
            if group in ("ubos","read","write"):
                r["name"]={"FrameInterpolationCounters_t":"r_counters","FrameInterpolationRWCounters_t":"rw_counters","cbFSR3UPSCALER_t":"cbFSR3Upscaler"}.get(r["name"],r["name"].removesuffix("_t"))
        counts.append(len(items))
        if not items:params+=['nullptr']*4;continue
        for key in ['name','binding','array','set']:
            a=sym+group+key;params.append(a)
            out.append('static const '+('char*' if key=='name' else 'uint32_t')+' '+a+'[]={'+','.join(json.dumps(r[key] if key!='array' else r.get(key,[1])[0]) for r in items)+'};')
    out.append('static const FfxShaderBlob '+sym+'blob={(const uint8_t*)'+sym+',sizeof('+sym+'),'+','.join(map(str,counts+params))+'};')
    lookup.append('if(e==FFX_EFFECT_'+effect.upper()+' && p=='+str(i)+'){memcpy(b,&'+sym+'blob,sizeof(*b));return FFX_OK;}')
out+=['FfxErrorCode ffxGetPermutationBlobByIndex(FfxEffect e,FfxPass p,FfxBindStage,uint32_t,FfxShaderBlob* b){',*lookup,'return FFX_ERROR_INVALID_ARGUMENT;}','FfxErrorCode ffxIsWave64(FfxEffect,uint32_t,bool& result){result=false;return FFX_OK;}']
Path('blobs.cpp').write_text('\n'.join(out)+'\n')
