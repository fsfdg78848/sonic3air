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

const float PI = 3.14159265359;

float sinc(float value)
{
	if (abs(value) < 0.0001)
		return 1.0;
	float angle = PI * value;
	return sin(angle) / angle;
}

float lanczos2(float value)
{
	value = abs(value);
	if (value >= 2.0)
		return 0.0;
	return sinc(value) * sinc(value * 0.5);
}

void main()
{
	vec2 resolution = max(GameResolution, vec2(1.0));
	vec2 sourcePosition = uv0 * resolution - 0.5;
	vec2 basePosition = floor(sourcePosition);
	vec2 minimumUV = 0.5 / resolution;
	vec2 maximumUV = 1.0 - minimumUV;

	// Calculate the separable Lanczos weights once per axis instead of
	// evaluating the sine-based kernel for every one of the 16 texture taps.
	vec4 weightsX = vec4(
		lanczos2(sourcePosition.x - (basePosition.x - 1.0)),
		lanczos2(sourcePosition.x -  basePosition.x),
		lanczos2(sourcePosition.x - (basePosition.x + 1.0)),
		lanczos2(sourcePosition.x - (basePosition.x + 2.0))
	);
	vec4 weightsY = vec4(
		lanczos2(sourcePosition.y - (basePosition.y - 1.0)),
		lanczos2(sourcePosition.y -  basePosition.y),
		lanczos2(sourcePosition.y - (basePosition.y + 1.0)),
		lanczos2(sourcePosition.y - (basePosition.y + 2.0))
	);

	vec4 accumulated = vec4(0.0);
	float totalWeight = 0.0;

	// 4x4 Lanczos-2 reconstruction gives a sharper high-quality upscale
	// than bilinear filtering without requiring additional render targets.
	for (int y = -1; y <= 2; ++y)
	{
		float weightY = (y == -1) ? weightsY.x : (y == 0) ? weightsY.y : (y == 1) ? weightsY.z : weightsY.w;
		for (int x = -1; x <= 2; ++x)
		{
			float weightX = (x == -1) ? weightsX.x : (x == 0) ? weightsX.y : (x == 1) ? weightsX.z : weightsX.w;
			vec2 samplePosition = basePosition + vec2(float(x), float(y));
			float weight = weightX * weightY;
			vec2 sampleUV = clamp((samplePosition + 0.5) / resolution, minimumUV, maximumUV);
			accumulated += texture(MainTexture, sampleUV) * weight;
			totalWeight += weight;
		}
	}

	vec3 result = accumulated.rgb / max(totalWeight, 0.0001);
	FragColor = vec4(clamp(result, 0.0, 1.0), 1.0);
}



## ----- TECH ---------------------------------------------------------------------

technique Standard
{
	blendfunc = opaque;
	vs = Shared + Vertex;
	fs = Shared + Fragment;
	vertexattrib[0] = position;
}
