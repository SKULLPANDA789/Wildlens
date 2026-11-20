in vec2 vUv;
layout(location = 0) out vec4 outColor;
layout(binding = 0) uniform sampler2D uSrc;
uniform float uScale;
void main() { outColor = vec4(texture(uSrc, vUv).rgb * uScale, 1.0); }
