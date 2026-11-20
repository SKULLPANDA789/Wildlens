#include "common.glsl"
// Sky pass, also used for each env-cube face (ENV_CUBE). Clouds are a thin procedural deck lit by the sun.
in vec2 vUv;
layout(location = 0) out vec4 outColor;
#ifdef ENV_CUBE
uniform mat4 uInvFace;
uniform vec3 uGroundAlbedo;
#endif

vec3 cloudLayer(vec3 ro, vec3 rd, vec3 sky, out float alpha) {
    alpha = 0.0;
    if (rd.y < .004) return sky;
    float t = (2200.0 - ro.y) / rd.y;
    vec3 p = ro + rd * t;
    float d = cloudDensityAt(p.xz);
    if (d <= .001) return sky;
    // March toward the sun through the deck for self-shadowing.
    vec3 L = uSunDir.xyz;
    float od = 0.0;
    for (int i = 1; i <= 4; i++) od += cloudDensityAt(p.xz + L.xz / max(L.y, .08) * float(i) * 55.0);
    float T = exp(-od * .55);
    float mu = dot(rd, L);
    float phase = .55 + .6 * pow(saturate(mu), 8.0);
    vec3 sun = uSunLux.rgb * T * phase / PI;
    vec3 amb = skyRadiance(vec3(0, 1, 0)) * .85 + skyRadiance(normalize(vec3(rd.x, .1, rd.z))) * .35;
    vec3 c = (sun * .85 + amb) * .95;
    // Under full overcast the gaps are not blue sky but thinner cloud: keep deck and gaps close in tone.
    c = mix(c, sky * 1.12, uSunLux.a * .82);
    // Distant cloud merges with the horizon haze.
    float fade = smoothstep(.004, .10, rd.y);
    alpha = d * fade * mix(.92, 1.0, uSunLux.a);
    return mix(sky, c, alpha);
}

void main() {
#ifdef ENV_CUBE
    vec4 w = uInvFace * vec4(vUv * 2.0 - 1.0, 1.0, 1.0);
    vec3 rd = normalize(w.xyz);
#else
    // Ray from the view matrix; includes the off-axis shear used by lens samples and TAA jitter.
    vec2 ndc = vUv * 2.0 - 1.0;
    vec3 vr = normalize(vec3((ndc.x + uProj[2][0]) / uProj[0][0], (ndc.y + uProj[2][1]) / uProj[1][1], -1.0));
    vec3 rd = normalize(transpose(mat3(uView)) * vr);
#endif
    vec3 c = skyRadiance(rd);
    float alpha;
    c = cloudLayer(uCamPos.xyz, rd, c, alpha);
#ifdef ENV_CUBE
    // Lower hemisphere = sunlit ground bounce, so upward-facing shadows and undersides are lit coherently.
    float dn = smoothstep(.02, -.08, rd.y);
    vec3 bounce = uGroundAlbedo * (uSunLux.rgb * max(uSunDir.y, 0.0) * mix(1.0, .35, uSunLux.a) + skyRadiance(vec3(0, 1, 0)) * PI) / PI;
    outColor = vec4(mix(c, bounce, dn), 1.0);
#else
    // Sun disk: luminance is capped far below reality but far above any sensor white.
    float mu = dot(rd, uSunDir.xyz);
    float disk = smoothstep(.99996, .99999, mu) * (1.0 - alpha) * uMisc.z * (1.0 - uSunLux.a);
    vec3 sunL = uSunLux.rgb * 1800.0;
    c += sunL * disk;
    // Aureole
    c += uSunLux.rgb * pow(saturate(mu), 900.0) * 1.4 * (1.0 - alpha * .75) * uMisc.z / PI;
    // Hide fog-dark horizon behind heavy fog/rain.
    vec3 hazeC = skyRadiance(normalize(vec3(rd.x, .02, rd.z)));
    float haze = saturate(uFog.x * 110.0) * smoothstep(.22, 0.0, rd.y);
    c = mix(c, hazeC, haze);
    outColor = vec4(c * uExposure.x, 1.0);
#endif
}
