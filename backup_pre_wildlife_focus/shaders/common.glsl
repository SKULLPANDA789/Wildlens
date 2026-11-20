// Shared frame data and lighting. Radiometry: luminance in cd/m2, illuminance in lux, multiplied by the
// camera's pre-exposure H so the HDR target stores sensor signal (1.0 is far above mid-grey, 0.18 = mid-grey).
layout(std140, binding = 0) uniform FrameUBO {
    mat4 uView, uProj, uViewProj, uInvViewProj, uPrevViewProj;
    mat4 uShadow[4];
    vec4 uCascade;      // view-depth far of each cascade
    vec4 uCamPos;       // xyz, w = near plane
    vec4 uSunDir;       // xyz toward the sun, w = sim time (s)
    vec4 uSunLux;       // rgb illuminance at ground (clouds excluded), a = cloud cover 0..1
    vec4 uWind;         // xy dir, z strength 0..1, w = cloud scroll time
    vec4 uFog;          // x density /m, y height falloff /m, z base height, w = rain 0..1
    vec4 uViewport;     // w, h, 1/w, 1/h
    vec4 uExposure;     // x H, y ambient scale, z wetness, w = aspect
    vec4 uClip;         // water reflection clip plane
    vec4 uMisc;         // x frame index, y lite shading (Low presets), z unused (the sun is always up), w shadow enabled
};

layout(binding = 8) uniform sampler2DArrayShadow uShadowMap;
layout(binding = 9) uniform samplerCube uEnv;
layout(binding = 10) uniform sampler2D uAo;
layout(binding = 11) uniform sampler2D uSkyView;
layout(binding = 12) uniform sampler2D uCloudNoise;
layout(binding = 14) uniform sampler2D uMacro;        // Sentinel-2 land-cover reflectance
layout(binding = 13) uniform sampler2D uHillShadow;   // sun visibility past the shadow cascades: ridges shading the glen

const float PI = 3.14159265359;
const float WATER_LEVEL = 0.0;

float saturate(float x) { return clamp(x, 0.0, 1.0); }
vec3 saturate(vec3 x) { return clamp(x, 0.0, 1.0); }

float hash12(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * .1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}
vec2 hash22(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * vec3(.1031, .1030, .0973));
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.xx + p3.yz) * p3.zy);
}

// --- procedural wind, spatially coherent gusts travelling along the wind direction ---
float windGust(vec2 xz, float t) {
    vec2 d = uWind.xy;
    float along = dot(xz, d);
    float a = sin(along * .045 - t * .9 + sin(dot(xz, vec2(-d.y, d.x)) * .02));
    float b = sin(along * .11 - t * 1.7 + 1.3);
    return (0.55 + .45 * a) * (.75 + .25 * b);
}

// --- cloud cover shared by the sky and the moving ground shadows ---
float cloudDensityAt(vec2 xz) {
    vec2 uv = xz * 0.000045 + uWind.xy * uWind.w * 0.0009;
    float n = texture(uCloudNoise, uv).r * .68 + texture(uCloudNoise, uv * 2.7 + .13).r * .24 + texture(uCloudNoise, uv * 7.3).r * .08;
    float cov = mix(.72, .30, uSunLux.a);
    return smoothstep(cov, cov + .16, n);
}
float cloudShadow(vec3 P) {
    vec3 L = uSunDir.xyz;
    if (L.y < .02) return mix(1.0, .25, uSunLux.a);
    vec2 xz = P.xz + L.xz / L.y * (2200.0 - P.y);
    float d;
    if (uMisc.y > .5) {   // Low preset: one noise octave for the moving cloud shadows instead of three (they are soft, large-scale shapes)
        vec2 uv = xz * 0.000045 + uWind.xy * uWind.w * 0.0009;
        float n = texture(uCloudNoise, uv).r * .92 + .04;
        float cov = mix(.72, .30, uSunLux.a);
        d = smoothstep(cov, cov + .16, n);
    } else {
        d = cloudDensityAt(xz);
    }
    // Overcast keeps a floor of direct light: thin cloud still leaves soft shape on the land.
    float hill = texture(uHillShadow, P.xz / 6144.0 + .5).r;
    return mix(1.0, .10, d) * mix(1.0, .55, uSunLux.a * uSunLux.a) * hill;
}

