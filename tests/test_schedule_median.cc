// Standalone regression for missing samples in saved journey and dwell times.
#include "../dataobj/schedule_entry.h"
#include <cassert>

int main()
{
	schedule_entry_t stop;
	assert(stop.get_median_journey_time() == 0);
	assert(stop.get_median_convoy_stopping_time() == 0);
	for (uint32 sample : {0u, 300u, 0u, 100u, 200u}) {
		stop.push_journey_time(sample);
	}
	assert(stop.get_median_journey_time() == 200);
	for (int i = 0; i < NUM_STOPPING_TIME_STORED - 1; ++i) {
		stop.push_convoy_stopping_time(0);
	}
	stop.push_convoy_stopping_time(27);
	assert(stop.get_median_convoy_stopping_time() == 27);
}
