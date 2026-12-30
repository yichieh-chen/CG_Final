out vec2 fragState; // height, previous height

uniform sampler2D uState;
uniform float uCourant2; // (c dt / dx)^2
uniform float uDamping;
uniform ivec2 uShift; // the area has moved by so many texels; flat water comes in

const float SPONGE = 0.12; // width of the absorbing border, fraction of the area

vec2 before(ivec2 p)
{
    p += uShift;
    ivec2 size = textureSize(uState, 0);
    return all(greaterThanEqual(p, ivec2(0))) && all(lessThan(p, size)) ? texelFetch(uState, p, 0).rg : vec2(0.0);
}

void main()
{
    ivec2 size = textureSize(uState, 0);
    ivec2 p = ivec2(gl_FragCoord.xy);
    ivec2 lo = max(p - 1, ivec2(0));
    ivec2 hi = min(p + 1, size - 1);

    vec2 state = before(p);
    float edges = before(ivec2(lo.x, p.y)).r + before(ivec2(hi.x, p.y)).r + before(ivec2(p.x, lo.y)).r + before(ivec2(p.x, hi.y)).r;
    float corners = before(lo).r + before(hi).r + before(ivec2(lo.x, hi.y)).r + before(ivec2(hi.x, lo.y)).r;
    // Nine-point Laplacian: rings stay round, unlike with the five-point one.
    float laplacian = (4.0 * edges + corners - 20.0 * state.r) / 6.0;

    float next = state.r + (state.r - state.g) * uDamping + uCourant2 * laplacian;

    // Outermost texels: let the wave run out at its own speed instead of bouncing back.
    if (lo.x == hi.x - 1 || lo.y == hi.y - 1) {
        ivec2 inner = clamp(p, ivec2(1), size - 2);
        next = mix(state.r, before(inner).r, sqrt(uCourant2));
    }

    // Weaken what is left gradually: an abrupt change would reflect waves too.
    vec2 uv = gl_FragCoord.xy / vec2(size);
    vec2 border = min(uv, 1.0 - uv);
    float sponge = 1.0 - clamp(min(border.x, border.y) / SPONGE, 0.0, 1.0);
    float keep = 1.0 - 0.015 * sponge * sponge;
    fragState = vec2(next, state.r) * keep;
}
