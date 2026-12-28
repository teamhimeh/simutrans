#pragma once
#include <string>

namespace s3d {
// The shadow, world and preview passes use the same object-space leaf cutouts.
// The last mip levels converge to solid foliage to avoid distant stippling.
inline const std::string noiseGLSL = R"GLSL(
float hash21(vec2 p) {
    uvec2 q=uvec2(ivec2(floor(p)));
    uint h=q.x*1597334677u^q.y*3812015801u;
    h=(h^(h>>16u))*2246822519u;
    h=(h^(h>>13u))*3266489917u;
    return float(h^(h>>16u))/4294967295.;
}
float valueNoise(vec2 p) {
    vec2 i=floor(p),f=fract(p);
    f=f*f*(3.-2.*f);
    return mix(mix(hash21(i),hash21(i+vec2(1,0)),f.x),
               mix(hash21(i+vec2(0,1)),hash21(i+vec2(1,1)),f.x),f.y);
}
float terrainNoise(vec2 p) {
    return valueNoise(p)*.57+valueNoise(p*2.07)*.28+valueNoise(p*4.19)*.15;
}
void cutLeaves(vec3 p) {
    vec2 leaf=(p.xy+vec2(.73,-.56)*p.z)*181.;
    float size=length(fwidth(leaf));
    float coverage=1.-smoothstep(.30,2.1,size);
    float coarse=valueNoise(leaf*.196);
    if(mix(coarse,valueNoise(leaf)*.69+coarse*.31,coverage)
       < mix(.39,.426,coverage)*(1.-smoothstep(4.,10.,size)))
        discard;
}
)GLSL";
inline const std::string shadowFS = std::string(R"GLSL(#version 150
in vec3 localPos;
flat in int leaves;
uniform sampler2DArray spriteMaps;
)GLSL") + noiseGLSL + R"GLSL(
void main() {
    if(leaves<0) discard;
    if(leaves==1) cutLeaves(localPos);
    if(leaves==2 && localPos.z>=0. && texture(spriteMaps,localPos).a<.42) discard;
}
)GLSL";

inline const std::string skyGLSL = noiseGLSL + R"GLSL(
const vec3 sunDir=vec3(-.516170, .794108, .317643);
const vec3 sunColor=vec3(1.,.889,.735);
float luminance(vec3 c) { return dot(c,vec3(.2126,.7152,.0722)); }

