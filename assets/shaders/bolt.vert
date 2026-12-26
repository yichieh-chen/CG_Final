#include "common.glsl"
#include "stroke.glsl"

// Lightning between a cloud and the sea, one stroke per instance: a glow around it all, then the violet
// edges of all pieces, then their white cores, so that no edge crosses a core.
const int TRUNK = 13;
const int BRANCHES = 4;
const int TWIGS = 4; // pieces of a branch
const int PIECES = TRUNK + BRANCHES * TWIGS;

uniform mat4 uViewProjection;
uniform vec2 uViewport;
uniform vec3 uGround;
uniform vec3 uAcross;
uniform float uHeight;
uniform float uDistance;
uniform float uSeed;
uniform float uStrength;
uniform float uGrown; // 0 = still in the cloud, 1 = down

flat out vec4 vEnds;
flat out vec2 vHalfWidth; // at both ends
flat out int vKind;       // 0 glow, 1 edge, 2 core

float jitter(float a, float b) { return hash12(vec2(a * 3.7 + uSeed, b * 5.3 + uSeed)) * 2.0 - 1.0; }

vec3 place(float across, float up) { return uGround + uHeight * (across * uAcross + vec3(0.0, up, 0.0)); }

vec2 trunkJoint(int i) // across and up, 1 = the height of the cloud
{
    float down = float(i) / float(TRUNK);
    float wander = 0.09 * sin(2.6 * down + uSeed) * (1.0 - down);
    return vec2(wander + (i == TRUNK ? 0.0 : 0.035 * jitter(float(i), 0.0)), 1.0 - down);
}

vec2 branchJoint(int branch, int i)
{
    vec2 at = trunkJoint(4 + 2 * branch);
    float side = (branch & 1) == 0 ? 1.0 : -1.0;
    for (int k = 1; k <= i; ++k)
        at += vec2(side * (0.030 + 0.020 * jitter(float(k), float(branch) + 1.0)), -0.040 - 0.020 * jitter(float(k), float(branch) + 9.0));
    return at;
}

void main()
{
    float near = clamp(260.0 / uDistance, 0.75, 1.4); // the line of a pen, but a little thicker when it is close
    vec2 from = vec2(0.0, 1.0);
    vec2 to = vec2(0.0);
    vec2 width = vec2(0.16, 0.05);
    vKind = 0;
    if (gl_InstanceID > 0) {
        int piece = (gl_InstanceID - 1) % PIECES;
        vKind = 1 + (gl_InstanceID - 1) / PIECES;
        if (piece < TRUNK) {
            from = trunkJoint(piece);
            to = trunkJoint(piece + 1);
            width = near * mix(vec2(0.0085), vec2(0.0045), vec2(piece, piece + 1) / float(TRUNK));
        } else {
            int branch = (piece - TRUNK) / TWIGS;
            int twig = (piece - TRUNK) % TWIGS;
            from = branchJoint(branch, twig);
            to = branchJoint(branch, twig + 1);
            width = near * mix(vec2(0.0040), vec2(0.0008), vec2(twig, twig + 1) / float(TWIGS));
        }
        if (from.y < 1.0 - uGrown) // not that far down yet
            to = from;
        width = width * uStrength + (vKind == 1 ? 0.0030 : 0.0);
    }
    vHalfWidth = width * uViewport.y;
    gl_Position = strokeCorner(uViewProjection * vec4(place(from.x, from.y), 1.0), uViewProjection * vec4(place(to.x, to.y), 1.0),
                               max(vHalfWidth.x, vHalfWidth.y), uViewport, vEnds);
}
