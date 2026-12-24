#version 450

layout(set = 0, binding = 0) uniform sampler2D texture0;

layout(push_constant) uniform PostEffects {
	int grade;
	int sharpen;
	int toneMap;
	int cinemaStrength;
} effects;

layout(location = 0) in vec2 frag_tex_coord;

layout(location = 0) out vec4 out_color;

layout(constant_id = 0) const float gamma = 1.0;
layout(constant_id = 1) const float obScale = 2.0;
layout(constant_id = 2) const float greyscale = 0.0;
//
layout(constant_id = 7) const int ditherMode = 0; // 0 - disabled, 1 - ordered
layout(constant_id = 8) const int depth_r = 255;
layout(constant_id = 9) const int depth_g = 255;
layout(constant_id = 10) const int depth_b = 255;
layout(constant_id = 11) const float sceneContrast = 1.0;

const vec3 sRGB = { 0.2126, 0.7152, 0.0722 };

const int bayerSize = 8;
const float bayerMatrix[bayerSize * bayerSize] = {
	0,  32, 8,  40, 2,  34, 10, 42,
	48, 16, 56, 24, 50, 18, 58, 26,
	12, 44, 4,  36, 14, 46, 6,  38,
	60, 28, 52, 20, 62, 30, 54, 22,
	3,  35, 11, 43, 1,  33, 9,  41,
	51, 19, 59, 27, 49, 17, 57, 25,
	15, 47, 7,  39, 13, 45, 5,  37,
	63, 31, 55, 23, 61, 29, 53, 21
};

float threshold() {
	ivec2 coordDenormalized = ivec2(gl_FragCoord.xy);
	ivec2 bayerCoord = coordDenormalized % bayerSize;
	float bayerSample = bayerMatrix[bayerCoord.x + bayerCoord.y * bayerSize];
	float threshold = (bayerSample + 0.5) / float(bayerSize * bayerSize);
	return threshold;
}

vec3 dither(vec3 color) {
	ivec3 depth = ivec3(depth_r, depth_g, depth_b);
	vec3 cDenormalized = color * depth;
	vec3 cLow = floor(cDenormalized);
	vec3 cFractional = cDenormalized - cLow;
	vec3 cDithered = cLow + step(threshold(), cFractional);
	return cDithered / depth;
}

// Use the same contrast-limited cross filter as the GL2 scene pass.
vec3 adaptiveSharpen(vec3 center) {
	vec3 north = textureOffset(texture0, frag_tex_coord, ivec2(0, -1)).rgb;
	vec3 south = textureOffset(texture0, frag_tex_coord, ivec2(0, 1)).rgb;
	vec3 east = textureOffset(texture0, frag_tex_coord, ivec2(1, 0)).rgb;
	vec3 west = textureOffset(texture0, frag_tex_coord, ivec2(-1, 0)).rgb;
	vec3 minimum = min(center, min(min(north, south), min(east, west)));
	vec3 maximum = max(center, max(max(north, south), max(east, west)));
	float peak = dot(maximum, sRGB);
	float contrast = (peak - dot(minimum, sRGB)) / (peak + 0.12);
	float strength = 0.28 * (1.0 - smoothstep(0.2, 0.7, contrast));
	vec3 average = (north + south + east + west) * 0.25;
	return clamp(center + (center - average) * strength * (float(effects.sharpen) * 0.01), minimum, maximum);
}