// Bright haze at the horizon, blue Rayleigh scattering overhead. Use the same
// environment below the horizon for grazing highlights on paint and glass.
vec3 skyLight(vec3 d,float dark) {
    float mu=clamp(dot(d,sunDir),0.,1.);
    float altitude=max(0.,d.y);
    vec3 haze=mix(vec3(.73,.88,1.02),vec3(1.5,1.36,1.19),mu*mu*mu);
    vec3 sky=mix(vec3(.049,.197,.524),haze,exp(-altitude*5.6));
    sky+=sunColor*(.34*pow(mu,9.)+1.5*pow(mu,168.)+18.*pow(mu,5200.));
    sky=mix(vec3(.095,.107,.091),sky,smoothstep(-.16,.035,d.y));
    return mix(sky,vec3(.007,.014,.031)+sky*.043,dark);
}
float cloudField(vec2 q) {
    // Rotated octaves avoid the axial grid visible in a single noise layer.
    mat2 turn=mat2(1.61,1.24,-1.24,1.61);
    float density=0., weight=.49;
    for(int i=0;i<6;i++){
        density+=weight*valueNoise(q);
        q=turn*q+vec2(17.1,2.9);
        weight*=.53;
    }
    return density;
}
vec3 cloudSky(vec3 d,float dark) {
    vec3 sky=skyLight(d,dark);
    if(d.y<=.004) return sky;
    vec2 q=d.xz/(d.y+.035)*1.31+vec2(7.,31.);
    float mass=cloudField(q);
    float rim=clamp((mass-cloudField(q+sunDir.xz*.19))*3.,-.35,.4);
    float alpha=smoothstep(.49,.65,mass)*smoothstep(.008,.125,d.y);
    vec3 light=mix(vec3(.53,.65,.81),vec3(1.58,1.57,1.52),
                   clamp(1.38-1.23*mass+rim,0.,1.));
    light+=sunColor*pow(max(dot(d,sunDir),0.),5.)*.58;
    return mix(sky,light*mix(1.,.038,dark),alpha*.91);
}
// Filmic shoulder and a gentle toe, then an sRGB display transfer.
vec3 displayColor(vec3 c) {
    c=max(c,vec3(0))*.89;
    vec3 roll=(c*(2.51*c+.03))/(c*(2.43*c+.59)+.14);
    return pow(clamp(roll,0.,1.),vec3(1./2.2));
}
)GLSL";
inline const std::string doorwayGLSL = R"GLSL(
// Shared by the game's material pass and the offline vehicle inspector.
// Only fragments visible between the door leaves pay for an interior.
// p.xy spans the opening; p.z carries the s3d-entry style from mesh.h.
vec3 doorwayLining(vec3 p, vec2 sight) {
    vec3 lining;
    if(p.z<.5) {
        // Commuter saloon, with the opposite wall and near rails at
        // different depths to preserve parallax through the open door.
        vec2 back=p.xy-sight*vec2(1.52,.94);
        vec2 pane=abs(vec2(fract(back.x*.91)-.5,back.y-.635));
        lining=vec3(.37,.36,.31)*(.46+.54*smoothstep(.08,.9,back.y));
        if(pane.x<.46 && pane.y<.205)
            lining=pane.x<.43 && pane.y<.18 ? vec3(.09,.15,.18) : vec3(.035);
        if(back.y<.31) lining=back.y>.14 ? vec3(.09,.15,.19) : vec3(.047,.04,.036);
        if(back.y<.025) lining=vec3(.12,.11,.10)+.1*smoothstep(-.23,.025,back.y);
        vec2 nearRail=p.xy-sight*vec2(.35,.22);
        // Stainless handrail and hanging straps at the near edge of the aisle.
        vec2 strap=vec2((fract(nearRail.x*3.)-.5)/3.,(nearRail.y-.776)*1.5);
        float ring=abs(length(strap)-.041);
        if((abs(strap.x)<.009 && nearRail.y>.80 && nearRail.y<.925) || ring<.009)
            lining=vec3(.64,.56,.39);
        float pole=min(abs(abs(p.x-.5-.14*sight.x)-.397),abs(nearRail.y-.925));
        lining=mix(lining,vec3(.69,.67,.6),1.-smoothstep(.006,.017,pole));
    } else {
        // The vestibule walls are closer than the train's far windows.
        // Limit the shift so that a grazing view meets the side partition.
        vec2 ray=sight/(1.+abs(sight));
        vec2 wall=p.xy-ray*vec2(.46,.24);
        float x=abs(wall.x-.5), y=wall.y;
        if(p.z<1.5) {
            // Coach or express train. Warm partition, tall smoked-glass
            // panel, recessed steps and a single grab bar by the entrance.
            lining=x<.307 ? vec3(.39,.31,.24) : vec3(.63,.56,.43);
            if(abs(x-.307)<.019) lining=vec3(.16,.14,.13);
            if(x<.216 && abs(y-.619)<.209) {
                lining=x<.193 && abs(y-.619)<.193
                    ? mix(vec3(.075,.108,.13),vec3(.16,.25,.29),y)
                    : vec3(.066,.058,.05);
            }
            if(y<.284) {
                float stepEdge=fract((p.y-.02*ray.y)*11.6);
                lining=stepEdge<.18 ? vec3(.78,.56,.23) :
                       stepEdge<.58 ? vec3(.26,.25,.23) : vec3(.09,.08,.07);
            }
            float rail=abs(p.x-.872-.10*ray.x);
            if(p.y>.21 && p.y<.776 && rail<.028)
                lining=mix(vec3(.86,.63,.25),vec3(.34,.19,.055),rail*34.);
        } else if(p.z<2.5) {
            // Ship. Painted coaming, porthole with a metal rim and a
            // lever handle in the watertight door opposite the gangway.
            lining=y<.352 ? vec3(.08,.23,.29) : vec3(.52,.59,.58);
            if(abs(x-.324)<.018 || abs(y-.86)<.009) lining*=.45;
            float r=length(vec2(wall.x-.5,(y-.634)*1.56));
            if(r<.223) {
                lining=r<.155 ? vec3(.055,.177,.234)+vec3(.08,.18,.21)*smoothstep(.56,.73,y)
                    : r<.18 ? vec3(.045,.06,.07) : vec3(.62,.63,.58);
            }
            if(abs(wall.x-.715)<.096 && abs(y-.442)<.016) lining=vec3(.87,.36,.08);
            if(y<.16) lining=vec3(.13,.17,.18)+.075*step(.56,fract(wall.x*10.));
        } else {
            // Aircraft. Recessed galley cabinets and a pressure door with
            // a small oval light, red release lever and metallic kick plate.
            lining=x>.278 ? vec3(.33,.39,.45) : vec3(.67,.71,.72);
            if(abs(x-.279)<.015 || (x>.28 && abs(fract(y*3.)-.42)<.022))
                lining*=.42;
            float r=length(vec2((wall.x-.5)*.79,y-.701));
            if(r<.106) lining=r<.077 ? vec3(.22,.38,.48) : vec3(.86,.86,.81);
            if(x<.145 && abs(y-.493)<.047) lining=vec3(.23,.27,.29);
            if(x<.118 && abs(y-.498)<.014) lining=vec3(.87,.16,.08);
            if(y<.236) lining=y>.16 ? vec3(.34,.37,.4) : vec3(.074,.102,.13);
        }
        if(y>.893 && x<.267) lining=vec3(.93,.856,.69);
        lining*=.65+.35*smoothstep(.16,.94,y);
    }
    float edge=min(min(p.x,1.-p.x),1.-p.y);
    lining*=.18+.82*smoothstep(.005,.095,edge);
    if(p.y<.029) lining=vec3(.68,.40,.062);
    return lining;
}
)GLSL";
inline const std::string materialGLSL = skyGLSL + doorwayGLSL + R"GLSL(
uniform sampler2DArray surfaceMaps, pavingMaps, spriteMaps;
uniform float textured;
vec3 texel(vec2 uv,float layer) { return texture(surfaceMaps,vec3(uv,layer)).rgb; }

