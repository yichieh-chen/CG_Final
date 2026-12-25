in vec2 vUv;
out float fragLight;

uniform sampler2D uLight;

// The light of a cell is constant, so single cells show up as beads along bright
// lines. The sun is no point source either: soften by about one texel.
void main()
{
    vec2 e = 0.5 / vec2(textureSize(uLight, 0));
    fragLight = 0.25 * (texture(uLight, vUv + vec2(e.x, e.y)).r + texture(uLight, vUv + vec2(-e.x, e.y)).r
                      + texture(uLight, vUv + vec2(e.x, -e.y)).r + texture(uLight, vUv - e).r);
}
