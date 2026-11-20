// Real-time viewfinder depth of field: a golden-angle disc gather whose radius comes from the same thin-lens
// formula as the captured photograph. The photograph itself uses true lens-sampled accumulation.
in vec2 vUv;
layout(location = 0) out vec4 outColor;
layout(binding = 0) uniform sampler2D uColor;
layout(binding = 1) uniform sampler2D uDepth;
uniform float uNear;
uniform float uFocusM;
uniform float uCocScale;   // pixels of diameter per (|1/s - 1/focus|) (metres^-1)
uniform float uMaxCoc;     // pixels
uniform vec2 uPx;

float cocPx(float d) {
    float s = uNear / max(d, 1e-7);
    return min(abs(1.0 / s - 1.0 / uFocusM) * uCocScale, uMaxCoc);
}
void main() {
    float d0 = textureLod(uDepth, vUv, 0.0).r;
    float c0 = cocPx(d0);
    vec3 sum = textureLod(uColor, vUv, 0.0).rgb;
    float w = 1.0;
    const float GA = 2.39996323;
    const int N = 48;
    float s0 = uNear / max(d0, 1e-7);
    float maxR = max(c0, uMaxCoc * .5) * .5;
    for (int i = 1; i <= N; i++) {
        float r = sqrt(float(i) / float(N)) * maxR;
        vec2 uv = vUv + vec2(cos(float(i) * GA), sin(float(i) * GA)) * r * uPx;
        float d = textureLod(uDepth, uv, 0.0).r;
        float c = cocPx(d) * .5;
        float s = uNear / max(d, 1e-7);
        // A sample contributes if its own blur disc reaches us, or if it is behind us and we are blurred.
        float reach = s > s0 + .2 ? min(c, c0 * .5) : c;
        float weight = smoothstep(r - 1.0, r + 1.0, reach + .5);
        sum += textureLod(uColor, uv, 0.0).rgb * weight;
        w += weight;
    }
    outColor = vec4(sum / w, 1.0);
}
