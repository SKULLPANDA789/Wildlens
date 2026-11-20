// Scene metering target: log2 luminance (un-exposed) with centre weighting; averaged via mips and read back.
in vec2 vUv;
layout(location = 0) out vec4 outV;
layout(binding = 0) uniform sampler2D uHdr;
uniform float uInvH;
void main() {
    vec3 c = texture(uHdr, vUv).rgb * uInvH;
    float L = max(dot(c, vec3(.2126, .7152, .0722)), 1e-3);
    vec2 q = vUv * 2.0 - 1.0;
    float w = exp(-dot(q, q) * 1.4);
    // Reject bright sky from the average a little, as matrix meters effectively do.
    float lg = min(log2(L), 13.0);
    outV = vec4(lg * w, w, 0.0, 1.0);
}
