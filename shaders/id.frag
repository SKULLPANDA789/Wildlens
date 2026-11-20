// Subject-id mask for photograph analysis. With uDepthTest set, pixels hidden behind scene depth are dropped.
in vec3 vPos;
in float vViewZ;
layout(location = 0) out float outId;
layout(binding = 1) uniform sampler2D uSceneDepth;
uniform int uDepthTest;
uniform float uIdValue;
uniform float uBias;
void main() {
    if (uDepthTest != 0) {
        vec2 sz = vec2(textureSize(uSceneDepth, 0));
        vec2 uv = gl_FragCoord.xy / vec2(960.0, 640.0);
        float scene = texture(uSceneDepth, uv).r;
        // Reversed-Z: scene depth greater than ours by a margin means a foreground occluder.
        if (scene > gl_FragCoord.z * (1.0 + uBias)) discard;
    }
    outId = uIdValue;
}
