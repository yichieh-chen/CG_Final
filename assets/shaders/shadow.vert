layout(location = 0) in vec3 aPosition;
layout(location = 4) in mat4 aModel;

uniform mat4 uLightMatrix;

out vec3 vLocalPosition;

void main()
{
    vLocalPosition = aPosition * vec3(length(aModel[0].xyz), length(aModel[1].xyz), length(aModel[2].xyz));
    gl_Position = uLightMatrix * aModel * vec4(aPosition, 1.0);
}
