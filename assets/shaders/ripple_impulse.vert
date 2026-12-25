out vec2 vWorld;

uniform vec2 uCenter;
uniform float uExtent;
uniform float uHalfSize; // of the simulated area

void main()
{
    // One triangle around the square; the shapes have faded out where it sticks out.
    vec2 corner = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2) * 2.0 - 1.0;
    vWorld = uCenter + corner * uExtent;
    gl_Position = vec4(vWorld / uHalfSize, 0.0, 1.0);
}
