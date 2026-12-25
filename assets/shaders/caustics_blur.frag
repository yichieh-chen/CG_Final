in vec2 vUv;
out float fragLight;

uniform sampler2D uLight;
uniform float uStep; // in texture coordinates

// The light of a cell is constant, so single cells show up as beads along bright
// lines. The sun is no point source either: a small tent filter gives the lines
// the same width in the world for every size of the lit area.
void main()
{
    float sum = 0.0;
    for (int y = -1; y <= 1; ++y)
        for (int x = -1; x <= 1; ++x)
            sum += float((2 - abs(x)) * (2 - abs(y))) * texture(uLight, vUv + vec2(x, y) * uStep).r;
    fragLight = sum / 16.0;
}
