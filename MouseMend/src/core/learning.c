#include "learning.h"
#include "config.h"

// The bucket at which `percentile` percent of this class is at or below.
//
// Walks the histogram rather than sorting samples, because there are no samples
// to sort: the histogram is the whole record (see signal_ring.h). Returns 0 when
// the class is empty, which the caller treats as "no answer".
static uint32_t class_percentile_bucket(const SignalRing *ring, int button, SignalClass classification,
										uint32_t samples, uint32_t percentile)
{
	if (samples == 0 || percentile == 0)
		return 0;

	uint32_t target = (samples * percentile + 99u) / 100u;
	uint32_t cumulative = 0;

	for (uint32_t bucket = 1; bucket <= SIGNAL_RING_BUCKET_COUNT; bucket++)
	{
		cumulative += signal_ring_class_bucket_value(ring, button, classification, bucket);
		if (cumulative >= target)
			return bucket;
	}

	return 0;
}

uint32_t learning_suggest_threshold(const SignalRing *ring, int button,
									uint32_t current_threshold, uint32_t *out_samples)
{
	if (out_samples)
		*out_samples = 0;

	if (!ring || button < 0 || button >= MOUSE_BUTTON_COUNT)
		return 0;

	uint32_t chatter = signal_ring_class_samples(ring, button, SIGNAL_CLASS_CHATTER);
	uint32_t clicks = signal_ring_class_samples(ring, button, SIGNAL_CLASS_CLICK);

	// The count shown next to a suggestion is the evidence behind it: how many
	// chatter presses this answer came from, not how many events were seen.
	if (out_samples)
		*out_samples = chatter;

	if (chatter < LEARNING_MIN_SAMPLES || clicks < LEARNING_MIN_CLICK_SAMPLES)
		return 0;

	// How high the threshold has to be: past all but the extreme tail of this
	// switch's chatter.
	uint32_t chatter_tail = class_percentile_bucket(ring, button, SIGNAL_CLASS_CHATTER, chatter,
													LEARNING_CHATTER_PERCENTILE);

	// How high it may be: the fastest gap this user actually produces with their
	// own hand, measured on presses that followed a human press. This is the
	// number that answers "will this eat my double click", and it is the reason
	// the two classes are kept apart.
	uint32_t click_floor = class_percentile_bucket(ring, button, SIGNAL_CLASS_CLICK, clicks,
												   LEARNING_CLICK_PERCENTILE);

	if (chatter_tail == 0 || click_floor == 0)
		return 0;

	uint32_t margin = chatter_tail * LEARNING_MARGIN_PERCENT / 100u;
	if (margin < LEARNING_MARGIN_MIN_MS)
		margin = LEARNING_MARGIN_MIN_MS;

	uint32_t candidate = chatter_tail + margin;

	// The two populations have met: covering the chatter would start eating this
	// user's deliberate clicks. There is no safe value, and a number here would
	// be a lie - the honest answer is silence (the menu shows "no suggestion").
	if (candidate >= click_floor)
		return 0;

	if (current_threshold == 0)
		current_threshold = THRESHOLD_MIN_VALUE;

	// Never downward, never on its own: lowering is the only change that can
	// hurt the user immediately, and the samples behind it are, by nature,
	// biased towards the gaps the filter already rejects. Lowering stays
	// available through an explicit recalibration, not through passive data.
	if (candidate <= current_threshold)
		return 0;

	// Never wake up to a threshold that moved a lot overnight
	uint32_t ceiling = current_threshold + current_threshold / 2u;
	if (ceiling > THRESHOLD_MAX_VALUE)
		ceiling = THRESHOLD_MAX_VALUE;

	// ...and never above the fraction of this user's fastest click that leaves a
	// human sense of "it still works". 40% of the shortest observed double click
	// is far below anything a hand needs, which is what makes the suggestion
	// safe even when the estimate is a little off.
	uint32_t floor_ceiling = click_floor * LEARNING_CEILING_PERCENT / 100u;
	if (floor_ceiling < THRESHOLD_MIN_VALUE)
		floor_ceiling = THRESHOLD_MIN_VALUE;

	if (floor_ceiling < ceiling)
		ceiling = floor_ceiling;

	if (candidate > ceiling)
		candidate = ceiling;

	if (candidate <= current_threshold)
		return 0;

	return candidate;
}

void learning_advice_from_ring(LearningAdvice *advice, const SignalRing *ring,
							   const uint32_t current_thresholds[MOUSE_BUTTON_COUNT])
{
	if (!advice)
		return;

	for (int i = 0; i < MOUSE_BUTTON_COUNT; i++)
	{
		advice->suggested_ms[i] = 0;
		advice->samples[i] = 0;
	}

	advice->seq = 0;

	if (!ring || !current_thresholds)
		return;

	for (int i = 0; i < MOUSE_BUTTON_COUNT; i++)
	{
		advice->suggested_ms[i] = learning_suggest_threshold(ring, i, current_thresholds[i],
														   &advice->samples[i]);
		advice->seq += advice->samples[i];
	}
}

void learning_shadow_evaluate(const SignalRing *ring, int button, uint32_t candidate_ms,
							  uint32_t *out_would_block, uint32_t *out_would_unblock)
{
	if (out_would_block)
		*out_would_block = 0;

	if (out_would_unblock)
		*out_would_unblock = 0;

	if (!ring || button < 0 || button >= MOUSE_BUTTON_COUNT || candidate_ms == 0)
		return;

	// Corrected against the outcome the engine actually produced, not against
	// "what the class suggests it would have been": a chatter-class press that
	// already passed is not going to be unblocked by a lower candidate, and
	// counting it would inflate the number the user is asked to trust.
	for (uint32_t bucket = 1; bucket <= SIGNAL_RING_BUCKET_COUNT; bucket++)
	{
		// Delivered presses closer than the candidate would be swallowed. These
		// are real presses the user made, which is why this number is the one
		// that answers "will this hurt me".
		uint32_t delivered = signal_ring_bucket_value(ring, button, SIGNAL_CLASS_CLICK, false, bucket) +
							 signal_ring_bucket_value(ring, button, SIGNAL_CLASS_CHATTER, false, bucket);

		if (delivered != 0 && bucket <= candidate_ms && out_would_block)
			*out_would_block += delivered;

		// Blocked presses beyond the candidate would come through again.
		uint32_t swallowed = signal_ring_bucket_value(ring, button, SIGNAL_CLASS_CLICK, true, bucket) +
							 signal_ring_bucket_value(ring, button, SIGNAL_CLASS_CHATTER, true, bucket);

		if (swallowed != 0 && bucket > candidate_ms && out_would_unblock)
			*out_would_unblock += swallowed;
	}
}

uint32_t learning_advice_visible_count(const LearningAdvice *advice)
{
	// The same three buttons the menu renders and adoption touches. Side buttons
	// are excluded on purpose: their advice is real but unreachable from the
	// menu, so counting it would announce something the user cannot act on.
	static const MouseButton shown[] = {MOUSE_BUTTON_LEFT, MOUSE_BUTTON_RIGHT,
										MOUSE_BUTTON_MIDDLE};
	uint32_t count = 0;

	if (!advice)
		return 0;

	for (int k = 0; k < (int)(sizeof(shown) / sizeof(shown[0])); k++)
	{
		if (advice->suggested_ms[shown[k]] != 0)
			count++;
	}

	return count;
}
