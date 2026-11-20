#include "common.glsl"
// Shell fur: concentric offset copies of the animal, each cutting away everything but the cross-section of hair
// strands at that height. Colour comes from the asset's own painted coat, so markings carry through the strands.
in vec3 vPos;
in vec3 vNormal;
in vec2 vUv;
in float vTint;
in float vViewZ;
in float vFurMask;
layout(binding = 0) uniform sampler2D uBase;
uniform vec4 uBaseFactor;
uniform float uShellT;     // 0 at the skin, 1 at the tips
uniform float uDensity;    // strands per UV unit
uniform vec3 uCoat;
layout(location = 0) out vec4 outColor;

void main() {
    if (vFurMask < .35) discard;
    vec2 g = vUv * uDensity;
    vec2 cell = floor(g), f = fract(g);
    // Each strand has its own length and a position jittered inside its cell.
    vec2 r = hash22(cell);
    float h = .35 + .65 * fract(r.x * 7.31 + r.y);
    if (uShellT > h) discard;
    vec2 c = f - (.28 + .44 * r);
    float taper = 1.0 - uShellT / h;
    if (dot(c, c) * 7.0 > taper * taper * .8 + .03) discard;
    vec4 base = texture(uBase, vUv) * uBaseFactor;
    // Eyes, nose and hoof caps are the darkest parts of the painted coat: keep them smooth and clear.
    float lum = dot(base.rgb, vec3(.2126, .7152, .0722));
    if (lum < .018) discard;
    Surface s;
    s.albedo = base.rgb * uCoat * (.94 + .12 * vTint) * mix(.93, 1.07, r.y);
    s.N = normalize(vNormal);
    s.rough = .78;
    s.metal = 0.0;
    // Self-shadowing between strands: the roots sit in the dark of the coat.
    s.ao = mix(.62, 1.0, uShellT);
    s.translucency = 0.0;
    s.sheen = .9 * uShellT;
    vec3 V = normalize(uCamPos.xyz - vPos);
    float sh = sunShadow(vPos, s.N, vViewZ, gl_FragCoord.xy);
    float ao = texture(uAo, gl_FragCoord.xy * uViewport.zw).r;
    vec3 col = shade(s, vPos, V, sh, ao);
    vec4 air = aerial(vPos);
    outColor = vec4(col * air.a + air.rgb, 1.0);
}
