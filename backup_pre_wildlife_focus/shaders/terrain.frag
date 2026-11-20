#include "common.glsl"
in vec3 vPos;
in float vViewZ;
layout(binding = 4) uniform sampler2D uHeight;
layout(binding = 5) uniform sampler2D uMask;     // R forest, G heather, B peat, A shore
layout(binding = 0) uniform sampler2DArray uLayersC;
layout(binding = 1) uniform sampler2DArray uLayersN;
layout(binding = 2) uniform sampler2DArray uLayersO;
uniform vec4 uWorldToUv;
uniform float uCellSize;
uniform float uDiscardInside;  // far ring: half-size of the core square to punch out

#ifdef DEPTH_ONLY
void main() {
    if (uDiscardInside > 0.0 && max(abs(vPos.x), abs(vPos.z)) < uDiscardInside) discard;
}
#else
layout(location = 0) out vec4 outColor;

// Layers: 0 moor grass, 1 green grass, 2 peat, 3 rock, 4 shingle, 5 forest floor, 6 scree, 7 mossy rock
const int L = 8;

// Two-scale, rotated sampling hides tiling across large slopes.
void sampleLayer(int i, vec2 uv, vec3 dx, out vec3 c, out vec3 n, out vec3 o, bool lite) {
    c = texture(uLayersC, vec3(uv, i)).rgb;
    if (!lite) {
        vec2 uv2 = mat2(.8, .6, -.6, .8) * uv * .37 + .13;
        vec3 c2 = texture(uLayersC, vec3(uv2, i)).rgb;
        c = mix(c, c2, .45);
    }
    n = decodeNormalBC5(texture(uLayersN, vec3(uv, i)).rg);
    o = texture(uLayersO, vec3(uv, i)).rgb;
}

// World-axis projection for rock: horizontal UVs would smear down steep faces into long bands.
void sampleTriplanar(int i, vec3 P, vec3 Ng, float s, out vec3 c, out vec3 worldPerturb, out vec3 o) {
    vec3 w = pow(abs(Ng), vec3(4.0));
    w /= w.x + w.y + w.z;
    vec3 uvx = vec3(P.zy * s, i), uvy = vec3(P.xz * s, i), uvz = vec3(P.xy * s, i);
    c = texture(uLayersC, uvx).rgb * w.x + texture(uLayersC, uvy).rgb * w.y + texture(uLayersC, uvz).rgb * w.z;
    o = texture(uLayersO, uvx).rgb * w.x + texture(uLayersO, uvy).rgb * w.y + texture(uLayersO, uvz).rgb * w.z;
    vec2 nx = texture(uLayersN, uvx).rg * 2.0 - 1.0, ny = texture(uLayersN, uvy).rg * 2.0 - 1.0, nz = texture(uLayersN, uvz).rg * 2.0 - 1.0;
    worldPerturb = vec3(0.0, nx.y, nx.x) * w.x + vec3(ny.x, 0.0, ny.y) * w.y + vec3(nz.x, nz.y, 0.0) * w.z;
}

float heightT(vec2 xz) { return textureLod(uHeight, xz * uWorldToUv.xy + uWorldToUv.zw, 0.0).r; }

