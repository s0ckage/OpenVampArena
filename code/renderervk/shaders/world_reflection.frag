#version 450
#extension GL_GOOGLE_include_directive : require
#include "material_brdf.glsl"

layout(set = 0, binding = 0) uniform UBO {
	vec4 eyePos;
	vec4 probeOriginRadius;
	vec4 reserved0;
	vec4 reserved1;
	vec4 fogDistanceVector;
	vec4 fogDepthVector;
	vec4 fogEyeT;
	vec4 fogColor;
};
layout(set = 1, binding = 0) uniform sampler2D baseTexture;
layout(set = 2, binding = 0) uniform sampler2D pbrTexture;
layout(set = 3, binding = 0) uniform sampler2D reflectionProbe;
#ifdef USE_FOG
layout(set = 4, binding = 0) uniform sampler2D fogTexture;
layout(location = 4) in vec2 fogUV;
#endif
#ifdef USE_WORLD_PROBE_NORMAL
#ifdef USE_FOG
layout(set = 6, binding = 0) uniform sampler2D normalMap;
#else
layout(set = 4, binding = 0) uniform sampler2D normalMap;
#endif
#endif
#ifdef USE_WORLD_PROBE_SPECULAR
layout(set = 5, binding = 0) uniform sampler2D worldSpecularMap;
#endif
#ifdef USE_WORLD_PROBE_PARALLAX
layout(set = 7, binding = 0) uniform sampler2D worldHeightNormalMap;
#endif
layout(location = 1) centroid in vec2 materialUV;
#ifdef OVA_SSR_PROBE_MSAA
layout(location = 7) sample in vec3 materialPosition;
#else
layout(location = 7) in vec3 materialPosition;
#endif
layout(location = 8) in vec3 materialNormal;
layout(location = 0) out vec4 fragmentColor;
#ifdef OVA_SSR_PROBE
layout(location = 1) out uvec4 probeContribution;
#endif

#if defined(USE_WORLD_PROBE_NORMAL) || defined(USE_WORLD_PROBE_PARALLAX)
bool WorldProbeTangentBasis(vec3 normal, vec2 dx, vec2 dy, out mat3 basis) {
	vec3 px = dFdx(materialPosition), py = dFdy(materialPosition);
	float determinant = dx.x * dy.y - dx.y * dy.x;
	vec3 tangent = px * dy.y - py * dx.y;
	tangent -= normal * dot(normal, tangent);
	if (abs(determinant) < 1e-10 || dot(tangent, tangent) < 1e-12)
		return false;
	tangent = normalize(tangent) * sign(determinant);
	vec3 orthogonal = cross(normal, tangent);
	float orientation = dot(orthogonal, py * dx.x - px * dy.x) * determinant;
	if (abs(orientation) < 1e-12)
		return false;
	basis = mat3(tangent, orthogonal * sign(orientation), normal);
	return true;
}
#endif

#ifdef USE_WORLD_PROBE_PARALLAX
vec2 MaterialParallaxUV(vec2 uv, vec2 dx, vec2 dy, vec3 eye) {
	if (eyePos.w <= 0.0)
		return uv;
	const int layers = 12;
	const float stepDepth = 1.0 / float(layers);
	float grazingFade = smoothstep(0.08, 0.28, eye.z);
	vec2 stepUV = -eye.xy * (eyePos.w * grazingFade * stepDepth / max(eye.z, 0.28));
	float depth = 1.0 - textureGrad(worldHeightNormalMap, uv, dx, dy).a;
	if (depth <= 0.0 || grazingFade <= 0.0)
		return uv;

	vec2 previousUV = uv;
	float previousGap = depth;
	for (int i = 1; i <= layers; ++i) {
		uv += stepUV;
		float gap = 1.0 - textureGrad(worldHeightNormalMap, uv, dx, dy).a - float(i) * stepDepth;
		if (gap <= 0.0)
			return mix(previousUV, uv, previousGap / max(previousGap - gap, 1e-6));
		previousUV = uv;
		previousGap = gap;
	}
	return uv;
}
vec3 WorldProbeSample(sampler2D image, vec2 uv, vec2 dx, vec2 dy) {
	return textureGrad(image, uv, dx, dy).rgb;
}
#else
vec3 WorldProbeSample(sampler2D image, vec2 uv, vec2 dx, vec2 dy) {
	return texture(image, uv).rgb;
}
#endif

