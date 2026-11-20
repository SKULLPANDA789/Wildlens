#include "common.glsl"
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec4 aNormal;
layout(location = 2) in vec4 aTangent;
layout(location = 3) in vec2 aUv;
layout(location = 4) in vec4 aJointsF;       // joint indices 0..255 as floats: an integer attribute is mis-delivered by Intel UHD (see assets.cpp)
layout(location = 5) in vec4 aWeights;

out gl_PerVertex { invariant vec4 gl_Position; float gl_ClipDistance[1]; };
out vec3 vPos;
out vec3 vNormal;
out vec4 vTangent;
out vec2 vUv;
out float vTint;
out float vViewZ;

#ifdef SKINNED
layout(std430, binding = 2) readonly buffer Joints { mat4 uJoints[]; };
uniform int uJointOffset;
uniform mat4 uModel;
uniform float uTintValue;
#ifdef FUR
uniform float uShellT;
uniform float uFurLen;
uniform uint uNoFurMask;
out float vFurMask;
#endif
#else
struct Inst { vec4 posScale; vec4 quat; vec4 extra; };
layout(std430, binding = 1) readonly buffer Instances { Inst uInst[]; };
uniform int uInstOffset;
uniform float uWindAmount;
vec3 qrot(vec4 q, vec3 v) { return v + 2.0 * cross(q.xyz, cross(q.xyz, v) + q.w * v); }
#endif
uniform mat4 uLightViewProj;   // shadow pass only

void main() {
    vec3 N = aNormal.xyz, T = aTangent.xyz, P;
#ifdef SKINNED
    uvec4 aJoints = uvec4(aJointsF + vec4(0.5));
    // Dividing by the sum matters: 8-bit weights can total 256/255, and that error would otherwise multiply the
    // animal's whole world position, throwing vertices metres away from the body.
    float wSum = aWeights.x + aWeights.y + aWeights.z + aWeights.w;
    mat4 skin = (aWeights.x * uJoints[uJointOffset + int(aJoints.x)] + aWeights.y * uJoints[uJointOffset + int(aJoints.y)] +
                 aWeights.z * uJoints[uJointOffset + int(aJoints.z)] + aWeights.w * uJoints[uJointOffset + int(aJoints.w)]) / wSum;
    mat4 M = uModel * skin;
    P = (M * vec4(aPos, 1.0)).xyz;
    mat3 nm = mat3(M);
    N = normalize(nm * N);
    T = normalize(nm * T);
    vTint = uTintValue;
#ifdef FUR
    // Antlers and hooves stay bare: their joints are listed in a per-species bit mask.
    float bare = 0.0;
    for (int k = 0; k < 4; k++)
        if ((uNoFurMask & (1u << aJoints[k])) != 0u) bare += aWeights[k];
    vFurMask = 1.0 - bare / wSum;
    // Hair lies back along the body: the shells shear toward the tail and droop, so strands appear as slanted lines.
    vec3 comb = normalize(mat3(uModel) * vec3(0.0, -.3, -1.0));
    P += (N * .55 + comb * 1.5) * uFurLen * uShellT * vFurMask;
    P.y -= uFurLen * .3 * uShellT * uShellT;
#endif
#else
    Inst I = uInst[uInstOffset + gl_InstanceID];
    P = qrot(I.quat, aPos * I.posScale.w) + I.posScale.xyz;
    N = qrot(I.quat, N);
    T = qrot(I.quat, T);
    vTint = I.extra.x;
    if (uWindAmount > 0.0) {
        // Tree-level bend plus per-spray flutter; both driven by the same travelling gust field.
        float t = uSunDir.w;
        float gust = windGust(I.posScale.xz, t) * uWind.z;
        float h = aPos.y * I.posScale.w;
        float bend = h * h * .00055 * gust * uWindAmount;
        P.xz += uWind.xy * bend;
        float phase = aWeights.z * 6.283 + I.extra.y;
        float fl = sin(t * (2.1 + aWeights.z) + phase + P.x * .4) * aWeights.x * .035 + sin(t * 5.3 + phase * 2.0) * aWeights.y * .012;
        P += vec3(uWind.x, .35, uWind.y) * fl * (gust + .15) * uWindAmount;
    }
#endif
    vPos = P;
    vNormal = N;
    vTangent = vec4(T, aTangent.w);
    vUv = aUv;
    gl_ClipDistance[0] = dot(vec4(P, 1.0), uClip);
#ifdef SHADOW_PASS
    gl_Position = uLightViewProj * vec4(P, 1.0);
    vViewZ = 0.0;
#else
    vec4 vp = uView * vec4(P, 1.0);
    vViewZ = -vp.z;
    gl_Position = uProj * vp;
#endif
}
