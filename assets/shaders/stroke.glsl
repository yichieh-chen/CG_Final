// A straight stroke of a pen between two points of the scene, in pixels: what a vertex and a fragment
// shader need to draw one as a triangle strip of four corners.

// Corner of the quad around the stroke from a to b (clip space), wide enough for half its width in pixels.
// ends receives both ends in pixels.
vec4 strokeCorner(vec4 a, vec4 b, float halfWidth, vec2 viewport, out vec4 ends)
{
    if (min(a.w, b.w) < 0.3) { // not in front of the camera
        ends = vec4(0.0);
        return vec4(0.0);
    }
    vec2 from = (a.xy / a.w * 0.5 + 0.5) * viewport;
    vec2 to = (b.xy / b.w * 0.5 + 0.5) * viewport;
    ends = vec4(from, to);
    vec2 along = to - from;
    along = length(along) > 1e-3 ? normalize(along) : vec2(0.0, 1.0);
    vec2 corner = vec2(gl_VertexID & 1, gl_VertexID >> 1) * 2.0 - 1.0;
    vec4 end = corner.x < 0.0 ? a : b;
    vec2 at = (corner.x < 0.0 ? from : to) + (halfWidth + 1.0) * (corner.x * along + corner.y * vec2(-along.y, along.x));
    return vec4((at / viewport * 2.0 - 1.0) * end.w, end.z, end.w);
}
