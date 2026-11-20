#include "common.glsl"
// Camera-facing tree impostor. Vertex data is synthesised; the bake stores 8 azimuth views per model.
struct Inst { vec4 posScale; vec4 quat; vec4 extra; };
layout(std430, binding = 1) readonly buffer Instances { Inst uInst[]; };
uniform int uInstOffset;
uniform vec3 uBoundsMin;    // model-space bounds of the baked view
uniform vec3 uBoundsMax;
uniform mat4 uLightViewProj;
uniform vec3 uFacingPos;    // camera for the main view; sun-side point for shadows
out gl_PerVertex { invariant vec4 gl_Position; float gl_ClipDistance[1]; };
out vec3 vPos;
out vec2 vUv;
flat out float vLayer;
out vec3 vRight;
out vec3 vFwd;
out float vTint;
out float vViewZ;

void main() {
    Inst I = uInst[uInstOffset + gl_InstanceID];
    float scale = I.posScale.w;
    vec3 base = I.posScale.xyz;
    vec2 corner = vec2((gl_VertexID == 1 || gl_VertexID == 2 || gl_VertexID == 4) ? 1.0 : 0.0, (gl_VertexID == 2 || gl_VertexID >= 4) ? 1.0 : 0.0);
    // Instance yaw from its quaternion (trees only rotate about Y).
    float yaw = 2.0 * atan(I.quat.y, I.quat.w);
    vec3 toCam = uFacingPos - base;
    toCam.y = 0.0;
    float len = length(toCam);
    vec3 fwd = len > 1e-3 ? toCam / len : vec3(0, 0, 1);
    vec3 right = vec3(fwd.z, 0.0, -fwd.x);
    float az = atan(fwd.x, fwd.z) - yaw;
    float l = mod(az / (2.0 * PI) * 8.0 + 0.5, 8.0);
    vLayer = floor(l);
    float halfW = max(uBoundsMax.x - uBoundsMin.x, uBoundsMax.z - uBoundsMin.z) * .5 * scale * 1.1;
    float bot = uBoundsMin.y * scale, top = uBoundsMax.y * scale * 1.02;
    vec3 P = base + right * (corner.x * 2.0 - 1.0) * halfW + vec3(0, mix(bot, top, corner.y), 0);
    // Gentle sway so that distant woodland is not frozen.
    float gust = windGust(base.xz, uSunDir.w) * uWind.z;
    P.xz += uWind.xy * corner.y * corner.y * gust * .12;
    vPos = P;
    vUv = corner;
    vRight = right;
    vFwd = fwd;
    vTint = I.extra.x;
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
