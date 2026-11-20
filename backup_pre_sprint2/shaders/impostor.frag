#include "common.glsl"
in vec3 vPos;
in vec2 vUv;
flat in float vLayer;
in vec3 vRight;
in vec3 vFwd;
in float vTint;
in float vViewZ;
layout(binding = 0) uniform sampler2DArray uAlbedoArr;
layout(binding = 1) uniform sampler2DArray uNormalArr;
#ifdef DEPTH_ONLY
void main() {
    if (texture(uAlbedoArr, vec3(vUv, vLayer)).a < .3) discard;
}
#else
layout(location = 0) out vec4 outColor;
void main() {
    vec4 a = texture(uAlbedoArr, vec3(vUv, vLayer));
    if (a.a < .3) discard;
    vec3 enc = texture(uNormalArr, vec3(vUv, vLayer)).xyz * 2.0 - 1.0;
    // enc is in impostor space: x right, y up, z toward camera at bake time.
    vec3 N = normalize(vRight * enc.x + vec3(0, 1, 0) * enc.y + vFwd * enc.z);
    Surface s;
    s.albedo = a.rgb * mix(vec3(.62, .72, .56), vec3(.86, .9, .66), vTint);
    s.N = N;
    s.rough = .7;
    s.metal = 0.0;
    s.ao = .8;
    s.translucency = .6;
    s.sheen = 0.0;
    vec3 V = normalize(uCamPos.xyz - vPos);
    float sh = sunShadow(vPos, N, vViewZ, gl_FragCoord.xy);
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
