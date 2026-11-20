#include "common.glsl"
// Temporal AA with reprojection from depth and YCoCg neighbourhood clipping.
in vec2 vUv;
layout(location = 0) out vec4 outColor;
layout(binding = 0) uniform sampler2D uCurrent;
layout(binding = 1) uniform sampler2D uHistory;
layout(binding = 2) uniform sampler2D uDepth;
uniform float uBlend;
uniform vec2 uJitterUv;

vec3 toYCoCg(vec3 c) { return vec3(dot(c, vec3(.25, .5, .25)), dot(c, vec3(.5, 0, -.5)), dot(c, vec3(-.25, .5, -.25))); }
vec3 fromYCoCg(vec3 c) { return vec3(c.x + c.y - c.z, c.x + c.z, c.x - c.y - c.z); }
vec3 tonemapped(vec3 c) { return c / (1.0 + max(c.r, max(c.g, c.b))); }
vec3 untonemapped(vec3 c) { return c / max(1.0 - max(c.r, max(c.g, c.b)), 1e-3); }

void main() {
    vec2 px = uViewport.zw;
    vec3 m1 = vec3(0), m2 = vec3(0);
    vec3 center = vec3(0);
    float closest = 0.0;
    vec2 closestUv = vUv;
    for (int y = -1; y <= 1; y++)
        for (int x = -1; x <= 1; x++) {
            vec2 o = vec2(x, y) * px;
            vec3 c = toYCoCg(tonemapped(textureLod(uCurrent, vUv + o, 0.0).rgb));
            m1 += c; m2 += c * c;
            if (x == 0 && y == 0) center = c;
            float d = textureLod(uDepth, vUv + o, 0.0).r;
            if (d > closest) { closest = d; closestUv = vUv + o; }
        }
    m1 /= 9.0; m2 /= 9.0;
    vec3 sigma = sqrt(max(m2 - m1 * m1, 0.0));
    vec3 bmin = m1 - sigma * 1.25, bmax = m1 + sigma * 1.25;

    vec4 world = uInvViewProj * vec4(vec2(closestUv * 2.0 - 1.0), closest, 1.0);
    world /= world.w;
    vec4 prev = uPrevViewProj * world;
    vec2 prevUv = prev.xy / prev.w * .5 + .5;

    vec3 result = center;
    if (all(greaterThan(prevUv, vec2(0))) && all(lessThan(prevUv, vec2(1))) && closest > 0.0) {
        vec3 hist = toYCoCg(tonemapped(textureLod(uHistory, prevUv, 0.0).rgb));
        // Clip toward the neighbourhood mean, reduces ghosting on moving animals and blowing grass.
        vec3 d = hist - m1, e = (bmax - bmin) * .5 + 1e-4;
        vec3 q = abs(d / e);
        float mx = max(q.x, max(q.y, q.z));
        if (mx > 1.0) hist = m1 + d / mx;
        result = mix(hist, center, uBlend);
    }
    outColor = vec4(untonemapped(max(fromYCoCg(result), 0.0)), 1.0);
}
