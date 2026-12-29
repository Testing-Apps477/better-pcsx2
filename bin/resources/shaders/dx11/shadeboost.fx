// SPDX-FileCopyrightText: 2002-2026 PCSX2 Dev Team
// SPDX-License-Identifier: GPL-3.0+

Texture2D Texture;
SamplerState Sampler;

cbuffer cb0
{
	float4 params;
	float4 effects; // vibrance, vignette, bloom, tone mapping
};

/*
** Contrast, saturation, brightness
** Code of this function is from TGM's shader pack
** http://irrlicht.sourceforge.net/phpBB2/viewtopic.php?t=21057
*/

// For all settings: 1.0 = 100% 0.5=50% 1.5 = 150% 
float4 ContrastSaturationBrightness(float4 color) // Ported to HLSL
{
	float brt = params.x;
	float con = params.y;
	float sat = params.z;
	float gam = params.w;
	
	// Increase or decrease these values to adjust r, g and b color channels separately
	const float AvgLumR = 0.5;
	const float AvgLumG = 0.5;
	const float AvgLumB = 0.5;
	
	const float3 LumCoeff = float3(0.2125, 0.7154, 0.0721);
	
	float3 AvgLumin = float3(AvgLumR, AvgLumG, AvgLumB);
	float3 brtColor = color.rgb * brt;
	float3 intensity = dot(brtColor, LumCoeff);
	float3 satColor = lerp(intensity, brtColor, sat);
	float3 conColor = lerp(AvgLumin, satColor, con);
	
	float3 csb = conColor;
	csb = exp2(log2(csb) * (1.0 / gam));
	color.rgb = csb;
	return color;
}

// Additional effects, 0.0 is off and 1.0 is the maximum. These need proper testing in more games.
float3 ApplyBloom(float3 color, float2 uv)
{
	// Average of the bright pixels around this one, on a spiral so that it is smooth with a single pass.
	float3 sum = float3(0.0, 0.0, 0.0);
	float total_weight = 0.0;
	for (int i = 0; i < 48; i++)
	{
		float dist = (float(i) + 0.5) / 48.0;
		float angle = float(i) * 2.3999632;
		float3 s = Texture.SampleLevel(Sampler, uv + float2(cos(angle) * 0.03, sin(angle) * 0.04) * sqrt(dist), 0.0).rgb;
		float weight = exp(-2.5 * dist);
		sum += s * (clamp((max(s.r, max(s.g, s.b)) - 0.55) / 0.45, 0.0, 1.0) * weight);
		total_weight += weight;
	}
	return color + sum * (1.2 * effects.z / total_weight);
}

float3 FilmicCurve(float3 x)
{
	return (x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14);
}

float3 ApplyToneMapping(float3 color)
{
	float3 linear_color = pow(max(color, float3(0.0, 0.0, 0.0)), float3(2.2, 2.2, 2.2));
	float3 mapped = FilmicCurve(linear_color * 0.6) / FilmicCurve(float3(0.6, 0.6, 0.6));
	return lerp(color, pow(mapped, float3(1.0 / 2.2, 1.0 / 2.2, 1.0 / 2.2)), effects.w);
}

float3 ApplyVibrance(float3 color)
{
	// Raises the saturation of dull colors more than that of colors which are strong already.
	float luma = dot(color, float3(0.2125, 0.7154, 0.0721));
	float saturation = max(color.r, max(color.g, color.b)) - min(color.r, min(color.g, color.b));
	return lerp(float3(luma, luma, luma), color, 1.0 + effects.x * (1.0 - clamp(saturation, 0.0, 1.0)));
}

float3 ApplyVignette(float3 color, float2 uv)
{
	float dist = length(uv - float2(0.5, 0.5)) * 1.4142135;
	return color * (1.0 - effects.y * smoothstep(0.35, 1.1, dist));
}

struct PS_INPUT
{
	float4 p : SV_Position;
	float2 t : TEXCOORD0;
};

float4 ps_main(PS_INPUT input) : SV_Target0
{
	float4 c = Texture.Sample(Sampler, input.t);
	if (effects.z > 0.0)
		c.rgb = ApplyBloom(c.rgb, input.t);
	if (effects.w > 0.0)
		c.rgb = ApplyToneMapping(c.rgb);
	c = ContrastSaturationBrightness(c);
	if (effects.x > 0.0)
		c.rgb = ApplyVibrance(c.rgb);
	if (effects.y > 0.0)
		c.rgb = ApplyVignette(c.rgb, input.t);
	return c;
}
