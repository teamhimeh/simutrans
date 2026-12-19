#pragma once
#include "shaders.h"

namespace s3d {
// Keep coordinates in metres until projection. Both shadowing and surface
// relief stay attached to the cab even near the far corner of a large map.
inline const char *cabVS = R"GLSL(#version 150
in vec3 position, normal, vertexColor, surface, texCoord;
uniform mat4 vp;
uniform mat3 basis;
out vec3 cabPos, cabNormal, albedo, finish, localPos;
void main() {
    cabPos=position;
    cabNormal=normal;
    localPos=texCoord;
    albedo=vertexColor;
    finish=surface;
    gl_Position=vp*vec4((basis*position)*.055,1.);
}
)GLSL";

inline const std::string cabFS = std::string(R"GLSL(#version 150
uniform mat3 basis;
uniform float night;
in vec3 cabPos, cabNormal, albedo, finish, localPos;
out vec4 outColor, outSurface;
)GLSL") + skyGLSL + R"GLSL(
// Window solid angle as seen by a surface, softened by the reflection lobe.
// Rays that hit the lining, floor or the rear partition receive bounce only.
float windows(vec3 p,vec3 d,float blur) {
    vec2 t=vec2((.89+p.z)/max(.001,-d.z),(.855-sign(d.x)*p.x)/max(.001,abs(d.x)));
    vec3 front=p+d*max(.0,t.x);
    vec3 side=p+d*max(.0,t.y);
    float a=min(.777-abs(front.x),min(.388-front.y,.51+front.y));
    float b=min(.715-abs(side.z+.16),min(.42-side.y,.61+side.y));
    return max(smoothstep(-blur,blur,a)*smoothstep(.0,.095,-d.z),
               smoothstep(-blur,blur,b)*smoothstep(.0,.095,abs(d.x)));
}
float grain(vec2 q,float width) {
    return (valueNoise(q)-.5)*(1.-smoothstep(.48,1.6,width));
}
void main(){
    int kind=int(finish.z+.5);
    vec3 v=normalize(-cabPos),n=normalize(cabNormal);
    if(dot(n,v)<0.) n=-n;
    vec3 base=pow(albedo,vec3(2.2));
    float rough=finish.x,metal=finish.y;
    vec2 uv=localPos.xy+vec2(.71,-.63)*localPos.z;
    // Suppress subpixel grain while zooming. Use the model's own coordinates
    // instead of a screen noise texture that would slide across the steering rim.
    float footprint=max(length(dFdx(uv)),length(dFdy(uv)));
    vec2 q=uv*422.;
    float coarse=grain(q*.42,footprint*177.);
    float fine=grain(q,footprint*422.);
    float bump=.0;
    if(kind==32 || kind==33 || kind==34 || kind==37){
        bump=(kind==33?.14:kind==34?.035:.085);
        base*=1.+(fine+coarse*.50)*(kind==33?.28:.18);
        rough=clamp(rough+fine*.16,.16,.95);
        if(kind==37) {
            vec2 weave=sin(uv*2590.);
            base*=1.+.17*weave.x*weave.y*(1.-smoothstep(.0004,.0014,footprint));
        }
    } else if(kind==36) {
        vec2 wood=uv*vec2(3.,39.);
        float wave=terrainNoise(wood*.46);
        wood.y+=1.3*wave+.18*sin(wood.x*4.3);
        float rings=grain(wood*vec2(2.3,5.2),footprint*203.);
        base*=1.+.37*rings+.23*(wave-.5)+.14*fine;
        rough+=.055*rings;
        bump=.027;
    } else if(kind==35 || kind==8) {
        float brushing=grain(uv*vec2(17.,670.),footprint*670.);
        base*=1.+.16*brushing;
        rough+=brushing*.085;
        bump=.016;
    }
    vec3 worldNormal=basis*n;
    outSurface=vec4(worldNormal*.5+.5,0.);
    if(kind==13) {
        // Dim the backlight at night without crushing narrow strokes.
        outColor=vec4(base*mix(1.65,1.04,night),1.);
        return;
    }
    if(bump>0.) {
        vec3 relief=vec3(fine,grain(q+vec2(38.,2.),footprint*422.),coarse);
        n=normalize(n+relief*bump);
    }
    // Filter the reflected window outline over the roughness lobe. Micro-
    // normals still break up highlights, without speckling the window edges.
    vec3 r=reflect(-v,normalize(mix(transpose(basis)*worldNormal,n,.25)));
    vec3 sun=transpose(basis)*sunDir;
    float sunlit=windows(cabPos,sun,.082)*(1.-night);
    float fr=pow(1.-clamp(dot(v,n),0.,1.),5.);
    vec3 f0=mix(vec3(.037),base,metal);
    vec3 f=f0+(1.-f0)*fr*(1.-rough);
    float gloss=1.-rough;
    float sky=windows(cabPos,r,.04+.48*rough);
    float key=max(.0,dot(n,normalize(vec3(-.52,.78,-.34))));
    float fill=max(.0,dot(n,normalize(vec3(.86,.39,.30))));
    float open=smoothstep(-1.19,-.4,cabPos.y);
    vec3 ambient=vec3(.32,.35,.39)+vec3(.38,.43,.5)*key+vec3(.22,.23,.24)*fill;
    ambient*=mix(.34,1.,open);
    // Warm light under the glare shield, cooler light through the windows.
    float panel=exp(-5.*length((cabPos-vec3(0,-.42,-.7))*vec3(.47,1.,1.)));
    vec3 lamps=vec3(.068,.087,.116)*(.58+.64*open)+panel*vec3(.39,.32,.27);
    vec3 diffuse=mix(ambient,lamps,night)+sunColor*sunlit*max(0.,dot(n,sun))*1.32;
    vec3 environment=mix(vec3(.115,.126,.14),vec3(.028,.034,.049),night);
    environment+=sky*(skyLight(basis*r,night)*.71+vec3(.46,.53,.63)*(1.-night));
    environment+=sunColor*sunlit*pow(max(.0,dot(r,sun)),mix(12.,195.,gloss*gloss))*gloss*4.5;
    environment+=mix(vec3(.055),vec3(.18,.145,.1),night)*panel;
    if(kind==39){
        // A softly reflected edge of the windscreen on the instrument cover.
        float edge=localPos.y+.24*localPos.x+.012;
        environment+=vec3(.42,.52,.62)*(1.-night)*smoothstep(-.012,.018,edge);
    }
    vec3 lit=base*(1.-metal)*diffuse+f*environment*(1.-rough*.8);
    outColor=vec4(lit,1.);
}
)GLSL";
} // namespace s3d
