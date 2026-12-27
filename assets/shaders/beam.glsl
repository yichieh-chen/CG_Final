// The light of the lighthouses: every lamp throws two opposite cones that turn. See render/LightBeam.
// uLampCount is 0 while they are out, and none of this costs anything then.

const int MAX_LAMPS = 4;
const float BEAM_LENGTH = 150.0;
const float BEAM_SPREAD = 0.105; // growth of the radius along a cone, from 1 at the lamp
const vec3 BEAM_COLOR = vec3(1.35, 0.86, 0.36);
const vec3 BEAM_LIGHT = vec3(0.55, 0.33, 0.12); // on what it meets

uniform int uLampCount = 0;
uniform vec3 uLamps[MAX_LAMPS];
uniform vec3 uBeamAxes[MAX_LAMPS]; // unit vectors; the other cone points the opposite way at the same slope
uniform float uLampPower;          // 0 to 1

// How much of a cone lies on a ray of the given length: an amount for halftone(). thickness = the radius of
// the cone there, relative to the distance from the origin.
float beamAmount(vec3 origin, vec3 ray, float limit, vec3 lamp, vec3 axis, out float thickness)
{
    thickness = 0.0;
    // Along the ray, s = s0 + t * ds is the way along the axis and p0 + t * dp the way off it.
    vec3 w = origin - lamp;
    float s0 = dot(w, axis);
    float ds = dot(ray, axis);
    vec3 p0 = w - s0 * axis;
    vec3 dp = ray - ds * axis;
    // The part of the ray between the two ends of the cone.
    vec2 ends = (vec2(0.0, BEAM_LENGTH) - s0) / (abs(ds) > 1e-5 ? ds : 1e-5);
    float from = max(min(ends.x, ends.y), 0.0);
    float to = max(ends.x, ends.y);
    if (from >= to)
        return 0.0;
    // Where the ray is nearest to the axis in terms of the radius there: the zero of the derivative of
    // |p0 + t dp|^2 / (r0 + t dr)^2.
    float r0 = 1.0 + BEAM_SPREAD * s0;
    float dr = BEAM_SPREAD * ds;
    float t = (dr * dot(p0, p0) - r0 * dot(p0, dp)) / (r0 * dot(dp, dp) - dr * dot(p0, dp));
    if (!(t > from && t < to)) {
        vec2 q = vec2(length(p0 + from * dp) / (r0 + from * dr), length(p0 + to * dp) / (r0 + to * dr));
        t = q.x < q.y ? from : to;
    }
    float radius = r0 + t * dr;
    thickness = radius / max(t, 1e-3);
    float left = 1.0 - (s0 + t * ds) / BEAM_LENGTH;
    float amount = clamp((1.05 - length(p0 + t * dp) / radius) * 1.6, 0.0, 1.0) * (0.25 + 0.75 * left);
    amount *= smoothstep(0.0, 0.2, left);
    amount *= smoothstep(-radius, radius, limit - t); // ends softly at a surface
    return amount * smoothstep(0.0, 30.0, t) * uLampPower; // and before the eye when that is inside
}

// How strongly the cones light what they sweep over, in flat bands: fully inside a cone, less in the
// curtain of light below it. normal is a unit vector.
float beamLight(vec3 point, vec3 normal)
{
    float light = 0.0;
    for (int i = 0; i < uLampCount; ++i) {
        vec3 way = point - uLamps[i];
        vec3 axis = uBeamAxes[i];
        axis.xz *= sign(dot(way.xz, axis.xz));
        float s = dot(way, axis);
        vec3 off = way - s * axis;
        float radius = 1.0 + BEAM_SPREAD * s;
        float cone = 1.0 - smoothstep(-0.2, 0.2, length(off) - radius);
        float curtain = (1.0 - smoothstep(-0.2, 0.2, length(off.xz) - radius)) * step(off.y, 0.0);
        float left = clamp(1.0 - s / BEAM_LENGTH, 0.0, 1.0);
        float facing = smoothstep(0.0, 0.05, -dot(normal, way) / max(length(way), 1e-3));
        light += max(cone, 0.45 * curtain) * ceil(4.0 * left) / 4.0 * facing;
    }
    return light * uLampPower;
}

// How much of the lamps and their cones the sea mirrors at a point, 0 to 1. reflected is the view ray, mirrored
// by a surface with this unit normal.
float beamMirror(vec3 point, vec3 reflected, vec3 normal)
{
    vec3 toEye = 2.0 * dot(normal, reflected) * normal - reflected;
    float light = 0.0;
    for (int i = 0; i < uLampCount; ++i) {
        vec3 axis = uBeamAxes[i];
        for (int side = 0; side < 2; ++side) {
            float thickness;
            float amount = beamAmount(point, reflected, 1e4, uLamps[i], axis, thickness);
            light = max(light, 0.5 * amount * (1.0 - smoothstep(0.05, 0.12, thickness))); // as in beam.frag
            axis.xz = -axis.xz;
        }
        // The path of glitter below a lamp: the steeper a wave has to be to mirror it to the eye, the fewer there
        // are (Cox and Munk 1954).
        vec3 facing = normalize(uLamps[i] - point) + toEye;
        vec2 slope = facing.xz / facing.y - normal.xz / normal.y;
        light = max(light, uLampPower * exp(-30.0 * dot(slope, slope)));
    }
    return light;
}