// A ray entering the glass meets the floor, a side wall, or the back wall.
// Window bays share a room on both sides of a mullion. This works without
// authored UVs, including third party OBJs and rotated building previews.
vec3 room(vec2 uv, vec3 view, float dark) {
    vec2 st=uv/vec2(.119,.145);
    float id=hash21(floor(st));
    vec2 f=fract(st);
    vec2 ray=view.xy/max(view.z,.06);
    vec2 hit=(step(vec2(0.),ray)-f)/(ray+vec2(1.e-5));
    float t=min(.69,min(hit.x,hit.y));
    vec2 at=f+ray*t;
    vec3 wall=mix(vec3(.085,.102,.104),vec3(.20,.156,.118),id);
    if(t<.689) wall*=hit.y<hit.x ? (ray.y>0. ? .84:.34):.59;
    else wall*=.56+.44*smoothstep(.02,.04,abs(at.x-.48));
    float blinds=mix(.59,1.,smoothstep(.12,.94,fract(f.y*18.)));
    float blindEdge=step(1.-.76*hash21(floor(st)+vec2(14,7)),f.y);
    wall=mix(wall,vec3(.29,.28,.24)*blinds,blindEdge*.69);
    return wall*(.28*(1.-dark)+vec3(2.3,1.41,.71)*dark*smoothstep(.48,.72,id));
}

