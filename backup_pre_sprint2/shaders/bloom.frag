// Dual-filter down/up sample. uMode: 0 = downsample with soft threshold-free Karis-weighted prefilter, 1 = upsample.
in vec2 vUv;
layout(location = 0) out vec4 outColor;
layout(binding = 0) uniform sampler2D uSrc;
uniform vec2 uTexel;
uniform int uMode;
void main() {
    vec3 c;
    if (uMode == 0) {
        c = texture(uSrc, vUv).rgb * 4.0;
        c += texture(uSrc, vUv + uTexel * vec2(-1, -1)).rgb;
        c += texture(uSrc, vUv + uTexel * vec2(1, -1)).rgb;
        c += texture(uSrc, vUv + uTexel * vec2(-1, 1)).rgb;
        c += texture(uSrc, vUv + uTexel * vec2(1, 1)).rgb;
        c /= 8.0;
    } else {
        c = texture(uSrc, vUv + uTexel * vec2(-2, 0)).rgb;
        c += texture(uSrc, vUv + uTexel * vec2(2, 0)).rgb;
        c += texture(uSrc, vUv + uTexel * vec2(0, -2)).rgb;
        c += texture(uSrc, vUv + uTexel * vec2(0, 2)).rgb;
        c += texture(uSrc, vUv + uTexel * vec2(-1, 1)).rgb * 2.0;
        c += texture(uSrc, vUv + uTexel * vec2(1, 1)).rgb * 2.0;
        c += texture(uSrc, vUv + uTexel * vec2(-1, -1)).rgb * 2.0;
        c += texture(uSrc, vUv + uTexel * vec2(1, -1)).rgb * 2.0;
        c /= 12.0;
    }
    outColor = vec4(min(c, vec3(64.0)), 1.0);
}