// --- atmosphere for distant surfaces: inscatter is read from the same sky LUT as the sky pass ---
vec2 skyViewUv(vec3 dir) {
    float lat = asin(clamp(dir.y, -1.0, 1.0));
    float az = atan(dir.z, dir.x);
    float sunAz = atan(uSunDir.z, uSunDir.x);
    float a = mod(az - sunAz + PI, 2.0 * PI) - PI;
    float v = 0.5 + 0.5 * sign(lat) * sqrt(abs(lat) / (PI * .5));
    return vec2(abs(a) / PI, v);
}
vec3 skyRadiance(vec3 dir) { return textureLod(uSkyView, skyViewUv(dir), 0.0).rgb; }

// Returns transmittance in .a, inscattered signal in .rgb (already pre-exposed).
vec4 aerial(vec3 P) {
    vec3 ro = uCamPos.xyz;
    vec3 rd = P - ro;
    float dist = length(rd);
    rd /= max(dist, 1e-3);
    // Height-integrated exponential fog + a clear-air term for the far mountains.
    float k = uFog.y;
    float h0 = ro.y - uFog.z;
    float integ = exp(-k * h0) * (abs(rd.y) > 1e-3 ? (1.0 - exp(-k * rd.y * dist)) / (k * rd.y) : dist);
    float fogOD = uFog.x * max(integ, 0.0);
    float airOD = dist * 0.00003 * (1.0 + 2.0 * uSunLux.a);
    float T = exp(-(fogOD + airOD));
    vec3 hor = normalize(vec3(rd.x, max(rd.y, 0.02), rd.z));
    vec3 inscatter = skyRadiance(hor);
    // Forward-scattered sun glow in haze.
    float mu = max(dot(rd, uSunDir.xyz), 0.0);
    inscatter += uSunLux.rgb * (0.05 * pow(mu, 12.0) + 0.012) * (1.0 - .7 * uSunLux.a) / PI;
    return vec4(inscatter * uExposure.x * (1.0 - T), T);
}

// --- cascaded shadows with PCF ---
const vec2 POISSON[12] = vec2[](vec2(-.326, -.406), vec2(-.840, -.074), vec2(-.696, .457), vec2(-.203, .621), vec2(.962, -.195), vec2(.473, -.480),
    vec2(.519, .767), vec2(.185, -.893), vec2(.507, .064), vec2(.896, .412), vec2(-.322, -.933), vec2(-.792, -.598));

float sampleCascade(int c, vec3 P, vec3 N, float rnd) {
    float texel = (c == 0 ? .03 : c == 1 ? .09 : c == 2 ? .3 : 1.0);
    float nl = saturate(dot(N, uSunDir.xyz));
    vec3 off = P + N * texel * (1.2 + 1.8 * (1.0 - nl));
    vec4 lp = uShadow[c] * vec4(off, 1.0);
    vec3 uvz = vec3(lp.xy * .5 + .5, lp.z);  // orthographic
    if (any(lessThan(uvz.xy, vec2(0.002))) || any(greaterThan(uvz.xy, vec2(0.998)))) return -1.0;
    float s = 0.0;
    float radius = (c == 0 ? 1.6 : 1.2) / 2048.0;
    float ca = cos(rnd * 6.283), sa = sin(rnd * 6.283);
    mat2 R = mat2(ca, sa, -sa, ca);
    // The Low preset (uMisc.y = 1) takes half the filter taps; the per-pixel rotation keeps the noise unstructured, and TAA averages it.
    int taps = uMisc.y > .5 ? 6 : 12;
    for (int i = 0; i < taps; i++)
        s += texture(uShadowMap, vec4(uvz.xy + R * POISSON[i] * radius, float(c), uvz.z - 0.00025));
    return s / float(taps);
}
float sunShadow(vec3 P, vec3 N, float viewZ, vec2 fragCoord) {
    if (uMisc.w < .5) return 1.0;
    float rnd = hash12(fragCoord + uMisc.x * 7.13);
    for (int c = 0; c < 4; c++) {
        if (viewZ > uCascade[c]) continue;
        float s = sampleCascade(c, P, N, rnd);
        if (s < 0.0) continue;
        float fade = 0.0;
        if (c < 3) {
            fade = smoothstep(uCascade[c] * .86, uCascade[c], viewZ);
            if (fade > rnd) {  // dithered cascade blend
                float s2 = sampleCascade(c + 1, P, N, rnd);
                if (s2 >= 0.0) s = s2;
            }
        } else {
            s = mix(s, 1.0, smoothstep(uCascade[3] * .8, uCascade[3], viewZ));
        }
        return s;
    }
    return 1.0;
}

