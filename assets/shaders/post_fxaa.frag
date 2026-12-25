// Fast approximate anti-aliasing: finds edges in the brightness of the
// finished picture and blurs along them.
in vec2 vUv;
out vec4 oColor;

uniform sampler2D uPicture;

float luma(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }

void main()
{
    vec2 texel = 1.0 / vec2(textureSize(uPicture, 0));
    vec3 center = texture(uPicture, vUv).rgb;
    float m = luma(center);
    float nw = luma(texture(uPicture, vUv + vec2(-0.5, 0.5) * texel).rgb);
    float ne = luma(texture(uPicture, vUv + vec2(0.5, 0.5) * texel).rgb);
    float sw = luma(texture(uPicture, vUv + vec2(-0.5, -0.5) * texel).rgb);
    float se = luma(texture(uPicture, vUv + vec2(0.5, -0.5) * texel).rgb);
    float lo = min(m, min(min(nw, ne), min(sw, se)));
    float hi = max(m, max(max(nw, ne), max(sw, se)));
    if (hi - lo < max(0.04, 0.1 * hi)) {
        oColor = vec4(center, 1.0);
        return;
    }

    // Along the edge: perpendicular to the brightness gradient.
    vec2 along = vec2((nw + ne) - (sw + se), (nw + sw) - (ne + se));
    float reach = 1.0 / (min(abs(along.x), abs(along.y)) + 0.03 * (nw + ne + sw + se) + 1e-3);
    along = clamp(along * reach, -6.0, 6.0) * texel;

    vec3 near = 0.5 * (texture(uPicture, vUv - along / 6.0).rgb + texture(uPicture, vUv + along / 6.0).rgb);
    vec3 far = 0.5 * near + 0.25 * (texture(uPicture, vUv - 0.5 * along).rgb + texture(uPicture, vUv + 0.5 * along).rgb);
    float f = luma(far);
    oColor = vec4(f < lo || f > hi ? near : far, 1.0); // the long blur reached past the edge
}
