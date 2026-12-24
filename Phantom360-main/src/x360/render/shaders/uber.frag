#version 450
// Fixed-function stand-in, pixel half: texture * vertex colour, lightmap, alpha
// test and fog, each switched by a constant.
layout(location = 0) in vec4 v_color;
layout(location = 1) in vec2 v_texcoord;
layout(location = 2) in vec2 v_light;
layout(location = 3) in float v_depth;

layout(set = 0, binding = 0, std140) uniform FragmentConstants
{
	vec4 fogColor;
	vec4 fog;      // start, end, density, mode (0 off, 1 linear, 2 exp, 3 exp2)
	vec4 alpha;    // func (0 always, 1 >, 2 >=, 3 <, 4 <=, 5 ==, 6 !=, 7 never), ref, texture on, lightmap on
} fc;

layout(set = 0, binding = 1) uniform sampler2D u_texture;
layout(set = 0, binding = 2) uniform sampler2D u_lightmap;

layout(location = 0) out vec4 o_color;

void main()
{
	vec4 c = v_color;
	if (fc.alpha.z > 0.5)
		c = c * texture(u_texture, v_texcoord);
	if (fc.alpha.w > 0.5)
		c.rgb = c.rgb * texture(u_lightmap, v_light).rgb;

	float f = fc.alpha.x;
	float r = fc.alpha.y;
	bool ok = true;
	if (f > 6.5)
		ok = false;
	else if (f > 5.5)
		ok = c.a != r;
	else if (f > 4.5)
		ok = c.a == r;
	else if (f > 3.5)
		ok = c.a <= r;
	else if (f > 2.5)
		ok = c.a < r;
	else if (f > 1.5)
		ok = c.a >= r;
	else if (f > 0.5)
		ok = c.a > r;
	if (!ok)
		discard;

	float mode = fc.fog.w;
	if (mode > 0.5)
	{
		float d = abs(v_depth);
		float vis = 1.0;
		if (mode > 2.5)
		{
			float e = d * fc.fog.z;
			vis = exp(-e * e);
		}
		else if (mode > 1.5)
		{
			vis = exp(-d * fc.fog.z);
		}
		else
		{
			vis = clamp((fc.fog.y - d) / max(fc.fog.y - fc.fog.x, 0.0001), 0.0, 1.0);
		}
		c.rgb = mix(fc.fogColor.rgb, c.rgb, vis);
	}
	o_color = c;
}
