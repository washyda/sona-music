#version 440

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    vec4 color1;
    vec4 color2;
    vec4 color3;
    vec4 baseColor;
    float time;
    float isDark;
};

float orbField(vec2 uv, vec2 center, vec2 radii) {
    vec2 d = (uv - center) / radii;
    float r2 = dot(d, d);
    return exp(-r2 * 1.45);
}

void main() {
    vec2 uv = qt_TexCoord0;
    float t = time * 0.28;

    vec2 c1 = vec2(0.24 + 0.14 * sin(t * 0.91 + 0.4), 0.28 + 0.13 * cos(t * 0.73));
    vec2 c2 = vec2(0.76 + 0.14 * cos(t * 0.83 + 1.2), 0.36 + 0.16 * sin(t * 0.67 + 0.9));
    vec2 c3 = vec2(0.48 + 0.18 * sin(t * 0.59 + 2.4), 0.78 + 0.13 * cos(t * 0.79 + 1.7));
    vec2 c4 = vec2(0.18 + 0.12 * cos(t * 0.47 + 3.1), 0.74 + 0.12 * sin(t * 0.53 + 2.1));

    float w1 = orbField(uv, c1, vec2(0.56, 0.52));
    float w2 = orbField(uv, c2, vec2(0.58, 0.56));
    float w3 = orbField(uv, c3, vec2(0.62, 0.50));
    float w4 = orbField(uv, c4, vec2(0.48, 0.46));

    vec3 mesh = baseColor.rgb;
    if (isDark > 0.5) {
        mesh = mix(mesh, color1.rgb, clamp(w1 * 0.52, 0.0, 0.58));
        mesh = mix(mesh, color2.rgb, clamp(w2 * 0.46, 0.0, 0.52));
        mesh = mix(mesh, color3.rgb, clamp(w3 * 0.36, 0.0, 0.42));
        mesh += color1.rgb * (w4 * 0.14);

        // Preserve lyric readability with subtle edge vignette & brightness ceiling
        float distCenter = length(uv - vec2(0.52, 0.48));
        float vignette = 1.0 - smoothstep(0.18, 0.95, distCenter);
        mesh *= (0.72 + 0.28 * vignette);
        mesh = min(mesh, vec3(0.56));
    } else {
        mesh = mix(mesh, color1.rgb, clamp(w1 * 0.24, 0.0, 0.26));
        mesh = mix(mesh, color2.rgb, clamp(w2 * 0.20, 0.0, 0.22));
        mesh = mix(mesh, color3.rgb, clamp(w3 * 0.16, 0.0, 0.18));
    }

    fragColor = vec4(mesh, 1.0) * qt_Opacity;
}
