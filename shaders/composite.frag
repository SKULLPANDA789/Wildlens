// Final image: bloom, white balance, sensor noise (photos only), AgX tone curve, sRGB encode.
// AgX is chosen over ACES because it keeps saturated sunsets from skewing hue and clips highlights to white gently.
in vec2 vUv;
layout(location = 0) out vec4 outColor;
layout(binding = 0) uniform sampler2D uHdr;
layout(binding = 1) uniform sampler2D uBloom;
uniform vec3 uWbGains;
uniform float uBloomAmount;
uniform float uGain;        // scales signal so the camera's metered mid-grey lands correctly
uniform float uNoiseSigma;
uniform float uSeed;
uniform float uClipWarn;    // >0 shows blinking clipped-highlight zebras in the live view
uniform float uTime;
uniform float uVignette;
uniform float uSharpen;

vec3 agxContrast(vec3 x) {
    vec3 x2 = x * x, x4 = x2 * x2;
    return 15.5 * x4 * x2 - 40.14 * x4 * x + 31.96 * x4 - 6.868 * x2 * x + 0.4298 * x2 + 0.1191 * x - 0.00232;
}
vec3 agx(vec3 c) {
    const mat3 inMat = mat3(0.842479, 0.0423282, 0.0423756, 0.0784336, 0.878468, 0.0784336, 0.0792237, 0.0791661, 0.879142);
    const mat3 outMat = mat3(1.19688, -0.0528969, -0.0529716, -0.0980209, 1.15190, -0.0980435, -0.0990297, -0.0989612, 1.15107);
    const float minEv = -12.47393, maxEv = 4.026069;
    c = inMat * c;
    c = clamp(log2(max(c, 1e-10)), minEv, maxEv);
    c = (c - minEv) / (maxEv - minEv);
    c = agxContrast(c);
    // "Punchy-lite" look: a touch of contrast and saturation to sit like an in-camera JPEG, not a flat log image.
    c = pow(max(c, 0.0), vec3(1.32));
    float l2 = dot(c, vec3(.2126, .7152, .0722));
    c = mix(vec3(l2), c, 1.28);
    return pow(clamp(outMat * c, 0.0, 1.0), vec3(2.2));  // AgX output is gamma-encoded: linearise for the sRGB step
}
float h12(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * .1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}
vec3 gauss(vec2 p) {
    float u1 = max(h12(p), 1e-4), u2 = h12(p + 17.3), u3 = h12(p + 31.7);
    float r = sqrt(-2.0 * log(u1));
    return vec3(r * cos(6.283 * u2), r * sin(6.283 * u2), r * cos(6.283 * u3));
}
vec3 srgb(vec3 c) {
    vec3 lo = c * 12.92, hi = 1.055 * pow(max(c, 1e-6), vec3(1.0 / 2.4)) - .055;
    return mix(lo, hi, step(vec3(.0031308), c));
}
void main() {
    vec3 c = texture(uHdr, vUv).rgb;
    if (uSharpen > 0.0) {
        vec2 px = 1.0 / vec2(textureSize(uHdr, 0));
        vec3 blur = (texture(uHdr, vUv + vec2(px.x, 0)).rgb + texture(uHdr, vUv - vec2(px.x, 0)).rgb + texture(uHdr, vUv + vec2(0, px.y)).rgb + texture(uHdr, vUv - vec2(0, px.y)).rgb) * .25;
        // Scaled by local brightness in a perceptual way, so that it does not ring around the sky.
        float l = max(dot(c, vec3(.2126, .7152, .0722)), 1e-4);
        c = max(c + (c - blur) * uSharpen / (1.0 + l * 2.0), 0.0);
    }
    c = mix(c, texture(uBloom, vUv).rgb, uBloomAmount);
    c *= uGain;
    c *= uWbGains;
    if (uNoiseSigma > 0.0) {
        // Shot noise grows with signal^0.5; a read-noise floor dominates in the shadows. Mostly luminance.
        vec3 n = gauss(gl_FragCoord.xy + uSeed);
        float l = dot(c, vec3(.2126, .7152, .0722));
        float sigma = uNoiseSigma * (sqrt(max(l, 0.0)) * 1.3 + .22);
        c += (mix(vec3(n.x), n, .28)) * sigma;
        c = max(c, 0.0);
    }
    vec3 display = agx(c);
    if (uVignette > 0.0) {
        vec2 q = vUv * 2.0 - 1.0;
        display *= 1.0 - uVignette * dot(q, q) * dot(q, q);
    }
    vec3 o = srgb(display);
    if (uClipWarn > 0.0 && max(c.r, max(c.g, c.b)) > 6.0) {
        float z = step(.5, fract((gl_FragCoord.x + gl_FragCoord.y + floor(uTime * 16.0) * 3.0) * .06));
        o = mix(o, vec3(z), .85);
    }
    outColor = vec4(o, 1.0);
}
