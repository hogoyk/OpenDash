#include "math.h"
#include <algorithm>
#include <cmath>

float GameToolbox::SquareDistance(float xa, float ya, float xb, float yb)
{
	const float dx = xb - xa;
	const float dy = yb - ya;
	return dx * dx + dy * dy;
}

float GameToolbox::repeat(float a, float length)
{
	const float wraps = floorf(a / length);
	return std::clamp(a - wraps * length, 0.0f, length);
}

float GameToolbox::slerp(float a, float b, float ratio)
{
	float turn = repeat(b - a, 360.f);
	if (turn > 180.f) turn -= 360.f;   // the other way round is shorter
	return a + turn * std::clamp(ratio, 0.f, 1.f);
}

float GameToolbox::iSlerp(float a, float b, float ratio, float dt)
{
	const float frames = dt / (1.f / 60.f);
	const float kept = 1.f - ratio;
	return slerp(a, b, 1.f - powf(kept, frames));
}
