#version 440

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    vec2 texelSize;
    float focusCenter;
    float focusHalf;
    float blurStrength;
};

layout(binding = 1) uniform sampler2D source;

void main() {
    vec2 uv = qt_TexCoord0;
    float dist = max(0.0, abs(uv.y - focusCenter) - focusHalf);
    float blurFactor = smoothstep(0.0, 0.34, dist) * blurStrength;
    float radius = blurFactor * 2.2;

    vec4 col;
    if (radius < 0.08) {
        col = texture(source, uv);
    } else {
        vec2 inner = texelSize * (radius * 0.55);
        vec2 outer = texelSize * (radius * 0.85);
        col  = texture(source, uv) * 0.24;
        col += texture(source, clamp(uv + vec2( inner.x,  0.0),     0.0, 1.0)) * 0.11;
        col += texture(source, clamp(uv + vec2(-inner.x,  0.0),     0.0, 1.0)) * 0.11;
        col += texture(source, clamp(uv + vec2( 0.0,      inner.y), 0.0, 1.0)) * 0.11;
        col += texture(source, clamp(uv + vec2( 0.0,     -inner.y), 0.0, 1.0)) * 0.11;
        col += texture(source, clamp(uv + vec2( outer.x,  outer.y), 0.0, 1.0)) * 0.08;
        col += texture(source, clamp(uv + vec2(-outer.x,  outer.y), 0.0, 1.0)) * 0.08;
        col += texture(source, clamp(uv + vec2( outer.x, -outer.y), 0.0, 1.0)) * 0.08;
        col += texture(source, clamp(uv + vec2(-outer.x, -outer.y), 0.0, 1.0)) * 0.08;
    }

    float edgeAlpha = smoothstep(0.0, 0.13, uv.y) * (1.0 - smoothstep(0.78, 1.0, uv.y));
    fragColor = col * (edgeAlpha * qt_Opacity);
}
