uniform sampler2D u_DiffuseMap;

uniform int       u_AlphaTest;

#if defined(USE_FLARE_VISIBILITY)
uniform sampler2D u_ScreenImageMap;
uniform vec4 u_ViewInfo;
#endif

#if defined(USE_SSAO)
uniform sampler2D u_SsaoMap;
uniform vec2      u_SsaoUvScale;
#endif

varying vec2      var_DiffuseTex;

varying vec4      var_Color;


#ifdef USE_SSR_MATERIAL_OUTPUT
uniform vec4 u_SsrReceiver;
out vec4 out_SsrMaterial;
#ifdef USE_SSR_PROBE_OUTPUT
out vec4 out_SsrProbe;
#endif
#ifdef USE_SSR_NORMAL_OUTPUT
out vec2 out_SsrNormal;
#endif
#endif

void main()
{
	#if defined(USE_FLARE_VISIBILITY)
	float flareFade = texture2D(u_ScreenImageMap, vec2(u_ViewInfo.x, 0.5)).r;
	if (flareFade <= 0.0) discard;
	#endif
	vec4 color  = texture2D(u_DiffuseMap, var_DiffuseTex);

	float alpha = color.a * var_Color.a;
	if (u_AlphaTest == 1)
	{
		if (alpha == 0.0)
			discard;
	}
	else if (u_AlphaTest == 2)
	{
		if (alpha >= 0.5)
			discard;
	}
	else if (u_AlphaTest == 3)
	{
		if (alpha < 0.5)
			discard;
	}
	
	gl_FragColor.rgb = color.rgb * var_Color.rgb;
#if defined(USE_SSAO)
	if (u_SsaoUvScale.x > 0.0)
		gl_FragColor.rgb *= texture2D(u_SsaoMap, gl_FragCoord.xy * u_SsaoUvScale).r;
#endif
	#if defined(USE_FLARE_VISIBILITY)
	gl_FragColor.rgb *= flareFade;
#endif
	gl_FragColor.a = alpha;
#ifdef USE_SSR_MATERIAL_OUTPUT
	float eyeDepth = 1.0 / gl_FragCoord.w;
	out_SsrMaterial = vec4(u_SsrReceiver.x, eyeDepth, u_SsrReceiver.y, 0.0);
#ifdef USE_SSR_NORMAL_OUTPUT
	out_SsrNormal = vec2(0.0);
#endif
#ifdef USE_SSR_PROBE_OUTPUT
	if (u_SsrReceiver.w >= 1.0) {
		vec3 f0 = mix(vec3(u_SsrReceiver.y), color.rgb * color.rgb, u_SsrReceiver.z);
		out_SsrMaterial = vec4(f0, eyeDepth);
	}
	out_SsrProbe = u_SsrReceiver.w == 1.0 ? vec4(u_SsrReceiver.x, 0.0, 0.0, 0.0)
		: vec4(0.0, 0.0, 0.0, u_SsrReceiver.x * 0.0625);
#endif
#endif
}
