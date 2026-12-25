#pragma once
namespace ShinobiVKFGShaders {
inline constexpr char fullscreen[] = R"SHADER(#version 450
void main(){
    // Vertex-index only, no vertex input or varying. Positive viewport, upper-left gl_FragCoord.
    vec2 pos=vec2(float((gl_VertexIndex<<1)&2),float(gl_VertexIndex&2));
    gl_Position=vec4(pos*2.0-1.0,0.0,1.0);
}
)SHADER";
inline constexpr char motion[] = R"SHADER(#version 450
// Shinobi optional GPU optical flow: 16x16 source-pixel tiles, signed integer
// forward displacement packed in RG, confidence B, residual A (RGBA8 UNORM).
layout(set=0,binding=0) uniform sampler2D Previous;
layout(set=0,binding=1) uniform sampler2D Current;
layout(location=0) out vec4 o_col;
const int TILE=16;
const int RADIUS=15;
const float PENALTY=.00003;
float cost(ivec2 center,ivec2 d,ivec2 size){
    float e=0.0, count=0.0;
    for(int y=-5;y<=5;y+=5) for(int x=-5;x<=5;x+=5){
        ivec2 a=center+ivec2(x,y),b=a+d;
        // The source edge is not a real replicated texture. Skip unavailable
        // source samples and penalize missing target samples, not clamp-match.
        if(any(lessThan(a,ivec2(0)))||any(greaterThanEqual(a,size))) continue;
        count+=1.0;
        if(any(lessThan(b,ivec2(0)))||any(greaterThanEqual(b,size))) {e+=0.6;continue;}
        e+=dot(abs(texelFetch(Previous,a,0).rgb-texelFetch(Current,b,0).rgb),vec3(1.0/3.0));
    }
    return e/max(count,1.0)+PENALTY*float(abs(d.x)+abs(d.y));
}
void main(){
    ivec2 size=textureSize(Previous,0);
    if(any(lessThanEqual(size,ivec2(0)))||any(notEqual(size,textureSize(Current,0)))) {o_col=vec4(vec2(128.0/255.0),0,1);return;}
    ivec2 c=min(ivec2(gl_FragCoord.xy)*TILE+ivec2(TILE/2),size-1);
    ivec2 best=ivec2(0);
    float s0=cost(c,best,size),m=s0;
    // Fixed upper bound 33 candidates, 9 patch taps each. Zero wins ties.
    for(int step=8;step>=1;step/=2){
        ivec2 old=best;
        for(int y=-1;y<=1;y++)for(int x=-1;x<=1;x++){
            if(x==0&&y==0)continue;
            ivec2 d=clamp(old+ivec2(x,y)*step,ivec2(-RADIUS),ivec2(RADIUS));
            float s=cost(c,d,size);
            if(s<m){m=s;best=d;}
        }
    }
    float conf=1.0-smoothstep(.06,.18,m);
    // Flat/ambiguous patches favor zero. A nonzero displacement must have
    // actually reduced error, otherwise reject instead of fabricating flow.
    if(any(notEqual(best,ivec2(0)))) conf*=smoothstep(.0001,.005,s0-m);
    o_col=vec4((vec2(best)+128.0)/255.0,clamp(conf,0.0,1.0),clamp(m,0.0,1.0));
}
)SHADER";
inline constexpr char warp[] = R"SHADER(#version 450
// Full-resolution bidirectional interpolation. Rejected flow chooses nearest
// real input in the disoccluded region instead of naked crossfade/ghosting.
layout(set=0,binding=0) uniform sampler2D Previous;
layout(set=0,binding=1) uniform sampler2D Current;
layout(set=0,binding=2) uniform sampler2D Forward;
layout(set=0,binding=3) uniform sampler2D Reverse;
layout(push_constant) uniform FGParams {vec4 timing;} pc;
layout(location=0) out vec4 o_col;
const float TILE=16.0;
vec4 motion(sampler2D map,vec2 p){
    ivec2 n=textureSize(map,0);
    vec4 v=texelFetch(map,clamp(ivec2(floor(p/TILE)),ivec2(0),n-1),0);
    return vec4(round(v.xy*255.0)-128.0,v.zw);
}
bool inBounds(vec2 p, vec2 size){return all(greaterThanEqual(p,vec2(.5)))&&all(lessThanEqual(p,size-.5));}
vec4 sampleBilinear(sampler2D tex,vec2 p,vec2 size){
    // Manual bilinear from texel centers, sampler state independent. Does not
    // require a sampled image with linear-filter format support.
    vec2 q=clamp(p,vec2(.5),size-.5)-.5;
    ivec2 i=ivec2(floor(q)),j=min(i+1,ivec2(size)-1);
    vec2 f=fract(q);
    vec4 a=texelFetch(tex,i,0),b=texelFetch(tex,ivec2(j.x,i.y),0);
    vec4 c=texelFetch(tex,ivec2(i.x,j.y),0),d=texelFetch(tex,j,0);
    return mix(mix(a,b,f.x),mix(c,d,f.x),f.y);
}
void main(){
    float t=clamp(pc.timing.x,0.0,1.0);
    ivec2 isize=textureSize(Current,0);
    ivec2 pix=clamp(ivec2(gl_FragCoord.xy),ivec2(0),isize-1);
    vec2 size=vec2(isize),p=vec2(pix)+.5;
    vec4 realA=texelFetch(Previous,pix,0),realB=texelFetch(Current,pix,0);
    if(t<=0.0){o_col=realA;return;}
    if(t>=1.0){o_col=realB;return;}
    vec4 f=motion(Forward,p),r=motion(Reverse,p);
    vec2 a=p-t*f.xy,b=p-(1.0-t)*r.xy;
    // One fixed-point refinement, not unbounded backward marching.
    f=motion(Forward,a);r=motion(Reverse,b);
    a=p-t*f.xy;b=p-(1.0-t)*r.xy;
    if(!inBounds(a,size)||!inBounds(b,size)){o_col=t<.5?realA:realB;return;}
    vec4 ca=sampleBilinear(Previous,a,size),cb=sampleBilinear(Current,b,size);
    float consistency=length(f.xy+r.xy);
    float disagreement=length(ca.rgb-cb.rgb);
    float c=min(f.z,r.z)*(1.0-smoothstep(2.0,8.0,consistency))*(1.0-smoothstep(.08,.30,disagreement));
    if(c<.30){o_col=t<.5?realA:realB;return;}
    o_col=mix(ca,cb,t);
}
)SHADER";
inline constexpr unsigned TileSize=16;
inline constexpr unsigned Radius=15;
}
