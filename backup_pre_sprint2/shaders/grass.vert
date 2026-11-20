#include "common.glsl"
// Procedural moorland tufts. Everything is derived from gl_InstanceID and gl_VertexID: there is no vertex buffer.
// Deer-grass tussocks on open moor, shorter dense heather where the mask says so.
layout(binding = 4) uniform sampler2D uHeight;
layout(binding = 5) uniform sampler2D uMask;
uniform vec4 uWorldToUv;
uniform int uTuftsPerPatch;
uniform int uBladesPerTuft;
uniform int uSegments;
uniform float uPatchSize;
uniform float uWidthScale;
uniform vec2 uFadeRange;
uniform float uClearRadius;   // the photographer has parted the grass right in front of the lens
layout(std430, binding = 4) readonly buffer Patches { vec2 uPatches[]; };
out gl_PerVertex { invariant vec4 gl_Position; float gl_ClipDistance[1]; };
out vec3 vPos;
out vec3 vNormal;
out vec3 vColor;
out float vHeightT;
out float vViewZ;
out float vTuftAo;

const vec3 cStraw  = vec3(.30, .225, .105);
const vec3 cRust   = vec3(.255, .135, .058);
const vec3 cOlive  = vec3(.135, .155, .06);
const vec3 cHeatherGreen = vec3(.092, .078, .036);
const vec3 cHeatherBloom = vec3(.20, .105, .135);

uvec3 pcg3d(uvec3 v) {
    v = v * 1664525u + 1013904223u;
    v.x += v.y * v.z; v.y += v.z * v.x; v.z += v.x * v.y;
    v ^= v >> 16u;
    v.x += v.y * v.z; v.y += v.z * v.x; v.z += v.x * v.y;
    return v;
}
vec3 rnd3(int a, int b, int c) { return vec3(pcg3d(uvec3(ivec3(a, b, c)))) / 4294967295.0; }

