uniform sampler2D u_TextureMap;

uniform vec4      u_Color;

uniform vec2      u_InvTexRes;
varying vec2      var_TexCoords;

#ifdef USE_OVA_POST_EFFECTS
uniform sampler2D u_ScreenDepthMap;
uniform sampler2D u_SsrMaterialMap;
uniform sampler2D u_SsrProbeMap;
uniform sampler2D u_SsrNormalMap;
uniform sampler2D u_SsaoMap;
uniform vec4 u_EnableTextures; // Material (2 = MSAA), receiver SSAO, spectral data, normal data.
uniform vec4 u_ViewInfo; // near clip, far clip, depth haze, reflection strength
uniform vec3 u_HazeSettings; // start, reference end, extinction multiplier
uniform vec3 u_DofSettings; // focal distance, soft onset and optical amplitude
uniform sampler2D u_PlayerVelocityMap;
uniform vec4 u_PostEffects; // depth of field, motion blur, sharpening, tint direction

float linearEyeDepth(float depth)
{
	float nearPlane = u_ViewInfo.x;
	float farPlane = u_ViewInfo.y;
	return nearPlane * farPlane / mix(farPlane, nearPlane, depth);
}

float eyeDepth(vec2 uv)
{
	return linearEyeDepth(texture2D(u_ScreenDepthMap, uv).r);
}

vec2 sampleUV(vec2 offset)
{
	vec2 halfPixel = u_InvTexRes * 0.5;
	return clamp(var_TexCoords + offset, u_Color.xy + halfPixel, u_Color.zw - halfPixel);
}

float surfaceWeight(vec2 uv, float centerDepth)
{
	float sampleDepth = eyeDepth(uv);
	float depthDelta = abs(sampleDepth - centerDepth) / max(sampleDepth, centerDepth);
	// Reject both sides of depth steps, matching Vulkan and avoiding sky halos.
	return 1.0 - smoothstep(0.05, 0.24, depthDelta);
}

void accumulate(vec2 offset, float centerDepth, inout vec4 sum, inout float weight)
{
	vec2 uv = sampleUV(offset);
	float strength = surfaceWeight(uv, centerDepth);
	sum += texture2D(u_TextureMap, uv) * strength;
	weight += strength;
}

void accumulateFocus(vec2 scale, vec2 direction, vec2 radial, float fringe, float depth, float focusDistance, float aperture,
	inout vec4 sum, inout vec3 focusWeights, inout float weight)
{
	vec2 uv = sampleUV(scale * direction);
	float packedDepth = texture2D(u_ScreenDepthMap, uv).r;
	if (packedDepth == 1.0)
		return;
	float sampleDepth = linearEyeDepth(packedDepth);
	if (sampleDepth <= focusDistance)
		return;
	float separation = (sampleDepth - depth) / max(sampleDepth, depth);
	float focusEnd = focusDistance + max(8.0, focusDistance * 0.05);
	float surface = smoothstep(focusDistance, focusEnd, sampleDepth) *
		(1.0 - smoothstep(0.015, 0.11, -separation)) *
		(1.0 - smoothstep(0.065, 0.26, separation));
	surface *= aperture;
	float dispersion = fringe * dot(direction, radial) * 1.4;
	vec3 wavelength = surface * (1.0 + dispersion * vec3(0.78, -0.82, 1.0));
	vec4 sampleColor = texture2D(u_TextureMap, uv);
	sum += sampleColor * vec4(wavelength, surface);
	focusWeights += wavelength;
	weight += surface;
}

uniform mat4 u_ModelMatrix;
uniform vec3 u_ViewOrigin; // projection scales and shutter fraction
uniform vec3 u_LocalViewOrigin; // world up in the depth reconstruction basis

vec3 eyePosition(vec2 uv, float depth)
{
	vec2 screen = (uv - u_Color.xy) / (u_Color.zw - u_Color.xy) * 2.0 - 1.0;
	return vec3(screen / u_ViewOrigin.xy * depth, depth);
}

vec2 projectedUV(vec3 point)
{
	vec2 screen = point.xy * u_ViewOrigin.xy / point.z;
	return mix(u_Color.xy, u_Color.zw, screen * 0.5 + 0.5);
}

// Match the highlight roll-off in the Vulkan SSR composite.
float reflectionSourceWeight(float peak, float chroma)
{
	float hot = smoothstep(0.76, 1.16, peak);
	float vivid = smoothstep(0.24, 0.62, chroma) * smoothstep(0.46, 0.86, peak);
	return 1.0 - max(0.65 * hot, 0.68 * vivid);
}

