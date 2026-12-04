#version 450
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
// Shadows use only WAD alpha coverage, independent of palette and sprite upscale.
// DECAL: bullet marks reuse the puff sprite's coverage as a dark, fading stain;
// flashlight silhouettes reuse a thing's sprite.
layout(set=2,binding=0) uniform sampler2D image;
layout(std140,set=3,binding=0) uniform Camera CAMERA_BLOCK c;
layout(location=0) out vec4 outColor;
#include "whiteout.glsl"
#include "fog_bank.glsl"
// Shadows and marks only darken what is behind them, drawn after the world
// has had the weather laid over it: they fade by as much as the air in front
// hides the surface, the fog bank (as seen from the eye's bank) and a
// blizzard's whiteout (out under the sky in full, else as much as is round
// the eye), or they stood sharp and black in the fog.
// The atmospheric fog in front (lighting.glsl heightFogTau): what of the
// surface still shows through it. A mark draws the fog's haze over what it
// covers (shadowColor), which darkens only the surface's part and keeps the
// haze in front, so a distant mark fades into the fog.
float fogThrough() {
    float distance=length(vWorld-c.eye.xyz);
    if(c.materials.z<=0.0||c.effects.z!=0.0||distance<0.01) return 1.0;
    float oz=c.eye.z,pz=vWorld.z,density=c.fog.x,falloff=c.fog.y,reference=c.fog.z;
    float lowest=reference-96.0,lo=min(oz,pz),hi=max(oz,pz);
    float below=hi-lo<1e-3?(lo<lowest?1.0:0.0):clamp((lowest-lo)/(hi-lo),0.0,1.0);
    float start=max(lo,lowest),x=falloff*(max(hi,lowest)-start);
    float f=x<1e-3?1.0-x*0.5+x*x/6.0:(1.0-exp(-x))/x;
    return exp(-density*distance*(below*exp(falloff*96.0)+(1.0-below)*exp(clamp(-falloff*(start-reference),-80.0,80.0))*f));
}
float shownThroughWeather() {
    float shown=1.0-whiteout(vWorld,(vMode&MODE_DECAL_OUTSIDE)!=0u);
    // With DOOM's distance darkening (c.doomLook.x) the surfaces far off sink
    // into the dark, and a mark on them with it: clear up close, faint across a large room.
    if(c.doomLook.x>0.0) {
        vec2 ahead=length(c.forward.xy)>1e-4?normalize(c.forward.xy):vec2(1.0,0.0);
        shown*=mix(1.0,0.15,smoothstep(192.0,900.0,max(dot(vWorld.xy-c.eye.xy,ahead),1.0)));
    }
    if(c.bank.w>0.0) shown*=bankNear(vWorld).a;
    return shown;
}
vec3 shadowColor() {return fogHaze(c.fx.yzw)*(1.0-fogThrough());}
float shadowCoverage(vec2 uv) {
    vec2 size=vec2(textureSize(image,0));
    if(any(lessThan(uv,vec2(0)))||any(greaterThanEqual(uv,size))) return 0.0;
    return textureLod(image,uv/size,0.0).g;
}
void main() {
#ifdef DECAL
    // With crisp walls and floors (c.effects.x 0), a mark on them keeps its texels
    // square as they do, instead of blending between them into a soft blot.
    float alpha=shadowCoverage(c.effects.x==0.0?floor(vUV)+0.5:vUV);
    // MODE_HARD_SILHOUETTE: hard-edged silhouettes keep the sprite's pixel outline.
    // MODE_STIPPLED: as the flashlight's other shadows (flashStipple in
    // lighting.glsl), the edge breaks into a 2x2 ordered dither in 4 steps.
    // Coverage spread a texel each way is held against the pattern, laid on
    // the sprite's own texels: the stipple matches the outline's pixel steps,
    // moves with the shadow so it never crawls, and widens with the shadow's
    // enlargement, the farther the wall behind the thing.
    if((vMode&MODE_STIPPLED)!=0u&&(vMode&MODE_HARD_SILHOUETTE)!=0u) {
        float spread=alpha*0.4+0.15*(shadowCoverage(vUV+vec2(1,0))+shadowCoverage(vUV-vec2(1,0))+
                                     shadowCoverage(vUV+vec2(0,1))+shadowCoverage(vUV-vec2(0,1)));
        ivec2 q=ivec2(floor(vUV))&1;
        alpha=step((float(2*(q.x^q.y)+q.y)+0.5)/4.0,spread);
    } else if((vMode&MODE_HARD_SILHOUETTE)!=0u) alpha=step(0.5,alpha);
    alpha*=shownThroughWeather();
    // Night vision sees into a thing's shadow in the flashlight (not a bullet mark).
    if(c.doomLook.w>0.0&&(vMode&(MODE_HARD_SILHOUETTE|MODE_STIPPLED))!=0u) alpha*=1.0-c.nightVision.y;
    if(alpha<0.02) discard;
    outColor=vec4(shadowColor(),alpha*vLight);
#else
    float softness=1.0;
    float alpha=shadowCoverage(vUV)*0.4;
    alpha+=shadowCoverage(vUV+vec2(softness,0))*0.15;
    alpha+=shadowCoverage(vUV-vec2(softness,0))*0.15;
    alpha+=shadowCoverage(vUV+vec2(0,softness))*0.15;
    alpha+=shadowCoverage(vUV-vec2(0,softness))*0.15;
    float along=clamp(vUV.y/float(textureSize(image,0).y),0.0,1.0);
    // Night vision sees into the things' shadows too.
    if(c.doomLook.w>0.0) alpha*=1.0-c.nightVision.y;
    outColor=vec4(shadowColor(),alpha*vLight*(0.35+0.65*along)*shownThroughWeather());
#endif
}
