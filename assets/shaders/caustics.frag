in vec2 vFlat;
out float fragLight;

uniform float uTexelArea;

void main()
{
    // Light of one surface cell spread over the floor area it lands on. The
    // target's own texel is the landing area, so only the source needs derivatives.
    vec2 dx = dFdx(vFlat);
    vec2 dy = dFdy(vFlat);
    fragLight = min(abs(dx.x * dy.y - dx.y * dy.x) / uTexelArea, 8.0);
}
