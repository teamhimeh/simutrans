/*
 * This file is part of the Simutrans project under the Artistic License.
 * (see LICENSE.txt)
 */

#ifndef FINDER_BUILDING_PLACEFINDER_H
#define FINDER_BUILDING_PLACEFINDER_H


#include "placefinder.h"
#include "../simworld.h"

/**
 * building_placefinder_t:
 *
 * Search a free site for building using function find_place().
 */
class building_placefinder_t : public placefinder_t {
protected:
	/// building to be built (for the height clearance check); NULL: only the ground below the floor is checked
	const building_desc_t *desc;
	/// only the ground below the floor is checked (not the clearance above, e.g. "ignore climates")
	bool ignore_clearance;
public:
	building_placefinder_t(karte_t *welt, sint16 radius = -1, const building_desc_t *desc_ = NULL, bool ignore_clearance_ = false) : placefinder_t(welt, radius), desc(desc_), ignore_clearance(ignore_clearance_) {}

	bool is_area_ok(koord pos, sint16 w, sint16 h, climate_bits cl) const OVERRIDE {
		return welt->square_is_free(pos, w, h, NULL, cl, desc, ignore_clearance);
	}
};

#endif
