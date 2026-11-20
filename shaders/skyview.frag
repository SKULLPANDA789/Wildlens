#include "common.glsl"
#include "atmosphere.glsl"
// Sky-view LUT: luminance (cd/m2) over (relative azimuth, sqrt-parameterised latitude).
in vec2 vUv;
layout(location = 0) out vec4 outColor;
uniform float uSunE;

vec3 inscatter(vec3 ro, vec3 rd, vec3 L) {
    float tG = raySphere(ro, rd, Rg), tA = raySphere(ro, rd, Rt);
    float tMax = (tG > 0.0) ? tG : tA;
    const int N = 24;
    float dt = tMax / float(N);
    float mu = dot(rd, L);
    float pR = 3.0 / (16.0 * PI) * (1.0 + mu * mu);
    const float g = .8;
    float pM = (1.0 - g * g) / (4.0 * PI * pow(1.0 + g * g - 2.0 * g * mu, 1.5));
    vec3 sum = vec3(0), od = vec3(0);
    for (int i = 0; i < N; i++) {
        vec3 p = ro + rd * (float(i) + .5) * dt;
        float h = length(p) - Rg;
        vec3 s, e;
        mediumAt(h, s, e);
        od += e * dt * .5;
        vec3 Tv = exp(-od);
        vec3 Ts = transmittanceTo(p, L);
        float dR = exp(-h / 8.0), dM = exp(-h / 1.2);
        vec3 single = rayleighS * dR * pR + mieS * dM * pM;
        // Constant isotropic multi-scatter term keeps twilight and shadow side of the sky from going black.
        vec3 multi = s * (Ts * .10 + .012) * (1.0 / (4.0 * PI));
        sum += (single * Ts + multi) * Tv * dt;
        od += e * dt * .5;
    }
    return sum;
}

void main() {
    float az = vUv.x * PI;
    float v = vUv.y * 2.0 - 1.0;
    float lat = sign(v) * v * v * PI * .5;
    float sunAz = atan(uSunDir.z, uSunDir.x);
    float a = az + sunAz;
    vec3 rd = vec3(cos(lat) * cos(a), sin(lat), cos(lat) * sin(a));
    vec3 ro = vec3(0.0, Rg + .25, 0.0);
    // Below the horizon, use a mirrored low-elevation ray: it is the haze colour seen against the far land.
    vec3 rdUse = rd;
    if (rdUse.y < .004) rdUse = normalize(vec3(rd.x, .004, rd.z));
    vec3 c = inscatter(ro, rdUse, uSunDir.xyz) * uSunE;
    // Overcast: scattered light flattens to a dull bright grey dome (Moon-Spencer sky: 1+2sin(elevation)).
    float cloud = uSunLux.a;
    float sunUp = smoothstep(-.12, .2, uSunDir.y);
    float grey = uSunE * .024 * (.28 + sunUp * sunUp * .95) * (1.0 + 2.0 * max(rdUse.y, 0.0)) / 3.0 * (.07 + sunUp);
    c = mix(c, vec3(grey) * vec3(.93, .97, 1.03), cloud * .92);
    outColor = vec4(c, 1.0);
}
