// Outputs unlit albedo + view-space normal when baking tree impostors.
in vec3 vPos;
in vec3 vNormal;
in vec4 vTangent;
in vec2 vUv;
layout(binding = 0) uniform sampler2D uBase;
layout(binding = 1) uniform sampler2D uNormalTex;
uniform vec4 uBaseFactor;
uniform int uFlags;
uniform int uHasTex;
uniform mat3 uBakeView;
layout(location = 0) out vec4 outAlbedo;
layout(location = 1) out vec4 outNormal;
void main() {
    vec4 base = ((uHasTex & 1) != 0 ? texture(uBase, vUv) : vec4(1.0)) * uBaseFactor;
    if ((uFlags & 1) != 0 && base.a < .45) discard;
    vec3 N = normalize(vNormal);
    if ((uFlags & 2) != 0 && !gl_FrontFacing) N = -N;
    outAlbedo = vec4(base.rgb, 1.0);
    outNormal = vec4(normalize(uBakeView * N) * .5 + .5, 1.0);
}
