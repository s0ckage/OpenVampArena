#version 450

layout(set = 0, binding = 0) uniform sampler2D texture0;

layout(location = 0) in vec2 frag_tex_coord;

layout(location = 0) out vec4 out_color;

//layout(constant_id = 0) const float gamma = 1.0;
//layout(constant_id = 1) const float obScale = 2.0;
//layout(constant_id = 2) const float greyscale = 0.0;
layout(constant_id = 3) const float threshold = 0.6;
//layout(constant_id = 4) const float factor = 0.5;
layout(constant_id = 5) const int extract_mode = 0;
layout(constant_id = 6) const int base_modulate = 0;

//const vec3 sRGB = { 0.2126, 0.7152, 0.0722 };

void main() {
	vec3 base = texture(texture0, frag_tex_coord).rgb;
	const vec3 luma = vec3(0.2126, 0.7152, 0.0722);
	float luminance = dot(base, luma);
	float level = extract_mode == 1 ? dot(base, vec3(1.0 / 3.0)) :
		(extract_mode == 2 ? luminance : max(base.r, max(base.g, base.b)));
	// A soft threshold keeps saturated emitters colored while preventing
	// a small bright change from turning the whole halo on at once.
	float knee = max(0.025, threshold * 0.22);
	float soft = clamp(level - threshold + knee, 0.0, 2.0 * knee);
	float excess = max(level - threshold, soft * soft / (4.0 * knee));
	float emitter = smoothstep(max(0.0, threshold - knee), threshold + knee * 0.55, level);
	// Let near-white diffuse surfaces cross the knee without a full halo.
	// Peak extraction can miss a coloured strip just below the knee.
	// Give saturated emitters headroom only for sub-white thresholds.
	float chroma = level - min(base.r, min(base.g, base.b));
	float vivid = extract_mode == 0 ? smoothstep(.16, .48, chroma)
		* (1.0 - smoothstep(.86, 1.0, threshold)) : 0.0;
	float glow = min(1.0, (.28 + .59 * vivid) * emitter + 1.3 * excess / max(level, 0.001));
	if (base_modulate == 1)
		base *= base;
	else if (base_modulate != 0)
		base *= luminance;
	float peak = max(base.r, max(base.g, base.b));
	out_color = vec4(base * (glow / (1.0 + 0.38 * max(0.0, peak - 1.0))), glow);
}
