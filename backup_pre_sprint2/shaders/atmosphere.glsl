// Single-scattering Earth atmosphere (after Hillaire 2020's parameterisation), with a small constant
// multi-scattering boost instead of the full LUT. Units: km.
const float Rg = 6360.0, Rt = 6460.0;
const vec3 rayleighS = vec3(5.802, 13.558, 33.1) * 1e-3;
const float mieS = 3.996e-3, mieE = 4.44e-3;
const vec3 ozoneA = vec3(0.650, 1.881, 0.085) * 1e-3;

float raySphere(vec3 ro, vec3 rd, float r) {
    float b = dot(ro, rd), c = dot(ro, ro) - r * r, d = b * b - c;
    if (d < 0.0) return -1.0;
    d = sqrt(d);
    float t = -b - d;
    if (t > 0.0) return t;
    return -b + d;
}
void mediumAt(float h, out vec3 scat, out vec3 ext) {
    float dR = exp(-h / 8.0), dM = exp(-h / 1.2);
    float dO = max(0.0, 1.0 - abs(h - 25.0) / 15.0);
    vec3 sR = rayleighS * dR;
    float sM = mieS * dM;
    scat = sR + sM;
    ext = sR + mieE * dM + ozoneA * dO;
}
vec3 transmittanceTo(vec3 p, vec3 dir) {
    float tMax = raySphere(p, dir, Rt);
    if (raySphere(p, dir, Rg) > 0.0) return vec3(0.0);
    vec3 od = vec3(0.0);
    const int N = 16;
    float dt = tMax / float(N);
    for (int i = 0; i < N; i++) {
        vec3 q = p + dir * (float(i) + .5) * dt;
        vec3 s, e;
        mediumAt(length(q) - Rg, s, e);
        od += e * dt;
    }
    return exp(-od);
}