vec3 floorReflection(vec3 base, float depth)
{
	vec2 pixel = u_InvTexRes;
	vec2 innerMin = u_Color.xy + 1.5 * pixel;
	vec2 innerMax = u_Color.zw - 1.5 * pixel;
	vec2 uv = var_TexCoords;
	float worldLimit = min(1400.0, u_ViewInfo.y * 0.85);
	if (depth < 24.0 || depth > worldLimit ||
		any(lessThan(uv, innerMin)) || any(greaterThan(uv, innerMax)))
		return base;

	vec2 dx = vec2(pixel.x, 0.0), dy = vec2(0.0, pixel.y);
	float left = eyeDepth(uv - dx), right = eyeDepth(uv + dx);
	float down = eyeDepth(uv - dy), up = eyeDepth(uv + dy);
	float discontinuity = max(abs(left + right - 2.0 * depth), abs(down + up - 2.0 * depth));
	float continuity = 1.0 - smoothstep(max(2.0, depth * 0.025), max(7.0, depth * 0.075), discontinuity);
	if (continuity <= 0.0)
		return base;
	vec3 start = eyePosition(uv, depth);
	vec3 horizontal = abs(left - depth) < abs(right - depth) ?
		start - eyePosition(uv - dx, left) : eyePosition(uv + dx, right) - start;
	vec3 vertical = abs(down - depth) < abs(up - depth) ?
		start - eyePosition(uv - dy, down) : eyePosition(uv + dy, up) - start;
	if (max(abs(horizontal.z), abs(vertical.z)) > max(4.0, depth * 0.09))
		return base;
	vec3 normal = cross(horizontal, vertical);
	float area = dot(normal, normal);
	if (area < 0.000001)
		return base;
	normal *= inversesqrt(area);
	vec3 incident = normalize(start);
	if (dot(normal, incident) > 0.0)
		normal = -normal;
	vec3 geometricNormal = normal;
	float floorWeight = smoothstep(0.91, 0.985, dot(normal, u_LocalViewOrigin));
	float surface = continuity * floorWeight;
	float roughness = 0.65;
	vec3 f0 = vec3(0.10);
	vec3 localProbe = vec3(0.0);
	bool spectralMaterial = false;
	if (u_EnableTextures.x > 0.0) {
		vec4 material = texture2D(u_SsrMaterialMap, uv);
		bool spectral = u_EnableTextures.z > 0.5;
		float materialDepth = spectral ? abs(material.a) : material.g;
		float depthTolerance = max(0.05, depth * 0.0015);
		if (u_EnableTextures.x > 1.5) {
			// Color resolves around the fragment center while the depth resolve can
			// select an off-center sample. Use the nearer slope on each axis to
			// bound their depth difference inside one pixel without crossing edges.
			vec2 slope = min(abs(vec2(left, down) - depth), abs(vec2(right, up) - depth));
			depthTolerance += 0.5 * (slope.x + slope.y);
		}
		if (abs(materialDepth - depth) <= depthTolerance) {
			// An unsplit local probe retains its existing indirect lobe.
			if (material.a < 0.0)
				return base;
			surface = continuity;
			if (spectral) {
				vec4 auxiliary = texture2D(u_SsrProbeMap, uv);
				f0 = clamp(material.rgb, 0.0, 1.0);
				spectralMaterial = true;
				if (u_EnableTextures.w > 0.0) {
					vec2 encoded = texture2D(u_SsrNormalMap, uv).rg;
					if (all(greaterThanEqual(encoded, vec2(0.25))) && all(lessThanEqual(encoded, vec2(0.75)))) {
						encoded = (encoded - 0.5) * 4.0;
						vec3 candidate = vec3(encoded, 1.0 - abs(encoded.x) - abs(encoded.y));
						candidate.xy += (1.0 - 2.0 * step(vec2(0.0), encoded)) * max(-candidate.z, 0.0);
						candidate = normalize(candidate);
						if (dot(candidate, geometricNormal) > 0.2 && dot(candidate, incident) < 0.0)
							normal = candidate;
					}
				}
				if (u_EnableTextures.z > 1.5) {
					// Roughness occupies [0, 1/16]. The additive probe
					// marker makes partial MSAA coverage distinguishable.
					if (auxiliary.a > 0.0625 && auxiliary.a < 1.0)
						return base;
					roughness = clamp(fract(auxiliary.a) * 16.0, 0.0, 1.0);
					if (auxiliary.a >= 1.0)
						localProbe = auxiliary.rgb;
				} else {
					roughness = clamp(auxiliary.r, 0.0, 1.0);
				}
			} else {
				roughness = clamp(material.x, 0.0, 1.0);
				f0 = vec3(clamp(material.z, 0.0, 1.0));
			}
		}
	}
	float grazing = 1.0 - clamp(-dot(normal, incident), 0.0, 1.0);
	float grazing2 = grazing * grazing;
	vec3 fresnel = mix(f0, vec3(1.0), grazing2 * grazing2 * grazing);
	float gloss = 1.0 - smoothstep(0.38, 0.59, roughness);
	float receiverWeight = surface * max(0.86 * floorWeight, 0.72 * gloss) * (1.0 + 0.10 * floorWeight) * u_ViewInfo.w *
		(1.0 - smoothstep(640.0, 1400.0, length(start)));
	if (!spectralMaterial)
		receiverWeight *= fresnel.r;
	if (receiverWeight < 0.001)
		return base;

	vec3 ray = reflect(incident, normal);

	float reach = min(896.0, depth + 224.0);
	start += geometricNormal * 1.5;
	if (ray.z < 0.0)
		reach = min(reach, (start.z - u_ViewInfo.x * 1.01) / -ray.z);
	if (reach <= 4.0)
		return base;

	// March uniformly in screen space with perspective-correct depth. World-
	// space strides skip close architecture while oversampling distant pixels.
	vec3 from = start + ray * 4.0;
	vec3 to = start + ray * reach;
	vec2 rayStart = projectedUV(from);
	vec2 raySpan = projectedUV(to) - rayStart;
	if (any(lessThan(rayStart, innerMin)) || any(greaterThan(rayStart, innerMax)))
		return base;
	vec2 pixelDirection = sign(raySpan);
	vec2 room = mix(rayStart - innerMin, innerMax - rayStart, step(vec2(0.0), pixelDirection));
	vec2 screenExtent = room / max(abs(raySpan), vec2(1e-6));
	float visible = min(1.0, min(screenExtent.x, screenExtent.y));
	raySpan *= visible;
	vec2 spanPixels = abs(raySpan / pixel);
	float sampleCount = clamp(ceil(max(spanPixels.x, spanPixels.y) / 3.0), 1.0, 24.0);
	vec2 inverseDepth = 1.0 / vec2(from.z, to.z);
	vec2 distanceOverDepth = vec2(4.0, reach) * inverseDepth;
	inverseDepth.y = mix(inverseDepth.x, inverseDepth.y, visible);
	distanceOverDepth.y = mix(distanceOverDepth.x, distanceOverDepth.y, visible);
	// Window depth is affine in reciprocal eye depth. Compare in screen
	// depth space until a hit needs a thickness measurement in world units.
	float clipSpan = u_ViewInfo.y - u_ViewInfo.x;
	vec2 windowDepth = (u_ViewInfo.y - (u_ViewInfo.x * u_ViewInfo.y) * inverseDepth) / clipSpan;
	float previous = 0.0;
	bool inFront = false;
	for (int stepIndex = 0; stepIndex <= 24; ++stepIndex) {
		float fraction = float(stepIndex) / sampleCount;
		if (fraction > 1.0)
			break;
		vec2 target = rayStart + raySpan * fraction;
		if (mix(windowDepth.x, windowDepth.y, fraction) <
			texture2D(u_ScreenDepthMap, target).r) {
			inFront = true;
			previous = fraction;
			continue;
		}
		if (!inFront)
			return base;

		// Refine the crossing in the same projected coordinate system.
		float hit = fraction;
		for (int i = 0; i < 6; ++i) {
			float middle = (previous + hit) * 0.5;
			if (mix(windowDepth.x, windowDepth.y, middle) <
				texture2D(u_ScreenDepthMap, rayStart + raySpan * middle).r)
				previous = middle;
			else
				hit = middle;
		}
		target = rayStart + raySpan * hit;
		float scene = eyeDepth(target);
		float rayDepth = 1.0 / mix(inverseDepth.x, inverseDepth.y, hit);
		float thickness = min(9.0, 1.5 + scene * 0.010);
		if (scene >= u_ViewInfo.y * 0.999 || scene < u_ViewInfo.x || abs(rayDepth - scene) >= thickness)
			return base;

        float leftDepth = eyeDepth(target - dx), rightDepth = eyeDepth(target + dx);
        float downDepth = eyeDepth(target - dy), upDepth = eyeDepth(target + dy);
        vec2 before = scene / max(vec2(leftDepth, downDepth), vec2(1.0));
        vec2 after = scene / max(vec2(rightDepth, upDepth), vec2(1.0));
        vec2 bend = abs(before + after - 2.0);
        float depthEdge = smoothstep(0.006, 0.039, max(bend.x, bend.y));
        float support = (1.0 - depthEdge) * (1.0 - depthEdge);
		float distance = mix(distanceOverDepth.x, distanceOverDepth.y, hit) * rayDepth;
		vec2 screen = (target - u_Color.xy) / (u_Color.zw - u_Color.xy);
		vec2 edge = min(screen, 1.0 - screen);
		float crossing = 1.0 - smoothstep(thickness * 0.25, thickness, abs(rayDepth - scene));
		float confidence = support * crossing * smoothstep(4.0, 21.0, distance) *
			(1.0 - smoothstep(520.0, 896.0, distance)) *
			smoothstep(0.003, 0.058, min(edge.x, edge.y));
        float weight = receiverWeight * confidence;
        if (weight < 0.001)
            return base;

		// Sample lit scene radiance before bloom. A wider lobe integrates
		// nearby samples only when their depth agrees with the hit plane.
		vec3 reflected = texture2D(u_TextureMap, target).rgb;
		float peak = max(reflected.r, max(reflected.g, reflected.b));
		float chroma = peak - min(reflected.r, min(reflected.g, reflected.b));
		float sourceWeight = reflectionSourceWeight(peak, chroma);
		float radius = roughness * roughness * mix(4.0, 9.0, smoothstep(24.0, 420.0, distance));
		if (radius > 0.55) {
			vec2 gradient = (after - before) * 0.5;
			float samples = 2.0;
			reflected *= samples;
			for (int tap = 0; tap < 4; ++tap) {
				vec2 axis = tap < 2 ? vec2(0.894, 0.447) : vec2(-0.447, 0.894);
				vec2 step = axis * radius * (mod(float(tap), 2.0) == 0.0 ? -1.0 : 1.0);
				vec2 samplePoint = target + step * pixel;
				if (any(lessThan(samplePoint, innerMin)) || any(greaterThan(samplePoint, innerMax)))
					continue;
				float residual = abs(scene / eyeDepth(samplePoint) - (1.0 + dot(gradient, step)));
				float sameSurface = 1.0 - smoothstep(0.009, 0.026, residual);
				if (sameSurface > 0.0) {
					reflected += texture2D(u_TextureMap, samplePoint).rgb * sameSurface;
					samples += sameSurface;
				}
			}
			reflected /= samples;
			peak = max(reflected.r, max(reflected.g, reflected.b));
			chroma = peak - min(reflected.r, min(reflected.g, reflected.b));
			sourceWeight = min(sourceWeight, reflectionSourceWeight(peak, chroma));
		}
		weight *= sourceWeight;
		float brightChroma = smoothstep(0.22, 0.62, chroma) * smoothstep(0.32, 0.73, peak);
		float reflectedLuma = dot(reflected, vec3(0.2126, 0.7152, 0.0722));
		reflected = mix(reflected, vec3(reflectedLuma), 0.68 * brightChroma);
		reflected /= 1.0 + 0.72 * max(0.0, peak - 0.55) + 0.67 * brightChroma;
		if (spectralMaterial) {
			float replacementConfidence = smoothstep(14.0, 72.0, distance) * (1.0 - 0.75 * depthEdge);
			vec3 unreflected = max(base - localProbe * replacementConfidence, vec3(0.0));
			vec3 linearSpecular = reflected * reflected * fresnel * (0.45 * 0.45);
			vec3 withSsr = sqrt(unreflected * unreflected + linearSpecular);
			float angularWeight = 0.12 + 0.18 * floorWeight + 0.40 * grazing2 * grazing;
			float coverage = min(weight * angularWeight * mix(1.0, 0.32, roughness * roughness), 1.0);
			return mix(base, withSsr, coverage);
		}
		// Nearby crossings and hit silhouettes should not remove as much light
		// as a stable reflection. Leave positive reflected channels intact.
		float darkConfidence = smoothstep(36.0, 158.0, distance) * (1.0 - depthEdge);
		float darkLimit = 0.46 * darkConfidence;
		vec3 delta = reflected - base;
		// Limit the contrast of fallback hits, as in the Vulkan path.
		// Keep the receiver's illumination underneath uncertain reflections.
		float highlight = max(max(delta.r, delta.g), delta.b);
		float baseLight = dot(base, vec3(0.2126, 0.7152, 0.0722));
		float contrast = mix(0.23, 0.38, floorWeight) + baseLight * 0.30;
		delta *= contrast / max(contrast, highlight);
		return base + max(delta, -darkLimit * base) * weight;
	}
	return base;
}

