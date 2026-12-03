#version 440

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform Parameters {
    mat4 qt_Matrix;
    float qt_Opacity;
    int operation;
    float brightness;
    float contrast;
    float strength;
    vec2 sampleStep;
    vec4 glowColor;
    vec4 motionBefore;  // Translation XY, angle in radians, scale X
    vec4 motionAfter;
    vec4 motionFactors; // Scale Y before and after, center time ratio, sample count
    vec4 motionArea;    // Texture width and height, followed by pivot XY in texture pixels
    vec2 shakeOffset;
    vec4 waveGeometry;  // Direction XY, amplitude, angular frequency
    float wavePhase;
} options;
layout(binding = 1) uniform sampler2D inputImage;
layout(binding = 2) uniform sampler2D originalImage;

vec4 gaussian(vec2 uv)
{
    const float weights[5] = float[5](70.0, 56.0, 28.0, 8.0, 1.0);
    vec4 sum = texture(inputImage, uv) * weights[0];
    for (int offset = 1; offset <= 4; ++offset) {
        vec2 step = options.sampleStep * float(offset);
        sum += (texture(inputImage, uv + step) + texture(inputImage, uv - step)) * weights[offset];
    }
    return sum / 256.0;
}

vec4 mixShutter(vec2 uv)
{
    vec2 point = uv * options.motionArea.xy - options.motionArea.zw;
    int samples = clamp(int(options.motionFactors.w), 4, 24);
    float center = options.motionFactors.z;
    vec4 sum = vec4(0.0);
    for (int i = 0; i < samples; ++i) {
        float t = (float(i) + 0.5) / float(samples);
        bool earlier = t < center;
        float progress = earlier ? (center - t) / center : (t - center) / (1.0 - center);
        vec4 endpoint = earlier ? options.motionBefore : options.motionAfter;
        float yScale = earlier ? options.motionFactors.x : options.motionFactors.y;
        float angle = endpoint.z * progress;
        float c = cos(angle), s = sin(angle);
        vec2 offset = point - endpoint.xy * progress;
        vec2 scale = mix(vec2(1.0), vec2(endpoint.w, yScale), progress);
        vec2 source = (vec2(c * offset.x + s * offset.y, -s * offset.x + c * offset.y)
            / scale + options.motionArea.zw) / options.motionArea.xy;
        if (all(greaterThanEqual(source, vec2(0.0))) && all(lessThanEqual(source, vec2(1.0))))
            sum += texture(inputImage, source);
    }
    return sum / float(samples);
}

vec4 sampleArtwork(vec2 uv)
{
    if (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0))))
        return vec4(0.0);
    return texture(inputImage, uv);
}

void main()
{
    vec4 pixel = texture(inputImage, qt_TexCoord0);
    if (options.operation == 1) {
        pixel = gaussian(qt_TexCoord0);
    } else if (options.operation == 2) {
        vec3 rgb = pixel.rgb / max(pixel.a, 0.00001);
        rgb = clamp((rgb - 0.5) * (1.0 + options.contrast) + 0.5 + options.brightness, 0.0, 1.0);
        pixel.rgb = rgb * pixel.a;
    } else if (options.operation == 3) {
        vec4 source = texture(originalImage, qt_TexCoord0);
        float alpha = clamp(gaussian(qt_TexCoord0).a * options.strength, 0.0, 1.0);
        pixel = source + vec4(options.glowColor.rgb * alpha, alpha) * (1.0 - source.a);
    } else if (options.operation == 4) {
        pixel = mixShutter(qt_TexCoord0);
    } else if (options.operation == 5) {
        pixel = sampleArtwork(qt_TexCoord0 - options.shakeOffset / options.motionArea.xy);
    } else if (options.operation == 6) {
        vec2 direction = options.waveGeometry.xy;
        vec2 crossAxis = vec2(-direction.y, direction.x);
        vec2 point = qt_TexCoord0 * options.motionArea.xy - options.motionArea.zw;
        float phase = dot(point, crossAxis) * options.waveGeometry.w - options.wavePhase;
        vec2 offset = direction * (options.waveGeometry.z * sin(phase));
        pixel = sampleArtwork(qt_TexCoord0 - offset / options.motionArea.xy);
    }
    fragColor = options.qt_Opacity * pixel;
}
