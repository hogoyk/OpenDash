#pragma once

namespace GameToolbox
{
	// the squared length of the vector from (xa, ya) to (xb, yb)
	float SquareDistance(float xa, float ya, float xb, float yb);

	// a turned towards b (degrees) by the shorter way, `ratio` (0..1) of the way
	float slerp(float a, float b, float ratio);
	// the same, with `ratio` the share covered per 1/60 s frame: dt is in seconds, a longer dt covers more
	float iSlerp(float a, float b, float ratio, float dt);

	// a wrapped into [0, length]
	float repeat(float a, float length);
}
