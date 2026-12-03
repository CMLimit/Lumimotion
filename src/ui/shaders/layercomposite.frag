#version 440

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform Parameters {
    mat4 qt_Matrix;
    float qt_Opacity;
    int blendMode;
    int matteMode;
    int matteAvailable;
    vec2 featherStep;
} options;

layout(binding = 1) uniform sampler2D foreground;
layout(binding = 2) uniform sampler2D backdrop;
layout(binding = 3) uniform sampler2D matte;

float alphaAt(vec2 uv)
{
    // The rendered matte has no coverage outside the project canvas.
    if (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0))))
        return 0.0;
    return texture(matte, uv).a;
}

float matteAlpha(vec2 uv)
{
    if (options.matteAvailable == 0)
        return 0.0;
    if (options.featherStep.x == 0.0)
        return alphaAt(uv);

    // A separable binomial kernel evaluated in one pass. The radius is in project pixels.
    float total = 0.0;
    for (int y = -2; y <= 2; ++y) {
        float wy = abs(y) == 2 ? 1.0 : (y == 0 ? 6.0 : 4.0);
        for (int x = -2; x <= 2; ++x) {
            float wx = abs(x) == 2 ? 1.0 : (x == 0 ? 6.0 : 4.0);
            total += wx * wy * alphaAt(uv + vec2(float(x), float(y)) * options.featherStep);
        }
    }
    return total / 256.0;
}

void main()
{
    vec4 source = texture(foreground, qt_TexCoord0);
    if (options.matteMode != 0 && source.a > 0.0) {
        float mask = matteAlpha(qt_TexCoord0);
        source *= options.matteMode == 2 ? 1.0 - mask : mask;
    }
    if (options.blendMode == 0) {
        fragColor = source * options.qt_Opacity;
        return;
    }

    vec4 base = texture(backdrop, qt_TexCoord0);
    vec3 b = base.rgb / max(base.a, 0.00001);
    vec3 s = source.rgb / max(source.a, 0.00001);
    vec3 multiply = b * s;
    vec3 screen = b + s - multiply;
    vec3 mixed = options.blendMode == 1 ? multiply : screen;
    if (options.blendMode == 3)
        mixed = mix(2.0 * multiply, 2.0 * screen - 1.0, step(vec3(0.5), b));

    // Porter-Duff source-over, blending only the region covered by both inputs.
    fragColor = vec4(base.rgb * (1.0 - source.a) + source.rgb * (1.0 - base.a)
        + mixed * (base.a * source.a), source.a + base.a * (1.0 - source.a)) * options.qt_Opacity;
}
