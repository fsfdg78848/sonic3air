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

void main()
{
	vec2 screen = uv0 * 2.0 - 1.0;
	float radiusSquared = dot(screen, screen);
	vec2 warped = screen * (1.0 + 0.075 * radiusSquared);
	vec2 uv = warped * 0.5 + 0.5;

	if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0)
	{
		FragColor = vec4(0.0, 0.0, 0.0, 1.0);
		return;
	}

	vec3 color = texture(MainTexture, uv).rgb;

	// CRT scanline structure and a subtle RGB phosphor triad mask.
	float scanline = 0.91 + 0.09 * cos(uv.y * GameResolution.y * 3.14159265);
	float triadIndex = mod(floor(uv.x * GameResolution.x * 3.0), 3.0);
	vec3 phosphor = vec3(0.94);
	if (triadIndex < 1.0)
		phosphor.r = 1.0;
	else if (triadIndex < 2.0)
		phosphor.g = 1.0;
	else
		phosphor.b = 1.0;

	float vignette = 1.0 - 0.16 * radiusSquared;
	color *= scanline * phosphor * clamp(vignette, 0.72, 1.0);
	FragColor = vec4(color, 1.0);
}



## ----- TECH ---------------------------------------------------------------------

technique Standard
{
	blendfunc = opaque;
	vs = Shared + Vertex;
	fs = Shared + Fragment;
	vertexattrib[0] = position;
}