void accumulateMotion(float depth, inout vec4 sum, inout float weight)
{
	vec2 modelVelocity = vec2(0.0);
    if (u_ViewOrigin.z < 0.0) {
        vec4 sampleVelocity = texture2D(u_PlayerVelocityMap, var_TexCoords);
        // RG16F single-sample textures return implicit depth zero and coverage one.
        // Reject partial MSAA coverage and pixels whose resolved depth disagrees with the velocity.
        if (sampleVelocity.a >= 0.999 &&
            (sampleVelocity.b == 0.0 || abs(sampleVelocity.b - depth) <= max(0.05, depth * 0.0015)))
            modelVelocity = sampleVelocity.rg;
    }
    bool modelMoving = any(notEqual(modelVelocity, vec2(0.0)));
    if (u_ViewOrigin.z == 0.0 || (depth <= 96.0 && !modelMoving))
        return;
	vec2 span = u_Color.zw - u_Color.xy;
	vec2 ndc = (var_TexCoords - u_Color.xy) / span * 2.0 - 1.0;
	vec3 position = vec3(ndc / u_ViewOrigin.xy * depth, depth);
	vec3 previous = (u_ModelMatrix * vec4(position, 1.0)).xyz;
	if (previous.z <= u_ViewInfo.x)
		return;
	vec2 past = previous.xy / previous.z * u_ViewOrigin.xy;
	vec2 pixels = ((past - ndc) * span * 0.5 + modelVelocity) / u_InvTexRes * abs(u_ViewOrigin.z);
	float radius = 18.0 * clamp(span.y / (u_InvTexRes.y * 1080.0), 0.65, 1.7);
	pixels *= min(1.0, radius / max(0.01, length(pixels)));
	pixels *= u_PostEffects.y * (modelMoving ? smoothstep(48.0, 144.0, depth) : smoothstep(96.0, 480.0, depth));
	if (dot(pixels, pixels) < 0.25)
		return;
	vec2 motion = pixels * u_InvTexRes;
	accumulate(motion * 0.25, depth, sum, weight);
	accumulate(motion * 0.50, depth, sum, weight);
	accumulate(motion * 0.75, depth, sum, weight);
	accumulate(motion, depth, sum, weight);
}
float luminance(vec3 rgb)
{
	return dot(rgb, vec3(0.2126, 0.7152, 0.0722));
}
vec3 sceneColour(vec2 offset)
{
	vec2 halfPixel = u_InvTexRes * 0.5;
	return texture2D(u_TextureMap, clamp(var_TexCoords + offset * u_InvTexRes,
		u_Color.xy + halfPixel, u_Color.zw - halfPixel)).rgb;
}

