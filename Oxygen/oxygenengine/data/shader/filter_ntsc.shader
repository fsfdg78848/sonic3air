## ----- Shared -------------------------------------------------------------------

#version 130

precision mediump float;
precision mediump int;



## ----- Vertex -------------------------------------------------------------------

in vec2 position;
out vec2 uv0;

void main()
{
	uv0 = position;
	gl_Position = vec4(position.x * 2.0 - 1.0, 1.0 - position.y * 2.0, 0.0, 1.0);
}



## ----- Fragment -----------------------------------------------------------------

in vec2 uv0;
out vec4 FragColor;

uniform sampler2D MainTexture;
uniform vec2 GameResolution;

vec3 rgbToYIQ(vec3 color)
{
	return vec3(
		dot(color, vec3(0.299, 0.587, 0.114)),
		dot(color, vec3(0.596, -0.274, -0.322)),
		dot(color, vec3(0.211, -0.523, 0.312))
	);
}

vec3 yiqToRGB(vec3 color)
{
	return vec3(
		color.x + 0.956 * color.y + 0.621 * color.z,
		color.x - 0.272 * color.y - 0.647 * color.z,
		color.x - 1.106 * color.y + 1.703 * color.z
	);
}

void main()
{
	vec2 texel = 1.0 / max(GameResolution, vec2(1.0));
	vec3 leftColor = rgbToYIQ(texture(MainTexture, uv0 - vec2(texel.x, 0.0)).rgb);
	vec3 centerColor = rgbToYIQ(texture(MainTexture, uv0).rgb);
	vec3 rightColor = rgbToYIQ(texture(MainTexture, uv0 + vec2(texel.x, 0.0)).rgb);

	// NTSC composite approximation: retain sharp luma while low-pass filtering
	// chroma across neighboring samples, as in an analog composite signal.
	vec2 chroma = (leftColor.yz + centerColor.yz * 2.0 + rightColor.yz) * 0.25;
	float phase = sin(uv0.y * GameResolution.y * 6.2831853 + uv0.x * GameResolution.x * 0.35);
	chroma += centerColor.yz * phase * 0.012;

	vec3 result = yiqToRGB(vec3(centerColor.x, chroma));
	result = clamp(result, 0.0, 1.0);
	FragColor = vec4(result, 1.0);
}



## ----- TECH ---------------------------------------------------------------------

technique Standard
{
	blendfunc = opaque;
	vs = Shared + Vertex;
	fs = Shared + Fragment;
	vertexattrib[0] = position;
}
