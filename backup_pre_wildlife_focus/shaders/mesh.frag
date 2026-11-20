#include "common.glsl"
in vec3 vPos;
in vec3 vNormal;
in vec4 vTangent;
in vec2 vUv;
in float vTint;
in float vViewZ;

layout(binding = 0) uniform sampler2D uBase;
layout(binding = 1) uniform sampler2D uNormalTex;
layout(binding = 2) uniform sampler2D uOrm;
uniform vec4 uBaseFactor;
uniform vec2 uRoughMetal;
uniform int uFlags;       // same bits as fmt::MaterialFlags
uniform int uHasTex;      // bit0 base, bit1 normal, bit2 orm
#ifdef SKINNED
uniform vec3 uCoat;
#endif

#ifdef DEPTH_ONLY
void main() {
    if ((uFlags & 1) != 0 && (uHasTex & 1) != 0) {
        if (texture(uBase, vUv).a < 0.45) discard;
    }
}
#else
layout(location = 0) out vec4 outColor;

void main() {
    vec4 base = ((uHasTex & 1) != 0 ? texture(uBase, vUv) : vec4(1.0)) * uBaseFactor;
    if ((uFlags & 1) != 0 && base.a < 0.45) discard;
    vec3 N = normalize(vNormal);
    if ((uFlags & 2) != 0 && !gl_FrontFacing) N = -N;
    if ((uHasTex & 2) != 0) {
        vec3 T = normalize(vTangent.xyz - N * dot(N, vTangent.xyz));
        vec3 B = cross(N, T) * vTangent.w;
        vec3 nt = decodeNormalBC5(texture(uNormalTex, vUv).rg);
        N = normalize(T * nt.x + B * nt.y + N * nt.z);
    }
    vec3 orm = (uHasTex & 4) != 0 ? texture(uOrm, vUv).rgb : vec3(1.0);
    Surface s;
    s.albedo = base.rgb * (0.92 + 0.16 * fract(vTint));
#ifdef SKINNED
    s.albedo *= uCoat;
#endif
    if ((uFlags & 4) != 0) {
        // Variation between neighbouring sprays and trees.
        if (vTint >= 2.0) {
            // Bracken in late September: gone from green to copper, some fronds lingering olive.
            float L = dot(s.albedo, vec3(.3, .59, .11));
            s.albedo = L * mix(vec3(1.05, .52, .19), vec3(.62, .58, .22), smoothstep(2.55, 2.95, vTint)) * 1.15;
        } else {
            s.albedo *= mix(vec3(.62, .72, .56), vec3(.86, .9, .66), vTint);
        }
    }
    s.N = N;
    s.rough = clamp(orm.g * uRoughMetal.x, .04, 1.0);
    s.metal = saturate(orm.b * uRoughMetal.y);
    s.ao = orm.r;
    s.translucency = (uFlags & 4) != 0 ? .9 : 0.0;
    s.sheen = (uFlags & 8) != 0 ? 1.2 : 0.0;
    applyWetness(s, (uFlags & 8) != 0 ? .35 : .8);
    vec3 V = normalize(uCamPos.xyz - vPos);
    float sh = sunShadow(vPos, normalize(vNormal), vViewZ, gl_FragCoord.xy);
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
