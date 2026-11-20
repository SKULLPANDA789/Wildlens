#include "common.glsl"
// Half-resolution horizon-style AO from the depth prepass. Only attenuates ambient light.
in vec2 vUv;
layout(location = 0) out float outAo;
layout(binding = 0) uniform sampler2D uDepth;
uniform vec2 uNoiseOff;

vec3 viewPos(vec2 uv) {
    float d = textureLod(uDepth, uv, 0.0).r;
    float z = uCamPos.w / max(d, 1e-7);
    vec2 ndc = uv * 2.0 - 1.0;
    return vec3(ndc.x * z / uProj[0][0], ndc.y * z / uProj[1][1], -z);
}

void main() {
    vec3 P = viewPos(vUv);
    float depthZ = -P.z;
    if (depthZ > 300.0) { outAo = 1.0; return; }
    vec2 px = uViewport.zw * 2.0;
    vec3 N = normalize(cross(viewPos(vUv + vec2(px.x, 0)) - P, viewPos(vUv + vec2(0, px.y)) - P));
    float radius = clamp(depthZ * .035, .35, 2.4);
    float rPx = radius * uProj[1][1] / depthZ * .5;   // radius in uv
    rPx = clamp(rPx, px.y * 3.0, .09);
    float rnd = hash12(gl_FragCoord.xy + uNoiseOff) * 6.283;
    float occ = 0.0;
    const int DIRS = 6, STEPS = 3;
    for (int i = 0; i < DIRS; i++) {
        float a = rnd + float(i) / float(DIRS) * 6.283;
        vec2 dir = vec2(cos(a), sin(a) * uViewport.x / uViewport.y);
        float best = 0.0;
        for (int s = 1; s <= STEPS; s++) {
            vec2 uv = vUv + dir * rPx * (float(s) - .3 * fract(rnd)) / float(STEPS);
            vec3 Q = viewPos(uv);
            vec3 v = Q - P;
            float l = length(v);
            float nv = dot(N, v) / max(l, 1e-3);
            best = max(best, (nv - .08) * saturate(1.0 - l * l / (radius * radius)));
        }
        occ += saturate(best);
    }
    outAo = 1.0 - saturate(occ / float(DIRS) * 1.5);
}