vec3 adaptiveSharpen(vec3 center)
{
	vec3 north = sceneColour(vec2(0.0, 1.0));
	vec3 south = sceneColour(vec2(0.0, -1.0));
	vec3 east = sceneColour(vec2(1.0, 0.0));
	vec3 west = sceneColour(vec2(-1.0, 0.0));
	vec3 minimum = min(center, min(min(north, south), min(east, west)));
	vec3 maximum = max(center, max(max(north, south), max(east, west)));
	float peak = luminance(maximum);
	float contrast = (peak - luminance(minimum)) / (peak + 0.12);
	float strength = 0.28 * (1.0 - smoothstep(0.2, 0.7, contrast));
	vec3 average = (north + south + east + west) * 0.25;
	return clamp(center + (center - average) * strength * u_PostEffects.z, minimum, maximum);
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
	float y = luminance(color);
	float tone = clamp(y, 0.0, 1.0);
	float shadows = (1.0 - smoothstep(0.12, 0.50, tone)) * smoothstep(0.015, 0.14, tone);
	float warmth = smoothstep(0.22, 0.68, tone) * (1.0 - smoothstep(0.76, 1.05, tone));
	vec3 graded = filmChroma(color,y,0.48);
	graded *= vec3(1.0 - 0.14 * shadows + 0.20 * warmth, 1.0 + 0.04 * warmth,
	               1.0 + 0.17 * shadows - 0.16 * warmth);
	graded += vec3(0.18 * tone * (tone - 0.35) * (1.0 - tone));
	return mix(color, max(graded, 0.0), strength);
}