void main() {
	vec3 normal = normalize(materialNormal);
	vec2 uv = materialUV;
	vec2 dx = vec2(0.0), dy = vec2(0.0);
#if defined(USE_WORLD_PROBE_NORMAL) || defined(USE_WORLD_PROBE_PARALLAX)
	dx = dFdx(uv);
	dy = dFdy(uv);
	mat3 tangentToWorld;
	if (WorldProbeTangentBasis(normal, dx, dy, tangentToWorld)) {
#ifdef USE_WORLD_PROBE_PARALLAX
		vec3 eyeDirection = eyePos.xyz - materialPosition;
		eyeDirection *= inversesqrt(max(dot(eyeDirection, eyeDirection), 1e-12));
		uv = MaterialParallaxUV(uv, dx, dy, eyeDirection * tangentToWorld);
#endif
#ifdef USE_WORLD_PROBE_NORMAL
		vec3 detail = textureGrad(normalMap, uv, dx, dy).rgb * 2.0 - 1.0;
		normal = normalize(tangentToWorld * detail);
#endif
	}
#endif
#ifdef USE_MODEL
	vec3 axis2 = vec3(eyePos.w, reserved0.w, reserved1.w);
	mat3 modelToWorld = mat3(reserved0.xyz, reserved1.xyz, axis2);
	vec3 position = modelToWorld * materialPosition;
	vec3 cofactor2 = cross(reserved0.xyz, reserved1.xyz);
	float determinant = dot(cofactor2, axis2);
	if (abs(determinant) < 1e-8)
		discard;
	mat3 cofactors = mat3(cross(reserved1.xyz, axis2), cross(axis2, reserved0.xyz), cofactor2);
	normal = normalize(cofactors * normal) * sign(determinant);
	vec3 eye = normalize(eyePos.xyz - position);
	vec3 reflection = reflect(-eye, normal);
	vec3 originOffset = position - probeOriginRadius.xyz;
#else
	vec3 eye = normalize(eyePos.xyz - materialPosition);
	vec3 reflection = reflect(-eye, normal);
	vec3 originOffset = materialPosition - probeOriginRadius.xyz;
#endif
	float radius = probeOriginRadius.w;
	float projection = dot(originOffset, reflection);
	float discriminant = projection * projection + radius * radius - dot(originOffset, originOffset);
	float travel = max(-projection + sqrt(max(discriminant, 0.0)), 0.0);
	vec2 probeUV = MaterialOctahedralUV(originOffset + reflection * travel);
	float influence = 1.0 - smoothstep(radius * 0.75, radius, length(originOffset));

	vec2 material = WorldProbeSample(pbrTexture, uv, dx, dy).rg;
	float roughness = 1.0 - material.r;
	vec3 base = WorldProbeSample(baseTexture, uv, dx, dy);
	float reflectivity = 0.04;
#ifdef USE_WORLD_PROBE_SPECULAR
	vec3 authoredSpecular = WorldProbeSample(worldSpecularMap, uv, dx, dy);
	reflectivity = MaterialDielectricF0(authoredSpecular);
#endif
	vec3 f0 = MaterialF0(MaterialAlbedoLinear(base), reflectivity, material.g);
	vec3 fresnel = MaterialFresnel(f0, dot(normal, eye));
	float maxLod = float(max(textureQueryLevels(reflectionProbe) - 1, 0));
	vec3 probe = textureLod(reflectionProbe, probeUV, roughness * maxLod).rgb;
	vec3 specular = MaterialIndirectSpecular(probe, fresnel) * influence;
#ifdef USE_FOG
	specular *= 1.0 - texture(fogTexture, fogUV).a;
#endif
	fragmentColor = vec4(specular, 0.0);
#ifdef OVA_SSR_PROBE
	// Keep the probe's weighted scene contribution and its depth stamp
	// independent of the material. Foreground geometry can cover the probe.
	uint depth = floatBitsToUint(gl_FragCoord.z) >> 8u;
	uint color = packUnorm4x8(vec4(sqrt(clamp(specular, 0.0, 1.0)), 0.0));
	probeContribution = uvec4(0u, color, depth, 0u);
#endif
}