vec3 shadeMaterial(vec3 base, vec3 mat, vec3 p, inout vec3 n, vec3 v, float shadow,
                   float dark, float time, vec3 worldP, out float mirror, out vec3 reflectance) {
    int kind=int(mat.z+.5);
    bool windscreen=kind==30;
    if(windscreen) kind=7;
    float rough=clamp(mat.x,.085,1.),metal=mat.y;
    vec3 dp1=dFdx(worldP),dp2=dFdy(worldP);
    if(kind==28) {
        vec2 sight=vec2(dot(v,vec3(n.z,0.,-n.x)), v.y)/max(.24,abs(dot(v,n)));
        mirror=0.;
        reflectance=vec3(0.);
        return doorwayLining(p,sight)*mix(.48,1.25,dark);
    }
    vec3 localN=normalize(cross(dFdx(p),dFdy(p)));
    vec2 uv=abs(localN.y)>.65 ? p.xz : (abs(localN.x)>abs(localN.z) ? p.zy : p.xy);
    if(kind==2 || kind==17 || kind==18 || kind==19) uv=p.xz;
    float fine=1.-smoothstep(.0015,.008,length(fwidth(uv)));
    float grain=(valueNoise(uv*231.)-.5)*fine;
    if(kind==10) cutLeaves(p);
    if(dot(n,v)<0.) n=-n;
    float relief=0., heightScale=0.;
    if(kind==31) {
        // UV and layer are independent of object and camera transforms.
        vec4 pixel=p.z<0. ? vec4(.64,.65,.62,1.) : texture(spriteMaps,p);
        if(pixel.a<.42) discard;
        base*=pixel.rgb/pixel.a;
    } else if(kind==26 || kind==27) {
        vec4 tile=texture(pavingMaps,vec3(p.xz,p.y));
        if(kind==27 && tile.a<.5) discard;
        base=mix(base,tile.rgb,tile.a)*(.97+.10*grain);
        relief=luminance(tile.rgb); heightScale=.00023;
    } else if(kind==25) {
        // Resolve individual blooms close up and converge to the sprite hue
        // once a pixel spans a whole cluster. The pattern is world-locked.
        vec2 bed=worldP.xz*46.;
        float lod=1.-smoothstep(.24,1.4,length(fwidth(bed)));
        float seed=valueNoise(floor(bed)*8.2);
        vec2 d=fract(bed)-.5+.18*(seed-.5);
        float petals=1.-smoothstep(.34,.56,length(d)+.12*grain);
        vec3 bloom=base*(1.04+.43*seed);
        vec3 leaves=vec3(.185,.27,.085);
        float foliageNoise=terrainNoise(worldP.xz*5.7);
        float fleck=(valueNoise(worldP.xz*27.)-.5)*(1.-smoothstep(.5,2.4,length(fwidth(bed))));
        base=mix(base*1.08,mix(leaves,bloom,petals),lod)*(.73+.5*foliageNoise+.24*fleck);
        relief=petals*lod; heightScale=.001;
        rough=.89;
    } else if(kind==1 || kind==14) {
        vec2 xz=worldP.xz;
        float broad=terrainNoise(xz*.18), scrub=terrainNoise(xz*1.53);
        float dry=smoothstep(.30,.75,broad*.72+scrub*.28+grain*.12);
        vec3 grass=mix(vec3(.259,.329,.171),vec3(.506,.474,.295),dry);
        if(textured>.5){
            // A second, rotated field breaks up the regular atlas repetition.
            vec3 a=texel(uv*4.25,0.);
            vec3 b=texel(mat2(.81,.59,-.59,.81)*uv*2.78,0.);
            vec3 tuft=mix(a,b,smoothstep(.24,.71,scrub));
            grass*=mix(vec3(1),clamp(tuft/vec3(.44,.49,.34),.38,1.76),.75);
            relief=luminance(tuft); heightScale=.00046;
        }
        grass*=.77+.32*scrub+.11*valueNoise(xz*8.)+grain*.16;
        vec3 rock=textured>.5 ? texel(uv*3.,2.)*.67 : vec3(.36,.35,.32);
        rock*=.75+.42*scrub;
        float cover=smoothstep(.81,.959,n.y+scrub*.041);
        if(kind==14) {
            // Sheltered gullies retain snow. Windward slopes expose rock.
            float ridge=terrainNoise(xz*.63+worldP.y*.49);
            cover=smoothstep(.81,1.04,n.y+(ridge-.5)*.39+(scrub-.5)*.155);
            base=mix(rock,base*(.82+.21*scrub),cover);
        } else base=mix(rock,grass,cover);
    } else if(kind==2 || kind==17 || kind==18 || kind==19) {
        // Roads carry transverse distance in their local y coordinate.
        float across=abs(p.y);
        float lane=(abs(across-.10)-.032)*64.;
        float rut=exp(-lane*lane);
        float surfaceNoise=terrainNoise(uv*3.6);
        vec3 sampleColor=textured>.5 ? texel(uv*10.,kind==2 ? 1.:kind==18 ? 2.:6.) : vec3(.48);
        relief=luminance(sampleColor);
        heightScale=kind==2 ? .00012:.00032;
        if(kind==19){
            vec2 brick=uv*vec2(137.,188.);
            vec2 footprint=fwidth(brick);
            float resolve=1.-smoothstep(.18,.62,max(footprint.x,footprint.y));
            brick.x+=.5*mod(floor(brick.y),2.);
            vec2 edge=abs(fract(brick)-.5);
            float joint=smoothstep(.39,.49,max(edge.x,edge.y));
            base*=.96+resolve*(hash21(brick)*.29-.08-joint*.36);
            relief=relief*.31-mix(.075,joint*.33,resolve);
        }
        base*=.80+.24*surfaceNoise+grain*.13;
        base*=.64+.76*relief;
        if(kind==2) {
            base*=1.-.088*rut+.08*smoothstep(.16,.20,across);
            rough=clamp(.88-.21*rut-.09*surfaceNoise,.4,1.);
        } else if(kind!=19) {
            base*=1.-.14*rut;
            if(kind==17) base=mix(base,vec3(.35,.39,.21),.38*(1.-smoothstep(.01,.065,across)));
        }
    } else if(kind==3 || kind==4 || kind==5 || kind==6 || kind==10 || kind==15) {
        if(kind==4) {
            vec2 joint=abs(fract(uv*4.)-.5);
            base*=1.-.15*fine*smoothstep(.486,.499,max(joint.x,joint.y));
        }
        if(textured>.5) {
            float layer=kind==3 ? 2.:kind==4 ? 3.:kind==5 ? 4.:kind==6 ? 5.:kind==15 ? 6.:7.;
            float freq=kind==3 ? 22.:kind==4 ? 6.:kind==5 ? 16.:kind==6 ? 9.:kind==15 ? 6.:15.;
            vec3 detail=texel(uv*freq,layer);
            relief=luminance(detail);
            heightScale=kind==4 ? .000105:kind==10 ? .00025:.00049;
            if(kind==5) base*=detail/vec3(.50,.407,.35);
            else if(kind==6) base*=detail/.31;
            else if(kind==10) base*=mix(vec3(.88),detail/vec3(.282,.36,.20),.69);
            else base*=mix(vec3(1),detail/(kind==4 ? .63:.51),.81);
        }
        base*=.97+grain*.095;
        if(kind==3) base*=.75+.41*valueNoise(uv*36.);
        if(kind==10) base*=.76+.46*valueNoise(p.xz*21.+p.y*16.);
    } else if(kind==11) {
        base*=.61+.63*valueNoise(vec2(uv.x*215.,uv.y*14.));
    } else if(kind==8 || kind==12) {
        // Longitudinal brushing, subtle panel variation and specular antialiasing.
        float brushed=(valueNoise(uv*vec2(27.,1980.))-.5)*fine;
        base*=1.+brushed*(kind==8 ? .105:.024);
        rough=clamp(rough+brushed*.09+grain*.04,.12,1.);
    }
    if(heightScale>0.) {
        vec3 r1=cross(dp2,n),r2=cross(n,dp1);
        float det=dot(dp1,r1);
        if(abs(det)>1.e-13)
            n=normalize(abs(det)*n-heightScale*sign(det)*(dFdx(relief)*r1+dFdy(relief)*r2));
    }
    if(kind==9) {
        // Water on a model and on the adjoining channel shares one wave field.
        vec2 q=worldP.xz;
        float t=time;
        vec2 warp=vec2(valueNoise(q*1.7+.23*t),valueNoise(q*2.7-.27*t))-.5;
        q+=warp*.088;
        vec2 wave=vec2(cos(dot(q,vec2(8.,3.))+t*.71),sin(dot(q,vec2(2.,15.))-t*.86))*.32;
        wave+=vec2(sin(dot(q,vec2(26.,-17.))+t*1.3),cos(q.y*24.+t))*.26;
        wave+=(vec2(terrainNoise(q*33.+t*.72),terrainNoise(q*39.-t*.69))-.5)*2.6+warp;
        n=normalize(vec3(wave.x*.048,1.,wave.y*.052));
        base=mix(vec3(.051,.18,.207),vec3(.078,.255,.245),terrainNoise(q*.39));
        rough=.135;
    }
    rough=min(1.,rough+.28*min(1.,length(fwidth(n))));
    vec3 albedo=pow(clamp(base,0.,1.),vec3(2.2));
    reflectance=albedo*(1.-.43*metal);
    vec3 h=normalize(v+sunDir);
    float nl=max(dot(n,sunDir),0.),nv=clamp(dot(n,v),.01,1.),nh=max(dot(n,h),0.);
    float vh=clamp(dot(v,h),0.,1.);
    vec3 f0=mix(vec3(.04),albedo,metal),f=f0+(1.-f0)*pow(1.-vh,5.);
    float a=rough*rough,aa=a*a,den=nh*nh*(aa-1.)+1.;
    float distribution=aa/max(.0000001,3.141593*den*den);
    float k=(rough+1.)*(rough+1.)/8.;
    float geometry=nv/(nv*(1.-k)+k)*nl/(nl*(1.-k)+k);
    vec3 spec=f*(distribution*geometry/max(.001,4.*nl*nv));
    vec3 diffuse=(1.-f)*(1.-metal)*albedo/3.141593;
    float sun=(1.-shadow*.97)*(1.-dark*.987);
    vec3 lit=(diffuse+spec)*sunColor*4.25*nl*sun;
    float hemi=.5+.5*n.y;
    vec3 ambient=mix(vec3(.092,.085,.066),vec3(.234,.317,.424),hemi);
    float groundBounce=clamp(1.-.21*shadow,.6,1.);
    lit+=albedo*ambient*groundBounce*(1.-dark*.81)*(1.-.38*metal);
    if(kind==31) {
        // The source already contains baked shading. Keep shaded facades
        // readable and avoid burning out light-coloured roofs in sunlight.
        lit=mix(lit,albedo*(.68-.23*shadow)*(1.-.90*dark),.49);
        // Only sprites with native window or signal colours carry a mask.
        float offset=2.*(p.z-floor(p.z+.5));
        if(dark>.001 && offset>.001) {
            vec4 lamp=texture(spriteMaps,p+vec3(offset,0.,0.));
            lit+=lamp.rgb*lamp.rgb/max(.001,lamp.a)*dark*1.75;
        }
    }
    vec3 reflection=reflect(-v,n);
    vec3 env=skyLight(reflection,dark);
    if ((kind==7 || kind==16 || kind==21 || kind==8) && reflection.y>.018) {
        vec2 skyUV=reflection.xz/(reflection.y+.035)*1.31+vec2(7.,31.);
        float alpha=smoothstep(.47,.65,terrainNoise(skyUV))*smoothstep(.025,.17,reflection.y);
        env=mix(env,vec3(1.2,1.24,1.29)*mix(1.,.04,dark),alpha*.9);
    }
    vec3 fresnel=f0+(max(vec3(1.-rough),f0)-f0)*pow(1.-nv,5.);
    lit+=mix(env,ambient*(1.-dark*.81),rough)*fresnel*(1.-rough*.79)*(.54+metal*.43);
    mirror=.24*metal*(1.-rough);
    if(kind==7 || kind==16 || kind==21) {
        vec3 tangent=normalize(vec3(n.z,.0001,-n.x));
        vec3 sight=vec3(dot(v,tangent),v.y,nv);
        vec3 inside=kind==16 ? room(uv,sight,dark) : albedo*(.22-.11*dark);
        if(windscreen) {
            // Local cab coordinates. The dash sits closer to the
            // glass than the seat and partition. The far mesh uses glass.
            vec2 slope=clamp(sight.xy/max(.35,nv),-1.5,1.5);
            vec2 pane=vec2(p.x*sign(p.z),p.y);
            vec2 wall=pane-slope*.052;
            vec2 seat=abs(pane-slope*.035-vec2(.023,.083));
            vec2 desk=pane-slope*.012;
            float back=1.-smoothstep(.009,.011,abs(wall.x+.002));
            back*=1.-smoothstep(.015,.017,abs(wall.y-.088));
            float chair=1.-smoothstep(.007,.009,max(seat.x,.57*seat.y));
            float visor=smoothstep(.101,.109,pane.y+.003*slope.y);
            float rim=1.-smoothstep(.0002,.0013,abs(desk.y-.075));
            inside=albedo*mix(.33,.19,visor)+vec3(.021,.029,.032)*back;
            inside*=1.-.67*chair;
            inside=mix(inside,vec3(.009,.016,.02),1.-smoothstep(.071,.075,desk.y));
            inside=(inside+vec3(.022,.027,.028)*rim)*mix(1.,.2,dark);
        }
        if(kind==21) {
            // Project the view onto the opposite carriage wall and nearer poles.
            // The coordinates follow each car, even when it reverses.
            vec2 slope=sight.xy/max(.18,nv);
            vec2 back=uv-.086*slope;
            float upper=smoothstep(.094,.105,back.y);
            float post=abs(fract((uv.x-.046*slope.x)*11.4+.5)-.5);
            float rail=1.-smoothstep(.003,.012,post);
            float tube=1.-smoothstep(.0007,.002,abs(back.y-.112));
            vec3 lining=mix(vec3(.16,.21,.22),vec3(.50,.49,.42),upper);
            lining*=.58+.42*smoothstep(.059,.079,back.y);
            lining+=vec3(.72,.71,.62)*tube;
            inside=mix(lining,vec3(.084,.072,.054),rail)*mix(.096,1.15,dark);
        }
        float fr=.075+.70*pow(1.-nv,3.5);
        lit=inside*(1.-fr)+env*fr*(.86-.32*shadow);
        mirror=.17+fr*.68;
    }
    if(kind==9) {
        mirror=.12+.76*pow(1.-nv,3.);
        lit=mix(lit,env,mirror*.81);
    }
    if(kind==10 || kind==20) {
        lit+=albedo*(.12+.53*max(dot(-n,sunDir),0.))*sun;
    }
    if(kind==13) {
        lit=albedo*mix(3.4,4.4,dark);
        mirror=0.;
    }
    return lit;
}
)GLSL";

