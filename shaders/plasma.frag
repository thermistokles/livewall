// Plasma Bloom: a classic plasma that drifts toward the mouse pointer.
void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec2 uv = (fragCoord - 0.5 * iResolution.xy) / iResolution.y;
    vec2 m = (iMouse.xy - 0.5 * iResolution.xy) / iResolution.y;
    float t = iTime * 0.4;
    float v = sin(uv.x * 6.0 + t) + sin(uv.y * 5.0 - t * 1.3) +
              sin(length(uv - m * 0.3) * 9.0 - t * 2.0);
    vec3 col = 0.5 + 0.5 * cos(v + vec3(0.0, 2.1, 4.2));
    fragColor = vec4(col * 0.6, 1.0);
}
