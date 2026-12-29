// SPDX-FileCopyrightText: 2002-2026 PCSX2 Dev Team
// SPDX-License-Identifier: GPL-3.0+

//#version 420 // Keep it for editor detection

#ifdef VERTEX_SHADER

layout(location = 0) in vec4 a_pos;
layout(location = 1) in vec2 a_tex;

layout(location = 0) out vec2 v_tex;

void main()
{
	gl_Position = vec4(a_pos.x, -a_pos.y, a_pos.z, a_pos.w);
	v_tex = a_tex;
}

#endif

/*
** Contrast, saturation, brightness
** Code of this function is from TGM's shader pack
** http://irrlicht.sourceforge.net/phpBB2/viewtopic.php?t=21057
** TGM's author comment about the license (included in the previous link)
** "do with it, what you want! its total free!
** (but would be nice, if you say that you used my shaders  :wink: ) but not necessary"
*/

#ifdef FRAGMENT_SHADER

layout(push_constant) uniform cb0
{
	vec4 params;
	vec4 effects; // vibrance, vignette, bloom, tone mapping
};

layout(set = 0, binding = 0) uniform sampler2D samp0;
layout(location = 0) in vec2 v_tex;
layout(location = 0) out vec4 o_col0;

// For all settings: 1.0 = 100% 0.5=50% 1.5 = 150%
vec4 ContrastSaturationBrightness(vec4 color)
{
    float brt = params.x;
    float con = params.y;
    float sat = params.z;
    float gam = params.w;

    // Increase or decrease these values to adjust r, g and b color channels separately
    const float AvgLumR = 0.5;
    const float AvgLumG = 0.5;
    const float AvgLumB = 0.5;

    const vec3 LumCoeff = vec3(0.2125, 0.7154, 0.0721);

    vec3 AvgLumin = vec3(AvgLumR, AvgLumG, AvgLumB);
    vec3 brtColor = color.rgb * brt;
    float dot_intensity = dot(brtColor, LumCoeff);
    vec3 intensity = vec3(dot_intensity, dot_intensity, dot_intensity);
    vec3 satColor = mix(intensity, brtColor, sat);
    vec3 conColor = mix(AvgLumin, satColor, con);

    vec3 csb = conColor;
    csb = pow(csb, vec3(1.0 / gam));
    color.rgb = csb;
    return color;
}

// Additional effects, 0.0 is off and 1.0 is the maximum. These need proper testing in more games.
vec3 ApplyBloom(vec3 color, vec2 uv)
{
	// Average of the bright pixels around this one, on a spiral so that it is smooth with a single pass.
	vec3 sum = vec3(0.0, 0.0, 0.0);
	float total_weight = 0.0;
	for (int i = 0; i < 48; i++)
	{
		float dist = (float(i) + 0.5) / 48.0;
		float angle = float(i) * 2.3999632;
		vec3 s = textureLod(samp0, uv + vec2(cos(angle) * 0.03, sin(angle) * 0.04) * sqrt(dist), 0.0).rgb;
		float weight = exp(-2.5 * dist);
		sum += s * (clamp((max(s.r, max(s.g, s.b)) - 0.55) / 0.45, 0.0, 1.0) * weight);
		total_weight += weight;
	}
	return color + sum * (1.2 * effects.z / total_weight);
}

vec3 FilmicCurve(vec3 x)
{
	return (x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14);
}

vec3 ApplyToneMapping(vec3 color)
{
	vec3 linear_color = pow(max(color, vec3(0.0, 0.0, 0.0)), vec3(2.2, 2.2, 2.2));
	vec3 mapped = FilmicCurve(linear_color * 0.6) / FilmicCurve(vec3(0.6, 0.6, 0.6));
	return mix(color, pow(mapped, vec3(1.0 / 2.2, 1.0 / 2.2, 1.0 / 2.2)), effects.w);
}

vec3 ApplyVibrance(vec3 color)
{
	// Raises the saturation of dull colors more than that of colors which are strong already.
	float luma = dot(color, vec3(0.2125, 0.7154, 0.0721));
	float saturation = max(color.r, max(color.g, color.b)) - min(color.r, min(color.g, color.b));
	return mix(vec3(luma, luma, luma), color, 1.0 + effects.x * (1.0 - clamp(saturation, 0.0, 1.0)));
}

vec3 ApplyVignette(vec3 color, vec2 uv)
{
	float dist = length(uv - vec2(0.5, 0.5)) * 1.4142135;
	return color * (1.0 - effects.y * smoothstep(0.35, 1.1, dist));
}

void main()
{
	vec4 c = texture(samp0, v_tex);
	if (effects.z > 0.0)
		c.rgb = ApplyBloom(c.rgb, v_tex);
	if (effects.w > 0.0)
		c.rgb = ApplyToneMapping(c.rgb);
	c = ContrastSaturationBrightness(c);
	if (effects.x > 0.0)
		c.rgb = ApplyVibrance(c.rgb);
	if (effects.y > 0.0)
		c.rgb = ApplyVignette(c.rgb, v_tex);
	o_col0 = c;
}


#endif
