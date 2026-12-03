#pragma once

#include <stdbool.h>
#include <stdint.h>

// Arithmetic for the learning page's histogram, kept away from the drawing.
//
// The three things that can be silently wrong in a chart are which value sets the
// scale, where a bucket lands on the x axis, and how tall a bar gets. Here they are
// small pure functions with assertions; the paint code only calls them.
//
// Nothing here touches a device context, allocates, or knows what a bucket means.

// Smallest "nice" ceiling at or above value: 1, 2 or 5 times a power of ten.
//
// The chart has no numeric y axis (84 pixels, two rows), so the ceiling is what
// tells the eye how tall "full" is. A scale that ends at 37 is technically correct
// and unreadable; 40 is not.
uint32_t chart_nice_ceiling(uint32_t value);

// Bar height in pixels for value on a scale that reaches scale_max.
//
// Zero stays zero: a floored one-pixel bar would draw data that is not there, which
// is exactly the lie a chart must not tell. Any non-zero value gets at least one
// pixel, because "one sample" and "no samples" must look different.
int chart_bar_height(uint32_t value, uint32_t scale_max, int height);

// x offset (0 .. width-1) of the one-millisecond column holding ms, for an axis that
// spans first_ms .. last_ms inclusive over width pixels. Values outside the axis are
// clamped to its ends.
int chart_x_for_ms(uint32_t ms, uint32_t first_ms, uint32_t last_ms, int width);
