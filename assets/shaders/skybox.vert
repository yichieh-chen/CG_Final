out vec3 vDirection;

uniform mat4 uInvViewProjection; // without the camera translation
uniform vec4 uClipPlane; // as if it went through the eye, because the sky is infinitely far away

void main()
{
    vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2) * 2.0 - 1.0;
    vec4 far = uInvViewProjection * vec4(p, 1.0, 1.0);
    vDirection = far.xyz / far.w;
    gl_Position = vec4(p, 1.0, 1.0);
    // The passes for the water draw the sky with a clip plane enabled for the scene.
    gl_ClipDistance[0] = dot(uClipPlane, vec4(vDirection, 1.0));
}
