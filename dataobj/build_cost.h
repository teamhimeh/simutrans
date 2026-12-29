/*
 * This file is part of the Simutrans project under the Artistic License.
 * (see LICENSE.txt)
 */

#ifndef DATAOBJ_BUILD_COST_H
#define DATAOBJ_BUILD_COST_H


#include "../simtypes.h"


/**
 * Breakdown of the construction costs of a building action (way, wayobj, sign, stop ...),
 * calculated before the action is done. All values are in 1/100 credits, positive values
 * are expenses (what the player pays), negative values are refunds.
 *
 * The estimates are made to match exactly what the construction itself books via
 * player_t::book_construction_costs(): if a construction code path is changed, the matching
 * estimate code (next to it) has to be changed too.
 */
struct build_cost_t
{
	/// new ways/objects/buildings and upgrades of existing ones
	sint64 building;
	/// removing trees, groundobjs, signs, wayobjs ... (also replaced ones)
	sint64 removing;
	/// changing slopes
	sint64 terraforming;
	/// extra fee for building at a stop of the public player
	sint64 public_fee;
	/// refund for upgrading an existing stop (negative)
	sint64 refund;

	/// number of tiles/objects which will be built, changed or removed
	uint32 count;

	/// the construction would stop with this error (built objects before it are counted)
	const char *error;

	build_cost_t() : building(0), removing(0), terraforming(0), public_fee(0), refund(0), count(0), error(NULL) {}

	sint64 total() const { return building + removing + terraforming + public_fee + refund; }

	void add(const build_cost_t &o)
	{
		building     += o.building;
		removing     += o.removing;
		terraforming += o.terraforming;
		public_fee   += o.public_fee;
		refund       += o.refund;
		count        += o.count;
		if(  !error  ) {
			error = o.error;
		}
	}
};

#endif