inline const char *materialVS = R"GLSL(#version 150
in vec3 position, normal, vertexColor, surface, texCoord;
uniform mat4 vp, lightVP, lightFarVP;
out vec3 fragColor, fragNormal, worldPos, fragMaterial, localPos;
out vec4 shadowPos, shadowFarPos;
void main(){
    worldPos=position; localPos=texCoord; fragMaterial=surface;
    fragColor=vertexColor; fragNormal=normal;
    shadowPos=lightVP*vec4(position,1);
    shadowFarPos=lightFarVP*vec4(position,1);
    gl_Position=vp*vec4(position,1);
}
)GLSL";
inline const std::string worldFS = std::string(R"GLSL(#version 150
in vec3 fragColor, fragNormal, worldPos, fragMaterial, localPos;
in vec4 shadowPos, shadowFarPos;
uniform sampler2D shadowMap, shadowMapFar;
uniform vec3 eye;
uniform float night, time;
uniform int shadowCascades;
uniform sampler2D lampGrid;
uniform ivec2 lampOrigin;
uniform int beamCount;
uniform vec3 beamOrigin[8],beamDir[8];
out vec4 outColor, outSurface;
)GLSL") + materialGLSL + R"GLSL(
float filteredShadow(sampler2D depths,vec3 sc,float texel) {
    // Compare the receiver plane at the texel centre. A separable tent
    // weights samples continuously as a wheel or a branch crosses the grid.
    vec3 dx=dFdx(sc),dy=dFdy(sc);
    float det=dx.x*dy.y-dx.y*dy.x;
    vec2 gradient=abs(det)>1e-14 ? vec2(dy.y*dx.z-dx.y*dy.z,dx.x*dy.z-dy.x*dx.z)/det : vec2(0);
    gradient=clamp(gradient,vec2(-5),vec2(5));
    float shade=0.,weight=0.;
    if(sc.x>.001&&sc.x<.999&&sc.y>.001&&sc.y<.999&&sc.z>0.&&sc.z<1.){
        vec2 center=floor(sc.xy/texel)+.5;
        for(int x=-1;x<=1;x++) for(int y=-1;y<=1;y++) {
            vec2 at=(center+vec2(x,y))*texel;
            vec2 tent=1.52-abs(at-sc.xy)/texel;
            float w=tent.x*tent.y;
            shade+=w*step(texture(depths,at).r,sc.z+dot(gradient,at-sc.xy)-.000004);
            weight+=w;
        }
    }
    return shade/max(weight,.001);
}
void main() {
    vec3 mat=fragMaterial;
    if(mat.z<-.5) {
        // Overlapping rounded lobes. Fade at grazing angles, break up each
        // silhouette with noise fixed to the expanding object, and use both
        // sides as thin layers rather than writing an opaque depth.
        vec3 view=normalize(eye-worldPos);
        float angle=abs(dot(normalize(fragNormal),view));
        vec2 uv=(localPos.xy+vec2(.65,-.42)*localPos.z)*88.;
        float mass=terrainNoise(uv)+.34*valueNoise(uv.yx*2.8);
        float edge=smoothstep(.04,.97,angle)*smoothstep(.18,1.02,mass);
        float coverage=1.-exp(-mat.y*edge*.85);
        vec3 light=pow(max(fragColor,vec3(0)),vec3(2.2))*(.90+.22*mass);
        outColor=vec4(light*mix(1.,.085,night),coverage);
        outSurface=vec4(0.);
        return;
    }
    if(mat.x<0.) {
        if(any(notEqual(ivec2(gl_FragCoord.xy)&ivec2(1),ivec2(0)))) discard;
        mat.x=-1.-mat.x;
    }
    vec3 n=normalize(fragNormal),v=normalize(eye-worldPos);
    vec3 sc=shadowPos.xyz*.5+.5;
    vec3 farSC=shadowFarPos.xyz*.5+.5;
    float edge=max(abs(sc.x-.5),abs(sc.y-.5));
    float fade=smoothstep(.42,.49,edge);
    float shadow=0.;
    if(shadowCascades>0){
        float closeShade=filteredShadow(shadowMap,sc,1./float(textureSize(shadowMap,0).x));
        float farShade=shadowCascades>1 ? filteredShadow(shadowMapFar,farSC,1./float(textureSize(shadowMapFar,0).x)) : 0.;
        shadow=mix(closeShade,farShade,fade);
    }
    float mirror;
    vec3 reflectance;
    vec3 lit=shadeMaterial(fragColor,mat,localPos,n,v,shadow,night,time,worldPos,mirror,reflectance);
    if(night>.5) {
        for(int i=0;i<8;i++) {
            if(i>=beamCount) break;
            vec3 delta=worldPos-beamOrigin[i];
            float d2=dot(delta,delta);
            if(d2<3.24) {
                vec3 ray=delta*inversesqrt(max(.0001,d2));
                float cone=smoothstep(.936,.989,dot(ray,beamDir[i]));
                float falloff=(1.-smoothstep(.4,3.24,d2))/(d2+.042);
                lit+=reflectance*vec3(.79,.76,.66)*max(dot(-n,ray),0.)*falloff*cone;
            }
        }
        ivec2 cell=ivec2(floor(worldPos.xz))-lampOrigin;
        ivec2 extent=textureSize(lampGrid,0);
        extent.y/=2;
        if(all(greaterThan(cell,ivec2(0))) && all(lessThan(cell,extent-ivec2(1)))) {
            for(int z=-1;z<=1;z++) for(int x=-1;x<=1;x++) {
                ivec2 tile=cell+ivec2(x,z);
                for(int layer=0;layer<2;layer++) {
                    vec4 lamp=texelFetch(lampGrid,tile+ivec2(0,layer*extent.y),0);
                    if(lamp.w==0.) break;
                    vec3 delta=lamp.xyz-worldPos;
                    float d2=dot(delta,delta);
                    if(d2>=lamp.w*lamp.w || delta.y<=0.) continue;
                    vec3 l=delta*inversesqrt(max(.0001,d2));
                    float cone=smoothstep(.1,.54,l.y);
                    vec3 tint=lamp.w<.50 ? vec3(.49,.48,.41) : vec3(1.,.69,.35);
                    lit+=reflectance*tint*max(dot(n,l),0.)*(1.-smoothstep(.12,lamp.w*lamp.w,d2))*cone*.17/(d2+.03);
                }
            }
        }
    }
    float dist=length(eye-worldPos);
    float fog=1.-exp(-dist*.00135-pow(dist*.0051,2.1));
    vec3 haze=skyLight(normalize(vec3(-v.x,.046,-v.z)),night);
    lit=mix(lit,haze*.83,min(.987,fog));
    outColor=vec4(clamp(lit,0.,14.),1.);
    outSurface=vec4(n*.5+.5,mirror*(1.-fog));
}
)GLSL";
inline const std::string objectFS = std::string(R"GLSL(#version 150
in vec3 fragColor, fragNormal, worldPos, fragMaterial, localPos;
uniform vec3 eye;
out vec4 outColor;
)GLSL") + materialGLSL + R"GLSL(
void main(){
    vec3 n=normalize(fragNormal);
    float mirror;
    vec3 reflectance;
    vec3 lit=shadeMaterial(fragColor,fragMaterial,localPos,n,normalize(eye-worldPos),
                           0.,0.,0.,worldPos,mirror,reflectance);
    outColor=vec4(displayColor(lit),1);
}
)GLSL";
inline const std::string skyFS = std::string(R"GLSL(#version 150
in vec2 uv;
uniform vec3 forward,right,up;
uniform float aspect,night,tanHalfFov;
out vec4 outColor,outSurface;
)GLSL") + skyGLSL + R"GLSL(
void main(){
    vec2 p=uv*2.-1.;
    vec3 d=normalize(forward+(p.x*aspect*right+p.y*up)*tanHalfFov);
    outColor=vec4(cloudSky(d,night),1.);
    outSurface=vec4(0.);
}
)GLSL";