void main() {
    if (uDiscardInside > 0.0 && max(abs(vPos.x), abs(vPos.z)) < uDiscardInside) discard;
    vec2 xz = vPos.xz;
    // Widen with distance on the fine core grid to avoid normal aliasing; the far grid is already coarse.
    float e = uDiscardInside > 0.0 ? uCellSize : uCellSize * clamp(vViewZ / 70.0, 1.0, 16.0);
    vec3 Ng = normalize(vec3(heightT(xz - vec2(e, 0)) - heightT(xz + vec2(e, 0)), 2.0 * e, heightT(xz - vec2(0, e)) - heightT(xz + vec2(0, e))));
    float slope = 1.0 - Ng.y;
    vec4 mask = texture(uMask, xz * uWorldToUv.xy + uWorldToUv.zw);
    float noise = texture(uCloudNoise, xz * .013).r, noise2 = texture(uCloudNoise, xz * .11).r;

    float w[L];
    for (int i = 0; i < L; i++) w[i] = 0.0;
    float rockAmt = smoothstep(.30, .46, slope + (noise - .5) * .16);
    float highAmt = smoothstep(180.0, 420.0, vPos.y + (noise - .5) * 90.0);
    float shore = mask.a * (1.0 - smoothstep(.9, 2.6, vPos.y + (noise2 - .5) * .9));
    float ground = (1.0 - rockAmt) * (1.0 - shore);
    float moor = mix(.70, .45, mask.b) * (1.0 - mask.r);
    w[0] = ground * moor * (1.0 - highAmt * .3);
    w[1] = ground * (1.0 - mask.r) * (.12 + .4 * smoothstep(.45, .7, noise) * (1.0 - mask.g));
    w[2] = ground * (mask.b * .85 + .05) * (1.0 - mask.r);
    w[5] = ground * mask.r * 1.3;
    w[6] = (ground * highAmt * smoothstep(.45, .62, noise2)) + rockAmt * smoothstep(.5, .64, noise2) * .55;
    w[3] = rockAmt * (1.0 - highAmt * .15);
    w[7] = rockAmt * (1.0 - highAmt) * .55 * smoothstep(.35, .6, noise);
    w[4] = shore * 1.4;

    // Far terrain only needs its dominant layers. The Low preset (uMisc.y = 1) keeps only layers that carry a tenth of the weight, so a
    // typical pixel samples two or three layers instead of four to six, and skips the second, rotated colour sample per layer.
    bool lite = uMisc.y > .5;
    float tot = 0.0;
    for (int i = 0; i < L; i++) tot += w[i];
    if (lite) {
        float tot0 = tot;
        tot = 0.0;
        for (int i = 0; i < L; i++) { if (w[i] < .10 * tot0) w[i] = 0.0; tot += w[i]; }
    }
    vec3 albedo = vec3(0), nts = vec3(0), orm = vec3(0), worldPerturb = vec3(0);
    float triWeight = 0.0;
    float scale = vViewZ < 400.0 ? 1.0 : .4;
    vec2 uvBase = xz * .42 * scale;
    for (int i = 0; i < L; i++) {
        float wi = w[i] / tot;
        if (wi < .02) continue;
        vec3 c, n, o;
        if (i == 3 || i == 7 || i == 6) {
            // Rock uses a coarser scale, rock features read better at metres than decimetres.
            vec3 wp;
            sampleTriplanar(i, vPos, Ng, (vViewZ < 60.0 ? .14 : .07) * scale, c, wp, o);
            worldPerturb += wp * wi;
            triWeight += wi;
        } else {
            sampleLayer(i, uvBase, Ng, c, n, o, lite);
            nts += n * wi;
        }
        albedo += c * wi; orm += o * wi;
    }
    // Real land-cover colour. Close up it tints the ground textures; further out it takes over, so hills show the
    // actual pattern of moor, heather, woodland and scree seen by Sentinel-2 on 18 September 2024.
    vec3 macroC = texture(uMacro, xz * uWorldToUv.xy + uWorldToUv.zw).rgb;
    vec3 ratio = clamp(macroC / vec3(.17, .15, .10), vec3(.35), vec3(1.7));
    float grain = dot(albedo, vec3(.3, .59, .11)) / .16;
    float macroMix = smoothstep(25.0, 350.0, vViewZ);
    albedo = mix(albedo * mix(vec3(.46), ratio * .62, .6), macroC * mix(clamp(grain, .55, 1.5), 1.0, smoothstep(350.0, 1500.0, vViewZ)), macroMix * (1.0 - rockAmt * (1.0 - smoothstep(150.0, 600.0, vViewZ))));
    if (uDiscardInside > 0.0) albedo = macroC;  // far mesh: only the satellite colour
    vec3 T = normalize(cross(Ng, vec3(0, 0, 1))), B = cross(T, Ng);
    vec3 N = normalize(T * nts.x + B * nts.y + Ng * max(nts.z + triWeight, .2) + worldPerturb);
    N = normalize(mix(N, Ng, smoothstep(200.0, 900.0, vViewZ)));
    Surface s;
    s.albedo = albedo;
    s.N = N;
    s.rough = clamp(orm.g, .3, 1.0);
    s.metal = 0.0;
    s.ao = mix(orm.r, 1.0, .25);
    s.translucency = 0.0;
    s.sheen = 0.0;
    float wetZone = saturate(mask.b + shore * (1.0 - smoothstep(0.0, 1.2, vPos.y)));
    applyWetness(s, .7 + wetZone * .3);
    // Waterline dampness regardless of weather, a darker band above the loch.
    float damp = (1.0 - smoothstep(0.0, .55, vPos.y)) * mask.a;
    s.albedo *= mix(1.0, .55, damp);
    s.rough = mix(s.rough, .35, damp);

    vec3 V = normalize(uCamPos.xyz - vPos);
    float sh = sunShadow(vPos, Ng, vViewZ, gl_FragCoord.xy);
#ifdef NO_SSAO
    float ao = 1.0;
#else
    float ao = texture(uAo, gl_FragCoord.xy * uViewport.zw).r;
#endif
    vec3 col = shade(s, vPos, V, sh, ao);
    vec4 air = aerial(vPos);
    outColor = vec4(col * air.a + air.rgb, 1.0);
}
#endif
