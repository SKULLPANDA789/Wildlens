#include "common.glsl"
out gl_PerVertex { invariant vec4 gl_Position; };
out vec3 vPos;
out float vViewZ;
layout(location = 0) in vec2 aGrid;
uniform vec4 uRect; // xz min, size
void main() {
    vec2 xz = uRect.xy + aGrid * uRect.zw;
    vec3 P = vec3(xz.x, WATER_LEVEL, xz.y);
    vPos = P;
    vec4 vp = uView * vec4(P, 1.0);
    vViewZ = -vp.z;
    gl_Position = uProj * vp;
}
