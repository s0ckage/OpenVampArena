#version 450
#extension GL_GOOGLE_include_directive : require
#include "material_brdf.glsl"

layout(set = 0, binding = 0) uniform Receiver {
	vec4 profile;
#if defined(USE_PARALLAX) || defined(USE_NORMAL)
	vec4 lightPos;
	vec4 viewRight;
	vec4 viewUp;
	vec4 viewForward;
#endif
};
layout(set = 1, binding = 0) uniform sampler2D worldPbrMap;
layout(set = 2, binding = 0) uniform sampler2D worldSpecularMap;
layout(set = 3, binding = 0) uniform sampler2D baseTexture;
layout(location = 1) in vec2 frag_tex_coord0;
layout(location = 1) out uvec4 material;

#if defined(USE_PARALLAX) || defined(USE_NORMAL)
layout(set = 4, binding = 0) uniform sampler2D normal_map;
layout(location = 7) in vec3 material_position;
layout(location = 8) in vec3 material_normal;

vec3 safeNormalize(vec3 v) {
	return v * inversesqrt(max(dot(v, v), 1e-12));
}
#endif

#ifdef USE_PARALLAX
// Match the Vulkan material color pass, including its gradient and crossing refinement.
vec2 MaterialParallaxUV(vec2 uv, vec2 dx, vec2 dy, vec3 eye) {
	const int layers = 12;
	const float stepDepth = 1.0 / float(layers);
	float grazingFade = smoothstep(0.08, 0.28, eye.z);
	vec2 stepUV = -eye.xy * (lightPos.w * grazingFade * stepDepth / max(eye.z, 0.28));
	float depth = 1.0 - textureGrad(normal_map, uv, dx, dy).a;
	if (depth <= 0.0 || grazingFade <= 0.0)
		return uv;

	vec2 previousUV = uv;
	float previousGap = depth;
	for (int i = 1; i <= layers; ++i) {
		uv += stepUV;
		float gap = 1.0 - textureGrad(normal_map, uv, dx, dy).a - float(i) * stepDepth;
		if (gap <= 0.0)
			return mix(previousUV, uv, previousGap / max(previousGap - gap, 1e-6));
		previousUV = uv;
		previousGap = gap;
	}
	return uv;
}
#endif

void main() {
	vec3 values = profile.rgb;
	int maps = int(profile.w);
	uint encodedNormal = 0u;
#if defined(USE_PARALLAX) || defined(USE_NORMAL)
	vec2 uv = frag_tex_coord0;
	vec2 dx = dFdx(uv), dy = dFdy(uv);
	vec3 positionDx = dFdx(material_position), positionDy = dFdy(material_position);
	vec3 normal = safeNormalize(material_normal);
	float determinant = dx.x * dy.y - dx.y * dy.x;
	vec3 tangent = positionDx * dy.y - positionDy * dx.y;
	tangent -= normal * dot(normal, tangent);
	if (abs(determinant) > 1e-12 && dot(tangent, tangent) > 1e-12) {
		tangent = safeNormalize(tangent) * sign(determinant);
		vec3 crossTangent = cross(normal, tangent);
		vec3 bitangent = positionDy * dx.x - positionDx * dy.x;
		bitangent = crossTangent * sign(dot(crossTangent, bitangent) * determinant);
		mat3 tangentToWorld = mat3(tangent, bitangent, normal);
#ifdef USE_PARALLAX
		if (lightPos.w > 0.0) {
			vec3 eye = safeNormalize(lightPos.xyz - material_position);
			uv = MaterialParallaxUV(uv, dx, dy, eye * tangentToWorld);
		}
#endif
		if ((maps & 8) != 0) {
			vec3 detail = textureGrad(normal_map, uv, dx, dy).rgb * 2.0 - 1.0;
			vec3 surfaceNormal = safeNormalize(tangentToWorld * detail);
			vec3 viewNormal = vec3(dot(surfaceNormal, viewRight.xyz),
				dot(surfaceNormal, viewUp.xyz), dot(surfaceNormal, viewForward.xyz));
			encodedNormal = 0x80000000u |
				packUnorm4x8(vec4(MaterialOctahedralUV(viewNormal), 0.0, 0.0));
		}
	}
#endif
	if ((maps & 1) != 0) {
#ifdef USE_PARALLAX
		vec2 authored = textureGrad(worldPbrMap, uv, dx, dy).rg;
#else
		vec2 authored = texture(worldPbrMap, frag_tex_coord0).rg;
#endif
		values = vec3(1.0 - authored.r, 0.04, authored.g);
	}
	if ((maps & 2) != 0) {
#ifdef USE_PARALLAX
		vec3 specular = textureGrad(worldSpecularMap, uv, dx, dy).rgb;
#else
		vec3 specular = texture(worldSpecularMap, frag_tex_coord0).rgb;
#endif
		values.y = MaterialDielectricF0(specular);
	}
	values = clamp(values, vec3(0), vec3(1));
	uint roughness = 1u + uint(round(62.0 * values.x));
	// G carries the normal in the two-lane attachment. When a probe uses
	// G and B, the pipeline selects A with the color write mask.
	material = uvec4(roughness, encodedNormal, 0u, encodedNormal);
	if ((maps & 4) != 0)
		material.r |= 0x80000000u;
	if ((maps & 3) == 0 && values.z == 0.0) {
		// Keep the original five-bit response for stock dielectric profiles.
		material.r |= uint(round(31.0 * sqrt(values.y))) << 6;
		return;
	}
	vec3 linearAlbedo = vec3(0.0);
	if (values.z > 0.0) {
#ifdef USE_PARALLAX
		linearAlbedo = MaterialAlbedoLinear(textureGrad(baseTexture, uv, dx, dy).rgb);
#else
		linearAlbedo = MaterialAlbedoLinear(texture(baseTexture, frag_tex_coord0).rgb);
#endif
	}
	vec3 f0 = MaterialF0(linearAlbedo, values.y, values.z);
	material.r |= 0x40000000u | (packUnorm4x8(vec4(sqrt(f0), 0.0)) << 6);
}