vec3 technicolorGrade(vec3 color, float strength) {
	float y = luminance(color);
	float tone = clamp(y, 0.0, 1.0);
	float reserve = 1.0 - smoothstep(0.58, 1.05, max(max(color.r, color.g), color.b));
	vec3 balanced = vec3(dot(color, vec3(1.12, -0.045, -0.075)),
	                     dot(color, vec3(-0.042, 1.082, -0.040)),
	                     dot(color, vec3(-0.032, -0.052, 1.084)));
    float cool = (1.0 - smoothstep(0.18, 0.62, tone)) * smoothstep(0.01, 0.12, tone);
    float warm = smoothstep(0.22, 0.68, tone) * (1.0 - smoothstep(0.80, 1.10, tone));
    vec3 graded = filmChroma(mix(color,balanced,0.74 * reserve),y,0.40);
    graded *= vec3(1.0 - 0.12 * cool + 0.18 * warm,
                   1.0 + 0.04 * cool + 0.028 * warm,
                   1.0 + 0.24 * cool - 0.14 * warm);
    graded += vec3(0.35 * tone * (tone - 0.38) * (1.0 - tone));
	return mix(color, max(graded, 0.0), strength);
}

void main()
{
	vec4 center = texture2D(u_TextureMap, var_TexCoords);
	float depth = 0.0;
	float packedDepth = 1.0;
	if (u_PostEffects.x != 0.0 || u_PostEffects.y != 0.0 || u_ViewInfo.z != 0.0 || u_ViewInfo.w != 0.0) {
		packedDepth = texture2D(u_ScreenDepthMap, var_TexCoords).r;
		depth = linearEyeDepth(packedDepth);
	}
	float weight = 2.0;
	vec4 sum = center * weight;
	if (u_PostEffects.x != 0.0 && packedDepth != 1.0) {
		float focusSettings = abs(u_PostEffects.x);
		float focus = mod(focusSettings, 256.0) * 0.01;
		bool raceView = u_PostEffects.x < 0.0;
		float focusDistance = u_DofSettings.x > 0.0 ? u_DofSettings.x : (raceView ? 560.0 : 384.0);
		// A positive thin-lens CoC grows with 1 - focalDistance / depth.
		// Scale the virtual aperture with the existing strength setting.
		float behind = max(0.0, depth - focusDistance);
		float coc = behind / max(depth, 1.0);
		float blurStart = max(focusDistance, 256.0);
		float onset = smoothstep(0.0, u_DofSettings.y, depth - blurStart);
		float radius = 27.5 * focus * (raceView ? 0.72 : 1.0) * coc * onset;
		radius *= clamp((u_Color.w - u_Color.y) / (u_InvTexRes.y * 1080.0), 0.65, 1.7);
		vec2 radial = (var_TexCoords - u_Color.xy) / (u_Color.zw - u_Color.xy) - 0.5;
		vec2 viewport = (u_Color.zw - u_Color.xy) / u_InvTexRes;
		radius *= mix(0.40, 1.0, smoothstep(0.065, 0.26, length(radial * vec2(viewport.x / viewport.y, 1.0))));
		if (u_DofSettings.z != 1.0)
			radius *= u_DofSettings.z;
		if (radius >= 0.5) {
			float fringe = floor(focusSettings / 256.0) * 0.01 * smoothstep(1.0, 5.0, radius);
			weight = mix(2.0, 0.70, smoothstep(0.6, 3.2, radius));
			sum = center * weight;
			vec3 focusWeights = vec3(weight);
			vec2 scale = u_InvTexRes * radius;
			float inner = smoothstep(0.5, 1.35, radius);
			float outer = inner * 0.65 * smoothstep(1.5, 3.0, radius);
			accumulateFocus(scale, vec2(0.35, 0.12), radial, fringe, depth, blurStart, inner, sum, focusWeights, weight);
			accumulateFocus(scale, vec2(-0.12, 0.35), radial, fringe, depth, blurStart, inner, sum, focusWeights, weight);
			accumulateFocus(scale, vec2(-0.35, -0.12), radial, fringe, depth, blurStart, inner, sum, focusWeights, weight);
			accumulateFocus(scale, vec2(0.12, -0.35), radial, fringe, depth, blurStart, inner, sum, focusWeights, weight);
			if (outer > 0.0) {
				accumulateFocus(scale, vec2(0.36, 0.88), radial, fringe, depth, blurStart, outer, sum, focusWeights, weight);
				accumulateFocus(scale, vec2(-0.88, 0.36), radial, fringe, depth, blurStart, outer, sum, focusWeights, weight);
				accumulateFocus(scale, vec2(-0.36, -0.88), radial, fringe, depth, blurStart, outer, sum, focusWeights, weight);
				accumulateFocus(scale, vec2(0.88, -0.36), radial, fringe, depth, blurStart, outer, sum, focusWeights, weight);
			}
			sum.rgb *= weight / focusWeights;
		}
	}
	if (u_PostEffects.y != 0.0)
		accumulateMotion(depth, sum, weight);
	vec4 result = sum / weight;
	if (u_PostEffects.z != 0.0 && weight == 2.0)
		result.rgb = adaptiveSharpen(result.rgb);
	if (u_ViewInfo.z > 0.0 && packedDepth < 1.0) {
		float range = length(eyePosition(var_TexCoords, depth));
		if (range > u_HazeSettings.x) {
			float span = u_HazeSettings.y > 0.0 ? max(512.0, u_HazeSettings.y - u_HazeSettings.x) : 1800.0;
			float travel = (range - u_HazeSettings.x) / span;
			float amount = u_ViewInfo.z * (1.0 - exp(-u_HazeSettings.z * travel * smoothstep(0.0, 1.0, travel)));
			float radius = mix(0.7, 2.4, amount) * clamp((u_Color.w - u_Color.y) / (u_InvTexRes.y * 1080.0), 0.65, 1.7);
			vec3 soft = result.rgb;
			float softWeight = 1.0;
			float tolerance = max(8.0, depth * 0.015);
			for (int i = 0; i < 4; ++i) {
				vec2 axis = i < 2 ? vec2(1.0, 0.32) : vec2(-0.32, 1.0);
				vec2 uv = clamp(var_TexCoords + axis * (mod(float(i), 2.0) * 2.0 - 1.0) * u_InvTexRes * radius,
					u_Color.xy + u_InvTexRes * 0.5, u_Color.zw - u_InvTexRes * 0.5);
				float raw = texture2D(u_ScreenDepthMap, uv).r;
				float tapWeight = raw == 1.0 ? 0.0 :
					0.5 * (1.0 - smoothstep(tolerance, 2.0 * tolerance, abs(linearEyeDepth(raw) - depth)));
				if (tapWeight > 0.0)
					soft += texture2D(u_TextureMap, uv).rgb * tapWeight;
				softWeight += tapWeight;
			}
			result.rgb = mix(result.rgb, soft / softWeight, 0.65 * amount) * (1.0 - 0.58 * amount);
		}
	}
	if (u_ViewInfo.w != 0.0)
		result.rgb = floorReflection(result.rgb, depth);
	if (u_PostEffects.w >= 4.0) {
		result.rgb = technicolorGrade(result.rgb, u_PostEffects.w - 4.0);
	} else if (u_PostEffects.w >= 2.0) {
		result.rgb = cinemaGrade(result.rgb, u_PostEffects.w - 2.0);
	} else if (u_PostEffects.w != 0.0) {
		// Reduce the grade in high-radiance areas and keep black at zero.
		float tint = u_PostEffects.w * 0.13 / (1.0 + luminance(result.rgb));
		result.rgb *= vec3(1.0 + tint, 1.0, 1.0 - tint);
	}
	gl_FragColor = result;
}
#elif defined(USE_OVA_HDR_BLOOM)
uniform vec4 u_ViewInfo; // extraction threshold, blur axis X and Y

