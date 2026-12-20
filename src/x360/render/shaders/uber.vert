#version 450
// Fixed-function stand-in, vertex half: MVP transform, vertex colour, one texcoord,
// the packed lightmap word and the eye-space depth the fog needs.
layout(location = 0) in vec3 a_position;
layout(location = 1) in vec4 a_color;
layout(location = 2) in vec2 a_texcoord;
layout(location = 3) in vec2 a_light; // block light << 4, sky light << 4 (whole numbers)

layout(set = 0, binding = 0, std140) uniform VertexConstants
{
	mat4 mvp;      // clip z already remapped to Xenos' 0..w
	vec4 mvz;      // model-view row 2: eye-space z
	vec4 uv;       // xy: texcoord scale; zw: model-wide lightmap coordinate
	vec4 flags;    // x: 1 when the vertices carry their own lightmap word
} vc;

layout(location = 0) out vec4 v_color;
layout(location = 1) out vec2 v_texcoord;
layout(location = 2) out vec2 v_light;
layout(location = 3) out float v_depth;

void main()
{
	vec4 p = vec4(a_position, 1.0);
	gl_Position = vc.mvp * p;
	v_color = a_color;
	v_texcoord = a_texcoord * vc.uv.xy;
	// The vanilla unit-1 texture matrix: scale 1/256, translate half a texel of 16x16.
	vec2 raw = mix(vc.uv.zw, a_light, vc.flags.x);
	v_light = (raw + vec2(8.0, 8.0)) * 0.00390625;
	v_depth = dot(vc.mvz, p);
}
