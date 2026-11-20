#include "common.glsl"
in vec2 vUv;
layout(location = 0) out float outAo;
layout(binding = 0) uniform sampler2D uSrc;
layout(binding = 1) uniform sampler2D uDepth;
uniform vec2 uDir;
void main() {
    float d0 = uCamPos.w / max(textureLod(uDepth, vUv, 0.0).r, 1e-7);
    float sum = 0.0, w = 0.0;
    for (int i = -3; i <= 3; i++) {
        vec2 uv = vUv + uDir * float(i);
        float d = uCamPos.w / max(textureLod(uDepth, uv, 0.0).r, 1e-7);
        float g = exp(-abs(d - d0) * 6.0 / max(d0 * .03, .05)) * (1.0 - abs(float(i)) / 4.0);
        sum += textureLod(uSrc, uv, 0.0).r * g;
        w += g;
    }
    outAo = sum / max(w, 1e-4);
}
