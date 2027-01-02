// OpenBFME. GPL-3.0.
//
// Which additive surfaces are not light sources (Enhanced mode's model lamps, W3DInstancer::EmissiveLightHint). River foam, coast waves and the ripples of a
// fountain are drawn additive like a flame, but they only shimmer: dull grey sheets lying flat on the water. Presentation only.

#pragma once

#include <algorithm>

// The size of the glowing samples (Godot axes, y up) and their average colour. Flames stand up, magic and night windows have a hue, glow discs are sampled
// black at their rims and the white ones are bright: none of them is a dull grey flat sheet.
inline bool isFlatGreyShimmer(float sizeX, float sizeY, float sizeZ, float r, float g, float b)
{
	const float brightest = std::max(r, std::max(g, b));
	const float darkest = std::min(r, std::min(g, b));
	const bool flat = sizeY < 0.08f * std::max(sizeX, sizeZ);
	const bool dull = brightest > 0.20f && brightest < 0.60f;
	const bool grey = brightest - darkest < 0.12f * brightest;
	return flat && dull && grey;
}
