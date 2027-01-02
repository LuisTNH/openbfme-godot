// OpenBFME. GPL-3.0.
// Which additive surfaces Enhanced mode takes for a lamp (FlatGreyShimmer.h). The numbers are what the instancer samples on retail's own models.

#include "doctest.h"

#include "GodotDevice/FlatGreyShimmer.h"

TEST_CASE("enhanced lamps: the shimmer on water is none")
{
	CHECK(isFlatGreyShimmer(87, 0, 65, 0.37f, 0.37f, 0.37f)); // RIVERFOAM
	CHECK(isFlatGreyShimmer(83, 0, 76, 0.55f, 0.54f, 0.55f)); // DB_FOUNTAIN.RIPPLES
	CHECK(isFlatGreyShimmer(92, 3, 103, 0.54f, 0.54f, 0.55f)); // EBFMFOUNT.EBFMFOUNT3
}

TEST_CASE("enhanced lamps: what stands up, has a hue, is bright or is sampled at a dark rim stays one")
{
	CHECK_FALSE(isFlatGreyShimmer(87, 40, 65, 0.37f, 0.37f, 0.37f)); // a standing veil of the same grey
	CHECK_FALSE(isFlatGreyShimmer(40, 0, 40, 0.63f, 0.06f, 0.00f)); // a fortress' fire glow, lying
	CHECK_FALSE(isFlatGreyShimmer(140, 0, 140, 0.49f, 0.62f, 0.64f)); // EBFCMOAT.EBFCMOAT2, blue
	CHECK_FALSE(isFlatGreyShimmer(18, 0, 77, 0.83f, 0.82f, 0.83f)); // DWARF.ICEWALL
	CHECK_FALSE(isFlatGreyShimmer(39, 1, 40, 0.0f, 0.0f, 0.0f)); // BB_TORCH.FXGLOW, a glow disc
}
