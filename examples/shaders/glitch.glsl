// Whisk3D 2D. Intensity in percent, speed in changes per second.
@input float intensity 24
@input float speed 12
@fragment
float hashBlock(float v) {
    return fract(sin(v) * 4375.5);
}
vec4 Fragment() {
    vec2 uv = w3d_uv;
    vec4 base = w3d_Texture(uv);
    float a = clamp(intensity * 0.01, 0.0, 1.0);
    if (a <= 0.0) return base;
    float tick = floor(w3d_time * speed);
    float line = floor(uv.y * 96.0);
    float row = hashBlock(line + tick * 113.0);
    float block = floor(uv.x * 18.0 + row * 4.0) + floor(line / 3.0) * 29.0 + tick * 997.0;
    float seed = hashBlock(block);
    if (min(row, seed) > a * 0.72 && a < 0.95) return base;
    float shift = (row - 0.5) * a * 0.5 + (seed - 0.5) * a * 0.22;
    vec2 at = vec2(fract(uv.x + shift), uv.y);
    vec3 split = w3d_Texture(at).rgb;
    split.r = w3d_Texture(vec2(fract(at.x + a * 0.025), uv.y)).r;
    split.b = w3d_Texture(vec2(fract(at.x - a * 0.018), uv.y)).b;
    vec3 error = vec3(hashBlock(block + 2.0), hashBlock(line + block), hashBlock(block + 8.0));
    split = mix(split, error, a * (0.65 + 0.35 * row));
    split = mix(split, error, smoothstep(0.80, 1.0, a));
    return vec4(mix(base.rgb, split, min(a * 4.0, 1.0)), base.a);
}
