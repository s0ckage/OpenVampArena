#version 450

#ifdef OVA_PLAYER_VELOCITY_MSAA
layout(location = 0) sample in vec3 staticClip;
layout(location = 1) sample in vec3 modelClip;
#else
layout(location = 0) in vec3 staticClip;
layout(location = 1) in vec3 modelClip;
#endif
layout(location = 0) out vec2 velocity;

void main() {
    // Store only the model's additional motion. The scene pass already
    // reconstructs the displacement caused by the camera.
    if (min(staticClip.z, modelClip.z) <= 0.001) {
        velocity = vec2(0.0);
        return;
    }

    vec2 staticNdc = staticClip.xy / staticClip.z;
    vec2 modelNdc = modelClip.xy / modelClip.z;
    // Vulkan uses a positive viewport height in this pass.
    velocity = clamp((modelNdc - staticNdc) * 0.5, vec2(-1.0), vec2(1.0));
}