vec3 brightSample(vec2 offset)
{
	vec2 halfPixel = u_InvTexRes * 0.5;
	vec2 uv = clamp(var_TexCoords + offset * u_InvTexRes,
		u_Color.xy + halfPixel, u_Color.zw - halfPixel);
	vec3 rgb = max(texture2D(u_TextureMap, uv).rgb, vec3(0.0));
	float intensity = max(max(rgb.r, rgb.g), rgb.b);
	float knee = max(0.025, u_ViewInfo.x * 0.22);
	float soft = clamp(intensity - u_ViewInfo.x + knee, 0.0, 2.0 * knee);
	float excess = max(intensity - u_ViewInfo.x, soft * soft / (4.0 * knee));
	float emitter = smoothstep(max(0.0, u_ViewInfo.x - knee), u_ViewInfo.x + knee * 0.55, intensity);
	float glow = max(0.65 * emitter, min(1.0, 1.6 * excess / max(intensity, 0.001)));
	return rgb * (glow / (1.0 + 0.10 * max(0.0, intensity - 1.0)));
}

void main()
{
	vec3 result;
	if (u_ViewInfo.x > 0.0) {
		result = (brightSample(vec2(-1.0, -1.0)) + brightSample(vec2(-1.0, 1.0)) +
		          brightSample(vec2(1.0, -1.0)) + brightSample(vec2(1.0, 1.0))) * 0.25;
	} else {
		vec2 axis = u_ViewInfo.yz * u_InvTexRes;
		result = texture2D(u_TextureMap, var_TexCoords).rgb * 0.227027;
		result += (texture2D(u_TextureMap, var_TexCoords - 1.384615 * axis).rgb +
		           texture2D(u_TextureMap, var_TexCoords + 1.384615 * axis).rgb) * 0.316216;
		result += (texture2D(u_TextureMap, var_TexCoords - 3.230769 * axis).rgb +
		           texture2D(u_TextureMap, var_TexCoords + 3.230769 * axis).rgb) * 0.070270;
	}
	gl_FragColor = vec4(result, 1.0);
}
#else
void main()
{
	vec4 color;
	vec2 tc;

#if 0
	float c[7];

	c[0] = 1.0;
	c[1] = 0.9659258263;
	c[2] = 0.8660254038;
	c[3] = 0.7071067812;
	c[4] = 0.5;
	c[5] = 0.2588190451;
	c[6] = 0.0;

	tc = var_TexCoords + u_InvTexRes * vec2(  c[0],  c[6]);  color =  texture2D(u_TextureMap, tc);
	tc = var_TexCoords + u_InvTexRes * vec2(  c[1],  c[5]);  color += texture2D(u_TextureMap, tc);
	tc = var_TexCoords + u_InvTexRes * vec2(  c[2],  c[4]);  color += texture2D(u_TextureMap, tc);
	tc = var_TexCoords + u_InvTexRes * vec2(  c[3],  c[3]);  color += texture2D(u_TextureMap, tc);
	tc = var_TexCoords + u_InvTexRes * vec2(  c[4],  c[2]);  color += texture2D(u_TextureMap, tc);
	tc = var_TexCoords + u_InvTexRes * vec2(  c[5],  c[1]);  color += texture2D(u_TextureMap, tc);
	tc = var_TexCoords + u_InvTexRes * vec2(  c[6],  c[0]);  color += texture2D(u_TextureMap, tc);

	tc = var_TexCoords + u_InvTexRes * vec2(  c[1], -c[5]);  color += texture2D(u_TextureMap, tc);
	tc = var_TexCoords + u_InvTexRes * vec2(  c[2], -c[4]);  color += texture2D(u_TextureMap, tc);
	tc = var_TexCoords + u_InvTexRes * vec2(  c[3], -c[3]);  color += texture2D(u_TextureMap, tc);
	tc = var_TexCoords + u_InvTexRes * vec2(  c[4], -c[2]);  color += texture2D(u_TextureMap, tc);
	tc = var_TexCoords + u_InvTexRes * vec2(  c[5], -c[1]);  color += texture2D(u_TextureMap, tc);
	tc = var_TexCoords + u_InvTexRes * vec2(  c[6], -c[0]);  color += texture2D(u_TextureMap, tc);

	tc = var_TexCoords + u_InvTexRes * vec2( -c[0],  c[6]);  color += texture2D(u_TextureMap, tc);
	tc = var_TexCoords + u_InvTexRes * vec2( -c[1],  c[5]);  color += texture2D(u_TextureMap, tc);
	tc = var_TexCoords + u_InvTexRes * vec2( -c[2],  c[4]);  color += texture2D(u_TextureMap, tc);
	tc = var_TexCoords + u_InvTexRes * vec2( -c[3],  c[3]);  color += texture2D(u_TextureMap, tc);
	tc = var_TexCoords + u_InvTexRes * vec2( -c[4],  c[2]);  color += texture2D(u_TextureMap, tc);
	tc = var_TexCoords + u_InvTexRes * vec2( -c[5],  c[1]);  color += texture2D(u_TextureMap, tc);

	tc = var_TexCoords + u_InvTexRes * vec2( -c[1], -c[5]);  color += texture2D(u_TextureMap, tc);
	tc = var_TexCoords + u_InvTexRes * vec2( -c[2], -c[4]);  color += texture2D(u_TextureMap, tc);
	tc = var_TexCoords + u_InvTexRes * vec2( -c[3], -c[3]);  color += texture2D(u_TextureMap, tc);
	tc = var_TexCoords + u_InvTexRes * vec2( -c[4], -c[2]);  color += texture2D(u_TextureMap, tc);
	tc = var_TexCoords + u_InvTexRes * vec2( -c[5], -c[1]);  color += texture2D(u_TextureMap, tc);
	
	gl_FragColor = color * 0.04166667 * u_Color;
#endif

	float c[5];

	c[0] = 1.0;
	c[1] = 0.9238795325;
	c[2] = 0.7071067812;
	c[3] = 0.3826834324;
	c[4] = 0.0;

	tc = var_TexCoords + u_InvTexRes * vec2(  c[0],  c[4]);  color =  texture2D(u_TextureMap, tc);
	tc = var_TexCoords + u_InvTexRes * vec2(  c[1],  c[3]);  color += texture2D(u_TextureMap, tc);
	tc = var_TexCoords + u_InvTexRes * vec2(  c[2],  c[2]);  color += texture2D(u_TextureMap, tc);
	tc = var_TexCoords + u_InvTexRes * vec2(  c[3],  c[1]);  color += texture2D(u_TextureMap, tc);
	tc = var_TexCoords + u_InvTexRes * vec2(  c[4],  c[0]);  color += texture2D(u_TextureMap, tc);

	tc = var_TexCoords + u_InvTexRes * vec2(  c[1], -c[3]);  color += texture2D(u_TextureMap, tc);
	tc = var_TexCoords + u_InvTexRes * vec2(  c[2], -c[2]);  color += texture2D(u_TextureMap, tc);
	tc = var_TexCoords + u_InvTexRes * vec2(  c[3], -c[1]);  color += texture2D(u_TextureMap, tc);
	tc = var_TexCoords + u_InvTexRes * vec2(  c[4], -c[0]);  color += texture2D(u_TextureMap, tc);

	tc = var_TexCoords + u_InvTexRes * vec2( -c[0],  c[4]);  color += texture2D(u_TextureMap, tc);
	tc = var_TexCoords + u_InvTexRes * vec2( -c[1],  c[3]);  color += texture2D(u_TextureMap, tc);
	tc = var_TexCoords + u_InvTexRes * vec2( -c[2],  c[2]);  color += texture2D(u_TextureMap, tc);
	tc = var_TexCoords + u_InvTexRes * vec2( -c[3],  c[1]);  color += texture2D(u_TextureMap, tc);

	tc = var_TexCoords + u_InvTexRes * vec2( -c[1], -c[3]);  color += texture2D(u_TextureMap, tc);
	tc = var_TexCoords + u_InvTexRes * vec2( -c[2], -c[2]);  color += texture2D(u_TextureMap, tc);
	tc = var_TexCoords + u_InvTexRes * vec2( -c[3], -c[1]);  color += texture2D(u_TextureMap, tc);
	
	gl_FragColor = color * 0.0625 * u_Color;
}
#endif
