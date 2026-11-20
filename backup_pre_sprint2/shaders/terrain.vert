#include "common.glsl"
// CDLOD: a unit grid is scaled per node; odd vertices morph toward coarser neighbours near the LOD boundary.
layout(location = 0) in vec2 aGrid;   // 0..1
struct Node { vec4 offsetScale; vec4 morph; };  // xy offset, z size, w grid N; morph: x start, y end
layout(std430, binding = 3) readonly buffer Nodes { Node uNodes[]; };
uniform int uNodeOffset;
layout(binding = 4) uniform sampler2D uHeight;
uniform vec4 uWorldToUv;   // xy scale, zw offset
uniform float uHeightBias;
uniform mat4 uLightViewProj;
out gl_PerVertex { invariant vec4 gl_Position; float gl_ClipDistance[1]; };
out vec3 vPos;
out float vViewZ;

float heightAt(vec2 xz) { return textureLod(uHeight, xz * uWorldToUv.xy + uWorldToUv.zw, 0.0).r + uHeightBias; }

void main() {
    Node n = uNodes[uNodeOffset + gl_InstanceID];
    float N = n.offsetScale.w;
    vec2 xz = n.offsetScale.xy + aGrid * n.offsetScale.z;
    float d = distance(vec3(xz.x, 0.0, xz.y), vec3(uCamPos.x, 0.0, uCamPos.z));
    float k = saturate((d - n.morph.x) / max(n.morph.y - n.morph.x, 1.0));
    vec2 gridPos = aGrid * N;
    vec2 snapped = floor(gridPos * .5) * 2.0;
    vec2 m = xz + (snapped - gridPos) * (n.offsetScale.z / N) * k;
    vec3 P = vec3(m.x, heightAt(m), m.y);
    vPos = P;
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