// --- BRDF ---
float D_GGX(float a, float NoH) {
    float a2 = a * a;
    float d = NoH * NoH * (a2 - 1.0) + 1.0;
    return a2 / max(PI * d * d, 1e-6);
}
float V_Smith(float a, float NoV, float NoL) {
    float k = a * .5;
    return 0.25 / max((NoL * (1.0 - k) + k) * (NoV * (1.0 - k) + k), 1e-4);
}
vec3 F_Schlick(vec3 f0, float VoH) { return f0 + (1.0 - f0) * pow(1.0 - VoH, 5.0); }
vec3 envBrdfApprox(vec3 f0, float rough, float NoV) {
    const vec4 c0 = vec4(-1, -0.0275, -0.572, 0.022), c1 = vec4(1, 0.0425, 1.04, -0.04);
    vec4 r = rough * c0 + c1;
    float a004 = min(r.x * r.x, exp2(-9.28 * NoV)) * r.x + r.y;
    vec2 ab = vec2(-1.04, 1.04) * a004 + r.zw;
    return f0 * ab.x + ab.y;
}

struct Surface {
    vec3 albedo;
    vec3 N;
    float rough;
    float metal;
    float ao;
    float translucency;  // foliage back-lighting
    float sheen;         // fur rim
};

vec3 shade(Surface s, vec3 P, vec3 V, float shadowTerm, float ssao) {
    vec3 N = s.N, L = uSunDir.xyz, H = normalize(V + L);
    float NoL = saturate(dot(N, L)), NoV = max(dot(N, V), 0.02), NoH = saturate(dot(N, H)), VoH = saturate(dot(V, H));
    vec3 f0 = mix(vec3(.04), s.albedo, s.metal);
    vec3 diffCol = s.albedo * (1.0 - s.metal);
    float a = max(s.rough * s.rough, .02);
    float cs = cloudShadow(P);
    vec3 sun = uSunLux.rgb * shadowTerm * cs;
    vec3 direct = (diffCol / PI + D_GGX(a, NoH) * V_Smith(a, NoV, NoL) * F_Schlick(f0, VoH)) * sun * NoL;
    if (s.translucency > 0.0) {
        // Thin foliage transmits light toward the viewer when backlit.
        float back = pow(saturate(dot(V, -L)), 3.0) * .9 + .22;
        direct += s.albedo * vec3(1.15, 1.2, .55) * s.translucency * back * sun * saturate(.6 - dot(N, L) * .4) / PI;
    }
    if (s.sheen > 0.0) {
        // Grazing fur highlights: a Charlie-like inverted lobe, tinted by the coat.
        float rim = pow(1.0 - NoV, 3.5);
        direct += s.albedo * s.sheen * rim * sun * (NoL * .7 + .3) / PI;
    }
    // Image-based ambient from the live sky cube.
    float occl = min(s.ao, ssao);
    vec3 irr = textureLod(uEnv, N, 5.0).rgb * uExposure.y;
    vec3 ambient = diffCol * irr * occl;
    // Sky visible below the horizon is ground bounce (already baked into the cube's lower hemisphere).
    vec3 R = reflect(-V, N);
    // Low preset: a rough surface's reflection is as blurry as its irradiance, so reuse that fetch instead of a second cube-map read.
    vec3 spec = (uMisc.y > .5 && s.rough > .6) ? irr : textureLod(uEnv, R, s.rough * 5.0).rgb * uExposure.y;
    float horizon = saturate(1.0 + dot(R, N));
    ambient += spec * envBrdfApprox(f0, s.rough, NoV) * occl * horizon * horizon;
    if (s.sheen > 0.0) ambient += s.albedo * irr * s.sheen * .35 * pow(1.0 - NoV, 3.0) * occl;
    return (direct + ambient) * uExposure.x;
}

// Wetness darkens dielectrics and tightens highlights (Lagarde's porosity approximation).
void applyWetness(inout Surface s, float amount) {
    float w = amount * uExposure.z;
    s.albedo *= mix(1.0, .55, w);
    s.rough = mix(s.rough, s.rough * .45, w);
}

vec3 decodeNormalBC5(vec2 rg) {
    vec2 xy = rg * 2.0 - 1.0;
    return vec3(xy, sqrt(saturate(1.0 - dot(xy, xy))));
}
