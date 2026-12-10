#version 440

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    vec4 dotColor;
    vec2 itemSize;
    float phase;
    float baseRadius;
    float dotPitch;
};

void main() {
    vec2 p = qt_TexCoord0 * itemSize;
    float px = max(length(dFdx(p)), length(dFdy(p)));
    float halfAa = max(px * 0.6, 0.15);

    float midY = itemSize.y * 0.5;
    float startX = itemSize.x * 0.5 - dotPitch;

    float alpha = 0.0;
    for (int i = 0; i < 3; ++i) {
        float wave = 0.5 - 0.5 * cos(phase - float(i) * 0.85);
        float r = baseRadius * (0.76 + 0.42 * wave);
        float dotOpacity = 0.26 + 0.70 * wave;
        vec2 center = vec2(startX + float(i) * dotPitch, midY);
        float d = length(p - center) - r;
        float coverage = 1.0 - smoothstep(-halfAa, halfAa, d);
        alpha = max(alpha, coverage * dotOpacity);
    }

    fragColor = dotColor * (alpha * qt_Opacity);
}
