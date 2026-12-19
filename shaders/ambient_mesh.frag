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
    float phase;
    float isDark;
};

void main() {
    vec2 uv = qt_TexCoord0;

    // Cross two slow waves, then bend the color boundaries with the same flow.
    // Integer phase multipliers make the loop seamless, even after a long pause.
    vec2 p = uv + 0.17 * sin(uv.yx * vec2(5.6, 4.3) + vec2(2.0, -3.0) * phase);
    p += 0.08 * sin(p.yx * vec2(7.0, 6.0) + vec2(-3.0, 2.0) * phase + 1.4);
    float sweep = sin(4.6 * p.x + 2.5 * p.y - 2.0 * phase);
    float ripple = sin(5.2 * p.y - 2.1 * p.x + 3.0 * phase + 0.8);
    float blend = smoothstep(-0.8, 0.8, sweep + 0.35 * ripple);
    float glow = smoothstep(-0.45, 1.1, ripple - 0.25 * sweep);

    // The cover extractor provides muted primary/secondary tones and a brighter accent.
    vec3 pigment = mix(color2.rgb * 1.65, color1.rgb, blend);
    pigment = mix(pigment, color3.rgb, glow * (0.38 + 0.5 * blend));
    float light = 0.68 + 0.18 * sweep + 0.14 * ripple;
    vec3 mesh;
    if (isDark > 0.5) {
        // Limit luminance rather than clipping individual channels on bright covers.
        float luma = dot(pigment, vec3(0.213, 0.715, 0.072));
        pigment *= min(1.0, 0.36 / max(luma, 0.01));
        mesh = mix(baseColor.rgb, pigment, light);
    } else {
        mesh = mix(baseColor.rgb, pigment, 0.22 + 0.15 * ripple + 0.06 * sweep);
    }

    // Leave more contrast for the small time labels and playback controls.
    float controls = smoothstep(0.55, 0.85, uv.y) * (1.0 - smoothstep(0.32, 0.56, uv.x));
    mesh = mix(mesh, baseColor.rgb, 0.32 * controls);
    fragColor = vec4(mesh, 1.0) * qt_Opacity;
}
