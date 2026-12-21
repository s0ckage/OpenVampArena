#version 450
#extension GL_ARB_shader_stencil_export : require

layout(set = 1, binding = 0) uniform sampler2D worldPbrMap;
layout(location = 1) in vec2 frag_tex_coord0;

void main() {
	float roughness = 1.0 - texture(worldPbrMap, frag_tex_coord0).r;
	// Zero is reserved for surfaces with no authored receiver data.
	gl_FragStencilRefARB = 1 + int(round(62.0 * roughness));
}
