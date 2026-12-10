#version 440

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    vec2 itemSize;
    vec2 texSize;
    float cornerRadius;
};

layout(binding = 1) uniform sampler2D source;

float sdRoundedBox(vec2 p, vec2 b, float r) {
    vec2 q = abs(p) - b + vec2(r);
    return min(max(q.x, q.y), 0.0) + length(max(q, 0.0)) - r;
}

void main() {
    vec2 uv = qt_TexCoord0;
    if (texSize.x > 0.0 && texSize.y > 0.0 && itemSize.x > 0.0 && itemSize.y > 0.0) {
        float texAspect = texSize.x / texSize.y;
        float itemAspect = itemSize.x / itemSize.y;
        if (texAspect > itemAspect) {
            float s = itemAspect / texAspect;
            uv.x = (uv.x - 0.5) * s + 0.5;
        } else {
            float s = texAspect / itemAspect;
            uv.y = (uv.y - 0.5) * s + 0.5;
        }
    }

    vec4 tex = texture(source, uv);
    vec2 halfSize = max(itemSize * 0.5, vec2(1.0));
    float r = clamp(cornerRadius, 0.0, min(halfSize.x, halfSize.y));
    vec2 p = (qt_TexCoord0 - vec2(0.5)) * itemSize;
    float d = sdRoundedBox(p, halfSize, r);
    float aa = max(fwidth(d), 0.75);
    float mask = 1.0 - smoothstep(-aa * 0.5, aa * 0.5, d);
    fragColor = tex * (mask * qt_Opacity);
}