// View-space geometry is reconstructed from the resolved 24-bit depth. The
// tone map runs once after MSAA, local occlusion, reflections and lens glow.
// UI and native 2D use their own output pass, bypassing all of these effects.
inline const std::string finishFS = std::string(R"GLSL(#version 150
in vec2 uv;
uniform sampler2D radiance, depthBuffer, surfaces;
uniform float exposure;
uniform mat3 eyeBasis;
uniform vec2 lens, clip;
out vec4 outColor;
)GLSL") + skyGLSL + R"GLSL(
float distanceAt(vec2 at) {
    return clip.x/(1.-texture(depthBuffer,at).r*(1.-clip.x/clip.y));
}
vec3 positionAt(vec2 at) { return vec3((at*2.-1.)*lens,1.)*distanceAt(at); }

const int aoSamples=14, reflectionSteps=19;
const float stepGrowth=1.32;
float obscurance(vec3 p,vec3 n,vec2 pixel,float seed) {
    // Distribute a short spiral in projected metres. Reject distant layers
    // across silhouettes and self-intersections on the tangent plane.
    // Continue shrinking the kernel at dashboard distances. The original
    // minimum was nearly a metre wide inside the cab.
    float radius=clamp(.048*p.z,p.z<.12 ? .002 : .038,.57);
    float pixels=clamp(.5*radius/(p.z*lens.y*pixel.y),2.,58.);
    vec2 dir=vec2(cos(seed),sin(seed));
    float sum=0.;
    for(int i=0;i<aoSamples;i++){
        float f=(float(i)+.6)/float(aoSamples);
        vec2 at=uv+dir*pixel*(1.5+pixels*f*f);
        vec3 delta=positionAt(at)-p;
        float r2=dot(delta,delta);
        float horizon=max(0.,dot(n,delta)*inversesqrt(r2+1.e-9)-.105);
        sum+=horizon*max(0.,1.-r2/(radius*radius));
        dir=mat2(-.73737,.67549,-.67549,-.73737)*dir;
    }
    return clamp(1.-sum*(2.25/float(aoSamples)),.42,1.);
}
vec4 trace(vec3 p,vec3 n) {
    vec3 dir=reflect(normalize(p),n);
    float stepSize=max(.0025,.005*p.z);
    vec3 q=p+n*stepSize*1.4;
    float prev=0.;
    for(int i=0;i<reflectionSteps;i++) {
        q+=dir*stepSize;
        if(q.z<=clip.x) break;
        vec2 at=.5+.5*q.xy/(q.z*lens);
        vec2 border=min(at,1.-at);
        if(min(border.x,border.y)<.002) break;
        float gap=q.z-distanceAt(at);
        if(gap>0. && prev<=0. && gap<stepSize*1.7 && i>0){
            vec3 hit=q-dir*stepSize*clamp(gap/(gap-prev),0.,1.);
            vec2 ref=.5+.5*hit.xy/(hit.z*lens);
            float confidence=smoothstep(.002,.10,min(border.x,border.y));
            return vec4(textureLod(radiance,ref,1.3).rgb,confidence);
        }
        prev=gap;
        stepSize*=stepGrowth;
    }
    return vec4(0.);
}
vec3 screenEffects(vec3 c, float noise) {
    vec2 pixel=1./vec2(textureSize(radiance,0));
    vec3 p=positionAt(uv);
    if(p.z<180.) {
        vec4 props=texture(surfaces,uv);
        vec3 n=normalize((props.xyz*2.-1.)*eyeBasis);
        if(props.w>.035 && p.z<44.){
            vec4 ref=trace(p,n);
            c=mix(c,ref.rgb,props.w*ref.a*(1.-smoothstep(26.,44.,p.z)));
        }
        float ao=obscurance(p,n,pixel,noise*6.283185);
        c*=mix(ao,1.,smoothstep(.69,1.6,luminance(c)));
    }
    vec3 glow=textureLod(radiance,uv,2.).rgb*.56+textureLod(radiance,uv,4.).rgb*.44;
    return c+max(glow-.74,vec3(0))*.095;
}
void main(){
    vec3 c=textureLod(radiance,uv,0.).rgb;
    float noise=fract(52.982*fract(dot(gl_FragCoord.xy,vec2(.06711056,.00583715))));
    c=screenEffects(c,noise);
    vec2 offset=uv-.5;
    c*=1.-.23*dot(offset,offset);
    c=displayColor(c*exposure);
    outColor=vec4(c+(noise-.5)/255.,1);
}
)GLSL";
} // namespace s3d
