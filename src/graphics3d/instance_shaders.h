#pragma once
#include "gpu_meadow.h"
#include "instance_pose.h"

namespace s3d {
// Both the scene and its map overlays use this projection. At large world
// coordinates independent dot products for clip.z and clip.w lose more
// precision than the distance between train windows and bodywork.
inline const std::string cameraGLSL = R"GLSL(
uniform vec3 eye;
uniform mat3 eyeBasis;
uniform vec4 lensClip;
vec4 cameraClip(vec3 relative) {
    vec3 v=relative*eyeBasis;
    return vec4(v.xy*lensClip.xy, v.z*lensClip.z+lensClip.w, v.z);
}
)GLSL";
// 32 * 7 vec4 plus three matrices fits the OpenGL 3.2 core minimum of
// 1024 vertex uniform components. No dependency on newer attribute divisors.
constexpr int posesPerDraw = 32;
inline const std::string instanceGLSL = "#version 150\n" + meadowGLSL + R"GLSL(
in vec3 position, normal, vertexColor, surface, texCoord;
uniform int drawKind;
uniform vec4 poses[)GLSL" + std::to_string(posesPerDraw * poseVectors) +
                                        R"GLSL(];
void vertexData(vec3 reference,out vec3 p,out vec3 n,out vec3 c,out vec3 mat,out vec3 uvw) {
    int i=gl_InstanceID*7;
    if(drawKind==2) {
        meadowVertex(poses[i],poses[i+1],poses[i+2].x,p,n,c);
        mat=vec3(.85,0.,20.);
        uvw=p;
        p-=reference;
        return;
    }
    mat=surface;
    uvw=texCoord;
    if(drawKind==1) {
        vec4 x=poses[i],y=poses[i+1],z=poses[i+2];
        vec4 origin=poses[i+3],tint=poses[i+4];
        mat3 r=mat3(x.xyz,y.xyz,z.xyz);
        vec3 scale=vec3(x.w,y.w,z.w);
        vec3 local=position, localNormal=normal;
        if(mat.z>=64.) {
            // Rotate both geometry and normals before the aircraft's bank,
            // pitch and yaw. The shadow and radiance passes share this code.
            float yaw=fract(mat.z)*6.2831853;
            float h=sqrt(max(0.,1.-texCoord.z*texCoord.z));
            vec3 axis=vec3(sin(yaw)*h,texCoord.z,cos(yaw)*h);
            vec3 across=vec3(cos(yaw),0,-sin(yaw));
            vec3 pivot=across*texCoord.x+cross(axis,across)*texCoord.y;
            float a=fract(-origin.w)*12.5663706;
            float s=sin(a), c1=cos(a)-1.;
            vec3 d=position-pivot;
            local+=c1*(d-axis*dot(axis,d))+s*cross(axis,d);
            localNormal+=c1*(normal-axis*dot(axis,normal))+s*cross(axis,normal);
            mat.z=floor(mat.z)-64.;
            uvw=position;
        } else if(mat.z>=32.) {
            mat.z-=32.;
            uvw=position;
            int side=position.x<0. ? 8 : 16;
            if((int(-origin.w)&side)!=0) {
                float open=fract(-origin.w)*2.;
                // Each vertex slides until it meets the pocket. Even the
                // glazing and stripes stay inside the original aperture.
                float dz=texCoord.x*open, limit=texCoord.y-position.z;
                // The last fraction of motion can round to zero in origin.w.
                // The original travel still gives the correct pocket direction.
                local.z+=texCoord.x<0. ? max(dz,limit) : min(dz,limit);
            }
        }
        // Subtract the eye before adding any millimetre-scale details.
        p=(origin.xyz-reference)+r*(local*scale);
        n=normalize(r*(localNormal/scale));
        c=vertexColor;
        vec4 body=poses[i+5],stripe=poses[i+6];
        if(body.w>=0. || stripe.w>=0.) {
            vec3 rgb=floor(clamp(vertexColor,0.,1.)*255.+.5);
            float key=dot(rgb,vec3(65536.,256.,1.));
            if(key==body.w) c=body.xyz;
            else if(key==stripe.w) c=stripe.xyz;
        }
        if((mat.z>=22. && mat.z<=24.) || mat.z==29.) {
            int ends=int(-origin.w);
            bool front=(position.z>0.)!=((ends&4)!=0);
            bool head=front && (ends&1)!=0 && mat.z!=24.;
            bool tail=!front && (ends&2)!=0 && mat.z!=23. && mat.z!=29.;
            vec3 bulb=mat.z==29. ? vec3(255,182,53) : vec3(255,245,216);
            c=(head ? bulb : tail ? vec3(255,32,17) : vec3(54,60,62))/255.;
            mat=head||tail ? vec3(.85,0.,13.) : vec3(.12,.25,7.);
        }
        if(tint.w<0.) {
            mat=vec3(1.,-tint.w,-1.);
            uvw=position;
        } else c=mix(c,tint.xyz,tint.w);
        if(origin.w>.5) mat.x=-1.-mat.x;
    } else {
        p=position-reference;
        n=normal;
        c=vertexColor;
    }
}
)GLSL";

inline const std::string worldVS = instanceGLSL + cameraGLSL + R"GLSL(
uniform mat4 lightVP, lightFarVP;
out vec3 fragColor, fragNormal, worldPos, fragMaterial, localPos;
out vec4 shadowPos, shadowFarPos;
void main(){
    vec3 relative;
    vertexData(eye,relative,fragNormal,fragColor,fragMaterial,localPos);
    gl_Position=cameraClip(relative);
    worldPos=relative+eye;
    shadowPos=lightVP*vec4(worldPos,1);
    shadowFarPos=lightFarVP*vec4(worldPos,1);
}
)GLSL";

inline const std::string shadowVS = instanceGLSL + R"GLSL(
uniform mat4 vp;
out vec3 localPos;
flat out int leaves;
void main(){
    vec3 p,n,c,mat;
    vertexData(vec3(0),p,n,c,mat,localPos);
    int kind=int(mat.z+.5);
    leaves=(mat.x<0. || kind==27) ? -1 : kind==10 ? 1 : kind==31 ? 2 : 0;
    gl_Position=vp*vec4(p,1);
}
)GLSL";
} // namespace s3d
