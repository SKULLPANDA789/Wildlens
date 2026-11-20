#include "common.glsl"
// Rain streaks and drifting midges/pollen near the viewer. Wrapped in a box that follows the camera.
out gl_PerVertex { invariant vec4 gl_Position; };
out vec2 vUv;
out float vFade;
out vec3 vPos;
uniform float uBoxSize;
uniform float uRain;
void main() {
    int id = gl_InstanceID;
    vec2 r0 = hash22(vec2(float(id) * .711, 1.3)), r1 = hash22(vec2(float(id) * 1.37, 7.9));
    vec3 seed = vec3(r0.x, r1.x, r0.y) * uBoxSize;
    float t = uSunDir.w;
    vec3 vel;
    vec3 sway = vec3(0);
    vec2 size;
    if (uRain > .5) {
        vel = vec3(uWind.x * 2.2 * uWind.z, -7.5, uWind.y * 2.2 * uWind.z);
        size = vec2(.0028, .22);
    } else {
        vel = vec3(uWind.x * .6, .02 * sin(float(id)), uWind.y * .6) * (.3 + uWind.z);
        sway = vec3(sin(t * .7 + r1.y * 40.0), sin(t * 1.3 + r0.x * 30.0) * .5, cos(t * .9 + r1.x * 20.0)) * .5;
        size = vec2(.012 + r1.y * .012);
    }
    vec3 p = seed + vel * t + sway;
    vec3 boxOrigin = uCamPos.xyz - vec3(uBoxSize * .5);
    p = boxOrigin + mod(p - boxOrigin, vec3(uBoxSize));
    vec2 corner = vec2((gl_VertexID == 1 || gl_VertexID == 2 || gl_VertexID == 4) ? 1.0 : 0.0, (gl_VertexID == 2 || gl_VertexID >= 4) ? 1.0 : 0.0);
    vec3 right = vec3(uView[0][0], uView[1][0], uView[2][0]);
    vec3 up = uRain > .5 ? normalize(vel) : vec3(uView[0][1], uView[1][1], uView[2][1]);
    vec3 P = p + right * (corner.x - .5) * size.x * 2.0 + up * (corner.y - .5) * size.y * 2.0;
    vUv = corner;
    vPos = P;
    vec3 fromCenter = (p - uCamPos.xyz) / (uBoxSize * .5);
    vFade = saturate(1.0 - dot(fromCenter, fromCenter));
    gl_Position = uViewProj * vec4(P, 1.0);
}
