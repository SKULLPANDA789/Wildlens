#include "common.glsl"
// Loch: Fresnel-weighted planar reflection over refracted scene, depth absorption, gust-driven ripples.
in vec3 vPos;
in float vViewZ;
layout(location = 0) out vec4 outColor;
layout(binding = 0) uniform sampler2D uReflection;
layout(binding = 1) uniform sampler2D uSceneColor;
layout(binding = 2) uniform sampler2D uSceneDepth;
layout(binding = 4) uniform sampler2D uHeight;
uniform vec4 uWorldToUv;

float ripple(vec2 p, float t) {
    // Sum of directional gradient-noise layers sampled from the shared noise texture.
    vec2 d = uWind.xy;
    float h = 0.0;
    h += texture(uCloudNoise, p * .035 + d * t * .012).r * 1.0;
    h += texture(uCloudNoise, p * .09 + vec2(-d.y, d.x) * t * .018 + d * t * .02).r * .5;
    h += texture(uCloudNoise, p * .26 - d * t * .05).r * .22;
    h += texture(uCloudNoise, p * .71 + vec2(d.y, -d.x) * t * .1).r * .09;
    return h;
}

void main() {
    vec3 V = normalize(uCamPos.xyz - vPos);
    float t = uSunDir.w;
    float e = .08 + vViewZ * .004;
    float gust = windGust(vPos.xz, t);
    float amp = mix(.02, .14, uWind.z * gust) + uFog.w * .03;
    float h0 = ripple(vPos.xz, t), hx = ripple(vPos.xz + vec2(e, 0), t), hz = ripple(vPos.xz + vec2(0, e), t);
    vec3 N = normalize(vec3((h0 - hx) / e * amp, 1.0, (h0 - hz) / e * amp));
    // Rain rings are approximated by fine high-frequency roughening.
    if (uFog.w > .01) N = normalize(N + vec3(hash22(floor(vPos.xz * 40.0) + floor(t * 12.0)) - .5, 0.0).xzy * uFog.w * .25);

    vec2 uv = gl_FragCoord.xy * uViewport.zw;
    float NoV = saturate(dot(N, V));
    float F = .02 + .98 * pow(1.0 - NoV, 5.0);

    // Planar reflection, distorted by the ripple normal.
    vec2 ruv = vec2(uv.x, uv.y) + N.xz * mix(.03, .12, uWind.z);
    vec3 refl = textureLod(uReflection, clamp(ruv, .001, .999), 0.0).rgb;

    // Refraction: fetch the bed, then absorb by the water-column length.
    vec2 distort = N.xz * .018 * smoothstep(0.0, 3.0, vViewZ * .1);
    vec2 buv = clamp(uv + distort, .001, .999);
    float d = texture(uSceneDepth, buv).r;
    float sceneZ = uCamPos.w / max(d, 1e-7);
    if (sceneZ < vViewZ) { buv = uv; d = texture(uSceneDepth, uv).r; sceneZ = uCamPos.w / max(d, 1e-7); }
    float thickness = max(sceneZ - vViewZ, 0.0);
    float bedH = textureLod(uHeight, vPos.xz * uWorldToUv.xy + uWorldToUv.zw, 0.0).r;
    float depth = max(WATER_LEVEL - bedH, 0.0);
    float path = min(thickness, depth * 2.5 + .1);
    vec3 bed = texture(uSceneColor, buv).rgb;
    // Peaty Highland water: red passes furthest, giving the tea-brown shallows and near-black depths.
    vec3 absorb = exp(-path * vec3(.42, .75, 1.35));
    vec3 scatterCol = vec3(.018, .022, .02) * skyRadiance(vec3(0, 1, 0)) * PI * uExposure.x * .08;
    vec3 water = bed * absorb + scatterCol * (1.0 - absorb);

    // Sun glitter: use a rough GGX with the rippled normal.
    vec3 L = uSunDir.xyz, H = normalize(L + V);
    float NoH = saturate(dot(N, H)), NoL = saturate(dot(N, L));
    float a = mix(.012, .09, uWind.z * gust);
    vec3 spec = uSunLux.rgb * D_GGX(a, NoH) * V_Smith(a, NoV, NoL) * NoL * .9 * cloudShadow(vPos) * uExposure.x;
    float sh = sunShadow(vPos, vec3(0, 1, 0), vViewZ, gl_FragCoord.xy);

    vec3 col = mix(water, refl, F) + spec * sh;
    // Soft shoreline.
    float edge = smoothstep(0.0, .06, depth);
    vec4 air = aerial(vPos);
    col = col * air.a + air.rgb;
    outColor = vec4(mix(texture(uSceneColor, uv).rgb, col, edge), 1.0);
}
