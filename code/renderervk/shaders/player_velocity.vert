#version 450

layout(push_constant) uniform Transform {
    mat4 currentMvp;
};

layout(set = 0, binding = 0) uniform MotionTransforms {
    mat4 previousStaticMvp;
    mat4 previousModelMvp;
};

layout(location = 0) in vec3 position;
layout(location = 0) out vec3 staticClip;
layout(location = 1) out vec3 modelClip;

out gl_PerVertex {
    vec4 gl_Position;
};

void main() {
    vec4 local = vec4(position, 1.0);
    gl_Position = currentMvp * local;
    staticClip = (previousStaticMvp * local).xyw;
    modelClip = (previousModelMvp * local).xyw;
}