void main() {
    int patchId = gl_InstanceID / uTuftsPerPatch;
    int tuftId = gl_InstanceID % uTuftsPerPatch;
    vec2 origin = uPatches[patchId];
    ivec2 ip = ivec2(floor(origin / uPatchSize + .5));
    vec3 rt = rnd3(ip.x, ip.y, tuftId);
    vec2 r0 = rt.xy;
    vec2 base = origin + r0 * uPatchSize;
    vec2 uv = base * uWorldToUv.xy + uWorldToUv.zw;
    vec4 mask = textureLod(uMask, uv, 0.0);
    float h = textureLod(uHeight, uv, 0.0).r;
    float e = 3.0 * uWorldToUv.x;
    float hx = textureLod(uHeight, uv + vec2(e, 0), 0.0).r, hz = textureLod(uHeight, uv + vec2(0, e), 0.0).r;
    vec3 Ng = normalize(vec3(h - hx, 3.0, h - hz));
    float d = distance(base, uCamPos.xz);

    // Survival: no grass under water, on shingle or on rock, thin on the shaded forest floor. Clumped by noise.
    vec2 r1 = rnd3(ip.y + 7001, ip.x, tuftId).xy;
    float clump = textureLod(uCloudNoise, base * .021, 0.0).r;
    float keep = (1.0 - smoothstep(.10, .24, 1.0 - Ng.y)) * smoothstep(.35, 1.2, h);
    keep *= (1.0 - mask.a * .85);
    keep *= mix(1.0, .22, mask.r);
    keep *= smoothstep(.12, .36, clump + mask.g * .35);
    // Distance fade by thinning, so that the LOD boundary dissolves rather than pops.
    keep *= 1.0 - smoothstep(uFadeRange.x, uFadeRange.y, d);
    if (uClearRadius > 0.0) keep *= smoothstep(uClearRadius * .55, uClearRadius, d);
    if (r1.x > keep) { gl_Position = vec4(2.0, 2.0, 2.0, 0.0); gl_ClipDistance[0] = -1.0; return; }

    bool heather = r1.y < mask.g * .9;
    // Independent triangles: 6 vertices per blade segment.
    int verts = uSegments * 6;
    int bladeId = gl_VertexID / verts;
    int v = gl_VertexID % verts;
    const int rowOff[6] = int[](0, 0, 1, 1, 0, 1);
    const int sideOff[6] = int[](0, 1, 0, 0, 1, 1);
    float t = float(v / 6 + rowOff[v % 6]) / float(uSegments);
    float side = float(sideOff[v % 6]) * 2.0 - 1.0;

    vec3 rb3 = rnd3(ip.x + tuftId * 131, ip.y - tuftId * 17, bladeId + 41);
    vec2 rb = rb3.xy;
    vec2 rb2 = vec2(rb3.z, fract(rb3.x * 17.3 + rb3.y * 3.1));
    float height = heather ? mix(.16, .36, rb.x) : mix(.26, .68, rb.x * rb.x) * mix(.8, 1.25, clump);
    if (mask.b > .5 && !heather) height *= 1.25;
    // Heather sprigs keep a nearly even width with a blunt, densely leafed tip; grass blades taper to a point.
    float taperW = heather ? (1.0 - t * .55) : (1.0 - t * .9);
    float width = (heather ? .0085 : .0105) * uWidthScale * taperW * mix(.8, 1.25, rb2.x);
    float az = rb.y * 6.283;
    vec2 dir = vec2(cos(az), sin(az));
    vec2 tuftOff = dir * (heather ? .34 : .13) * sqrt(rb2.y);

    // Static droop plus wind: the blade curves further along the gust direction.
    float windT = uSunDir.w;
    float gust = windGust(base, windT) * uWind.z;
    float flutter = sin(windT * 3.3 + rb.x * 40.0 + base.x * .9) * .10;
    float bendAmt = (heather ? .42 * rb2.x + .12 : .45) + (gust * 1.15 + flutter * uWind.z) * (heather ? .12 : .9);
    vec2 bendDir = normalize(dir * (heather ? .6 : .55) + uWind.xy * gust * 1.8 + 1e-4);
    float y = t * height * (1.0 - .32 * bendAmt * t);
    vec2 lateral = bendDir * bendAmt * height * t * t;
    vec2 perp = vec2(-bendDir.y, bendDir.x);
    vec3 P = vec3(base.x + tuftOff.x + lateral.x + perp.x * side * width, h + y - .02, base.y + tuftOff.y + lateral.y + perp.y * side * width);

    // Blade normal blended with the terrain normal for the soft read of a sward.
    vec3 bladeN = normalize(vec3(bendDir.x, 1.0 - t, bendDir.y) * -1.0 + vec3(0, 1.4, 0));
    vNormal = normalize(mix(Ng, bladeN, .45));
    float tone = r1.x + rb.x * .35;
    vec3 tip;
    if (heather) {
        vec3 c = mix(cHeatherGreen, cHeatherGreen * 1.5, rb.x);
        tip = mix(c, cHeatherBloom * mix(.65, 1.25, rb2.x), smoothstep(.62, 1.0, t) * smoothstep(.3, .75, rb2.x));
    } else {
        vec3 c = mix(cRust, cStraw, smoothstep(.15, .85, fract(tone * 3.7)));
        c = mix(c, cOlive, smoothstep(.35, .7, 1.0 - clump) * .85 + mask.b * .35);
        tip = mix(c * .55, c, smoothstep(.0, .6, t)) * mix(1.0, 1.18, t);
    }
    // The sward picks up the real local cover colour from the satellite map.
    vec3 macroC = textureLod(uMacro, uv, 1.0).rgb;
    vec3 ratio = clamp(macroC / vec3(.135, .115, .07), vec3(.45), vec3(1.6));
    vColor = tip * (.85 + .3 * rb2.y) * mix(vec3(1.0), ratio, .55);
    vHeightT = t;
    vTuftAo = mix(.35, 1.0, smoothstep(.0, .75, t));
    vPos = P;
    gl_ClipDistance[0] = dot(vec4(P, 1.0), uClip);
    vec4 vp = uView * vec4(P, 1.0);
    vViewZ = -vp.z;
    gl_Position = uProj * vp;
}
