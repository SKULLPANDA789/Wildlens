#include "common.glsl"
in vec2 vUv;
in float vFade;
in vec3 vPos;
layout(location = 0) out vec4 outColor;
uniform float uRain;
layout(binding = 2) uniform sampler2D uSceneDepth;
void main() {
    float d = texture(uSceneDepth, gl_FragCoord.xy * uViewport.zw).r;
    if (gl_FragCoord.z < d) discard;
    vec3 V = normalize(uCamPos.xyz - vPos);
    vec3 amb = textureLod(uEnv, vec3(0, 1, 0), 5.0).rgb * uExposure.y;
    if (uRain > .5) {
        float a = smoothstep(0.0, .5, 1.0 - abs(vUv.x * 2.0 - 1.0)) * .35 * vFade;
        outColor = vec4(amb * .15 * uExposure.x, a);
    } else {
        float r = length(vUv - .5) * 2.0;
        float a = smoothstep(1.0, .3, r) * vFade * .7;
        float mu = saturate(dot(V, -uSunDir.xyz));
        // Midges/pollen glow when backlit, the way they read at golden hour.
        vec3 lit = uSunLux.rgb * (.015 + .28 * pow(mu, 5.0)) * cloudShadow(vPos) / PI + amb * .06;
        outColor = vec4(lit * vec3(1.0, .93, .78) * uExposure.x, a);
    }
}
