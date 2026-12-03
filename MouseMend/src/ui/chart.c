#include "chart.h"

uint32_t chart_nice_ceiling(uint32_t value)
{
	if (value <= 1)
		return 1;

	// Largest power of ten not above the value, then the first of 1/2/5/10 steps
	// that covers it. Bounded so a corrupt count cannot loop forever.
	uint32_t magnitude = 1;

	while (magnitude <= 100000000u && magnitude * 10u <= value)
		magnitude *= 10u;

	static const uint32_t steps[] = {1, 2, 5, 10};

	for (int i = 0; i < (int)(sizeof(steps) / sizeof(steps[0])); i++)
	{
		if (steps[i] * magnitude >= value)
			return steps[i] * magnitude;
	}

	return 10u * magnitude;
}

int chart_bar_height(uint32_t value, uint32_t scale_max, int height)
{
	if (value == 0 || scale_max == 0 || height <= 0)
		return 0;

	uint64_t pixels = ((uint64_t)value * (uint64_t)height) / (uint64_t)scale_max;

	if (pixels == 0)
		pixels = 1;

	if (pixels > (uint64_t)height)
		pixels = (uint64_t)height;

	return (int)pixels;
}

int chart_x_for_ms(uint32_t ms, uint32_t first_ms, uint32_t last_ms, int width)
{
	if (width <= 0 || last_ms <= first_ms)
		return 0;

	if (ms < first_ms)
		ms = first_ms;

	if (ms > last_ms)
		ms = last_ms;

	const uint32_t span = last_ms - first_ms + 1;
	int x = (int)(((uint64_t)(ms - first_ms) * (uint64_t)width) / (uint64_t)span);

	if (x >= width)
		x = width - 1;

	return x;
}