// Compress chroma where it dominates the image while retaining luma.
vec3 filmChroma(vec3 color, float luminance, float amount) {
    float peak = max(color.r,max(color.g,color.b));
    float low = min(color.r,min(color.g,color.b));
    float vivid = smoothstep(0.12,0.52,peak-low);
    float light = smoothstep(0.06,0.32,peak);
    return mix(color,vec3(luminance),amount*vivid*light);
}
vec3 cinemaGrade(vec3 color, float strength) {
	float y = dot(color, sRGB);
	float tone = clamp(y, 0.0, 1.0);
	float shadows = (1.0 - smoothstep(0.12, 0.50, tone)) * smoothstep(0.015, 0.14, tone);
	float warmth = smoothstep(0.22, 0.68, tone) * (1.0 - smoothstep(0.76, 1.05, tone));
	// Keep stone and metal neutral. Restore low-chroma midtones and
    // compress the shoulder by luminance to avoid clipping individual hues.
    vec3 graded = filmChroma(color,y,0.24);
    // Retain the depth of older baked lightmaps under high map overbright.
    // Saturation tapers off before bright plaster starts turning orange.
    graded = mix(vec3(y),graded,1.0 + 0.075 * warmth);
    graded *= 1.0 - 0.105 * smoothstep(0.06, 0.40, tone);
    graded *= vec3(1.0 - 0.065 * shadows + 0.032 * warmth, 1.0 + 0.016 * warmth,
                   1.0 + 0.085 * shadows - 0.060 * warmth);
    graded += vec3(0.23 * tone * (tone - 0.43) * (1.0 - tone));
    float excess = max(0.0,y - 0.72);
    graded *= (0.72 + excess / (1.0 + 1.5 * excess)) / max(0.72,y);
    return mix(color, max(graded, 0.0), strength);
}

// Grade the scene before display encoding. Keep a single white point:
// hue comes from the surface and the light, including in the shadows.
vec3 technicolorGrade(vec3 color, float strength) {
    float y = dot(color, sRGB);
    float pivot = smoothstep(.035, .37, y);
    float curve = .83 + .24 * pivot;
    // Fade back to unity towards emissive peaks, never invert the HDR slope.
    curve = mix(curve, 1., smoothstep(.38, .96, y));
    // Mild adaptation to warm baked light, weighted away from emitters.
    float adapt = smoothstep(.01,.08,y) * (1. - smoothstep(.24,.68,y));
    vec3 balance = vec3(1.) + vec3(-.036,.003,.063) * adapt;
    return mix(color, filmChroma(color, y, .36) * balance * curve, strength);
}

void main() {
	vec3 base = max(texture(texture0, frag_tex_coord).rgb, vec3(0.0));
	if ( effects.sharpen != 0 ) {
		base = adaptiveSharpen(base);
	}
	if ( effects.grade == 4 ) {
		base = technicolorGrade(base, float(effects.cinemaStrength) * 0.01);
	} else if ( effects.grade == 3 ) {
		base = cinemaGrade(base, float(effects.cinemaStrength) * 0.01);
	} else if ( effects.grade != 0 ) {
		float direction = effects.grade == 1 ? 1.0 : -1.0;
		float tint = direction * 0.13 / (1.0 + dot(base, sRGB));
		base *= vec3(1.0 + tint, 1.0, 1.0 - tint);
	}

	if ( greyscale == 1 )
	{
		base = vec3(dot(base, sRGB));
	}
	else if ( greyscale != 0 )
	{
		vec3 luma = vec3(dot(base, sRGB));
		base = mix(base, luma, greyscale);
	}

    // Fold the renderer's post-gamma overbright into exposure for Cinema.
    // One continuous shoulder in scene space, before the display transfer.
    bool film = effects.grade == 4 && effects.toneMap != 0 && effects.cinemaStrength > 0;
    if (film) {
        vec3 scene = max(base, vec3(0.)) * pow(obScale, 1. / max(gamma, .01));
        float peak = max(scene.r, max(scene.g, scene.b));
        // Reserve a little more headroom for baked highlights in Cinema.
        float excess = max(peak - .47, 0.);
        scene *= (.47 + excess / (1. + excess / .48)) / max(.47, peak);
        out_color = vec4(pow(scene, vec3(gamma)), 1.);
    }
    else if ( gamma != 1.0 )
	{
		out_color = vec4(pow(max(base, vec3(0.0)), vec3(gamma)) * obScale, 1);
	}
	else
	{
		out_color = vec4(base * obScale, 1);
	}

	if ( effects.toneMap != 0 && !film ) {
		const float knee = 0.72;
		const float shoulder = 1.0 - knee;
		float peak = max(out_color.r, max(out_color.g, out_color.b));
		if ( peak > knee ) {
			float compressedPeak = 1.0 - shoulder * shoulder / (peak - knee + shoulder);
			out_color.rgb *= compressedPeak / peak;
		}
	}

	if (sceneContrast != 1.0) out_color.rgb = mix(vec3(0.5),out_color.rgb,sceneContrast);
	if ( ditherMode == 1 ) {
		out_color.rgb = dither(out_color.rgb);
	}
}
