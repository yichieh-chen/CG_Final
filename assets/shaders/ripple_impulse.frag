in vec2 vWorld;
out vec2 fragState; // added to height and previous height

uniform int uShape; // 0 = drop, 1 = straight wavefront
uniform vec2 uPoint;
uniform vec2 uDirection;
uniform float uSize;
uniform float uLength; // half the length of a wavefront
uniform float uStrength;
uniform float uTravel; // distance a wave moves in one step

void main()
{
    vec2 offset = vWorld - uPoint;
    if (uShape == 0) {
        // The rim balances the centre, so a drop adds no water.
        float s = dot(offset, offset) / (uSize * uSize);
        fragState = vec2(uStrength * (1.0 - s) * exp(-s));
    } else {
        // A previous height that lags by one step makes the crest run only forwards.
        float now = dot(offset, uDirection) / uSize;
        float before = now + uTravel / uSize;
        float side = dot(offset, vec2(-uDirection.y, uDirection.x)) / uLength;
        side *= side;
        fragState = uStrength * exp(-side * side) * vec2(exp(-now * now), exp(-before * before));
    }
}
