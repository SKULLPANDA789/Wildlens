#include "common.glsl"
in vec3 vPos;
in vec3 vNormal;
in vec3 vColor;
in float vHeightT;
in float vViewZ;
in float vTuftAo;
#ifdef DEPTH_ONLY
void main() {}
#else
layout(location = 0) out vec4 outColor;
void main() {
    vec3 N = normalize(vNormal);
    Surface s;
    s.albedo = vColor;
    s.N = N;
    s.rough = .72;
    s.metal = 0.0;
    s.ao = vTuftAo;
    s.translucency = .55;
    s.sheen = 0.0;
    applyWetness(s, .9);
    vec3 V = normalize(uCamPos.xyz - vPos);
    float sh = sunShadow(vPos, N, vViewZ, gl_FragCoord.xy);
    float ao = texture(uAo, gl_FragCoord.xy * uViewport.zw).r;
    vec3 col = shade(s, vPos, V, sh, ao);
    vec4 air = aerial(vPos);
    outColor = vec4(col * air.a + air.rgb, 1.0);
}
#endif
