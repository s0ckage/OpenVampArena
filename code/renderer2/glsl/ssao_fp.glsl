uniform sampler2D u_ScreenDepthMap;
uniform vec4 u_Color; // Strength, inverse full-resolution depth dimensions
uniform vec4 u_ViewInfo; // zfar/znear, zfar, tan(fovX/2), tan(fovY/2)
varying vec2 var_ScreenTex;

float eyeDepth(vec2 uv)
{
	return u_ViewInfo.y / mix(u_ViewInfo.x, 1.0, texture2D(u_ScreenDepthMap, uv).r);
}

vec3 eyePosition(vec2 uv, float depth)
{
	return vec3((2.0 * uv - 1.0) * u_ViewInfo.zw * depth, depth);
}

vec3 surfaceTangent(vec3 center, vec2 stepUV)
{
	vec2 a = var_ScreenTex - stepUV;
	vec2 b = var_ScreenTex + stepUV;
	float da = eyeDepth(a);
	float db = eyeDepth(b);
	return abs(da - center.z) < abs(db - center.z)
		? center - eyePosition(a, da) : eyePosition(b, db) - center;
}

float occlusionTap(vec3 position, vec3 normal, vec2 uv)
{
	const float radius = 32.0;
	float sampledDepth = eyeDepth(uv);
	vec3 delta = eyePosition(uv, sampledDepth) - position;
	float distanceSquared = dot(delta, delta);
	float separation = max(dot(normal, delta) - 1.25, 0.0);
	float falloff = max(1.0 - distanceSquared / (radius * radius), 0.0);
	return separation * separation / (distanceSquared + 125.44) * falloff * falloff *
		(1.0 - smoothstep(8.0, 23.0, separation)) *
		smoothstep(32.0, 55.0, sampledDepth);
}

void main()
{
	float depth = eyeDepth(var_ScreenTex);
	float depthWeight = smoothstep(32.0, 96.0, depth) * (1.0 - smoothstep(560.0, 1400.0, depth));
	float mask = 1.0;
	if (depthWeight > 0.0)
	{
		vec3 center = eyePosition(var_ScreenTex, depth);
		vec2 stepUV = 2.0 * u_Color.yz;
		vec3 tangentX = surfaceTangent(center, vec2(stepUV.x, 0.0));
		vec3 tangentY = surfaceTangent(center, vec2(0.0, stepUV.y));
		vec3 plane = cross(tangentX, tangentY);
		float areaSquared = dot(plane, plane);
		if (areaSquared > 1e-9)
		{
			vec3 normal = plane * (dot(plane, center) <= 0.0 ? 1.0 : -1.0) * inversesqrt(areaSquared);
			float continuous = 1.0 - smoothstep(8.0, 24.0, max(abs(tangentX.z), abs(tangentY.z)));
			vec2 span = min(16.0 / (u_ViewInfo.zw * depth), 20.0 * u_Color.yz);
			float sum = occlusionTap(center, normal, var_ScreenTex + span * vec2(0.73, 0.17))
				+ occlusionTap(center, normal, var_ScreenTex + span * vec2(-0.58, -0.32))
				+ occlusionTap(center, normal, var_ScreenTex + span * vec2(0.22, -0.68))
				+ occlusionTap(center, normal, var_ScreenTex + span * vec2(-0.13, 0.60));
			mask -= 0.27 * sum / (0.24 + sum) * depthWeight * continuous * u_Color.x;
		}
	}
	gl_FragColor = vec4(vec3(mask), 1.0);
}
