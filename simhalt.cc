/*
 * This file is part of the Simutrans project under the Artistic License.
 * (see LICENSE.txt)
 */

#include <algorithm>
#include <unordered_map>
#include <unordered_set>

#include "freight_list_sorter.h"

#include "simcity.h"
#include "simcolor.h"
#include "simconvoi.h"
#include "simdebug.h"
#include "simdepot.h"
#include "simfab.h"
#include "simhalt.h"
#include "simintr.h"
#include "simline.h"
#include "simmem.h"
#include "simmesg.h"
#include "simplan.h"
#include "player/simplay.h"
#include "gui/simwin.h"
#include "simworld.h"
#include "simware.h"

#include "bauer/hausbauer.h"
#include "bauer/goods_manager.h"

#include "descriptor/goods_desc.h"
#include "descriptor/tunnel_desc.h"

#include "boden/boden.h"
#include "boden/grund.h"
#include "boden/wasser.h"
#include "boden/wege/strasse.h"

#include "dataobj/settings.h"
#include "dataobj/schedule.h"
#include "dataobj/loadsave.h"
#include "dataobj/translator.h"
#include "dataobj/environment.h"

#include "obj/gebaeude.h"
#include "obj/label.h"
#include "obj/tunnel.h"
#include "obj/wayobj.h"

#include "gui/halt_info.h"
#include "gui/minimap.h"

#include "utils/simrandom.h"
#include "utils/simstring.h"

#include "tpl/binary_heap_tpl.h"

#include "vehicle/simvehicle.h"
#include "vehicle/pedestrian.h"

karte_ptr_t haltestelle_t::welt;

vector_tpl<halthandle_t> haltestelle_t::alle_haltestellen;

stringhashtable_tpl<halthandle_t> haltestelle_t::all_names;

// hash table only used during loading
inthashtable_tpl<sint32,halthandle_t> *haltestelle_t::all_koords = NULL;
// since size_x*size_y < 0x1000000, we have just to shift the high bits
#define get_halt_key(k,width) ( ((k).x*(width)+(k).y) /*+ ((k).z << 25)*/ )

uint8 haltestelle_t::status_step = 0;
uint8 haltestelle_t::reconnect_counter = 0;
uint8 haltestelle_t::connection_update_counter = 0;


static vector_tpl<convoihandle_t>stale_convois;
static vector_tpl<linehandle_t>stale_lines;

#ifndef UINT32_MAX
#define UINT32_MAX 4294967295u // (1<<32)-1
#endif

// The goods info which is waiting at the halt
struct halt_waiting_goods_t {
    ware_t goods;

    // The time when the cargo arrived at this stop.
    // When this is INVALID_CARGO_ARRIVED_TIME, arrived_time is not available.
    uint32 arrived_time;

    // True if the cargo walked to this stop (transit by foot). Its next leg must then be a
    // real vehicle: passengers never make two consecutive walking legs.
    // Cleared implicitly when the cargo is loaded into a vehicle.
    bool arrived_by_foot;

	halt_waiting_goods_t(const ware_t& w, uint32 t, bool by_foot = false) : goods(w), arrived_time(t), arrived_by_foot(by_foot) {}
    halt_waiting_goods_t() : arrived_time(INVALID_CARGO_ARRIVED_TIME), arrived_by_foot(false) {}
    halt_waiting_goods_t(const halt_waiting_goods_t& o) : goods(o.goods), arrived_time(o.arrived_time), arrived_by_foot(o.arrived_by_foot) {}
};


// The data structure to append and pop the cargo items with less than O(N) calculation,
// where N is the number of cargo items in the queue.
struct haltestelle_t::cargo_queue_t {
	private:
		struct item_t;
		typedef std::list<std::list<item_t>::iterator> item_iterator_list;

		struct item_t {
			cargo_item_t cargo;
			uint64 index;

			// inverted indexes
			uint32 zwischenziel_id;
			// The iterator to this item's iterator in zwischenziel_index.
			item_iterator_list::iterator zwischenziel_iter;
			uint32 ziel_id;
			// The iterator to this item's iterator in ziel_index.
			item_iterator_list::iterator ziel_iter;

			bool is_fresh;
			item_iterator_list::iterator fresh_iter;

			item_t(const cargo_item_t& c, uint64 idx): cargo(c), index(idx), is_fresh(false) {
				zwischenziel_id = c->goods.get_zwischenziel().get_id();
				ziel_id = c->goods.get_ziel().get_id();
				// Initialize iterators to empty
				zwischenziel_iter = item_iterator_list::iterator();
				ziel_iter = item_iterator_list::iterator();
				fresh_iter = item_iterator_list::iterator();
			}
		};
		std::list<item_t> cargos;

		// key: halt id to get off, value: the vector of the cargo item iterators
		std::unordered_map<uint32, item_iterator_list> zwischenziel_index;

		// key: halt id of final destination, value: the vector of the cargo item iterators
		std::unordered_map<uint32, item_iterator_list> ziel_index;

		// The set of the halt id whose ziel_index needs re-sorting.
		std::unordered_set<uint32> ziel_index_resorting_halts;

		// The set of the halt id whose zwischenziel_index needs re-sorting.
		std::unordered_set<uint32> zwischenziel_index_resorting_halts;

		item_iterator_list fresh_index;

	public:
		// Iterator wrapper class
		class iterator {
		private:
			std::list<item_t>::iterator it;
			
		public:
			iterator(std::list<item_t>::iterator iter) : it(iter) {}

			cargo_item_t& operator*() { return it->cargo; }
			cargo_item_t* operator->() { return &it->cargo; }
			const cargo_item_t* operator->() const { return &it->cargo; }

			bool operator==(const iterator& other) const { return it == other.it; }
			bool operator!=(const iterator& other) const { return !(*this == other); }
			
			iterator& operator++() { 
				++it;
				return *this;
			}
			iterator operator++(int) {
				iterator tmp(*this);
				it++;
				return tmp;
			}
			
			friend struct cargo_queue_t;
		};
		
		// Const iterator wrapper class
		class const_iterator {
		private:
			std::list<item_t>::const_iterator it;
			
		public:
			const_iterator(std::list<item_t>::const_iterator iter) : it(iter) {}

			const cargo_item_t& operator*() const { return it->cargo; }
			const cargo_item_t* operator->() const { return &it->cargo; }

			bool operator==(const const_iterator& other) const { return it == other.it; }
			bool operator!=(const const_iterator& other) const { return !(*this == other); }
			
			const_iterator& operator++() { 
				++it;
				return *this;
			}
			const_iterator operator++(int) {
				const_iterator tmp(*this);
				it++;
				return tmp;
			}
			
			friend struct cargo_queue_t;
		};

		class zwischenziel_iterator {
		private:
			item_iterator_list *list_ptr;
			item_iterator_list::iterator list_iter;
			halthandle_t zwischenziel;

		public:
			zwischenziel_iterator() : list_ptr(nullptr) {}
			zwischenziel_iterator(item_iterator_list *ptr, item_iterator_list::iterator iter, halthandle_t id)
				: list_ptr(ptr), list_iter(iter), zwischenziel(id) {}

			bool valid() const { return list_ptr != nullptr && list_iter != list_ptr->end(); }

			cargo_item_t& operator*() { return (*list_iter)->cargo; }
			cargo_item_t* operator->() { return &((*list_iter)->cargo); }

			bool operator==(const zwischenziel_iterator& other) const {
				if (list_ptr == nullptr && other.list_ptr == nullptr) return zwischenziel == other.zwischenziel;
				return zwischenziel == other.zwischenziel && list_ptr == other.list_ptr && list_iter == other.list_iter;
			}
			bool operator!=(const zwischenziel_iterator& other) const { return !(*this == other); }

			zwischenziel_iterator& operator++() {
				++list_iter;
				return *this;
			}
			zwischenziel_iterator operator++(int) {
				zwischenziel_iterator tmp(*this);
				++list_iter;
				return tmp;
			}

			halthandle_t get_zwischenziel() const { return zwischenziel; }
			uint64 get_storage_index() const { return (*list_iter)->index; }

			friend struct cargo_queue_t;
		};
		
		// Invalid iterator
		iterator end_iterator() { return iterator(cargos.end()); }

		// Invalid const iterator
		const_iterator end_iterator() const { return const_iterator(cargos.end()); }

		// Returns true if any cargo (amount > 0) waiting here has the given next hop. Read-only.
		bool has_zwischenziel(halthandle_t zwischenziel) const {
			auto it = zwischenziel_index.find(zwischenziel.get_id());
			if (it == zwischenziel_index.end()) {
				return false;
			}
			for (const auto& item_iter : it->second) {
				if (item_iter->cargo->goods.menge > 0) {
					return true;
				}
			}
			return false;
		}

		zwischenziel_iterator zwischenziel_begin(halthandle_t zwischenziel) {
			auto it = zwischenziel_index.find(zwischenziel.get_id());
			if (it == zwischenziel_index.end() || it->second.empty()) {
				return zwischenziel_iterator(nullptr, {}, zwischenziel);
			}
			return zwischenziel_iterator(&it->second, it->second.begin(), zwischenziel);
		}

		void append(const cargo_item_t& item) {
			// Create a new item in the storage
			uint64 item_index = cargos.empty() ? 0 : cargos.back().index + 1;
			cargos.push_back(item_t(item, item_index));
			std::list<item_t>::iterator item_iterator = std::prev(cargos.end());

			item_iterator_list& zwischenziel_itr_list = zwischenziel_index[item.get()->goods.get_zwischenziel().get_id()];
			zwischenziel_itr_list.push_back(item_iterator);
			item_iterator->zwischenziel_iter = std::prev(zwischenziel_itr_list.end());

			item_iterator_list& ziel_itr_list = ziel_index[item.get()->goods.get_ziel().get_id()];
			ziel_itr_list.push_back(item_iterator);
			item_iterator->ziel_iter = std::prev(ziel_itr_list.end());

			item_iterator->is_fresh = true;
			fresh_index.push_back(item_iterator);
			item_iterator->fresh_iter = std::prev(fresh_index.end());
		}

		// TODO: hide internal properties
		const std::list<std::list<item_t>::iterator>& get_ziel_iterators(halthandle_t ziel) const {
			if(ziel_index.find(ziel.get_id()) == ziel_index.end()) {
				static std::list<std::list<item_t>::iterator> empty_list;
				return empty_list; // Return an empty list if no items found
			}
			return ziel_index.at(ziel.get_id());
		}

		// Erase function compatible with slist_tpl iterators - returns iterator to next element
		iterator erase(const iterator& iter) {
			if (iter == end_iterator()) {
				return iterator(cargos.end());
			}
			// Erase from the index tables; purge map entries if now empty.
			auto& zw_list = zwischenziel_index[iter.it->zwischenziel_id];
			zw_list.erase(iter.it->zwischenziel_iter);
			if (zw_list.empty()) {
				zwischenziel_index.erase(iter.it->zwischenziel_id);
			}
			auto& ziel_list = ziel_index[iter.it->ziel_id];
			ziel_list.erase(iter.it->ziel_iter);
			if (ziel_list.empty()) {
				ziel_index.erase(iter.it->ziel_id);
			}

			if (iter.it->is_fresh) {
				fresh_index.erase(iter.it->fresh_iter);
				iter.it->is_fresh = false;
			}

			// Erase from cargos and return next iterator
			return iterator(cargos.erase(iter.it));
		}

		zwischenziel_iterator erase(const zwischenziel_iterator& iter) {
			if (!iter.valid()) {
				return iter;
			}
			// Make a local copy of the item here since it will be removed from cargos.
			item_t item_copy = **iter.list_iter;
			cargos.erase(*iter.list_iter);
			// Erase from ziel_index; purge map entry if now empty.
			auto& ziel_list = ziel_index[item_copy.ziel_id];
			ziel_list.erase(item_copy.ziel_iter);
			if (ziel_list.empty()) {
				ziel_index.erase(item_copy.ziel_id);
			}
			if (item_copy.is_fresh) {
				fresh_index.erase(item_copy.fresh_iter);
			}
			// Erase from zwischenziel_index; purge map entry if now empty.
			auto& zw_list = zwischenziel_index[item_copy.zwischenziel_id];
			auto next_itr = zw_list.erase(iter.list_iter);
			if (zw_list.empty()) {
				zwischenziel_index.erase(item_copy.zwischenziel_id);
				return zwischenziel_iterator(nullptr, {}, iter.zwischenziel);
			}
			return zwischenziel_iterator(&zw_list, next_itr, iter.zwischenziel);
		}

		void clear_fresh() {
			for (auto& item : cargos) {
				item.is_fresh = false;
			}
			fresh_index.clear();
		}

		void make_fresh(const cargo_item_t& item) {
			for (auto it = cargos.begin(); it != cargos.end(); ++it) {
				if (it->cargo == item) {
					if (!it->is_fresh) {
						it->is_fresh = true;
						fresh_index.push_back(it);
						it->fresh_iter = std::prev(fresh_index.end());
					}
					break;
				}
			}
		}

		void get_fresh_addresses(vector_tpl<sint64>& ref_addresses) const {
			for (auto it : fresh_index) {
				sint64 pointer = (sint64)it->cargo.get();
				ref_addresses.append(pointer);
			}
		}

		void fetch_loadable_fresh_goods(vector_tpl<loadable_fresh_goods_t>& to_array, const vector_tpl<halthandle_t>& destination_halts) {
			auto iterator = fresh_index.begin();
			while (iterator != fresh_index.end()) {
				auto item_iter = *iterator;
				cargo_item_t& item = item_iter->cargo;

				if (!destination_halts.is_contained(item->goods.get_zwischenziel())) {
					iterator++;
					continue;
				}

				to_array.append(loadable_fresh_goods_t(item->goods.menge, item->arrived_time));
				item_iter->is_fresh = false;
				iterator = fresh_index.erase(iterator);
			}
		}

		// Updates the storage internal index of the given iterator.
		// IMPORTANT: Call sort_indices after calling update_index for all required iterators.
		void update_index(const iterator& iter) {
			const uint32 ziel_id = iter->get()->goods.get_ziel().get_id();
			if(  iter.it->ziel_id!=ziel_id  ) {
				// Ziel changed
				// Remove from old index; purge map entry if now empty.
				auto& old_ziel_list = ziel_index[iter.it->ziel_id];
				old_ziel_list.erase(iter.it->ziel_iter);
				if (old_ziel_list.empty()) {
					ziel_index.erase(iter.it->ziel_id);
				}
				// Add to new index
				iter.it->ziel_id = ziel_id;
				item_iterator_list& ziel_itr_list = ziel_index[ziel_id];
				// Sorted later by sort_indices. Append to the last to reduce the calculation cost.
				ziel_itr_list.push_back(iter.it);
				iter.it->ziel_iter = std::prev(ziel_itr_list.end());
				ziel_index_resorting_halts.insert(ziel_id);
			}
			const uint32 zwischenziel_id = iter->get()->goods.get_zwischenziel().get_id();
			if(  iter.it->zwischenziel_id!=zwischenziel_id  ) {
				// Zwischenziel changed
				// Remove from old index; purge map entry if now empty.
				auto& old_zw_list = zwischenziel_index[iter.it->zwischenziel_id];
				old_zw_list.erase(iter.it->zwischenziel_iter);
				if (old_zw_list.empty()) {
					zwischenziel_index.erase(iter.it->zwischenziel_id);
				}
				// Add to new index
				iter.it->zwischenziel_id = zwischenziel_id;
				item_iterator_list& zwischenziel_itr_list = zwischenziel_index[zwischenziel_id];
				// Sorted later by sort_indices. Append to the last to reduce the calculation cost.
				zwischenziel_itr_list.push_back(iter.it);
				iter.it->zwischenziel_iter = std::prev(zwischenziel_itr_list.end());
				zwischenziel_index_resorting_halts.insert(zwischenziel_id);
			}
		}

		void update_index(const zwischenziel_iterator& iter) {
			update_index(iterator(*iter.list_iter));
		}

		void sort_indices() {
			// Sort the zwischenziel_index entries which need resorting
			for (uint32 halt_id : zwischenziel_index_resorting_halts) {
				item_iterator_list& list = zwischenziel_index[halt_id];
				if (list.size() <= 1) {
					continue; // No need to sort
				}
				list.sort([](const std::list<item_t>::iterator& a, const std::list<item_t>::iterator& b) {
					return a->index < b->index;
				});
			}
			zwischenziel_index_resorting_halts.clear();

			// Sort the ziel_index entries which need resorting
			for (uint32 halt_id : ziel_index_resorting_halts) {
				item_iterator_list& list = ziel_index[halt_id];
				if (list.size() <= 1) {
					continue; // No need to sort
				}
				list.sort([](const std::list<item_t>::iterator& a, const std::list<item_t>::iterator& b) {
					return a->index < b->index;
				});
			}
			ziel_index_resorting_halts.clear();
		}

		bool empty() const { return cargos.empty(); }

		uint32 get_count() const { return cargos.size(); }

		void clear() {
			cargos.clear();
			zwischenziel_index.clear();
			ziel_index.clear();
			fresh_index.clear();
		}

		// Sets all zwischenziels of the waiting items in the storage
		void get_zwischenziel_of_items(vector_tpl<halthandle_t>& zwischenziels) const {
			for(const auto& zwischenziel_index_entry : zwischenziel_index) {
				if(zwischenziel_index_entry.second.empty()) {
					continue;
				}
				const halthandle_t zwischenziel = (*zwischenziel_index_entry.second.cbegin())->cargo.get()->goods.get_zwischenziel();
				if(zwischenziel.get_id() != zwischenziel_index_entry.first) {
					dbg->error("cargo_queue_t::get_zwischenziel_of_items", "Inconsistent zwischenziel index: id %d, zwischenziel id %d", zwischenziel_index_entry.first, zwischenziel.get_id());
				}
				zwischenziels.append(zwischenziel);
			}
		}

		// Provide range-based iteration support
		iterator begin() { return iterator(cargos.begin()); }
		iterator end() { return iterator(cargos.end()); }
		const_iterator begin() const { return const_iterator(cargos.begin()); }
		const_iterator end() const { return const_iterator(cargos.end()); }
		const_iterator cbegin() const { return const_iterator(cargos.cbegin()); }
		const_iterator cend() const { return const_iterator(cargos.cend()); }
};

void haltestelle_t::reset_routing()
{
	reconnect_counter = welt->get_schedule_counter()-1;
}


#define WEIGHT_UPDATE_INTERVAL_TICKS 5000

void haltestelle_t::step_all()
{
	// tell all stale convois to reroute their goods
	if(  !stale_convois.empty()  ) {
		convoihandle_t cnv = stale_convois.pop_back();
		if(  cnv.is_bound()  ) {
			cnv->check_freight();
		}
	}
	// same for stale lines
	if(  !stale_lines.empty()  ) {
		linehandle_t line = stale_lines.pop_back();
		if(  line.is_bound()  ) {
			line->check_freight();
		}
	}

	static vector_tpl<halthandle_t>::iterator iter( alle_haltestellen.begin() );
	if (alle_haltestellen.empty()) {
		return;
	}
	static uint32 last_reconnection_started_ticks = 0;
	const uint8 schedule_counter = welt->get_schedule_counter();
	if (reconnect_counter != schedule_counter) {
		// always start with reconnection, re-routing will happen after complete reconnection
		status_step = RECONNECTING;
		reconnect_counter = schedule_counter;
		iter = alle_haltestellen.begin();
		last_reconnection_started_ticks = welt->get_ticks();
	}

	// Regurally update the connection weight only when time based routing is used.
	bool is_tbgr_used = false;
	for(  uint32 catg_idx = 0;  catg_idx < goods_manager_t::get_max_catg_index();  catg_idx++  ) {
		if(  welt->get_settings().get_time_based_routing_enabled(catg_idx)  ) {
			is_tbgr_used = true;
			break;
		}
	}
	if(  status_step==0  &&  is_tbgr_used  &&  welt->get_ticks() > last_reconnection_started_ticks + WEIGHT_UPDATE_INTERVAL_TICKS  ) {
		status_step = WEIGHT_UPDATE;
		last_reconnection_started_ticks = welt->get_ticks();
	}

	sint16 units_remaining = 128;
	for (; iter != alle_haltestellen.end(); ++iter) {
		if (units_remaining <= 0) return;

		// iterate until the specified number of units were handled
		if(  !(*iter)->step(status_step, units_remaining)  ) {
			// too much rerouted => needs to continue at next round!
			return;
		}
	}

	if (status_step == RECONNECTING || status_step == WEIGHT_UPDATE) {
		// reconnecting finished, compute connected components in one sweep
		rebuild_connected_components();
	}

	if (status_step == RECONNECTING) {
		// reroute in next call
		status_step = REROUTING;
	}
	else if (status_step == REROUTING  ||  status_step == WEIGHT_UPDATE) {
		status_step = 0;
	}
	iter = alle_haltestellen.begin();
}


void haltestelle_t::start_load_game()
{
	all_koords = new inthashtable_tpl<sint32,halthandle_t>;
}


void haltestelle_t::end_load_game()
{
	delete all_koords;
	all_koords = NULL;
}

/**
 * return an index to a halt; it is only used for old games
 * by default create a new halt if none found
 */
halthandle_t haltestelle_t::get_halt_koord_index(koord k)
{
	if(!welt->is_within_limits(k)) {
		return halthandle_t();
	}
	// check in hashtable
	halthandle_t h;
	const sint32 n = get_halt_key(koord3d(k,-128), welt->get_size().y);
	assert(all_koords);
	h = all_koords->get( n );

	if(  !h.is_bound()  ) {
		// No halts found => create one
		h = haltestelle_t::create(k, NULL );
		all_koords->set( n,  h );
	}
	return h;
}


/* we allow only for a single stop per grund
 * this will only return something if this stop belongs to same player or is public, or is a dock (when on water)
 */
halthandle_t haltestelle_t::get_halt(const koord3d pos, const player_t *player )
{
	const grund_t *gr = welt->lookup(pos);
	if(gr) {
		if(gr->get_halt().is_bound()  &&  player_t::check_owner(player,gr->get_halt()->get_owner())  ) {
			return gr->get_halt();
		}
		// no halt? => we do the water check
		if(gr->is_water()) {
			// may catch bus stops close to water ...
			const planquadrat_t *plan = welt->access(pos.get_2d());
			const uint8 cnt = plan->get_haltlist_count();
			// first check for own stop
			for(  uint8 i=0;  i<cnt;  i++  ) {
				halthandle_t halt = plan->get_haltlist()[i];
				if(  halt->get_owner()==player  &&  halt->get_station_type()&dock  ) {
					return halt;
				}
			}
			// then for public stop
			for(  uint8 i=0;  i<cnt;  i++  ) {
				halthandle_t halt = plan->get_haltlist()[i];
				if(  halt->get_owner()==welt->get_public_player()  &&  halt->get_station_type()&dock  ) {
					return halt;
				}
			}
			// so: nothing found
		}
	}
	return halthandle_t();
}


halthandle_t haltestelle_t::get_stoppable_halt(const koord3d pos, const player_t *player, const waytype_t wt )
{
	// if wt == any_wt, always return halts
	// if wt == tram_wt, searching track_wt(because tram way return track_wt).
	const grund_t *gr = welt->lookup(pos);
	if(  !gr  ) { return halthandle_t(); }
	const halthandle_t halt = gr->get_halt();
	if(  halt.is_bound() && (gr->get_weg(wt) || wt == any_wt || (wt==tram_wt && gr->get_weg(track_wt)))   ) {
		if(  halt->is_connection_allowed(player)  ) {
			return halt;
		}
	}
	if(  !gr->is_water()  ) { return halthandle_t(); }
	// no halt? => we do the water check
	// if waytype is not water_wt, return false.
	if(  wt!=water_wt && wt!=any_wt  ) {return halthandle_t(); }
	// may catch bus stops close to water ...
	const planquadrat_t *plan = welt->access(pos.get_2d());
	const uint8 cnt = plan->get_haltlist_count();
	for(  uint8 i=0;  i<cnt;  i++  ) {
		halthandle_t halt = plan->get_haltlist()[i];
		if(  halt->is_connection_allowed(player)  &&  halt->get_station_type()&dock  ) {
			return halt;
		}
	}
	// so: nothing found
	return halthandle_t();
}


koord haltestelle_t::get_basis_pos() const
{
	return get_basis_pos3d().get_2d();
}


koord3d haltestelle_t::get_basis_pos3d() const
{
	if (tiles.empty()) {
		return koord3d::invalid;
	}
	//assert(tiles.front().grund->get_pos().get_2d() == init_pos);
	return tiles.front().grund->get_pos();
}

// returns tile closest to this coordinate
grund_t *haltestelle_t::get_ground_closest_to( const koord here ) const
{
	uint32 distance = 0x7FFFFFFFu;
	grund_t *closest = NULL;
	FOR(slist_tpl<tile_t>, const& i, tiles) {
		uint32 dist = shortest_distance( i.grund->get_pos().get_2d(), here );
		if(  dist < distance  ) {
			distance = dist;
			closest = i.grund;
			if(  distance == 0  ) {
				break;
			}
		}
	}

	return closest;
}



/**
 * return the closest square that belongs to this halt
 */
koord haltestelle_t::get_next_pos( koord start ) const
{
	if(  grund_t *gr=get_ground_closest_to(start)  ) {
		return gr->get_pos().get_2d();
	}
	return koord::invalid;
}



/* Calculate and set basis position of this station
 * It is the avarage of all tiles' coordinate weighed by level of the building */
void haltestelle_t::recalc_basis_pos()
{
	sint64 cent_x, cent_y;
	cent_x = cent_y = 0;
	uint64 level_sum;
	level_sum = 0;
	FOR(slist_tpl<tile_t>, const& i, tiles) {
		if(  gebaeude_t* const gb = i.grund->find<gebaeude_t>()  ) {
			uint32 lv;
			lv = gb->get_tile()->get_desc()->get_level() + 1;
			cent_x += gb->get_pos().get_2d().x * lv;
			cent_y += gb->get_pos().get_2d().y * lv;
			level_sum += lv;
		}
	}
	koord cent;
	cent = koord((sint16)(cent_x/level_sum),(sint16)(cent_y/level_sum));

	// save old name
	plainstring name = get_name();
	// clear name at old place (and the book-keeping)
	set_name(NULL);

	if ( level_sum > 0 ) {
		grund_t *new_center = get_ground_closest_to( cent );
		if(  new_center != tiles.front().grund  &&  new_center->get_text()==NULL  ) {
			// move to new center, if there is not yet a name on it
			// keep the tile data (e.g. coverage)
			slist_tpl<tile_t>::iterator i = std::find(tiles.begin(), tiles.end(), new_center);
			tile_t const center_tile = *i;
			tiles.erase( i );
			tiles.insert( center_tile );
			init_pos = new_center->get_pos().get_2d();
		}
	}
	// .. and set name again (and do all the book-keeping)
	set_name(name);

	return;
}

/**
 * Station factory method. Returns handles instead of pointers.
 */
halthandle_t haltestelle_t::create(koord pos, player_t *player)
{
	haltestelle_t * p = new haltestelle_t(pos, player);
	return p->self;
}


/**
 * removes a ground tile from a station
 */
bool haltestelle_t::remove(player_t *player, koord3d pos)
{
	grund_t *bd = welt->lookup(pos);

	// wrong ground?
	if(bd==NULL) {
		dbg->error("haltestelle_t::remove()","illegal ground at %d,%d,%d", pos.x, pos.y, pos.z);
		return false;
	}

	halthandle_t halt = bd->get_halt();
	if(!halt.is_bound()) {
		dbg->error("haltestelle_t::remove()","no halt at %d,%d,%d", pos.x, pos.y, pos.z);
		return false;
	}

DBG_MESSAGE("haltestelle_t::remove()","removing segment from %d,%d,%d", pos.x, pos.y, pos.z);
	// otherwise there will be marked tiles left ...
	halt->mark_unmark_coverage(false);

	// only try to remove connected buildings, when still in list to avoid infinite loops
	if(  halt->rem_grund(bd)  ) {
		// remove station building?
		gebaeude_t* gb = bd->find<gebaeude_t>();
		if(gb) {
			DBG_MESSAGE("haltestelle_t::remove()",  "removing building" );
			hausbauer_t::remove( player, gb );
			bd = NULL; // no need to recalc image
			// removing the building could have destroyed this halt already
			if (!halt.is_bound()){
				return true;
			}
		}
	}

	if(!halt->existiert_in_welt()) {
DBG_DEBUG("haltestelle_t::remove()","remove last");
		// all deleted?
DBG_DEBUG("haltestelle_t::remove()","destroy");
		haltestelle_t::destroy( halt );
	}
	else {
		halt->recalc_basis_pos();
	}

	// if building was removed this is false!
	if(bd) {
		bd->calc_image();
		minimap_t::get_instance()->calc_map_pixel(pos.get_2d());
	}
	return true;
}



/**
 * Station factory method. Returns handles instead of pointers.
 */
halthandle_t haltestelle_t::create(loadsave_t *file)
{
	haltestelle_t *p = new haltestelle_t(file);
	return p->self;
}


/**
 * Station destruction method.
 */
void haltestelle_t::destroy(halthandle_t const halt)
{
	delete halt.get_rep();
}


/**
 * Station destruction method.
 * Da destroy() alle_haltestellen modifiziert kann kein Iterator benutzt
 * werden!
 */
void haltestelle_t::destroy_all()
{
	while (!alle_haltestellen.empty()) {
		halthandle_t halt = alle_haltestellen.back();
		destroy(halt);
	}
	delete all_koords;
	all_koords = NULL;
	status_step = 0;
}


haltestelle_t::haltestelle_t(loadsave_t* file)
{
	last_loading_step = welt->get_steps();

	cargo = new cargo_queue_t*[goods_manager_t::get_max_catg_index()];
	for (size_t i = 0; i < goods_manager_t::get_max_catg_index(); i++) {
		cargo[i] = NULL;
	}
	all_links = new link_t[ goods_manager_t::get_max_catg_index() ];
	staged_all_links = NULL;

	status_color = SYSCOL_TEXT_UNUSED;
	last_status_color = color_idx_to_rgb(COL_PURPLE);
	last_bar_count = 0;
	last_permissions = 0;
	last_player_count = 0;

	reconnect_counter = welt->get_schedule_counter()-1;

	enables = NOT_ENABLED;
	flags = 0;
	permissions = 0;

	sortierung = freight_list_sorter_t::by_name;
	resort_freight_info = true;

	rdwr(file);

	resize_halt_arrays(halthandle_t::get_size());
	markers[ self.get_id() ] = current_marker;

	alle_haltestellen.append(self);
}


haltestelle_t::haltestelle_t(koord k, player_t* player)
{
	self = halthandle_t(this);
	assert( !alle_haltestellen.is_contained(self) );
	alle_haltestellen.append(self);

	resize_halt_arrays(halthandle_t::get_size());
	markers[ self.get_id() ] = current_marker;

	last_loading_step = welt->get_steps();

	this->init_pos = k;
	owner = player;

	enables = NOT_ENABLED;
	flags = 0;
	permissions = 0;
	// force total re-routing
	reconnect_counter = welt->get_schedule_counter()-1;
	last_catg_index = goods_manager_t::INVALID_GOODS_INDEX;

	cargo = new cargo_queue_t*[goods_manager_t::get_max_catg_index()];
	for (size_t i = 0; i < goods_manager_t::get_max_catg_index(); i++) {
		cargo[i] = NULL;
	}
	all_links = new link_t[ goods_manager_t::get_max_catg_index() ];
	staged_all_links = NULL;

	status_color = SYSCOL_TEXT_UNUSED;
	last_status_color = color_idx_to_rgb(COL_PURPLE);
	last_bar_count = 0;
	last_permissions = 0;
	last_player_count = 0;

	sortierung = freight_list_sorter_t::by_name;
	init_financial_history();
	// Initialize permissions for a newly created halt: owner only
	set_permissions(0);
}


haltestelle_t::~haltestelle_t()
{
	assert(self.is_bound());

	// first: remove halt from all lists
	int i=0;
	while(alle_haltestellen.is_contained(self)) {
		alle_haltestellen.remove(self);
		i++;
	}
	if (i != 1) {
		dbg->error("haltestelle_t::~haltestelle_t()", "handle %i found %i times in haltlist!", self.get_id(), i );
	}

	// free name
	set_name(NULL);

	// remove from ground and planquadrat (tile) haltlists
	koord ul(32767,32767);
	koord lr(0,0);
	while(  !tiles.empty()  ) {
		grund_t *gr = tiles.remove_first().grund;
		koord pos = gr->get_pos().get_2d();
		gr->set_halt( halthandle_t() );
		// bounding box for adjustments
		ul.clip_max(pos);
		lr.clip_min(pos);
	}

	// remove from all haltlists — skip during map teardown, plan array is about to be deleted
	if(  !welt->is_destroying()  ) {
		uint16 const cov = welt->get_settings().get_max_station_coverage();
		ul.x = max(0, ul.x - cov);
		ul.y = max(0, ul.y - cov);
		lr.x = min(welt->get_size().x, lr.x + 1 + cov);
		lr.y = min(welt->get_size().y, lr.y + 1 + cov);
		for(  int y=ul.y;  y<lr.y;  y++  ) {
			for(  int x=ul.x;  x<lr.x;  x++  ) {
				planquadrat_t *plan = welt->access(x,y);
				if(plan->get_haltlist_count()>0) {
					plan->remove_from_haltlist(self);
				}
			}
		}
	}

	destroy_win( magic_halt_info + self.get_id() );

	// finally detach handle
	// before it is needed for clearing up the planqudrat and tiles
	self.detach();

	for(uint32 i=0; i<goods_manager_t::get_max_catg_index(); i++) {
		if(cargo[i]) {
			if(  !welt->is_destroying()  ) {
				for(const auto& w : *cargo[i]) {
					fabrik_t::update_transit(&w->goods, false);
				}
			}
			delete cargo[i];
		}
	}
	delete[] cargo;
	delete[] all_links;
	if(  staged_all_links  ) {
		delete[] staged_all_links;
	}

	// routes may have changed without this station ...
	if(  !welt->is_destroying()  ) {
		reconnect_factories();
	}
}


void haltestelle_t::rotate90( const sint16 y_size )
{
	init_pos.rotate90( y_size );

	// rotate cargo (good) destinations
	// iterate over all different categories
	for(uint32 i=0; i<goods_manager_t::get_max_catg_index(); i++) {
		if(cargo[i]==NULL) {
			continue;
		}
		for(haltestelle_t::cargo_queue_t::iterator ware = cargo[i]->begin(); ware != cargo[i]->end();) {
			if(ware->get()->goods.menge > 0) {
				ware->get()->goods.rotate90(y_size);
				ware++;
			} else {
				// empty => remove
				ware = cargo[i]->erase(ware);
			}
		}
	}

	// re-linking factories
	reconnect_factories();
}



const char* haltestelle_t::get_name() const
{
	const char *name = "Unknown";
	if (tiles.empty()) {
		name = "Unnamed";
	}
	else {
		grund_t* bd = welt->lookup(get_basis_pos3d());
		if(bd  &&  bd->get_flag(grund_t::has_text)) {
			name = bd->get_text();
		}
	}
	return name;
}



/**
 * Sets the name. Creates a copy of name.
 */
void haltestelle_t::set_name(const char *new_name)
{
	grund_t *gr = welt->lookup(get_basis_pos3d());
	if(gr) {
		if(gr->get_flag(grund_t::has_text)) {
			halthandle_t h = all_names.remove(gr->get_text());
			if(h!=self) {
				DBG_MESSAGE("haltestelle_t::set_name()","removing name %s already used!",gr->get_text());
			}
		}
		if(!gr->find<label_t>()) {
			gr->set_text( new_name );
			if(new_name  &&  all_names.set(gr->get_text(),self).is_bound() ) {
				DBG_MESSAGE("haltestelle_t::set_name()","name %s already used!",new_name);
			}
		}
		halt_info_t *const info_frame = dynamic_cast<halt_info_t *>( win_get_magic( magic_halt_info + self.get_id() ) );
		if(  info_frame  ) {
			info_frame->set_name( get_name() );
		}
	}
}


// makes sure this halt has a name that is not used by another halt (used after loading)
void haltestelle_t::fix_name()
{
	grund_t *gr = welt->lookup(get_basis_pos3d());
	if(  gr == NULL  ||  gr->find<label_t>()  ) {
		return;
	}
	const char *current_name = gr->get_text();
	if(  current_name  &&  strcmp(current_name, "undef") != 0  ) {
		const halthandle_t other = all_names.get(current_name);
		if(  !other.is_bound()  ||  other == self  ) {
			all_names.set( current_name, self );
			return;
		}
	}
	// missing or duplicated name: create a new unique one
	const char *type = "H";
	if(  station_type & airstop  ) {
		type = "Airport";
	}
	else if(  station_type & dock  ) {
		type = "Dock";
	}
	else if(  station_type & (railstation|monorailstop|maglevstop|narrowgaugestop)  ) {
		type = "BF";
	}
	char *new_name = create_name( get_basis_pos(), type );
	dbg->warning( "haltestelle_t::fix_name()", "name '%s' is missing or already used -> '%s'", current_name ? current_name : "(none)", new_name );
	gr->set_text( new_name );
	all_names.set( gr->get_text(), self );
	free( new_name );
}


// returns the number of % in a printf string ....
static int count_printf_param( const char *str )
{
	int count = 0;
	while( *str!=0  ) {
		if(  *str=='%'  ) {
			str++;
			if(  *str!='%'  ) {
				count++;
			}
		}
		str ++;
	}
	return count;
}


// creates stops with unique! names
char* haltestelle_t::create_name(koord const k, char const* const typ)
{
	int const lang = welt->get_settings().get_name_language_id();
	stadt_t *stadt = welt->find_nearest_city(k);
	const char *stop = translator::translate(typ,lang);
	cbuffer_t buf;

	// this fails only, if there are no towns at all!
	if(stadt==NULL) {
		for(  uint32 i=1;  i<65536;  i++  ) {
			// get a default name
			buf.printf( translator::translate("land stop %i %s",lang), i, stop );
			if(  !all_names.get(buf).is_bound()  ) {
				return strdup(buf);
			}
			buf.clear();
		}
		return strdup("Unnamed");
	}

	// now we have a city
	const char *city_name = stadt->get_name();
	sint16 li_gr = stadt->get_linksoben().x - 2;
	sint16 re_gr = stadt->get_rechtsunten().x + 2;
	sint16 ob_gr = stadt->get_linksoben().y - 2;
	sint16 un_gr = stadt->get_rechtsunten().y + 2;

	// strings for intown / outside of town
	const bool inside = (li_gr < k.x  &&  re_gr > k.x  &&  ob_gr < k.y  &&  un_gr > k.y);
	const bool suburb = !inside  &&  (li_gr - 6 < k.x  &&  re_gr + 6 > k.x  &&  ob_gr - 6 < k.y  &&  un_gr + 6 > k.y);

	if (!welt->get_settings().get_numbered_stations()) {
		static const koord next_building[24] = {
			koord( 0, -1), // north
			koord( 1,  0), // east
			koord( 0,  1), // south
			koord(-1,  0), // west
			koord( 1, -1), // northeast
			koord( 1,  1), // southeast
			koord(-1,  1), // southwest
			koord(-1, -1), // northwest
			koord( 0, -2), // double nswo
			koord( 2,  0),
			koord( 0,  2),
			koord(-2,  0),
			koord( 1, -2), // all the remaining 3s
			koord( 2, -1),
			koord( 2,  1),
			koord( 1,  2),
			koord(-1,  2),
			koord(-2,  1),
			koord(-2, -1),
			koord(-1, -2),
			koord( 2, -2), // and now all buildings with distance 4
			koord( 2,  2),
			koord(-2,  2),
			koord(-2, -2)
		};

		// standard names:
		// order: factory, attraction, direction, normal name
		// first we try a factory name

		// is there a translation for factory defined?
		const char *fab_base_text = "%s factory %s %s";
		const char *fab_base = translator::translate(fab_base_text,lang);
		if(  fab_base_text != fab_base  ) {
			slist_tpl<fabrik_t *>fabs;
			if (self.is_bound()) {
				// first factories (so with same distance, they have priority)
				int this_distance = 999;
				FOR(slist_tpl<fabrik_t*>, const f, get_fab_list()) {
					int distance = koord_distance(f->get_pos().get_2d(), k);
					if(  distance < this_distance  ) {
						fabs.insert(f);
						this_distance = distance;
					}
					else {
						fabs.append(f);
					}
				}
			}
			else {
				// since the distance are presorted, we can just append for a good choice ...
				for(  int test=0;  test<24;  test++  ) {
					fabrik_t *fab = fabrik_t::get_fab(k+next_building[test]);
					if(fab  &&  fabs.is_contained(fab)) {
						fabs.append(fab);
					}
				}
			}

			// are there fabs?
			FOR(slist_tpl<fabrik_t*>, const f, fabs) {
				// with factories
				buf.printf(fab_base, city_name, f->get_name(), stop);
				if(  !all_names.get(buf).is_bound()  ) {
					return strdup(buf);
				}
				buf.clear();
			}
		}

		// no fabs or all names used up already
		// is there a translation for buildings defined?
		const char *building_base_text = "%s building %s %s";
		const char *building_base = translator::translate(building_base_text,lang);
		if(  building_base_text != building_base  ) {
			// check for other special building (townhall, monument, tourist attraction)
			for (int i=0; i<24; i++) {
				grund_t *gr = welt->lookup_kartenboden( next_building[i] + k);
				if(gr==NULL) {
					continue;
				}
				if(gr->get_typ()!=grund_t::fundament) {
					// no building here
					if (gr->get_depot()!=NULL) {
						// we find depot, we set depot name
						const char *building_name = NULL;
						building_name = gr->get_depot()->get_name();
						// now we have a name: try it
						buf.printf( building_base, city_name, building_name, stop );
						if(  !all_names.get(buf).is_bound()  ) {
							return strdup(buf);
						}
						buf.clear();
					}
					continue;
				}
				// since closes coordinates are tested first, we do not need to not sort this
				const char *building_name = NULL;
				const gebaeude_t* gb = gr->find<gebaeude_t>();
				if(gb==NULL) {
					// field may have foundations but no building
					continue;
				}
				// now we have a building here
				if (gb->is_monument()) {
					building_name = translator::translate(gb->get_name(),lang);
				}
				else if (gb->is_townhall() ||
					gb->get_tile()->get_desc()->get_type() == building_desc_t::attraction_land || // land attraction
					gb->get_tile()->get_desc()->get_type() == building_desc_t::attraction_city) { // town attraction
					building_name = make_single_line_string(translator::translate(gb->get_tile()->get_desc()->get_name(),lang), 2);
				}
				else {
					// normal town house => not suitable for naming
					continue;
				}
				// now we have a name: try it
				buf.printf( building_base, city_name, building_name, stop );
				if(  !all_names.get(buf).is_bound()  ) {
					return strdup(buf);
				}
				buf.clear();
			}
		}

		// if there are street names, use them
		if(  inside  ||  suburb  ) {
			const vector_tpl<char*>& street_names( translator::get_street_name_list() );
			// make sure we do only ONE random call regardless of how many names are available (to avoid desyncs in network games)
			if(  const uint32 count = street_names.get_count()  ) {
				uint32 idx = simrand( count );
				static const uint32 some_primes[] = { 19, 31, 109, 199, 409, 571, 631, 829, 1489, 1999, 2341, 2971, 3529, 4621, 4789, 7039, 7669, 8779, 9721 };
				// find prime that does not divide count
				uint32 offset = 1;
				for(uint8 i=0; i<lengthof(some_primes); i++) {
					if (count % some_primes[i]!=0) {
						offset = some_primes[i];
						break;
					}
				}
				// as count % offset != 0 we are guaranteed to test all street names
				for(uint32 i=0; i<count; i++) {
					buf.clear();
					if (cbuffer_t::check_format_strings("%s %s", street_names[idx])) {
						buf.printf( street_names[idx], city_name, stop );
						if(  !all_names.get(buf).is_bound()  ) {
							return strdup(buf);
						}
					}
					idx = (idx+offset) % count;
				}
				buf.clear();
			}
			else {
				/* the one random call to avoid desyncs */
				simrand(5);
			}
		}

		// still all names taken => then try the normal naming scheme ...
		char numbername[10];
		if(inside) {
			strcpy( numbername, "0center" );
		} else if(suburb) {
			// close to the city we use a different scheme, with suburbs
			strcpy( numbername, "0suburb" );
		}
		else {
			strcpy( numbername, "0extern" );
		}

		const char *dirname = NULL;
		static const char *diagonal_name[4] = { "nordwest", "nordost", "suedost", "suedwest" };
		static const char *direction_name[4] = { "nord", "ost", "sued", "west" };

		uint8 const rot = welt->get_settings().get_rotation();
		if (k.y < ob_gr  ||  (inside  &&  k.y*3 < (un_gr+ob_gr+ob_gr))  ) {
			if (k.x < li_gr) {
				dirname = diagonal_name[(4 - rot) % 4];
			}
			else if (k.x > re_gr) {
				dirname = diagonal_name[(5 - rot) % 4];
			}
			else {
				dirname = direction_name[(4 - rot) % 4];
			}
		} else if (k.y > un_gr  ||  (inside  &&  k.y*3 > (un_gr+un_gr+ob_gr))  ) {
			if (k.x < li_gr) {
				dirname = diagonal_name[(3 - rot) % 4];
			}
			else if (k.x > re_gr) {
				dirname = diagonal_name[(6 - rot) % 4];
			}
			else {
				dirname = direction_name[(6 - rot) % 4];
			}
		} else {
			if (k.x <= stadt->get_pos().x) {
				dirname = direction_name[(3 - rot) % 4];
			}
			else {
				dirname = direction_name[(5 - rot) % 4];
			}
		}
		dirname = translator::translate(dirname,lang);

		// Try everything to get a unique name
		while(true) {
			// well now try them all from "0..." over "9..." to "A..." to "Z..."
			for(  int i=0;  i<10+26;  i++  ) {
				numbername[0] = i<10 ? '0'+i : 'A'+i-10;
				const char *base_name = translator::translate(numbername,lang);
				if(base_name==numbername) {
					// not translated ... try next
					continue;
				}
				// allow for names without direction
				uint8 count_s = count_printf_param( base_name );
				if(count_s==3) {
					if (cbuffer_t::check_format_strings("%s %s %s", base_name) ) {
						// ok, try this name, if free ...
						buf.printf( base_name, city_name, dirname, stop );
					}
				}
				else {
					if (cbuffer_t::check_format_strings("%s %s", base_name) ) {
						// ok, try this name, if free ...
						buf.printf( base_name, city_name, stop );
					}
				}
				if(  buf.len()>0  &&  !all_names.get(buf).is_bound()  ) {
					return strdup(buf);
				}
				buf.clear();
			}
			// here we did not find a suitable name ...
			// ok, no suitable city names, try the suburb ones ...
			if(  strcmp(numbername+1,"center")==0  ) {
				strcpy( numbername, "0suburb" );
			}
			// ok, no suitable suburb names, try the external ones (if not inside city) ...
			else if(  strcmp(numbername+1,"suburb")==0  &&  !inside  ) {
				strcpy( numbername, "0extern" );
			}
			else {
				// no suitable unique name found at all ...
				break;
			}
		}
	}

	/* so far we did not found a matching station name
	 * as a last resort, we will try numbered names
	 * (or the user requested this anyway)
	 */

	// strings for intown / outside of town
	const char *base_name = translator::translate( inside ? "%s city %d %s" : "%s land %d %s", lang);

	// finally: is there a stop with this name already?
	for(  uint32 i=1;  i<65536;  i++  ) {
		buf.printf( base_name, city_name, i, stop );
		if(  !all_names.get(buf).is_bound()  ) {
			return strdup(buf);
		}
		buf.clear();
	}

	// emergency measure: But before we should run out of handles anyway ...
	assert(0);
	return strdup("Unnamed");
}



// add convoi to loading
void haltestelle_t::request_loading( convoihandle_t cnv )
{
	if(  !loading_here.is_contained( cnv )  ) {
		loading_here.append( cnv );
	}
	if(  last_loading_step != welt->get_steps()  ) {
		last_loading_step = welt->get_steps();
		// now iterate over all convois
		for(  vector_tpl<convoihandle_t>::iterator i = loading_here.begin(); i != loading_here.end();  ) {
			convoihandle_t const c = *i;
			if (c.is_bound() && c->is_loading()) {
				// now we load into convoi
				const uint32 halt_length_for_convoy = c->calc_available_halt_length_in_vehicle_steps(c->front()->get_pos(), c->front()->get_direction());
				c->hat_gehalten(self, halt_length_for_convoy);
			}
			if (c.is_bound() && c->is_loading()) {
				++i;
			}
			else {
				i = loading_here.erase( i );
			}
		}
	}
}



bool haltestelle_t::has_available_network(const player_t* player, uint16 catg_index) const
{
	if(!player_t::check_owner( player, owner )) {
		return false;
	}
	if(  catg_index != goods_manager_t::INDEX_NONE  &&  !is_enabled(catg_index)  ) {
		return false;
	}
	// Check if there is a player's line
	FOR(vector_tpl<linehandle_t>, const l, registered_lines) {
		if(  l->get_owner() == player  &&  l->count_convoys()>0  ) {
			if(  catg_index == goods_manager_t::INDEX_NONE  ) {
				return true;
			}
			else if(  l->get_goods_catg_index().is_contained(catg_index)) {
				return true;
			}
		}
	}
	// Check lineless convoys
	FOR( vector_tpl<convoihandle_t>, cnv, registered_convoys ) {
		if(  cnv->get_owner() == player  &&  cnv->get_state() != convoi_t::INITIAL  ) {
			if(  catg_index == goods_manager_t::INDEX_NONE  ) {
				return true;
			}
			else if(  cnv->get_goods_catg_index().is_contained(catg_index)  ) {
				return true;
			}
		}
	};
	return false;
}




bool haltestelle_t::step(uint8 what, sint16 &units_remaining)
{
	switch(what) {
		case RECONNECTING:
		case WEIGHT_UPDATE:
			units_remaining -= (rebuild_connections()/256)+2;
			break;
		case REROUTING:
			if(  !reroute_goods(units_remaining)  ) {
				return false;
			}
			recalc_status();
			break;
		default:
			break;
	}
	return true;
}



/**
 * Called every month
 */
void haltestelle_t::new_month()
{
	if(  welt->get_active_player()==owner  &&  status_color==color_idx_to_rgb(COL_RED)  ) {
		cbuffer_t buf;
		buf.printf( translator::translate("%s\nis crowded."), get_name() );
		welt->get_message()->add_message(buf, get_basis_pos(),message_t::full|message_t::expire_after_one_month_flag, PLAYER_FLAG|owner->get_player_nr(), IMG_EMPTY );
		enables &= (PAX|POST|WARE);
	}

	// roll financial history
	for (int j = 0; j<MAX_HALT_COST; j++) {
		for (int k = MAX_MONTHS-1; k>0; k--) {
			financial_history[k][j] = financial_history[k-1][j];
		}
		financial_history[0][j] = 0;
	}
	// number of waiting should be constant ...
	financial_history[0][HALT_WAITING] = financial_history[1][HALT_WAITING];

	// update departure slot if ticks is updated (avoid overflow)
	if(  welt->get_ticks()<welt->ticks_per_world_month  ) {
		for (uint32 i = 0; i < DST_SIZE; ++i) {
			for (departure_t &slot : departure_slot_table[i]) {
				slot.dep_tick %= welt->ticks_per_world_month;
				slot.exp_tick %= welt->ticks_per_world_month;
			}
		}
	}

}


void haltestelle_t::book_pax_boarding_revenue(uint16 boarded_pax)
{
	const sint32 base = welt->get_settings().get_base_revenue_from_halt();
	if(  base <= 0  ||  boarded_pax == 0  ) {
		return;
	}
	if(  is_overcrowded( goods_manager_t::passengers->get_index() )  ) {
		return;
	}
	// Sum level contributions only from buildings that can handle passengers
	// (enabled == NOT_ENABLED means all goods; enabled & PAX means explicitly passenger-capable).
	// Buildings that only handle post or freight are excluded.
	sint32 capacity_factor = 0;
	FOR(slist_tpl<tile_t>, const& t, tiles) {
		if(  gebaeude_t* const gb = t.grund->find<gebaeude_t>()  ) {
			const building_desc_t *desc = gb->get_tile()->get_desc();
			if(  desc  ) {
				const uint8 enabled = desc->get_enabled();
				if(  enabled == NOT_ENABLED  ||  (enabled & PAX)  ) {
					sint32 lv = (sint32)desc->get_level() - 3;
					if(  lv > 0  ) { capacity_factor += min(lv / 2 + 1, 2); }
				}
			}
		}
		// we set max value of revenue
		if(  capacity_factor>=50  ) {
			capacity_factor = 50;
			break;
		}
	}
	if(  capacity_factor > 0  ) {
		sint64 revenue = (sint64)base * capacity_factor * (sint64)boarded_pax / 10000;
		owner->book_revenue( revenue, get_basis_pos(), ignore_wt, goods_manager_t::passengers->get_index() );
		financial_history[0][HALT_REVENUE] += revenue;
	}
}



/**
 * Called after schedule calculation of all stations is finished
 * will distribute the goods to changed routes (if there are any)
 * returns true upon completion
 */
bool haltestelle_t::reroute_goods(sint16 &units_remaining)
{
	if(  last_catg_index==goods_manager_t::INVALID_GOODS_INDEX  ) {
		last_catg_index = 0;
	}

	for(  ; last_catg_index<goods_manager_t::get_max_catg_index(); last_catg_index++) {

		if(  units_remaining<=0  ) {
			return false;
		}
		if(  !cargo[last_catg_index]  ) {
			continue;
		}

		// first: clean out the array
		cargo_queue_t * warray = cargo[last_catg_index];
		for (  cargo_queue_t::iterator ware = warray->begin(); ware!=warray->end();  ) {
			const ware_t& goods = ware->get()->goods;
			if(  goods.menge==0  ) {
				ware = warray->erase(ware);
				continue;
			}
			// since also the factory halt list is added to the ground, we can use just this ...
			else if(  welt->access(goods.get_zielpos())->is_connected(self)  ) {
				// we are already there!
				if(  goods.to_factory  ) {
					liefere_an_fabrik(goods);
				}
				ware = warray->erase(ware);
				continue;
			}
			ware ++;
		}

		// delete, if nothing connects here
		if(  warray->empty()  &&  all_links[last_catg_index].connections.empty()  ) {
			// no connections from here => delete
			delete cargo[last_catg_index];
			cargo[last_catg_index] = NULL;
			continue;
		}

		// if something left
		// re-route goods to adapt to changes in world layout,
		// remove all goods whose destination was removed from the map
		for(  cargo_queue_t::iterator ware = warray->begin();  ware!=warray->end();  ) {
			ware_t& goods = ware->get()->goods;
			// Waiting goods which walked here keep their planned route as long as it is valid,
			// and if it is not, the new route must not start with another walking leg.
			const bool arrived_by_foot = ware->get()->arrived_by_foot;
			if(  arrived_by_foot ? !is_route_search_needed_after_walk(goods) : !is_route_search_needed(goods)  ) {
				// The planned route is kept (TBGR). But its next hop may have turned into a
				// walking connection meanwhile (e.g. all convoys serving it were sold), and no
				// vehicle fetches goods for a foot-only leg: walk them now, as below.
				// (Walked-in goods never get here with a walking next hop, see
				// is_route_search_needed_after_walk().)
				if(  !arrived_by_foot  &&  try_foot_transit(goods)  ) {
					ware = warray->erase(ware);
				}
				else {
					ware++;
				}
				continue;
			}
			search_route_resumable(goods, arrived_by_foot);
			if(  goods.get_ziel()==halthandle_t()  ) {
				// remove invalid destinations
				fabrik_t::update_transit( &goods, false);
				ware = warray->erase(ware);
			}
			else if(  try_foot_transit(goods, arrived_by_foot ? 1 : 0)  ) {
				// The (re-)routed next hop is a walking connection. No vehicle ever fetches
				// ware bound for a foot-only leg, so it must be walked immediately here rather
				// than left queued forever. try_foot_transit() has already forwarded it to the
				// next halt's own waiting queue, so drop our (now stale) copy of it.
				ware = warray->erase(ware);
			}
			else {
				warray->update_index(ware);
				ware++;
			}
		}
		warray->sort_indices(); // Required to call after calling update_index()
	}
	// likely the display must be updated after this
	resort_freight_info = true;
	last_catg_index = goods_manager_t::INVALID_GOODS_INDEX; // all categories are rerouted
	return true; // all updated ...
}



/*
 * connects a factory to a halt
 */
bool haltestelle_t::connect_factory(fabrik_t *fab)
{
	if(!fab_list.is_contained(fab)) {
		// water factories can only connect to docks
		if(  fab->get_desc()->get_placement() != factory_desc_t::Water  ||  (station_type & dock) > 0  ) {
			// do no link to oil rigs via stations ...
			fab_list.insert(fab);
			return true;
		}
	}
	return false;
}


void haltestelle_t::reconnect_factories()
{
	// unlink all
	FOR(slist_tpl<fabrik_t*>, const f, fab_list) {
		f->unlink_halt(self);
	}
	fab_list.clear();

	// then reconnect
	FOR(slist_tpl<tile_t>, const& i, tiles) {
		koord const p = i.grund->get_pos().get_2d();

		sint16 const reach = get_tile_reach(i);
		for(  sint16 y = -reach;  y <= reach;  y++  ) {
			for(  sint16 x = -reach;  x <= reach;  x++  ) {
				koord const q = p + koord(x, y);
				if(  !is_tile_covering(i, q)  ) {
					continue;
				}
				fabrik_t *fab = fabrik_t::get_fab(q);
				if(  fab  &&  connect_factory(fab)  ) {
					// also connect the factory to this halt
					fab->link_halt(self);
				}
			}
		}
	}
}


void haltestelle_t::set_permissions(uint64 perms)
{
	if(  !owner  ||  owner->is_public_service()  ) {
		permissions = ~(uint64)0;
	}
	else {
		permissions = perms | ((uint64)1 << owner->get_player_nr());
	}
	if(  rebuilt_schedule_registration()  ) {
		welt->set_schedule_counter();
	}
}


bool haltestelle_t::rebuilt_schedule_registration()
{
	bool change = false;

	// Remove lines/convoys from players who no longer have permission
	for(  int i = registered_lines.get_count()-1;  i >= 0;  i--  ) {
		if(  !is_connection_allowed( registered_lines[i]->get_owner() )  ) {
			stale_lines.append_unique( registered_lines[i] );
			registered_lines.remove_at(i);
			change = true;
		}
	}
	for(  int i = registered_convoys.get_count()-1;  i >= 0;  i--  ) {
		if(  !is_connection_allowed( registered_convoys[i]->get_owner() )  ) {
			stale_convois.append_unique( registered_convoys[i] );
			registered_convoys.remove_at(i);
			change = true;
		}
	}

	// Add lines/convoys for newly permitted players
	vector_tpl<linehandle_t> check_line(0);
	for(  uint8 i = 0;  i < MAX_PLAYER_COUNT;  i++  ) {
		player_t *player = welt->get_player(i);
		if(  player  &&  is_connection_allowed(player)  ) {
			player->simlinemgmt.get_lines(simline_t::line, &check_line);
			FOR(  vector_tpl<linehandle_t>, const j, check_line  ) {
				if(  !registered_lines.is_contained(j)  &&  j->count_convoys() > 0  ) {
					FOR(  minivec_tpl<schedule_entry_t>, const& k, j->get_schedule()->get_entries()  ) {
						if(  get_stoppable_halt(k.pos, player, j->get_schedule()->get_waytype()) == self  ) {
							registered_lines.append(j);
							change = true;
							break;
						}
					}
				}
			}
		}
	}
	FOR(  vector_tpl<convoihandle_t>, const cnv, welt->convoys()  ) {
		if(  !cnv->get_line().is_bound()  &&  is_connection_allowed(cnv->get_owner())  &&  !registered_convoys.is_contained(cnv)  ) {
			if(  const schedule_t *const schedule = cnv->get_schedule()  ) {
				FOR(  minivec_tpl<schedule_entry_t>, const& k, schedule->get_entries()  ) {
					if(  get_stoppable_halt(k.pos, cnv->get_owner(), schedule->get_waytype()) == self  ) {
						registered_convoys.append(cnv);
						change = true;
						break;
					}
				}
			}
		}
	}

	return change;
}


/*
 * removes factory to a halt
 */
void haltestelle_t::remove_fabriken(fabrik_t *fab)
{
	fab_list.remove(fab);
}


// A helper method of rebuild_connections() when the time based goods routing is enabled.
// Returns the estimated waiting time for the given schedule, for the given index halt.
// The base waiting ticks is added as a waiting time.
uint32 estimated_waiting_ticks(const schedule_t* schedule, uint8 index) {
	const schedule_entry_t schedule_entry = schedule->at(index);
	const uint32 average_waiting_time = schedule_entry.get_average_waiting_time();
	const uint32 base_waiting_ticks = world()->get_settings().get_base_waiting_ticks(schedule->get_waytype());
	const uint32 additional_ticks_by_schedule = (uint64)schedule->get_additional_base_waiting_time() * world()->ticks_per_world_month / world()->get_settings().get_spacing_shift_divisor();
	return average_waiting_time + base_waiting_ticks + additional_ticks_by_schedule;
}


/**
 * Rebuilds the list of connections to directly reachable halts
 * Returns the number of stops considered
 */
#define WEIGHT_WAIT welt->get_settings().get_routecost_wait()
#define WEIGHT_HALT welt->get_settings().get_routecost_halt()
// the minimum weight of a connection from a transfer halt
#define WEIGHT_MIN (WEIGHT_WAIT+WEIGHT_HALT)
sint32 haltestelle_t::rebuild_connections()
{
	// These variables are for calculating is_transfer. They are indexed by goods category
	// index, so they are sized at runtime: there can be as many categories as there are goods,
	// and an array for the worst case would be far too big to build on every call.
	const uint32 catg_count = goods_manager_t::get_max_catg_index();
	// halts which either immediately precede or succeed self halt in serving schedules
	vector_tpl<halthandle_t> *consecutive_halts = new vector_tpl<halthandle_t>[catg_count];
	// halts which either immediately precede or succeed self halt in currently processed schedule
	vector_tpl<halthandle_t> *consecutive_halts_schedule = new vector_tpl<halthandle_t>[catg_count];
	// remember max number of consecutive halts for one schedule
	uint8 *max_consecutive_halts_schedule = new uint8[catg_count]();
	// previous halt supporting the ware categories of the serving line
	halthandle_t *previous_halt = new halthandle_t[catg_count];

	// first, remove all old entries
	if(  staged_all_links  ) {
		// rebuild_connections() is called before the staged links are commited.
		delete[] staged_all_links;
	}
	staged_all_links = new link_t[ goods_manager_t::get_max_catg_index() ];
	resort_freight_info = true; // might result in error in routing

	last_catg_index = goods_manager_t::INVALID_GOODS_INDEX; // must reroute everything
	sint32 connections_searched = 0;

// DBG_MESSAGE("haltestelle_t::rebuild_destinations()", "Adding new table entries");

	const player_t *owner;
	schedule_t *schedule;
	const vector_tpl<uint16> *goods_catg_index;
	sint32 speedbonus_kmh = 0;
	traveler_t traveler;

	vector_tpl<uint16> supported_catg_index(32);

	/*
	 * In the first loops:
	 * lines==true => search for lines
	 * After this:
	 * lines==false => search for single convoys without lines
	 */
	bool lines = true;
	uint32 current_index = 0;
	// Is unload_all applied for this halt?
	// HACK: When unload_all, no_load or no_unload is applied, is_transfer is true regardless of connections.
	bool force_transfer_search = false;
	while(  lines  ||  current_index < registered_convoys.get_count()  ) {
		// Now, collect the "schedule", "owner" and "add_catg_index" from line resp. convoy.
		if(  lines  ) {
			if(  current_index >= registered_lines.get_count()  ) {
				// We have looped over all lines.
				lines = false;
				current_index = 0; // start over for registered lineless convoys
				continue;
			}

			const linehandle_t line = registered_lines[current_index];
			++current_index;

			owner = line->get_owner();
			schedule = line->get_schedule();
			goods_catg_index = &line->get_goods_catg_index();
			const sint32 line_speedbonus_kmh = line->get_finance_history(1, LINE_MAXSPEED);
			if(  line_speedbonus_kmh > 0  ) {
				speedbonus_kmh = line_speedbonus_kmh;
			}
			else {
				// use speed bonus of the convoy
				FOR(vector_tpl<convoihandle_t>, const cnv, line->get_convoys()) {
					if(  !cnv.is_bound()  ) { continue; }
					const sint32 cnv_speedbonus_kmh = cnv->get_speedbonus_kmh();
					if(  cnv_speedbonus_kmh > 0  ) {
						speedbonus_kmh = cnv_speedbonus_kmh;
						break;
					}
				}
				if(  speedbonus_kmh == 0  ) {
					speedbonus_kmh = 10; // To avoid zero division
				}
			}
			traveler = line;
		}
		else {
			const convoihandle_t cnv = registered_convoys[current_index];
			++current_index;

			owner = cnv->get_owner();
			schedule = cnv->get_schedule();
			goods_catg_index = &cnv->get_goods_catg_index();
			speedbonus_kmh = max(cnv->get_speedbonus_kmh(), 10); // To avoid zero division
			traveler = cnv;
		}

		if(  schedule->is_temporary()  ) {
			// this schedule does not affect connection calculation.
			continue;
		}

		// find the index from which to start processing
		uint8 start_index = 0;
		while(  start_index < schedule->get_count()  &&  get_stoppable_halt( schedule->at(start_index).pos, owner, schedule->get_waytype() ) != self  ) {
			++start_index;
		}
		if(  start_index==schedule->get_count()  ) {
			// self halt entry was not found.
			dbg->error("haltestelle_t::rebuild_connections()", "The self halt was not found for the schedule at %s. Type: %d, number of halts: %d", get_name(), schedule->get_type(), schedule->get_count());
			continue;
		}
		++start_index;	// the next index after self halt; it's okay to be out-of-range

		// determine goods category indices supported by this halt
		supported_catg_index.clear();
		FOR(vector_tpl<uint16>, const catg_index, *goods_catg_index) {
			if(  is_enabled(catg_index)  ) {
				supported_catg_index.append(catg_index);
				previous_halt[catg_index] = self;
				consecutive_halts_schedule[catg_index].clear();
			}
		}

		if(  supported_catg_index.empty()  ) {
			// this halt does not support the goods categories handled by the line/lineless convoy
			continue;
		}

		INT_CHECK("simhalt.cc 612");

		// now we add the schedule to the connection array
		const schedule_entry_t start_entry = schedule->at(start_index-1);

		// We calculate the connection weight by both route cost and journey time,
		// because it depends on the routing configuration for the goods category.
		sint32 aggregate_weight_rc; // weight by route cost. WEIGHT_HALT + WEIGHT_WAIT * (stops count)
		sint32 aggregate_weight_jt; // weight by journey time. (average goods waiting time) + (median journey time)
		// the journey time of the first entry contains the stopping time at the starting point, which should be excluded.
		const auto calc_initial_journey_weight = [&](uint8 entry_index) -> sint32 {
			const sint64 waiting_ticks = estimated_waiting_ticks(schedule, entry_index);
			const sint64 stopping_ticks = schedule->at(entry_index).get_median_convoy_stopping_time();
			const sint64 initial_weight = waiting_ticks - stopping_ticks;
			// Using negative weight breaks Dijkstra.
			return initial_weight > 0 ? (sint32)initial_weight : 0;
		};

		aggregate_weight_jt = calc_initial_journey_weight(start_index-1);
		aggregate_weight_rc = WEIGHT_WAIT;

		bool no_load_section = start_entry.is_no_load() || start_entry.is_temp_load();
		force_transfer_search |= (start_entry.is_unload_all()  ||  start_entry.is_no_load()  ||  start_entry.is_no_unload()  ||  start_entry.is_temp_load()  ||  start_entry.is_temp_unload_all());
		uint8 interval = 0;
		for(  uint8 j=0;  j<schedule->get_count();  ++j  ) {
			const uint8 current_entry_index = (start_index+j)%schedule->get_count();
			const schedule_entry_t current_entry = schedule->at(current_entry_index);
			halthandle_t current_halt = get_stoppable_halt(current_entry.pos, owner, schedule->get_waytype() );
			if(  !current_halt.is_bound()  ) {
				// ignore way points.
				// just count the journey time
				aggregate_weight_jt += schedule->get_median_journey_time(current_entry_index, speedbonus_kmh);
				continue;
			}
			if(  current_halt == self  ) {
				// check for consecutive halts which precede self halt
				FOR(vector_tpl<uint16>, const catg_index, supported_catg_index) {
					if(  previous_halt[catg_index]!=self  ) {
						consecutive_halts[catg_index].append_unique(previous_halt[catg_index]);
						consecutive_halts_schedule[catg_index].append_unique(previous_halt[catg_index]);
						previous_halt[catg_index] = self;
					}
				}
				// reset aggregate weight
				aggregate_weight_jt = calc_initial_journey_weight(current_entry_index);
				aggregate_weight_rc = WEIGHT_WAIT;
			 	force_transfer_search |= (current_entry.is_unload_all()  ||  current_entry.is_no_load()  ||  current_entry.is_no_unload()  ||  current_entry.is_temp_load()  ||  current_entry.is_temp_unload_all());
				// If loading is allowed at somewhere by here, we still need to connect the further halts.
				// Reset no_load_section to false in case that we can load here.
				no_load_section &= (current_entry.is_no_load()||current_entry.is_temp_load());
				interval = 0;
				continue;
			}

			// Add weight
			aggregate_weight_jt += schedule->get_median_journey_time(current_entry_index, (uint32)speedbonus_kmh);
			aggregate_weight_rc += WEIGHT_HALT;

			if(  current_entry.is_no_unload() || current_entry.is_temp_unload()  ||  no_load_section  ) {
				// do not add connection if this halt is set no_unload or if the previous self stop is set no_load.
				continue;
			}

			no_load_section |= (current_entry.is_unload_all()||current_entry.is_temp_unload_all());
			
			if(current_entry.is_transfer_interval()){
				if(interval == 1){
					no_load_section |= current_entry.is_transfer_interval();
				}
				++interval;
			}

			FOR(vector_tpl<uint16>, const catg_index, supported_catg_index) {
				if(  current_halt->is_enabled(catg_index)  ) {
					// check for consecutive halts which succeed self halt
					if(  previous_halt[catg_index] == self  ) {
						consecutive_halts[catg_index].append_unique(current_halt);
						consecutive_halts_schedule[catg_index].append_unique(current_halt);
					}
					previous_halt[catg_index] = current_halt;

					// either add a new connection or update the weight of an existing connection where necessary
					const uint32 aggregate_weight = welt->get_settings().get_time_based_routing_enabled(catg_index) ? aggregate_weight_jt : aggregate_weight_rc;
					connection_t *const existing_connection = staged_all_links[catg_index].connections.insert_unique_ordered( connection_t( current_halt, aggregate_weight, traveler ), connection_t::compare );
					if(  existing_connection  &&  aggregate_weight<existing_connection->weight  ) {
						existing_connection->weight = aggregate_weight;
						existing_connection->best_weight_traveler = traveler;
					}
				}
			}
		}

		FOR(vector_tpl<uint16>, const catg_index, supported_catg_index) {
			if(  consecutive_halts_schedule[catg_index].get_count() > max_consecutive_halts_schedule[catg_index]  ) {
				max_consecutive_halts_schedule[catg_index] = consecutive_halts_schedule[catg_index].get_count();
			}
		}
		connections_searched += schedule->get_count();
	}
	for(  uint32 i=0;  i<goods_manager_t::get_max_catg_index();  i++  ){
		// one schedule reaches all consecutive halts -> this is not transfer halt
		staged_all_links[i].is_transfer = !consecutive_halts[i].empty()  &&
			(consecutive_halts[i].get_count() != max_consecutive_halts_schedule[i]  ||
			force_transfer_search);
	}

	// Add foot-path connections: pax can walk between overlapping nearby stops.
	// Only for the pax category, never for mail or goods.
	// Scan tiles within coverage area directly rather than iterating all halts.
	if(  welt->get_settings().is_transit_by_foot()  &&  is_enabled(goods_manager_t::INDEX_PAS)  ) {
		// Per-candidate tracking: for each nearby halt, keep the tile pair that
		// minimises Manhattan walk distance + height difference (= total walk cost).
		struct foot_candidate_t {
			halthandle_t halt;
			uint16 walk_d;  // Manhattan 2D distance of best tile pair
			uint16 z_diff;  // height difference of best tile pair
		};
		vector_tpl<foot_candidate_t> candidates;

		for(  auto const &my_tile : tiles  ) {
			const koord3d my_pos3d = my_tile.grund->get_pos();
			const koord    my_pos  = my_pos3d.get_2d();
			const sint16   reach   = get_tile_reach(my_tile);

			for(  sint16 dy = -reach;  dy <= reach;  dy++  ) {
				for(  sint16 dx = -reach;  dx <= reach;  dx++  ) {
					// Eligibility: the other halt's tile is covered by my tile.
					if(  !is_tile_covering( my_tile, my_pos + koord(dx, dy) )  ) { continue; }

					const planquadrat_t *plan = welt->access( my_pos + koord(dx, dy) );
					if(  !plan  ) { continue; }

					for(  uint8 i = 0;  i < plan->get_boden_count();  i++  ) {
						const grund_t *gr = plan->get_boden_bei(i);
						const halthandle_t other_halt = gr->get_halt();
						if(  !other_halt.is_bound()  ||  other_halt == self  ) { continue; }
						if(  !other_halt->is_enabled(goods_manager_t::INDEX_PAS)  ) { continue; }

						const uint16 walk_d = (uint16)( abs(dx) + abs(dy) );
						const uint16 z_diff = (uint16)abs( my_pos3d.z - gr->get_pos().z );

						// Update or insert candidate entry for this halt.
						bool found = false;
						for(  uint32 ci = 0;  ci < candidates.get_count();  ci++  ) {
							if(  candidates[ci].halt == other_halt  ) {
								if(  walk_d + z_diff < candidates[ci].walk_d + candidates[ci].z_diff  ) {
									candidates[ci].walk_d = walk_d;
									candidates[ci].z_diff = z_diff;
								}
								found = true;
								break;
							}
						}
						if(  !found  ) {
							foot_candidate_t fc;
							fc.halt   = other_halt;
							fc.walk_d = walk_d;
							fc.z_diff = z_diff;
							candidates.append(fc);
						}
					}
				}
			}
		}

		// Returns true if a (non-foot) connection is actually served by at least one convoy right
		// now. A line with zero convoys (all sold/removed but the line itself kept) offers no real
		// transport, so it must not keep blocking the walking fallback between two close halts.
		auto real_connection_is_active = [](const connection_t &c) -> bool {
			if(  std::holds_alternative<linehandle_t>(c.best_weight_traveler)  ) {
				const linehandle_t line = std::get<linehandle_t>(c.best_weight_traveler);
				return line.is_bound()  &&  line->count_convoys() > 0;
			}
			if(  std::holds_alternative<convoihandle_t>(c.best_weight_traveler)  ) {
				return std::get<convoihandle_t>(c.best_weight_traveler).is_bound();
			}
			return false;
		};

		// Build connections for all candidates found in the coverage area.
		const uint32 base_rc = welt->get_settings().get_foot_path_weight();
		const uint32 base_jt = welt->get_settings().get_foot_path_time_ticks();
		const bool time_based = welt->get_settings().get_time_based_routing_enabled(goods_manager_t::INDEX_PAS);
		for(  uint32 ci = 0;  ci < candidates.get_count();  ci++  ) {
			const foot_candidate_t &fc = candidates[ci];
			// Walking also needs the other halt to cover one of my tiles (coverage may differ by waytype).
			if(  !fc.halt->covers_any_tile_of( self )  ) { continue; }
			const uint32 dist = (uint32)(fc.walk_d > 0 ? fc.walk_d : 1u) + fc.z_diff;
			const uint32 aggregate_weight = time_based ? base_jt * dist : base_rc * dist;
			connection_t foot_conn(fc.halt, aggregate_weight, linehandle_t());
			foot_conn.is_foot_path = true;
			connection_t *const existing = staged_all_links[goods_manager_t::INDEX_PAS].connections.insert_unique_ordered(
				foot_conn, connection_t::compare);
			if(  existing  &&  !existing->is_foot_path  &&  !real_connection_is_active(*existing)  ) {
				// The existing "real" connection is actually served by no convoy right now
				// (e.g. all convoys on that line were sold) - fall back to walking.
				existing->weight              = aggregate_weight;
				existing->is_foot_path         = true;
				existing->best_weight_traveler = linehandle_t();
			}
			// Never let a walking leg overwrite an already-known, actively-served vehicle
			// connection between this pair of halts, even if the walk cost looks cheaper.
			else if(  existing  &&  existing->is_foot_path  &&  aggregate_weight < existing->weight  ) {
				existing->weight = aggregate_weight;
			}
		}

		// Any halt with foot connections must be a transfer point so Dijkstra will explore
		// it as an intermediate hop, even if it carries only one vehicle line.
		FOR(vector_tpl<connection_t>, const& c, staged_all_links[goods_manager_t::INDEX_PAS].connections) {
			if(  c.is_foot_path  ) {
				staged_all_links[goods_manager_t::INDEX_PAS].is_transfer = true;
				break;
			}
		}
	}

	delete [] consecutive_halts;
	delete [] consecutive_halts_schedule;
	delete [] max_consecutive_halts_schedule;
	delete [] previous_halt;

	return connections_searched;
}


void haltestelle_t::rebuild_linked_connections()
{
	vector_tpl<halthandle_t> all; // all halts connected to this halt
	// since this halt only knows the halts which can reach from here, not all halts which can reach here from them.
	// so, we must recalc all halts of all lines and convoys which stop this halt.
	// check all lines
	for(uint32 i=0; i<registered_lines.get_count(); ++i) {
		// Now, collect the "schedule", "owner" from line.
		const linehandle_t line = registered_lines[i];
		const player_t *owner = line->get_owner();
		schedule_t *schedule = line->get_schedule();
		if(  schedule->is_temporary()  ) {
			// this schedule does not affect connection calculation.
			continue;
		}
		// now we add the schedule to the connection array
		for(  uint8 j=0;  j<schedule->get_count();  ++j  ) {
			const schedule_entry_t current_entry = schedule->at(j);
			halthandle_t current_halt = get_stoppable_halt(current_entry.pos, owner, schedule->get_waytype() );
			if(  !current_halt.is_bound()  ) {
				// ignore way points.
				continue;
			}
			if(  current_halt != self  ) {
				// check for consecutive halts
				all.append_unique(current_halt);
			}
		}
	}
	// check all convoys
	for(uint32 i=0; i<registered_convoys.get_count(); ++i) {
		// Now, collect the "schedule", "owner" from convoy.
		const convoihandle_t cnv = registered_convoys[i];
		const player_t *owner = cnv->get_owner();
		schedule_t *schedule = cnv->get_schedule();
		if(  schedule->is_temporary()  ) {
			// this schedule does not affect connection calculation.
			continue;
		}
		// now we add the schedule to the connection array
		for(  uint8 j=0;  j<schedule->get_count();  ++j  ) {
			const schedule_entry_t current_entry = schedule->at(j);
			halthandle_t current_halt = get_stoppable_halt(current_entry.pos, owner, schedule->get_waytype() );
			if(  !current_halt.is_bound()  ) {
				// ignore way points.
				continue;
			}
			if(  current_halt != self  ) {
				// check for consecutive halts
				all.append_unique(current_halt);
			}
		}
	}
	// Also include foot-adjacent halts so their reverse foot connections are rebuilt too.
	if(  welt->get_settings().is_transit_by_foot()  &&  is_enabled(goods_manager_t::INDEX_PAS)  ) {
		// halts which are walkable now (or may have lost the walking link) ...
		FOR(vector_tpl<connection_t>, const& c, all_links[goods_manager_t::INDEX_PAS].connections) {
			if(  c.is_foot_path  &&  c.halt.is_bound()  ) {
				all.append_unique(c.halt);
			}
		}
		// ... and halts which may become walkable: one of both covers a tile of the other
		for(  auto const& other : alle_haltestellen  ) {
			if(  !other.is_bound()  ||  other == self  ) { continue; }
			if(  !other->is_enabled(goods_manager_t::INDEX_PAS)  ) { continue; }
			if(  covers_any_tile_of( other )  ||  other->covers_any_tile_of( self )  ) {
				all.append_unique(other);
			}
		}
	}

	FOR(vector_tpl<halthandle_t>, h, all) {
		if(h.is_bound()) {
			h->rebuild_connections();
		}
	}
}


void haltestelle_t::fill_connected_component(uint16 catg_idx, uint16 comp)
{
	if (all_links[catg_idx].catg_connected_component != UNDECIDED_CONNECTED_COMPONENT) {
		// already connected
		return;
	}
	all_links[catg_idx].catg_connected_component = comp;

	FOR(vector_tpl<connection_t>, &c, all_links[catg_idx].connections) {
		// halt may have been deleted or joined => test if still valid
		if(  !c.halt.is_bound()  ) {
			continue;
		}
		c.halt->fill_connected_component(catg_idx, comp);
		// cache the is_transfer value; foot connections always act as transfer so Dijkstra explores them
		c.is_transfer = c.is_foot_path ? true : c.halt->is_transfer(catg_idx);
	}
}


void haltestelle_t::rebuild_connected_components()
{
	// commit staged_all_links of all halts
	FOR(vector_tpl<halthandle_t>, halt, alle_haltestellen) {
		if(  halt->staged_all_links  ) {
			delete[] halt->all_links;
			halt->all_links = halt->staged_all_links;
			halt->staged_all_links = NULL;
		}
	}
	// calculate catg_connected_component
	for(uint32 catg_idx = 0; catg_idx<goods_manager_t::get_max_catg_index(); catg_idx++) {
		FOR(vector_tpl<halthandle_t>, halt, alle_haltestellen) {
			if (halt->all_links[catg_idx].catg_connected_component == UNDECIDED_CONNECTED_COMPONENT) {
				// start recursion
				halt->fill_connected_component(catg_idx, halt.get_id());
			}
		}
	}
	connection_update_counter += 1; // notify that the connections have been updated
}


sint8 haltestelle_t::is_connected(halthandle_t halt, uint16 catg_index) const
{
	if (!halt.is_bound()) {
		return 0; // not connected
	}
	const link_t& linka =       all_links[catg_index];
	const link_t& linkb = halt->all_links[catg_index];
	if (linka.connections.empty()  ||  linkb.connections.empty()) {
		return 0; // empty connections -> not connected
	}
	if (linka.catg_connected_component == UNDECIDED_CONNECTED_COMPONENT  ||  linkb.catg_connected_component == UNDECIDED_CONNECTED_COMPONENT) {
		return -1; // undecided - try later
	}
	// now check whether both halts are in the same component
	return linka.catg_connected_component == linkb.catg_connected_component ? 1 : 0;
}


/**
 * Helper class that combines a vector_tpl
 * with WEIGHT_HEAP elements and a binary_heap_tpl.
 * If inserted node has weight less than WEIGHT_HEAP,
 * then node is inserted in one of the vectors.
 * If weight is larger, then node goes into the heap.
 *
 * WEIGHT_HEAP = 200 should be safe for even the largest games.
 */
template<class T> class bucket_heap_tpl
{
#define WEIGHT_HEAP (200)
	vector_tpl<T> *buckets;  ///< array of vectors
	binary_heap_tpl<T> heap; ///< the heap

	uint16 min_weight; ///< current min_weight of nodes in the buckets
	uint32 node_count; ///< total count of nodes
public:
	bucket_heap_tpl() : heap(128)
	{
		min_weight = WEIGHT_HEAP;
		node_count = 0;
		buckets = new vector_tpl<T> [WEIGHT_HEAP];
	}

	~bucket_heap_tpl()
	{
		delete [] buckets;
	}

	void insert(const T item)
	{
		node_count++;
		uint16 weight = *item;

		if (weight < WEIGHT_HEAP) {
			if (weight < min_weight) {
				min_weight = weight;
			}
			buckets[weight].append(item);
		}
		else {
			heap.insert(item);
		}
	}

	T pop()
	{
		assert(!empty());
		node_count--;

		if (min_weight < WEIGHT_HEAP) {
			T ret = buckets[min_weight].pop_back();

			while(min_weight < WEIGHT_HEAP  &&  buckets[min_weight].empty()) {
				min_weight++;
			}
			return ret;
		}
		else {
			return heap.pop();
		}
	}

	void clear()
	{
		for(uint16 i=min_weight; i<WEIGHT_HEAP; i++) {
			buckets[i].clear();
		}
		min_weight = WEIGHT_HEAP;
		node_count = 0;

		heap.clear();
	}

	uint32 get_count() const
	{
		return node_count;
	}

	const T& front()
	{
		assert(!empty());
		if (min_weight < WEIGHT_HEAP) {
			return buckets[min_weight].back();
		}
		else {
			return heap.front();
		}
	}

	bool empty() const { return node_count == 0; }
};

/**
 * Data for route searching
 */
haltestelle_t::halt_data_t *haltestelle_t::halt_data = NULL;
bucket_heap_tpl<haltestelle_t::route_node_t> haltestelle_t::open_list;
uint8 *haltestelle_t::markers = NULL;
uint8 haltestelle_t::current_marker = 0;
uint32 haltestelle_t::halt_array_size = 0;

void haltestelle_t::resize_halt_arrays(uint32 new_size)
{
	if(  new_size <= halt_array_size  ) {
		return;
	}
	halt_data_t *new_halt_data = new halt_data_t[new_size]();
	uint8 *new_markers = new uint8[new_size]();
	if(  halt_data  ) {
		memcpy(new_halt_data, halt_data, sizeof(halt_data_t) * halt_array_size);
		memcpy(new_markers, markers, sizeof(uint8) * halt_array_size);
		delete[] halt_data;
		delete[] markers;
	}
	halt_data = new_halt_data;
	markers = new_markers;
	halt_array_size = new_size;
}
/**
 * Data for resumable route search
 */
halthandle_t haltestelle_t::last_search_origin;
uint16 haltestelle_t::last_search_ware_catg_idx = goods_manager_t::INVALID_GOODS_INDEX;
bool haltestelle_t::last_search_origin_by_foot = false;
/**
 * This routine tries to find a route for a good packet (ware)
 * it will be called for
 *  - new goods (either from simcity.cc or simfab.cc)
 *  - goods that transfer and cannot be joined with other goods
 *  - during re-routing
 * Therefore this routine eats up most of the performance in
 * later games. So all changes should be done with this in mind!
 *
 * If no route is found, ziel and zwischenziel are unbound handles.
 * If next_to_ziel in not NULL, it will get the koordinate of the stop
 * previous to target. Can be used to create passengers/mail back the
 * same route back
 *
 * if USE_ROUTE_SLIST_TPL is defined, the list template will be used.
 * However, this is about 50% slower.
 */
int haltestelle_t::search_route( const halthandle_t *const start_halts, const uint32 start_halt_count, const bool no_routing_over_overcrowding, ware_t &ware, ware_t *const return_ware, const koord start_pos )
{
	const uint16 ware_catg_idx = ware.get_desc()->get_catg_index();
	const uint16 ware_idx = ware.get_desc()->get_index();

	// Walking cost setup: only for passengers when transit_by_foot is enabled.
	// Origin walking cost penalises start halts that are farther from the passenger's building.
	// Destination walking cost penalises end halts that are farther from the destination tile.
	const bool use_walk_cost = (start_pos != koord::invalid)
	                           && welt->get_settings().is_transit_by_foot()
	                           && welt->get_settings().is_walk_cost_to_halt()
	                           && ware_catg_idx == goods_manager_t::INDEX_PAS;
	const bool tbgr_walk = use_walk_cost && welt->get_settings().get_time_based_routing_enabled(ware_catg_idx);
	const uint32 walk_factor = tbgr_walk
	                           ? welt->get_settings().get_foot_path_time_ticks()
	                           : welt->get_settings().get_foot_path_weight();
	const koord dest_pos = use_walk_cost ? ware.get_zielpos() : koord::invalid;

	// Returns Manhattan walking cost between two 2D positions; 0 when walking disabled.
	auto compute_walk_weight = [&](const koord& from, const koord& to) -> uint32 {
		if(!use_walk_cost) return 0;
		return koord_distance(from, to) * walk_factor;
	};

	// since also the factory halt list is added to the ground, we can use just this ...
	const planquadrat_t *const plan = welt->access( ware.get_zielpos() );
	const halthandle_t *const halt_list = plan->get_haltlist();
	// but we can only use a subset of these
	static vector_tpl<halthandle_t> end_halts(16);
	end_halts.clear();
	// parallel walking costs from each end halt to dest_pos (0 when use_walk_cost is false)
	static vector_tpl<uint32> end_halt_walk_costs(16);
	end_halt_walk_costs.clear();
	// target halts are in these connected components
	// we start from halts only in the same components
	static vector_tpl<uint16> end_conn_comp(16);
	end_conn_comp.clear();
	// if one target halt is undefined, we have to start search from all halts
	bool end_conn_comp_undefined = false;

	if(  ware.menge>0  ||  !ware.get_ziel().is_bound()  ) {
		// usual searching of target halt
		for( uint32 h=0;  h<plan->get_haltlist_count();  ++h ) {
			halthandle_t halt = halt_list[h];
			if(  halt.is_bound()  &&  halt->is_enabled(ware_catg_idx)  ) {
				// check if this is present in the list of start halts
				for(  uint32 s=0;  s<start_halt_count;  ++s  ) {
					if(  halt==start_halts[s]  ) {
						// destination halt is also a start halt -> within walking distance
						ware.set_ziel( start_halts[s] );
						ware.clear_transit_halts();
						if(  return_ware  ) {
							return_ware->set_ziel( start_halts[s] );
							ware.clear_transit_halts();
						}
						return ROUTE_WALK;
					}
				}
				end_halts.append(halt);
				end_halt_walk_costs.append( compute_walk_weight(halt->get_init_pos(), dest_pos) );

				// check connected component of target halt
				uint16 endhalt_conn_comp = halt->all_links[ware_catg_idx].catg_connected_component;
				if (endhalt_conn_comp == UNDECIDED_CONNECTED_COMPONENT) {
					// undefined: all start halts are probably connected to this target
					end_conn_comp_undefined = true;
				}
				else {
					// store connected component
					if (!end_conn_comp_undefined) {
						end_conn_comp.append_unique( endhalt_conn_comp );
					}
				}
			}
		}
	}
	else {
		// goods menge==0 and target halt is already set.
		// we already set getoff stop (because this goods is dummy!)
		// e.g. called by route_search_frame_t
		halthandle_t halt = ware.get_ziel();
		end_halts.append(halt);
		end_halt_walk_costs.append( compute_walk_weight(halt->get_init_pos(), dest_pos) );

		// check connected component of target halt
		uint16 endhalt_conn_comp = halt->all_links[ware_catg_idx].catg_connected_component;
		if (endhalt_conn_comp == UNDECIDED_CONNECTED_COMPONENT) {
			// undefined: all start halts are probably connected to this target
			end_conn_comp_undefined = true;
		}
		else {
			// store connected component
			if (!end_conn_comp_undefined) {
				end_conn_comp.append_unique( endhalt_conn_comp );
			}
		}
	}

	if(  end_halts.empty()  ) {
		// no end halt found
		ware.set_ziel( halthandle_t() );
		ware.clear_transit_halts();
		if(  return_ware  ) {
			return_ware->set_ziel( halthandle_t() );
			return_ware->clear_transit_halts();
		}
		return NO_ROUTE;
	}
	// invalidate search history
	last_search_origin = halthandle_t();

	// set current marker
	++current_marker;
	if(  current_marker==0  ) {
		MEMZERON(markers, halthandle_t::get_size());
		current_marker = 1u;
	}

	// initialisations for end halts => save some checking inside search loop
	FOR(vector_tpl<halthandle_t>, const e, end_halts) {
		uint32 const halt_id = e.get_id();
		halt_data[ halt_id ].best_weight = UINT32_MAX;
		halt_data[ halt_id ].destination = 1u;
		halt_data[ halt_id ].depth       = 1u; // to distinct them from start halts
		markers[ halt_id ] = current_marker;
	}

	sint32 const max_transfers = welt->get_settings().get_max_transfers();
	uint32 const max_hops      = (uint32)welt->get_settings().get_max_hops();
	uint32 allocation_pointer = 0;
	uint32 best_destination_weight = UINT32_MAX; // best weight among all destinations

	open_list.clear();

	uint32 overcrowded_nodes = 0;
	// initialise the origin node(s)
	for(  ;  allocation_pointer<start_halt_count;  ++allocation_pointer  ) {
		halthandle_t start_halt = start_halts[allocation_pointer];

		uint16 start_conn_comp = start_halt->all_links[ware_catg_idx].catg_connected_component;

		if (!end_conn_comp_undefined   &&  start_conn_comp != UNDECIDED_CONNECTED_COMPONENT  &&  !end_conn_comp.is_contained( start_conn_comp  )){
			// this start halt will not lead to any target
			continue;
		}
		// Walking distance from origin building to this start halt.
		// Using max(1u, ...) so best_weight never equals 0 (which is the closed-list sentinel).
		// When use_walk_cost is false the walk weight is 0, giving best_weight=1 — negligible
		// compared to typical connection weights and preserves backward-compatible behaviour.
		const uint32 origin_walk_w = max(1u, compute_walk_weight(start_pos, start_halt->get_init_pos()));
		open_list.insert( route_node_t(start_halt, origin_walk_w) );

		halt_data_t & start_data = halt_data[ start_halt.get_id() ];
		start_data.best_weight    = origin_walk_w;
		start_data.destination    = 0;
		start_data.depth          = 0;
		start_data.overcrowded    = false; // start halt overcrowding is handled by routines calling this one
		start_data.transfer       = halthandle_t();
		start_data.arrived_by_foot = false;

		markers[ start_halt.get_id() ] = current_marker;
	}

	// Look up pre-computed destination walking cost for a given halt id (0 for non-end halts).
	auto get_dest_walk_cost = [&](uint32 halt_id) -> uint32 {
		if(!use_walk_cost) return 0;
		for(uint32 i = 0; i < end_halts.get_count(); i++) {
			if(end_halts[i].get_id() == halt_id) return end_halt_walk_costs[i];
		}
		return 0u;
	};

	// here the normal routing with overcrowded stops is done
	while (!open_list.empty())
	{
		if(  overcrowded_nodes == open_list.get_count()  ) {
			// all unexplored routes go over overcrowded stations
			return ROUTE_OVERCROWDED;
		}

		// take node out of open list
		route_node_t current_node = open_list.pop();
		// do not use aggregate_weight as it is _not_ the weight of the current_node
		// there might be a heuristic weight added

		const uint32 current_halt_id = current_node.halt.get_id();
		halt_data_t & current_halt_data = halt_data[ current_halt_id ];
		overcrowded_nodes -= current_halt_data.overcrowded;

		if(  current_halt_data.destination  ) {
			// destination found
			ware.set_ziel( current_node.halt );
			assert(current_halt_data.transfer.get_id() != 0);
			if(  return_ware  ) {
				// next transfer for the reverse route
				// if the end halt and its connections contain more than one transfer halt then
				// the transfer halt may not be the last transfer of the forward route
				// (the re-routing will happen in haltestelle_t::fetch_goods)

				// count the connected transfer halts (including end halt)
				uint8 t = current_node.halt->is_transfer(ware_catg_idx);
				FOR(vector_tpl<connection_t>, const& i, current_node.halt->all_links[ware_catg_idx].connections) {
					if (t > 1) {
						break;
					}
					t += i.halt.is_bound() && i.is_transfer;
				}
				if(  t<=1  ) {
					vector_tpl<halthandle_t> transit_halts;
					transit_halts.append(current_halt_data.transfer);
					return_ware->set_transit_halts( transit_halts );
				} else {
					return_ware->clear_transit_halts();
				}
			}
			// build the transit_halts
			vector_tpl<halthandle_t> transit_halts;
			build_transit_halts_from_halt_data(transit_halts, current_node.halt);
			ware.set_transit_halts(transit_halts);
			const halthandle_t first_transfer_halt = transit_halts.front();
			if(  return_ware  ) {
				// return ware's destination halt is the start halt of the forward trip
				assert( halt_data[ first_transfer_halt.get_id() ].transfer.get_id() );
				return_ware->set_ziel( halt_data[ first_transfer_halt.get_id() ].transfer );
			}
			return current_halt_data.overcrowded ? ROUTE_OVERCROWDED : ROUTE_OK;
		}

		// check if the current halt is already in closed list
		if(  current_halt_data.best_weight==0  ) {
			// shortest path to the current halt has already been found earlier
			continue;
		}

		if(  current_halt_data.depth > max_transfers  ) {
			// maximum transfer limit is reached -> do not add reachable halts to open list
			continue;
		}

		FOR(vector_tpl<connection_t>, const& current_conn, current_node.halt->all_links[ware_catg_idx].connections) {

			// halt may have been deleted or joined => test if still valid
			if(  !current_conn.halt.is_bound()  ) {
				// removal seems better though ...
				continue;
			}

			// since these are pre-calculated, they should be always pointing to a valid ground
			// (if not, we were just under construction, and will be fine after 16 steps)
			const uint32 reachable_halt_id = current_conn.halt.get_id();

			// Prohibited foot-path patterns:
			// - no two consecutive walking legs, a real vehicle must be boarded in between
			// - the first hop out of the origin halt must be a real vehicle connection
			// - the last hop into a destination halt must be a real vehicle connection
			// halt_data[] is a static array reused across searches: its .destination field is
			// only valid for halts already touched (markers[]==current_marker) in THIS search -
			// otherwise it is a stale leftover from a previous, unrelated search's destination set.
			if(  current_conn.is_foot_path  &&
			     (  current_halt_data.arrived_by_foot  ||  current_halt_data.depth == 0  ||
			        (  markers[ reachable_halt_id ]==current_marker  &&  halt_data[ reachable_halt_id ].destination  )  )  ) {
				continue;
			}

			if(  markers[ reachable_halt_id ]!=current_marker  ) {
				// Case : not processed before

				// indicate that this halt has been processed
				markers[ reachable_halt_id ] = current_marker;

				if(  current_conn.halt.is_bound()  &&  current_conn.is_transfer  &&  allocation_pointer<max_hops  ) {
					// Case : transfer halt
					// Use WEIGHT_MIN as lower bound on any destination's additional walk cost for pruning.
					const uint32 total_weight = current_halt_data.best_weight + current_conn.weight;

					if(  total_weight < best_destination_weight  ) {
						const bool overcrowded_transfer = no_routing_over_overcrowding  &&  ( current_halt_data.overcrowded  ||  current_conn.halt->is_overcrowded( ware_idx ) );

						halt_data[ reachable_halt_id ].best_weight    = total_weight;
						halt_data[ reachable_halt_id ].destination    = 0;
						halt_data[ reachable_halt_id ].depth          = current_halt_data.depth + 1u;
						halt_data[ reachable_halt_id ].transfer       = current_node.halt;
						halt_data[ reachable_halt_id ].overcrowded    = overcrowded_transfer;
						halt_data[ reachable_halt_id ].arrived_by_foot = current_conn.is_foot_path;
						overcrowded_nodes                             += overcrowded_transfer;

						allocation_pointer++;
						// as the next halt is not a destination add WEIGHT_MIN
						// TODO: (TBGR) use estimated time. Should include waiting time
						open_list.insert( route_node_t(current_conn.halt, total_weight + WEIGHT_MIN) );
					}
					else {
						// Case: non-optimal transfer halt -> put in closed list
						halt_data[ reachable_halt_id ].best_weight = 0;
					}
				}
				else {
					// Case: halt is removed / no transfer halt -> put in closed list
					halt_data[ reachable_halt_id ].best_weight = 0;
				}

			} // if not processed before
			else if(  halt_data[ reachable_halt_id ].best_weight!=0  &&  halt_data[ reachable_halt_id ].depth>0) {
				// Case : processed before but not in closed list : that is, in open list
				//        --> can only be destination halt or transfer halt
				//        or start halt (filter the latter out with the condition depth>0)

				uint32 total_weight = current_halt_data.best_weight + current_conn.weight;

				// For end halts, include walking cost from the halt to dest_pos in pruning and
				// priority so that closer destination halts are preferred even if transit is equal.
				const uint32 dest_walk = get_dest_walk_cost(reachable_halt_id);
				const uint32 effective_weight = total_weight + dest_walk;

				if(  total_weight<halt_data[ reachable_halt_id ].best_weight  &&  effective_weight<best_destination_weight  &&  allocation_pointer<max_hops  ) {
					// new weight is lower than lowest weight --> create new node and update halt data
					const bool overcrowded_transfer = no_routing_over_overcrowding  &&  ( current_halt_data.overcrowded  ||  ( !halt_data[reachable_halt_id].destination  &&  current_conn.halt->is_overcrowded( ware_idx ) ) );

					halt_data[ reachable_halt_id ].best_weight    = total_weight;
					// no need to update destination, as halt nature (as destination or transfer) will not change
					halt_data[ reachable_halt_id ].depth          = current_halt_data.depth + 1u;
					halt_data[ reachable_halt_id ].transfer       = current_node.halt;
					halt_data[ reachable_halt_id ].overcrowded    = overcrowded_transfer;
					halt_data[ reachable_halt_id ].arrived_by_foot = current_conn.is_foot_path;
					overcrowded_nodes                             += overcrowded_transfer;

					if(  halt_data[reachable_halt_id].destination  ) {
						// Use walk-adjusted weight for pruning so routes to nearer end halts win.
						best_destination_weight = effective_weight;
						open_list.insert( route_node_t(current_conn.halt, effective_weight) );
					}
					else {
						// as the next halt is not a destination add WEIGHT_MIN
						// TODO: (TBGR) use estimated time. Should include waiting time
						total_weight += WEIGHT_MIN;
						open_list.insert( route_node_t(current_conn.halt, total_weight) );
					}

					allocation_pointer++;
				}
			} // else if not in closed list
		} // for each connection entry

		// indicate that the current halt is in closed list
		current_halt_data.best_weight = 0;
	}

	// if the loop ends, nothing was found
	ware.set_ziel( halthandle_t() );
	ware.clear_transit_halts();
	if(  return_ware  ) {
		return_ware->set_ziel( halthandle_t() );
		return_ware->clear_transit_halts();
	}
	return NO_ROUTE;
}


void haltestelle_t::search_route_resumable(  ware_t &ware, bool origin_arrived_by_foot  )
{
	const uint16 ware_catg_idx = ware.get_desc()->get_catg_index();

	// continue search if start halt, good category and walking state of the origin did not change
	// (a search for walked-in goods forbids walking out of the origin, so its result differs)
	const bool resume_search = last_search_origin == self  &&  ware_catg_idx == last_search_ware_catg_idx  &&  origin_arrived_by_foot == last_search_origin_by_foot;

	if (!resume_search) {
		last_search_origin = self;
		last_search_ware_catg_idx = ware_catg_idx;
		last_search_origin_by_foot = origin_arrived_by_foot;
		open_list.clear();
		// set current marker
		++current_marker;
		if(  current_marker==0  ) {
			MEMZERON(markers, halthandle_t::get_size());
			current_marker = 1u;
		}
	}

	// remember destination nodes, to reset them before returning
	static vector_tpl<uint32> dest_indices(16);
	dest_indices.clear();

	uint32 best_destination_weight = UINT32_MAX;

	// reset next transfer and destination halt to null -> if they remain null after search, no route can be found
	ware.set_ziel( halthandle_t() );
	ware.clear_transit_halts();
	// find suitable destination halts for the ware packet's target position
	const planquadrat_t *const plan = welt->access( ware.get_zielpos() );
	const halthandle_t *const halt_list = plan->get_haltlist();

	// check halt list for presence of current halt
	for( uint8 h = 0;  h<plan->get_haltlist_count(); ++h  ) {
		if (halt_list[h] == self) {
			// a destination halt is the same as the current halt -> no route searching is necessary
			ware.set_ziel( self );
			return;
		}
	}

	// check explored connection
	if (resume_search) {
		for( uint8 h=0;  h<plan->get_haltlist_count();  ++h  ) {
			const halthandle_t halt = halt_list[h];
			if (markers[ halt.get_id() ]==current_marker  &&  halt_data[ halt.get_id() ].best_weight < best_destination_weight  &&  halt.is_bound()) {
				best_destination_weight = halt_data[ halt.get_id() ].best_weight;
				ware.set_ziel( halt );
				vector_tpl<halthandle_t> transit_halts;
				build_transit_halts_from_halt_data(transit_halts, halt);
				ware.set_transit_halts(transit_halts);
			}
		}
		// for all halts with halt_data.weight < explored_weight one of the best routes is found
		const uint32 explored_weight = open_list.empty()  ? UINT32_MAX : open_list.front().aggregate_weight;

		if (best_destination_weight <= explored_weight  &&  best_destination_weight < UINT32_MAX) {
			// we explored best route to this destination in last run
			// (any other not yet explored connection will have larger weight)
			// no need to search route for this ware
			return;
		}
	}
	// we start in this connected component
	uint16 const conn_comp = all_links[ ware_catg_idx ].catg_connected_component;

	// find suitable destination halt(s), if any
	for( uint8 h=0;  h<plan->get_haltlist_count();  ++h  ) {
		const halthandle_t halt = halt_list[h];
		if(  halt.is_bound()  &&  halt->is_enabled(ware_catg_idx)  ) {

			// test for connected component
			uint16 const dest_comp = halt->all_links[ ware_catg_idx ].catg_connected_component;
			if (dest_comp != UNDECIDED_CONNECTED_COMPONENT  &&  conn_comp != UNDECIDED_CONNECTED_COMPONENT  &&  conn_comp != dest_comp) {
				continue;
			}

			// initialisations for destination halts => save some checking inside search loop
			if(  markers[ halt.get_id() ]!=current_marker  ) {
				// first time -> initialise marker and all halt data
				markers[ halt.get_id() ] = current_marker;
				halt_data[ halt.get_id() ].best_weight = UINT32_MAX;
				halt_data[ halt.get_id() ].destination = true;
			}
			else {
				// initialised before -> only update destination bit set
				halt_data[ halt.get_id() ].destination = true;
			}
			dest_indices.append(halt.get_id());
		}
	}

	if(  dest_indices.empty()  ) {
		// no destination halt found or current halt is the same as (all) the destination halt(s)
		return;
	}

	sint32 const max_transfers = welt->get_settings().get_max_transfers();
	uint32 const max_hops      = (uint32)welt->get_settings().get_max_hops();

	static uint32 allocation_pointer;
	if (!resume_search) {
		// initialise the origin node
		allocation_pointer = 1u;
		open_list.insert( route_node_t(self, 0) );

		halt_data_t & start_data = halt_data[ self.get_id() ];
		start_data.best_weight    = 0;
		start_data.destination    = 0;
		start_data.depth          = 0;
		start_data.transfer       = halthandle_t();
		// goods which walked here must board a real vehicle first
		start_data.arrived_by_foot = origin_arrived_by_foot;

		markers[ self.get_id() ] = current_marker;
	}

	while(  !open_list.empty()  ) {

		if (best_destination_weight <= open_list.front().aggregate_weight) {
			// best route to destination found already
			break;
		}

		route_node_t current_node = open_list.pop();

		const uint32 current_halt_id = current_node.halt.get_id();
		const uint32 current_weight = current_node.aggregate_weight;
		halt_data_t & current_halt_data = halt_data[ current_halt_id ];

		// check if the current halt is already in closed list (or removed)
		if(  !current_node.halt.is_bound()  ) {
			continue;
		}
		else if(  current_halt_data.best_weight < current_weight) {
			// shortest path to the current halt has already been found earlier
			// assert(markers[ current_halt_id ]==current_marker);
			continue;
		}
		else {
			// no need to update weight, as it is already the right one
			// assert(current_halt_data.best_weight == current_weight);
		}

		if(  current_halt_data.destination  ) {
			// destination found
			ware.set_ziel( current_node.halt );
			vector_tpl<halthandle_t> transit_halts;
			build_transit_halts_from_halt_data(transit_halts, current_node.halt);
			ware.set_transit_halts(transit_halts);
			// update best_destination_weight to leave loop due to first check above
			best_destination_weight = current_weight;
			// if this destination halt is not a transfer halt -> do not proceed to process its reachable halt(s)
			if(  !current_node.halt->is_transfer(ware_catg_idx)  ) {
				continue;
			}
		}

		// not start halt, not transfer halt -> do not expand further
		if(  current_halt_data.depth > 0   &&  !current_node.halt->is_transfer(ware_catg_idx)  ) {
			continue;
		}

		if(  current_halt_data.depth > max_transfers  ) {
			// maximum transfer limit is reached -> do not add reachable halts to open list
			continue;
		}

		FOR(vector_tpl<connection_t>, const& current_conn, current_node.halt->all_links[ware_catg_idx].connections) {
			const uint32 reachable_halt_id = current_conn.halt.get_id();

			// Prohibited foot-path patterns (mirrors search_route()):
			// - no two consecutive walking legs, a real vehicle must be boarded in between
			// - the last hop into a destination halt must be a real vehicle connection
			// Note: unlike search_route(), there is no "first hop out of the origin must be
			// real" rule here - this function is re-entered from whatever halt the ware is
			// currently sitting at (every transfer stop when TBGR is off, via liefere_an()),
			// so depth==0 means "resume from here", not "leave the true trip origin".
			// Blocking foot legs at depth==0 would incorrectly forbid a legitimate mid-journey
			// walk to the next transfer halt right after getting off a real vehicle.
			// Goods which walked to the origin halt are covered by the first rule instead:
			// the caller passes origin_arrived_by_foot, which is set on the start node.
			// halt_data[] is a static array reused across searches: its .destination field is
			// only valid for halts already touched (markers[]==current_marker) in THIS search -
			// otherwise it is a stale leftover from a previous, unrelated search's destination set.
			if(  current_conn.is_foot_path  &&
			     (  current_halt_data.arrived_by_foot  ||
			        (  markers[ reachable_halt_id ]==current_marker  &&  halt_data[ reachable_halt_id ].destination  )  )  ) {
				continue;
			}

			const uint32 total_weight = current_weight + current_conn.weight;

			if(  !current_conn.halt.is_bound()  ) {
				// Case: halt removed -> make sure we never visit it again
				markers[ reachable_halt_id ] = current_marker;
				halt_data[ reachable_halt_id ].best_weight = 0;
			}
			else if(  markers[ reachable_halt_id ]!=current_marker  ) {
				// Case : not processed before and not destination

				// indicate that this halt has been processed
				markers[ reachable_halt_id ] = current_marker;

				// update data
				halt_data[ reachable_halt_id ].best_weight = total_weight;
				halt_data[ reachable_halt_id ].destination = false; // reset necessary if this was set by search_route
				halt_data[ reachable_halt_id ].depth       = current_halt_data.depth + 1u;
				halt_data[ reachable_halt_id ].transfer    = current_node.halt;
				halt_data[ reachable_halt_id ].arrived_by_foot = current_conn.is_foot_path;

				if(  current_conn.is_transfer  &&  allocation_pointer<max_hops  ) {
					// Case : transfer halt
					allocation_pointer++;
					open_list.insert( route_node_t(current_conn.halt, total_weight) );
				}
			} // if not processed before
			else {
				// Case : processed before (or destination halt)
				//        -> need to check whether we can reach it with smaller weight
				if(  total_weight<halt_data[ reachable_halt_id ].best_weight  ) {
					// new weight is lower than lowest weight --> update halt data

					halt_data[ reachable_halt_id ].best_weight = total_weight;
					halt_data[ reachable_halt_id ].transfer    = current_node.halt;
					halt_data[ reachable_halt_id ].arrived_by_foot = current_conn.is_foot_path;

					// for transfer/destination nodes create new node
					if ( (halt_data[ reachable_halt_id ].destination  ||  current_conn.is_transfer )  &&  allocation_pointer<max_hops ) {
						halt_data[ reachable_halt_id ].depth = current_halt_data.depth + 1u;
						allocation_pointer++;
						open_list.insert( route_node_t(current_conn.halt, total_weight) );
					}
				}
			} // else processed before
		} // for each connection entry
	}

	// clear destinations since we may want to do another search with the same current_marker
	FOR(vector_tpl<uint32>, const i, dest_indices) {
		halt_data[i].destination = false;
		if (halt_data[i].best_weight == UINT32_MAX) {
			// not processed -> reset marker
			--markers[i];
		}
	}
}


/* 
 * A helper function of search_route and search_route_resumable.
 * The consturcted vector is set to transit_halts.
 * The vector includes all transit halts and the final destination.
 */
void haltestelle_t::build_transit_halts_from_halt_data(vector_tpl<halthandle_t> &transit_halts, const halthandle_t destination) {
	halthandle_t transfer_halt = destination;
	transit_halts.append(transfer_halt);
	while(  halt_data[ transfer_halt.get_id() ].depth > 1   ) {
		transfer_halt = halt_data[ transfer_halt.get_id() ].transfer;
		transit_halts.insert_at(0, transfer_halt);
	}
}


/**
 * Found route and station uncrowded
 */
void haltestelle_t::add_pax_happy(int n)
{
	book(n, HALT_HAPPY);
	recalc_status();
}


/**
 * Station in walking distance
 */
void haltestelle_t::add_pax_walked(int n)
{
	book(n, HALT_WALKED);
}


/**
 * Station crowded
 */
void haltestelle_t::add_pax_unhappy(int n)
{
	book(n, HALT_UNHAPPY);
	recalc_status();
}


/**
 * Found no route
 */
void haltestelle_t::add_pax_no_route(int n)
{
	book(n, HALT_NOROUTE);
}



void haltestelle_t::liefere_an_fabrik(const ware_t& ware) const
{
	fabrik_t *const factory = fabrik_t::get_fab(ware.get_zielpos() );
	if(  factory  ) {
		factory->liefere_an(ware.get_desc(), ware.menge);
	}
}


/* retrieves a ware packet for any destination in the list
 * needed, if the factory in question wants to remove something
 */
bool haltestelle_t::recall_ware( ware_t& w, uint32 menge )
{
	w.menge = 0;
	cargo_queue_t *warray = cargo[w.get_desc()->get_catg_index()];
	if(warray!=NULL) {
		for(cargo_item_t &tmp : *warray) {
			ware_t& goods = tmp->goods;
			// skip empty entries
			if(goods.menge==0  ||  w.get_index()!=goods.get_index()  ||  w.get_zielpos()!=goods.get_zielpos()) {
				continue;
			}

			// not too much?
			if(goods.menge > menge) {
				// not all can be loaded
				goods.menge -= menge;
				w.menge = menge;
			}
			else {
				// leave an empty entry => joining will more often work
				w.menge = goods.menge;
				goods.menge = 0;
			}
			book(w.menge, HALT_ARRIVED);
			fabrik_t::update_transit( &w, false );
			resort_freight_info = true;
			return true;
		}
	}
	// nothing to take out
	return false;
}


void haltestelle_t::fetch_goods_nearest_first(slist_tpl<ware_t> &load, const goods_desc_t *good_category, uint32 requested_amount, const vector_tpl<halthandle_t>& destination_halts) {
	cargo_queue_t *wares = cargo[good_category->get_catg_index()];
	if(  !wares  ||  wares->empty()  ) {
		return;
	}
	search_route_for_invalid_zwischenziel_goods(wares);

	// first iterate over the next stop, then over the ware
	// might be a little slower, but ensures that passengers to nearest stop are served first
	// this allows for separate high speed and normal service
	for(  uint32 i=0; i < destination_halts.get_count();  i++  ) {
		halthandle_t plan_halt = destination_halts[i];

		for( cargo_queue_t::zwischenziel_iterator iter = wares->zwischenziel_begin(plan_halt);  iter.valid();) {
			ware_t& goods = iter->get()->goods;
			if(goods.menge==0) {
				iter = wares->erase(iter);
				continue;
			}

			// compatible car and right target stop?
			if(  plan_halt->is_overcrowded( goods.get_index() )  ) {
				if (welt->get_settings().is_avoid_overcrowding() && goods.get_ziel() != plan_halt) {
					// do not go for transfer to overcrowded transfer stop
					iter++;
					continue;
				}
			}

			// not too much?
			ware_t neu(goods);
			if(  goods.menge > requested_amount  ) {
				// not all can be loaded
				neu.menge = requested_amount;
				goods.menge -= requested_amount;
				requested_amount = 0;
			}
			else {
				requested_amount -= goods.menge;
				goods.menge = 0;
				iter = wares->erase(iter);
			}
			load.insert(neu);

			book(neu.menge, HALT_DEPARTED);
			resort_freight_info = true;

			if (requested_amount==0) {
				return;
			}
		}
		// nothing there to load
	}
}


void haltestelle_t::fetch_goods_FIFO(slist_tpl<ware_t> &load, const goods_desc_t *good_category, uint32 requested_amount, const vector_tpl<halthandle_t>& destination_halts) {
	cargo_queue_t *wares = cargo[good_category->get_catg_index()];
	if(  !wares  ||  wares->empty()  ||  destination_halts.empty()  ) {
		return;
	}
	search_route_for_invalid_zwischenziel_goods(wares);

	auto increment_while_zwischenziel_is_overcrowded = [&](cargo_queue_t::zwischenziel_iterator& iter) {
		while(iter.valid()) {
			ware_t& goods = (*iter)->goods;
			const bool is_ware_to_overcrowded_halt = welt->get_settings().is_avoid_overcrowding()  &&
				goods.get_zwischenziel()->is_overcrowded(goods.get_index())  &&
				goods.get_ziel() != goods.get_zwischenziel();
			if(  is_ware_to_overcrowded_halt  ) {
				++iter;
			} else {
				break;
			}
		}
	};

	// Key: destination halt id, value: the iterator to the earliest cargo item to the destination.
	std::unordered_map<uint32, cargo_queue_t::zwischenziel_iterator> dest_cargo_item_map;
	// First, fill dest_cargo_item_map
	FOR(vector_tpl<halthandle_t>, const& h, destination_halts) {
		cargo_queue_t::zwischenziel_iterator first_item_itr = wares->zwischenziel_begin(h);
		increment_while_zwischenziel_is_overcrowded(first_item_itr);
		dest_cargo_item_map[h.get_id()] = first_item_itr;
	}

	while(requested_amount > 0) {
		// Pick the goods whose storage index is the earliest across all destinations.
		cargo_queue_t::zwischenziel_iterator first_item_itr = std::min_element(
			dest_cargo_item_map.begin(),
			dest_cargo_item_map.end(),
			[&](const auto& a, const auto& b) {
				// Compare by storage index
				uint64 storage_index_a = a.second.valid() ? a.second.get_storage_index() : UINT64_MAX;
				uint64 storage_index_b = b.second.valid() ? b.second.get_storage_index() : UINT64_MAX;
				return storage_index_a < storage_index_b;
			}
		)->second;
		if(!first_item_itr.valid()) {
			// no more goods for these destination halts
			break;
		}
		ware_t& goods = first_item_itr->get()->goods;
		if (goods.menge == 0) {
			cargo_queue_t::zwischenziel_iterator next_item_itr = wares->erase(first_item_itr);
			increment_while_zwischenziel_is_overcrowded(next_item_itr);
			dest_cargo_item_map[next_item_itr.get_zwischenziel().get_id()] = next_item_itr;
			continue;
		}

		ware_t new_goods(goods);
		if(  goods.menge > requested_amount  ) {
			// not all can be loaded
			new_goods.menge = requested_amount;
			goods.menge -= requested_amount;
			requested_amount = 0;
		}
		else {
			requested_amount -= goods.menge;
			// leave an empty entry => joining will more often work
			goods.menge = 0;
			cargo_queue_t::zwischenziel_iterator next_item_itr = wares->erase(first_item_itr);
			increment_while_zwischenziel_is_overcrowded(next_item_itr);
			dest_cargo_item_map[next_item_itr.get_zwischenziel().get_id()] = next_item_itr;
		}
		load.insert(new_goods);

		book(new_goods.menge, HALT_DEPARTED);
		resort_freight_info = true;
	}
}


void haltestelle_t::search_route_for_invalid_zwischenziel_goods(cargo_queue_t *wares) {
vector_tpl<halthandle_t> goods_zwischenziels;
	wares->get_zwischenziel_of_items(goods_zwischenziels);
	vector_tpl<cargo_queue_t::zwischenziel_iterator> rerouted_iterators;
	for(const auto& zwischenziel : goods_zwischenziels) {
		if(  zwischenziel.is_bound()  ) {
			continue;
		}
		// Needs rerouting
		for(cargo_queue_t::zwischenziel_iterator itr = wares->zwischenziel_begin(zwischenziel); itr.valid();)
		{
			search_route_resumable(itr->get()->goods, itr->get()->arrived_by_foot);
			if(  itr->get()->goods.get_ziel().is_bound()  ) {
				// update_index should not be called here. Otherwise, search_route_resumable may be ran for already rerouted goods.
				rerouted_iterators.append(itr);
				itr++;
			} else {
				// no route anymore
				itr = wares->erase(itr);
			}
		}
	}
	for(cargo_queue_t::zwischenziel_iterator itr : rerouted_iterators) {
		wares->update_index(itr);
	}
	wares->sort_indices();
}


uint32 haltestelle_t::get_ware_summe(const goods_desc_t *wtyp) const
{
	int sum = 0;
	const cargo_queue_t * warray = cargo[wtyp->get_catg_index()];
	if(warray!=NULL) {
		for(const cargo_item_t& i : *warray) {
			if (wtyp->get_index() == i->goods.get_index()) {
				sum += i->goods.menge;
			}
		}
	}
	return sum;
}


uint32 haltestelle_t::get_ware_fuer_zielpos(const goods_desc_t *wtyp, const koord zielpos) const
{
	// One destination can be spread over several packets - they are not always merged
	// (first-come-first-serve keeps them apart, and a packet holds at most
	// ware_t::GOODS_AMOUNT_LIMIT units), so all of them have to be counted.
	uint32 sum = 0;
	const cargo_queue_t * warray = cargo[wtyp->get_catg_index()];
	if(warray!=NULL) {
		for(const cargo_item_t& ware : *warray) {
			const ware_t& goods = ware->goods;
			if(wtyp->get_index()==goods.get_index()  &&  goods.get_zielpos()==zielpos) {
				sum += goods.menge;
			}
		}
	}
	return sum;
}


uint32 haltestelle_t::get_ware_fuer_zwischenziel(const goods_desc_t *wtyp, const halthandle_t zwischenziel) const
{
	uint32 sum = 0;
	const cargo_queue_t * warray = cargo[wtyp->get_catg_index()];
	if(warray!=NULL) {
		for(const cargo_item_t& ware : *warray) {
			const ware_t& goods = ware->goods;
			if(wtyp->get_index()==goods.get_index()  &&  goods.get_zwischenziel()==zwischenziel) {
				sum += goods.menge;
			}
		}
	}
	return sum;
}


bool haltestelle_t::vereinige_waren(const ware_t &ware, bool arrived_by_foot)
{
	// merge cargos only when "load nearest first" policy is applied.
	const settings_t &settings = world()->get_settings();
	const uint16 goods_catg_index = ware.get_desc()->get_catg_index();
	const bool* wefl = waiting_amount_exceeds_FIFO_limit.access(goods_catg_index);
	if(  settings.get_first_come_first_serve(goods_catg_index)  &&  (wefl==NULL  ||  !*wefl)  ) {
		return false;
	}

	// pruefen ob die ware mit bereits wartender ware vereinigt werden kann
	cargo_queue_t * warray = cargo[ware.get_desc()->get_catg_index()];
	if(  !warray  ) {
		return false;
	}
	// menge is a bit field capped at GOODS_AMOUNT_LIMIT, so a merge can overflow the waiting
	// packet. add_goods() saturates and hands back what did not fit; that surplus becomes a
	// packet of its own rather than being silently truncated away.
	ware_t::goods_amount_t surplus = 0;
	bool joined = false;
	for(auto& tmp_cargo : warray->get_ziel_iterators(ware.get_ziel())) {
		ware_t& tmp = tmp_cargo->cargo->goods;
		// join packets with same destination
		// (and the same walking state: otherwise a walked-in packet could receive a route
		// starting with another walk, or a vehicle-arrived packet would lose its walk option)
		if(  ware.same_destination(tmp)  &&  tmp_cargo->cargo->arrived_by_foot==arrived_by_foot  ) {
			if(  ware.get_zwischenziel().is_bound()  &&  ware.get_zwischenziel()!=self  ) {
				// update route if there is newer route
				tmp.set_transit_halts( ware.get_transit_halts() );
				warray->update_index(tmp_cargo);
				warray->sort_indices();
			}
			surplus = tmp.add_goods( ware.menge );
			joined = true;
			break;
		}
	}
	if(  !joined  ) {
		return false;
	}
	// Appended only after the loop: add_goods_to_halt() writes to the very queue that is
	// being iterated above.
	if(  surplus > 0  ) {
		ware_t rest( ware );
		rest.menge = 0;
		rest.add_goods( surplus );
		add_goods_to_halt( halt_waiting_goods_t( rest, welt->get_ticks(), arrived_by_foot ) );
	}
	resort_freight_info = true;
	return true;
}



// put the ware into the internal storage
// take care of all allocation necessary
std::shared_ptr<halt_waiting_goods_t> haltestelle_t::add_goods_to_halt(halt_waiting_goods_t wg)
{
	// now we have to add the ware to the stop
	cargo_queue_t * warray = cargo[wg.goods.get_desc()->get_catg_index()];
	if(warray==NULL) {
		// this type was not stored here before ...
		warray = new cargo_queue_t();
		cargo[wg.goods.get_desc()->get_catg_index()] = warray;
	}
	resort_freight_info = true;
	cargo_item_t goods_ref = cargo_item_t(new halt_waiting_goods_t(wg));
	warray->append(goods_ref);

	return goods_ref;
}



bool haltestelle_t::is_foot_path_connection(halthandle_t dest, uint16 catg_index) const
{
	for(  auto const& conn : all_links[catg_index].connections  ) {
		if(  conn.halt == dest  ) {
			return conn.is_foot_path;
		}
	}
	return false;
}


bool haltestelle_t::try_foot_transit(ware_t &ware, uint8 foot_steps)
{
	if(  foot_steps >= 1  ) { return false; }
	if(  !welt->get_settings().is_transit_by_foot()  ) { return false; }
	const halthandle_t next = ware.get_zwischenziel();
	if(  !next.is_bound()  ||  next == self  ) { return false; }
	if(  !is_foot_path_connection(next, ware.get_desc()->get_catg_index())  ) { return false; }
	// Walk pax to the next halt. Pop the foot hop from transit list so next halt
	// routes from its own position rather than re-entering liefere_an with stale state.
	ware.pop_first_transit_halts();
	next->starte_mit_route(ware, foot_steps + 1);
	return true;
}


/* same as liefere an, but there will be no route calculated,
 * since it hase be calculated just before
 * (execption: route contains us as intermediate stop)
 */
uint32 haltestelle_t::starte_mit_route(ware_t ware, uint8 foot_steps)
{
	if(ware.get_ziel()==self) {
		if(  ware.to_factory  ) {
			// muss an factory geliefert werden
			liefere_an_fabrik(ware);
		}
		// already there: finished (may be happen with overlapping areas and returning passengers)
		return ware.menge;
	}

	// no valid next stops? Or we are the next stop?
	if(ware.get_zwischenziel()==self) {
		dbg->error("haltestelle_t::starte_mit_route()","route cannot contain us as first transfer stop => recalc route!");
		if(  search_route( &self, 1u, false, ware )==NO_ROUTE  ) {
			// no route found?
			dbg->error("haltestelle_t::starte_mit_route()","no route found!");
			return ware.menge;
		}
	}

	// foot_steps>0: the ware has just walked here, so its next leg must be a real vehicle
	const bool arrived_by_foot = foot_steps > 0;

	// If the next hop is a foot-path, walk passengers immediately — no vehicle needed.
	// Checked before joining: joining copies our route onto the waiting packet, and a
	// waiting packet whose next hop is a walk would never be picked up by any vehicle.
	if(  try_foot_transit(ware, foot_steps)  ) {
		return ware.menge;
	}

	// passt das zu bereits wartender ware ?
	// (walked-in and vehicle-arrived goods are kept apart until they board the next vehicle)
	if(vereinige_waren(ware, arrived_by_foot)) {
		// dann sind wir schon fertig;
		return ware.menge;
	}

	// add to internal storage
	add_goods_to_halt(halt_waiting_goods_t(ware, welt->get_ticks(), arrived_by_foot));

	return ware.menge;
}


uint32 haltestelle_t::liefere_an(ware_t ware)
{
	// no valid next stops?
	if(!ware.get_ziel().is_bound()  ||  !ware.get_zwischenziel().is_bound()) {
		// write a log entry and discard the goods
dbg->warning("haltestelle_t::liefere_an()","%d %s delivered to %s have no longer a route to their destination!", ware.menge, translator::translate(ware.get_name()), get_name() );
		return ware.menge;
	}

	// did we arrived?
	if(  welt->access(ware.get_zielpos())->is_connected(self)  ) {
		if(  ware.to_factory  ) {
			// muss an factory geliefert werden
			liefere_an_fabrik(ware);
		}
		else if(  ware.is_passenger()  ) {
			// arriving passenger may create pedestrians
			if(  welt->get_settings().get_show_pax()  ) {
				int menge = ware.menge;
				FOR( slist_tpl<tile_t>, const& i, tiles ) {
					if (menge <= 0) {
						break;
					}
					menge = generate_pedestrians(i.grund->get_pos(), menge);
				}
				INT_CHECK("simhalt 938");
			}
		}
		return ware.menge;
	}

	// do we have already something going in this direction here?
	if(  vereinige_waren(ware)  ) {
		return ware.menge;
	}

	// not near enough => we may need to do a re-routing
	if(  ware.get_zwischenziel()==self  ) {
		ware.pop_first_transit_halts();
	}
	bool target_changed = false;
	if(  is_route_search_needed(ware)  ) {
		halthandle_t old_target = ware.get_ziel();

		search_route_resumable(ware);
		if (!ware.get_ziel().is_bound()) {
			// target halt no longer there => delete and remove from fab in transit
			fabrik_t::update_transit( &ware, false );
			return ware.menge;
		}
		target_changed = old_target != ware.get_ziel();
	}

	// If the (re-)routed next hop is a foot-path, teleport immediately.
	// Checked before joining: joining copies our route onto the waiting packet, and a
	// waiting packet whose next hop is a walk would never be picked up by any vehicle.
	if(  try_foot_transit(ware)  ) {
		return ware.menge;
	}

	// try to join with existing freight only if target has changed
	if(  target_changed  &&  vereinige_waren(ware)  ) {
		return ware.menge;
	}

	// add to internal storage
	add_goods_to_halt(halt_waiting_goods_t(ware, welt->get_ticks()));

	return ware.menge;
}


/**
 * @param[out] buf Goods description text (buf)
 */
void haltestelle_t::get_freight_info(cbuffer_t & buf)
{
	if(resort_freight_info) {
		// resort only inf absolutely needed ...
		resort_freight_info = false;
		buf.clear();

		for(uint32 i=0; i<goods_manager_t::get_max_catg_index(); i++) {
			if(  !cargo[i]  ) {
				continue;
			}
			vector_tpl<ware_t> wvector;
			for(cargo_item_t &w : *cargo[i]) {
				wvector.append(w->goods);
			}
			freight_list_sorter_t::sort_freight(wvector, buf, (freight_list_sorter_t::sort_mode_t)sortierung, NULL, "waiting");
		}
	}
}



void haltestelle_t::get_short_freight_info(cbuffer_t & buf, const char* end) const
{
	bool got_one = false;

	for(unsigned int i=0; i<goods_manager_t::get_count(); i++) {
		const goods_desc_t *wtyp = goods_manager_t::get_info(i);
		if(gibt_ab(wtyp)) {

			// ignore goods with sum=zero
			const int summe=get_ware_summe(wtyp);
			if(summe>0) {

				if(got_one) {
					buf.append(", ");
				}

				int max = get_capacity( min(i, 2) );
				buf.printf("%d(%d)%s %s", summe, max, translator::translate(wtyp->get_mass()), translator::translate(wtyp->get_name()));

				got_one = true;
			}
		}
	}

	if(got_one) {
		buf.append(" ");
		buf.append(translator::translate("waiting"));
		buf.append(end);
	}
	else {
		buf.append(translator::translate("no goods waiting"));
		buf.append(end);
	}
}


void haltestelle_t::get_throughput_info(cbuffer_t& buf, const char* end) const
{
	// check if more than 1 month of history
	int month = get_finance_history( 1, HALT_ARRIVED) == 0 ||
		get_finance_history( 1, HALT_DEPARTED) == 0 ? 0 : 1;
	
	// get throughput of this month (either this or previous month)
	auto throughput = get_finance_history( month, HALT_ARRIVED) <
		get_finance_history( month, HALT_DEPARTED) ?
		get_finance_history( month, HALT_ARRIVED) :
		get_finance_history( month, HALT_DEPARTED);

	// add info to buffer
	buf.printf("%d ", throughput);
	buf.append(translator::translate("transfers"));
	buf.append(end);
}

void haltestelle_t::get_waiting_occupancy_info(cbuffer_t& buf, const char* end) const
{
	// set the waiting values to 0
	bool got_one = false;
	int waiting[3] = {0, 0, 0};

	// find the waiting values and add all wares together
	for(unsigned int i=0; i<goods_manager_t::get_count(); i++) {
		const goods_desc_t *wtyp = goods_manager_t::get_info(i);
		if(gibt_ab(wtyp)) {

			// ignore goods with sum=zero
			const int sum=get_ware_summe(wtyp);
			
			switch (i) {
				case goods_manager_t::INDEX_PAS:
					waiting[0] = sum;
					break;
				case goods_manager_t::INDEX_MAIL:
					waiting[1] = sum;
					break;
				default:
					waiting[2] += sum;
			}
		}
	}

	// prepare the label
	for (uint8 i = 0; i < 3; i++) {
		if (get_capacity(i)) {

			// ignore goods with sum=zero
			const int sum=get_capacity(i);
			if(sum>0) {

				if(got_one) {
					buf.append(", ");
				}

				auto typ = i == 2 ? "ware" : goods_manager_t::get_info(i)->get_name();
				

				auto per = (double) waiting[i]/sum * 100;
				buf.printf("%.2f%% %s", per, translator::translate(typ));

				got_one = true;
			}
		}
	}

	// add label suffix
	if(got_one) {
		buf.append(" ");
		buf.append(translator::translate("waiting"));
		buf.append(end);
	}
	else {
		buf.append(translator::translate("no goods waiting"));
		buf.append(end);
	}
}


void haltestelle_t::open_info_window()
{
	create_win( new halt_info_t(self), w_info, magic_halt_info + self.get_id() );
}


sint64 haltestelle_t::calc_maintenance() const
{
	sint64 maintenance = 0;
	FOR(  slist_tpl<tile_t>,  const& i,  tiles  ) {
		if(  gebaeude_t* const gb = i.grund->find<gebaeude_t>()  ) {
			maintenance += welt->get_settings().maint_building * gb->get_tile()->get_desc()->get_level();
		}
	}
	return maintenance;
}



// changes the owner of this transfer exchange stop, public as well as private
// no_cost == true : public undertaking mode : no cost spend
void haltestelle_t::change_owner( player_t *player, bool halt_only, bool no_cost )
{
	// check if already owned by this player
	if(  owner == player  ) {
		return;
	}

	// change owner of halt
	player_t* const prev_owner = owner;
	// [mod : shingoushori] a public stop taken over by a company: cost and permissions work the other way round
	const bool to_private = prev_owner  &&  prev_owner->is_public_service()  &&  !player->is_public_service();
	owner = player;
	if(  player->is_public_service()  ) {
		// everybody may use a public stop
		flags |= HS_ALLOW_OTHER_PLAYER_CONNECTION;
		set_permissions(~(uint64)0);
	}
	else if(  to_private  ) {
		// the all-players permission of a public stop is meaningless now: only the new owner may use it
		flags &= ~HS_ALLOW_OTHER_PLAYER_CONNECTION;
		set_permissions(0); // set_permissions() always adds the owner
	}
	else {
		// company to company: everybody allowed so far may go on using this stop
		set_permissions(permissions);
	}
	rebuild_connections();
	rebuild_linked_connections();
	rebuild_connected_components();

	// tell the world of it ...
	if(  env_t::networkmode  ) {
		cbuffer_t buf;
		if(  player == welt->get_public_player()  ) {
			buf.printf( translator::translate("%s at (%i,%i) now public stop."), get_name(), get_basis_pos().x, get_basis_pos().y );
		}
		else if(  to_private  ) {
			buf.printf( translator::translate("%s at (%i,%i) now private stop."), get_name(), get_basis_pos().x, get_basis_pos().y );
		}
		if(  buf.len()>0  ) {
			welt->get_message()->add_message( buf, get_basis_pos(), message_t::ai, PLAYER_FLAG|player->get_player_nr(), IMG_EMPTY );
		}
	}

	if(  halt_only  ) {
		// do not change
		return;
	}

	// process every tile of stop
	FOR(slist_tpl<tile_t>, const& i, tiles) {

		grund_t* const gr = i.grund;
		if(  gebaeude_t* gb = gr->find<gebaeude_t>()  ) {
			// change ownership
			player_t *gbplayer =gb->get_owner();
			gb->set_owner(player);
			gb->set_flag(obj_t::dirty);
			sint64 const monthly_costs = welt->get_settings().maint_building * gb->get_tile()->get_desc()->get_level() * gb->get_platform_count();
			waytype_t const costs_type = gb->get_waytype();
			player_t::add_maintenance(gbplayer, -monthly_costs, costs_type);
			player_t::add_maintenance(player, monthly_costs, costs_type);

			// cost is computed as cst_make_public_months
			if(  !no_cost  ) {
				sint64 cost = -welt->scale_with_month_length(monthly_costs * welt->get_settings().cst_make_public_months);
				if(  to_private  ) {
					// the new owner buys the building from the public player
					cost = -cost;
				}
				player_t::book_construction_costs(gbplayer, cost, get_basis_pos(), costs_type);
				player_t::book_construction_costs(player, -cost, koord::invalid, costs_type);
			}
		}

		// change way ownership
		bool has_been_announced = false;
		for(  int j=0;  j<2;  j++  ) {
			if(  weg_t *w=gr->get_weg_nr(j)  ) {
				// change ownership of way...
				player_t *wplayer = w->get_owner();
				if(  prev_owner==wplayer  ) {
					w->set_owner( player );
					w->set_flag(obj_t::dirty);
					sint64 cost = w->get_desc()->get_maintenance();
					// of tunnel...
					if(  tunnel_t *t=gr->find<tunnel_t>()  ) {
						t->set_owner( player );
						t->set_flag(obj_t::dirty);
						cost = t->get_desc()->get_maintenance();
					}
					waytype_t const financetype = w->get_desc()->get_finance_waytype();
					player_t::add_maintenance( wplayer, -cost, financetype);
					player_t::add_maintenance( player, cost, financetype);
					// multiplayer notification message
					if(  prev_owner != welt->get_public_player()  &&  env_t::networkmode  &&  !has_been_announced  ) {
						cbuffer_t buf;
						buf.printf( translator::translate("(%s) now public way."), w->get_pos().get_str() );
						welt->get_message()->add_message( buf, w->get_pos().get_2d(), message_t::ai, PLAYER_FLAG|player->get_player_nr(), IMG_EMPTY );
						has_been_announced = true; // one message is enough
					}
					else if(  to_private  &&  env_t::networkmode  &&  !has_been_announced  ) {
						cbuffer_t buf;
						buf.printf( translator::translate("(%s) now private way."), w->get_pos().get_str() );
						welt->get_message()->add_message( buf, w->get_pos().get_2d(), message_t::ai, PLAYER_FLAG|player->get_player_nr(), IMG_EMPTY );
						has_been_announced = true; // one message is enough
					}
					if(  !no_cost  ) {
						if(  to_private  ) {
							// the new owner buys the way from the public player
							sint64 const price = welt->scale_with_month_length(cost * welt->get_settings().cst_make_public_months );
							player_t::book_construction_costs(wplayer, price, koord::invalid, financetype);
							player_t::book_construction_costs(player, -price, koord::invalid, financetype);
						}
						else {
							sint64 const price = -welt->scale_with_month_length(cost * (player==welt->get_public_player())*welt->get_settings().cst_make_public_months );
							player_t::book_construction_costs(wplayer, price, koord::invalid, financetype);
						}
					}
				}
			}
		}

		// make way object public if any suitable
		for(  uint8 i = 1;  i < gr->get_top();  i++  ) {
			if(  wayobj_t *const wo = obj_cast<wayobj_t>(gr->obj_bei(i))  ) {
				player_t *woplayer = wo->get_owner();
				if(  prev_owner==woplayer  ) {
					sint64 const cost = wo->get_desc()->get_maintenance();
					// change ownership
					wo->set_owner( player );
					wo->set_flag(obj_t::dirty);
					waytype_t const financetype = wo->get_desc()->get_waytype();
					player_t::add_maintenance( woplayer, -cost, financetype);
					player_t::add_maintenance( player, cost, financetype);
					if(  !no_cost  ) {
						player_t::book_construction_costs( woplayer, cost, koord::invalid, financetype);
						if(  to_private  ) {
							// the new owner buys the way object from the public player
							player_t::book_construction_costs( player, -cost, koord::invalid, financetype);
						}
					}
				}
			}
		}
	}
}

bool haltestelle_t::is_connection_allowed(const player_t* player) const {
	return !player
	       ||  (flags & HS_ALLOW_OTHER_PLAYER_CONNECTION)
	       ||  (permissions & ((uint64)1 << player->get_player_nr())) != 0;
}

// merge stop
void haltestelle_t::merge_halt( halthandle_t halt_merged )
{
	if(  halt_merged ==  self  ||  !halt_merged.is_bound()  ) {
		return;
	}

	// After merging, allow everyone who could stop at either halt to continue doing so
	const uint64 merged_perms = halt_merged->get_permissions();

	halt_merged->change_owner( owner, false );

	// add statistics
	for(  int month=0;  month<MAX_MONTHS;  month++  ) {
		for(  int type=0;  type<MAX_HALT_COST;  type++  ) {
			financial_history[month][type] += halt_merged->financial_history[month][type];
			halt_merged->financial_history[month][type] = 0;
		}
	}

	slist_tpl<tile_t> tiles_to_join;
	FOR(slist_tpl<tile_t>, const& i, halt_merged->get_tiles()) {
		tiles_to_join.append(i);
	}

	while(  !tiles_to_join.empty()  ) {

		// ATTENTION: Anz convoi reservation to this tile will be lost!
		grund_t *gr = tiles_to_join.remove_first().grund;

		// transfer tiles to us
		halt_merged->rem_grund(gr);
		add_grund(gr);
	}

	assert(!halt_merged->existiert_in_welt());

	// transfer goods
	halt_merged->transfer_goods(self);
	destroy(halt_merged);

	// Allow everyone who could stop at either halt to continue doing so
	set_permissions(merged_perms | permissions);

	recalc_basis_pos();

	// also rebuild our connections
	recalc_station_type();
	rebuild_connections();
	rebuild_linked_connections();
	rebuild_connected_components();
}
// [mod : shingoushori] mod : changes this to a private transfer exchange stop 3/3
// changes this to a private transfer exchange stop and joins it with the adjacent stops of the new owner
// public_undertaking == true : public undertaking mode : no cost spend
void haltestelle_t::make_private_and_join( player_t *player, bool public_undertaking )
{
	// check if already private
	if(  owner == player  ) {
		return;
	}

	// search for stops to join, before the takeover: afterwards our own tiles would match too
	slist_tpl<halthandle_t> joining;
	FOR(slist_tpl<tile_t>, const& i, tiles) {
		const koord pos = i.grund->get_pos().get_2d();
		for(  uint8 n=0;  n<9;  n++  ) {
			// n==8 is the tile itself, 0...7 are its neighbours
			const planquadrat_t *pl = welt->access( n==8 ? pos : pos+koord::neighbours[n] );
			if(  !pl  ) {
				continue;
			}
			for(  uint8 b=0;  b < pl->get_boden_count();  b++  ) {
				halthandle_t my_halt = pl->get_boden_bei(b)->get_halt();
				if(  my_halt.is_bound()  &&  my_halt!=self  &&  my_halt->get_owner()==player  &&  !joining.is_contained(my_halt)  ) {
					joining.append(my_halt);
				}
			}
		}
	}

	// transfer ownership of the stop and of the buildings, ways and way objects on it
	change_owner( player, false, public_undertaking );

	// set name to name of first stop of the new owner
	if(  !joining.empty()  ) {
		set_name( joining.front()->get_name());
	}

	// after joining, allow everyone who could stop at any of the joined halts to continue doing so
	uint64 joined_perms = permissions;

	while(  !joining.empty()  ) {
		// join this halt with me
		halthandle_t halt = joining.remove_first();
		joined_perms |= halt->get_permissions();
		if(  halt->is_allow_other_player_connection()  ) {
			flags |= HS_ALLOW_OTHER_PLAYER_CONNECTION;
		}

		// now with the second stop
		while(  halt.is_bound()  &&  halt!=self  ) {
			// add statistics
			for(  int month=0;  month<MAX_MONTHS;  month++  ) {
				for(  int type=0;  type<MAX_HALT_COST;  type++  ) {
					financial_history[month][type] += halt->financial_history[month][type];
					halt->financial_history[month][type] = 0;	// to avoid counting twice
				}
			}

			// we always take the first remaining tile and transfer it => more safe
			koord3d t = halt->get_basis_pos3d();
			grund_t *gr = welt->lookup(t);

			// transfer tiles to us
			halt->rem_grund(gr);
			add_grund(gr);
			// and check for existence
			if(!halt->existiert_in_welt()) {
				// transfer goods
				halt->transfer_goods(self);

				// rebuild connections of all linked halts
				// otherwise these halts would lose connections and freight might get lost
				// (until complete rebuild_connections task is finished)
				halt->rebuild_linked_connections();

				destroy(halt);
			}
		}
	}
	set_permissions(joined_perms);

	recalc_basis_pos();

	// also rebuild our connections
	recalc_station_type();
	rebuild_connections();
	rebuild_linked_connections();
	rebuild_connected_components();
}

void haltestelle_t::transfer_goods(halthandle_t halt)
{
	if (!self.is_bound() || !halt.is_bound()) {
		return;
	}
	// transfer goods to halt
	for(uint32 i=0; i<goods_manager_t::get_max_catg_index(); i++) {
		const cargo_queue_t * warray = cargo[i];
		if (warray) {
			for(const cargo_item_t &j : *warray) {
				halt->add_goods_to_halt(*j.get());
			}
			delete cargo[i];
			cargo[i] = NULL;
		}
	}
}


// private helper function for recalc_station_type()
void haltestelle_t::add_to_station_type( grund_t *gr )
{
	// init in any case ...
	if(  tiles.empty()  ) {
		capacity[0] = 0;
		capacity[1] = 0;
		capacity[2] = 0;
		enables = 0;
		station_type = invalid;
	}

	const gebaeude_t* gb = gr->find<gebaeude_t>();
	const building_desc_t *desc=gb?gb->get_tile()->get_desc():NULL;

	if(  gr->is_water()  &&  gb  ) {
		// may happen around oil rigs and so on
		station_type |= dock;
		// for water factories
		if(desc) {
			// enabled the matching types
			enables |= desc->get_enabled();
			if (welt->get_settings().is_separate_halt_capacities()) {
				if(desc->get_enabled()&1) {
					capacity[0] += desc->get_capacity();
				}
				if(desc->get_enabled()&2) {
					capacity[1] += desc->get_capacity();
				}
				if(desc->get_enabled()&4) {
					capacity[2] += desc->get_capacity();
				}
			}
			else {
				// no separate capacities: sum up all
				capacity[0] += desc->get_capacity();
				capacity[2] = capacity[1] = capacity[0];
			}
		}
		return;
	}

	if(  desc==NULL  ) {
		// no desc, but solid ground?!?
		dbg->error("haltestelle_t::get_station_type()","ground belongs to halt but no desc?");
		return;
	}

	// there is only one loading bay ...
	switch (desc->get_type()) {
		case building_desc_t::dock:
		case building_desc_t::flat_dock: station_type |= dock;         break;

		// two ways on ground can only happen for tram tracks on streets, there buses and trams can stop
		case building_desc_t::generic_stop:
			switch (desc->get_extra()) {
				case road_wt:
					station_type |= (desc->get_enabled()&3)!=0 ? busstop : loadingbay;
					if (gr->has_two_ways()  &&  !gr->has_two_same_waytype_ways()) { // tram track on street (not a closed diagonal)
						station_type |= tramstop;
					}
					break;
				case water_wt:       station_type |= dock;            break;
				case air_wt:         station_type |= airstop;         break;
				case monorail_wt:    station_type |= monorailstop;    break;
				case track_wt:       station_type |= railstation;     break;
				case tram_wt:
					station_type |= tramstop;
					if (gr->has_two_ways()  &&  !gr->has_two_same_waytype_ways()) { // tram track on street (not a closed diagonal)
						station_type |= (desc->get_enabled()&3)!=0 ? busstop : loadingbay;
					}
					break;
				case maglev_wt:      station_type |= maglevstop;      break;
				case narrowgauge_wt: station_type |= narrowgaugestop; break;
				default: ;
			}
			break;
		default: ;
	}

	// enabled the matching types
	enables |= desc->get_enabled();
	// a closed diagonal stop has a platform on each leg
	const uint32 platform_capacity = desc->get_capacity() * gb->get_platform_count();
	if (welt->get_settings().is_separate_halt_capacities()) {
		if(desc->get_enabled()&1) {
			capacity[0] += platform_capacity;
		}
		if(desc->get_enabled()&2) {
			capacity[1] += platform_capacity;
		}
		if(desc->get_enabled()&4) {
			capacity[2] += platform_capacity;
		}
	}
	else {
		// no separate capacities: sum up all
		capacity[0] += platform_capacity;
		capacity[2] = capacity[1] = capacity[0];
	}
}

/*
 * recalculated the station type(s)
 * since it iterates over all ground, this is better not done too often, because line management and station list
 * queries this information regularly; Thus, we do this, when adding new ground
 * This recalculates also the capacity from the building levels ...
 */
void haltestelle_t::recalc_station_type()
{
	capacity[0] = 0;
	capacity[1] = 0;
	capacity[2] = 0;
	enables = 0;
	station_type = invalid;

	// iterate over all tiles
	FOR(slist_tpl<tile_t>, const& i, tiles) {
		grund_t* const gr = i.grund;
		add_to_station_type( gr );
	}
	// and set halt info again
	FOR(slist_tpl<tile_t>, const& i, tiles) {
		i.grund->set_halt( self );
	}
	recalc_status();
}

haltestelle_t::stationtyp haltestelle_t::get_connected_station_type() const
{
	stationtyp typ = invalid;
	for(uint32 i=registered_lines.get_count(); i-->0;) {
		waytype_t wt = registered_lines[i]->get_schedule()->get_waytype();
		switch (wt)
		{
			case road_wt:	 	 typ |= busstop; 		 break;
			case water_wt:       typ |= dock;            break;
			case air_wt:         typ |= airstop;         break;
			case monorail_wt:    typ |= monorailstop;    break;
			case tram_wt:
			case track_wt:       typ |= railstation;     break;
			case maglev_wt:      typ |= maglevstop;      break;
			case narrowgauge_wt: typ |= narrowgaugestop; break;
			default: ;
		}
	}
	for(uint32 i=registered_convoys.get_count(); i-->0;) {
		waytype_t wt = registered_convoys[i]->get_schedule()->get_waytype();
		switch (wt)
		{
			case road_wt:	 	 typ |= busstop; 		 break;
			case water_wt:       typ |= dock;            break;
			case air_wt:         typ |= airstop;         break;
			case monorail_wt:    typ |= monorailstop;    break;
			case tram_wt:
			case track_wt:       typ |= railstation;     break;
			case maglev_wt:      typ |= maglevstop;      break;
			case narrowgauge_wt: typ |= narrowgaugestop; break;
			default: ;
		}		
	}
	return typ&station_type;
}


int haltestelle_t::generate_pedestrians(koord3d pos, int count)
{
	pedestrian_t::generate_pedestrians_at(pos, count);
	for(int i=0; i<4 && count>0; i++) {
		pedestrian_t::generate_pedestrians_at(pos+koord::nesw[i], count);
	}
	return count;
}

// necessary to load pre0.99.13 savegames
void warenziel_rdwr(loadsave_t *file)
{
	koord ziel;
	ziel.rdwr(file);
	char tn[256];
	file->rdwr_str(tn, lengthof(tn));
}


void haltestelle_t::rdwr(loadsave_t *file)
{
	xml_tag_t h( file, "haltestelle_t" );

	sint32 owner_n;
	koord3d k;

	// will restore halthandle_t after loading
	if(file->is_version_atleast(110, 6)) {
		if(  file->get_OTRP_version() >= 55  ) {
			if(file->is_saving()) {
				uint32 halt_id = self.is_bound() ? self.get_id() : 0;
				file->rdwr_long(halt_id);
			}
			else {
				uint32 halt_id;
				file->rdwr_long(halt_id);
				self.set_id(halt_id);
				self = halthandle_t(this, halt_id);
			}
		}
		else {
			if(file->is_saving()) {
				uint16 halt_id = self.is_bound() ? (uint16)self.get_id() : 0;
				file->rdwr_short(halt_id);
			}
			else {
				uint16 halt_id;
				file->rdwr_short(halt_id);
				self.set_id(halt_id);
				self = halthandle_t(this, (uint32)halt_id);
			}
		}
	}
	else {
		if (file->is_loading()) {
			self = halthandle_t(this);
		}
	}

	if(file->is_saving()) {
		owner_n = welt->sp2num( owner );
	}

	if(file->is_version_less(99, 8)) {
		init_pos.rdwr( file );
	}
	file->rdwr_player_nr(owner_n);

	if(file->is_version_less(88, 6)) {
		bool dummy;
		file->rdwr_bool(dummy); // pax
		file->rdwr_bool(dummy); // mail
		file->rdwr_bool(dummy); // ware
	}

	if(file->is_loading()) {
		owner = welt->get_player(owner_n);
		k.rdwr( file );
		while(k!=koord3d::invalid) {
			grund_t *gr = welt->lookup(k);
			if(!gr) {
				dbg->error("haltestelle_t::rdwr()", "invalid position %s", k.get_str() );
				gr = welt->lookup_kartenboden(k.get_2d());
				dbg->error("haltestelle_t::rdwr()", "setting to %s", gr->get_pos().get_str() );
			}
			// during loading and saving halts will be referred by their base position
			// so we may already be defined ...
			if(gr->get_halt().is_bound()) {
				dbg->warning( "haltestelle_t::rdwr()", "bound to ground twice at (%i,%i)!", k.x, k.y );
			}
			// now check, if there is a building -> we allow no longer ground without building!
			const gebaeude_t* gb = gr->find<gebaeude_t>();
			const building_desc_t *desc=gb?gb->get_tile()->get_desc():NULL;
			if(desc) {
				add_grund( gr, false /*do not relink factories now*/ );
				// reconnect_factories will be called in finish_rd
			}
			else {
				dbg->warning("haltestelle_t::rdwr()", "will no longer add ground without building at %s!", k.get_str() );
			}
			k.rdwr( file );
		}
	}
	else {
		FOR(slist_tpl<tile_t>, const& i, tiles) {
			k = i.grund->get_pos();
			k.rdwr( file );
		}
		k = koord3d::invalid;
		k.rdwr( file );
	}

	// Used only in loading, for constructing fresh_cargo reference lists from the archived addresses.
	// The hash table of (archived address value, shared_ptr) of cargo items.
	// std::unordered_map is used here instead of inthashtable_tpl because inthashtable_tpl is slow.
	std::unordered_map<sint64, cargo_item_t> archived_cargo_address_table;

	init_pos = tiles.empty() ? koord::invalid : tiles.front().grund->get_pos().get_2d();
	if(file->is_saving()) {
		const char *s;
		for(uint32 i=0; i<goods_manager_t::get_max_catg_index(); i++) {
			cargo_queue_t *warray = cargo[i];
			if(warray) {
				s = "y"; // needs to be non-empty
				file->rdwr_str(s);
				if(  file->is_version_less(112, 3)  ) {
					uint16 count = warray->get_count();
					file->rdwr_short(count);
				}
				else {
					uint32 count = warray->get_count();
					file->rdwr_long(count);
				}
				for(cargo_item_t &ware : *warray) {
					ware->goods.rdwr(file);
					if(  file->get_OTRP_version()>=36  ) {
						file->rdwr_long(ware->arrived_time);
					}
					if(  file->get_OTRP_version()>=40  ) {
						sint64 pointer = (sint64)ware.get(); 
						file->rdwr_longlong(pointer); // save the address
					}
					if(  file->get_OTRP_version()>=65  ) {
						file->rdwr_bool(ware->arrived_by_foot);
					}
				}
			}
		}
		s = "";
		file->rdwr_str(s);
	}
	else {
		// restoring all goods in the station
		char s[256];
		file->rdwr_str(s, lengthof(s));
		while(*s) {
			uint32 count;
			if(  file->is_version_less(112, 3)  ) {
				uint16 scount;
				file->rdwr_short(scount);
				count = scount;
			}
			else {
				file->rdwr_long(count);
			}
			if(count>0) {
				for(  uint32 i = 0;  i < count;  i++  ) {
					// add to internal storage (use this function, since the old categories were different)
					// A packet saved with a wider amount field than ware_t has now is split
					// into several; only the first of them keeps the archived address, so the
					// extra ones simply do not take part in the fresh-cargo bookkeeping.
					ware_t ware;
					vector_tpl<ware_t> split_off;
					ware.rdwr(file, &split_off);
					uint32 arrived_time = INVALID_CARGO_ARRIVED_TIME;
					if(  file->get_OTRP_version()>=36  ) {
						file->rdwr_long(arrived_time);
					}
					sint64 archived_address;
					if(  file->get_OTRP_version()>=40  ) {
						file->rdwr_longlong(archived_address);
					}
					bool arrived_by_foot = false;
					if(  file->get_OTRP_version()>=65  ) {
						file->rdwr_bool(arrived_by_foot);
					}
					if(  ware.get_desc()  &&  ware.menge>0  &&  welt->is_within_limits(ware.get_zielpos())  ) {
						cargo_item_t goods_ref = add_goods_to_halt(halt_waiting_goods_t(ware, arrived_time, arrived_by_foot));
						if(  file->get_OTRP_version()>=40  ) {
							archived_cargo_address_table.emplace(archived_address, goods_ref);
						}
						// restore in-transit information
						fabrik_t::update_transit( &ware, true );
						FOR(vector_tpl<ware_t>, &extra, split_off) {
							add_goods_to_halt(halt_waiting_goods_t(extra, arrived_time, arrived_by_foot));
							fabrik_t::update_transit( &extra, true );
						}
					}
					else if(  ware.menge>0  ) {
						if(  ware.get_desc()  ) {
							dbg->error( "haltestelle_t::rdwr()", "%i of %s to %s ignored!", ware.menge, ware.get_name(), ware.get_zielpos().get_str() );
						}
						else {
							dbg->error( "haltestelle_t::rdwr()", "%i of unknown to %s ignored!", ware.menge, ware.get_zielpos().get_str() );
						}
					}
				}
			}
			file->rdwr_str(s, lengthof(s));
		}

		// old games save the list with stations
		// however, we have to rebuilt them anyway for the new format
		if(file->is_version_less(99, 13)) {
			uint16 count;
			file->rdwr_short(count);
			for(int i=0; i<count; i++) {
				warenziel_rdwr(file);
			}
		}

	}

	if(  file->is_version_atleast(111, 1)  ) {
		// read/write original 8 stats
		for (int j = 0; j<8; j++) {
			for (size_t k = MAX_MONTHS; k-- != 0;) {
				file->rdwr_longlong(financial_history[k][j]);
			}
		}
		// HALT_REVENUE added in OTRP version 59
		if(  file->get_OTRP_version() >= 59  ) {
			for (size_t k = MAX_MONTHS; k-- != 0;) {
				file->rdwr_longlong(financial_history[k][HALT_REVENUE]);
			}
		}
		else {
			for (size_t k = MAX_MONTHS; k-- != 0;) {
				financial_history[k][HALT_REVENUE] = 0;
			}
		}
	}
	else {
		// old history did not know about walked pax
		for (int j = 0; j<7; j++) {
			for (size_t k = MAX_MONTHS; k-- != 0;) {
				file->rdwr_longlong(financial_history[k][j]);
			}
		}
		for (size_t k = MAX_MONTHS; k-- != 0;) {
			financial_history[k][HALT_WALKED] = 0;
			financial_history[k][HALT_REVENUE] = 0;
		}
	}

	// read and write departure slots.
	if(  file->get_OTRP_version()>=24  ) {
		for(uint8 idx=0; idx<DST_SIZE; idx++) {
			uint32 n = departure_slot_table[idx].get_count();
			file->rdwr_long(n);
			slist_tpl<departure_t>::iterator i = departure_slot_table[idx].begin();
			if(  file->is_loading()  ) {
				departure_slot_table[idx].clear();
			}
			for(uint8 k=0; k<n; k++) {
				departure_t d = file->is_loading() ? departure_t() : *i;
				file->rdwr_long(d.arr_tick);
				file->rdwr_long(d.dep_tick);
				file->rdwr_long(d.exp_tick);
				if(  file->get_OTRP_version()>=27  ) {
					file->rdwr_byte(d.stop_index);
				} else {
					d.stop_index = 0;
				}
				convoi_t::rdwr_convoihandle_t(file, d.cnv);
				if(  file->is_loading()  ) {
					departure_slot_table[idx].append(d);
				} else {
					i++; // increment iterator
				}
			}
		}
	}

	// read and write fresh_cargo
	auto rdwr_longlong_item = [](loadsave_t *file, sint64 &v) {
		file->rdwr_longlong(v);
	};
	if(  file->is_loading()  ) {
		for(uint32 i=0; i<goods_manager_t::get_max_catg_index(); i++) {
			if (cargo[i]) {
				cargo[i]->clear_fresh();
			}
		}
	}
	if(  file->get_OTRP_version()>=40  ) {
		// The number of goods categories no longer fits into a byte since OTRP version 64.
		if(  file->is_loading()  ) {
			uint32 list_count;
			if(  file->get_OTRP_version()>=64  ) {
				uint16 c;
				file->rdwr_short(c);
				list_count = c;
			}
			else {
				uint8 c;
				file->rdwr_byte(c);
				list_count = c;
			}
			for(uint32 i=0; i<list_count; i++) {
				vector_tpl<sint64> ref_addresses;
				file->rdwr_vector(ref_addresses, rdwr_longlong_item);
				FOR(vector_tpl<sint64>, &addr, ref_addresses) {
					auto cargo_ptr = archived_cargo_address_table.find(addr);
					if(  cargo_ptr != archived_cargo_address_table.end()  ) {
						if (i < goods_manager_t::get_max_catg_index() && cargo[i]) {
							cargo[i]->make_fresh(cargo_ptr->second);
						}
					}
				}
			}
		} else {
			uint32 list_count = goods_manager_t::get_max_catg_index();
			if(  file->get_OTRP_version()>=64  ) {
				uint16 c = (uint16)list_count;
				file->rdwr_short(c);
			}
			else {
				// old format: the count has to fit into a byte, so the rest cannot be stored
				list_count = min( list_count, (uint32)255 );
				uint8 c = (uint8)list_count;
				file->rdwr_byte(c);
			}
			for(uint32 i=0; i<list_count; i++) {
				vector_tpl<sint64> ref_addresses;
				if (cargo[i]) {
					cargo[i]->get_fresh_addresses(ref_addresses);
				}
				file->rdwr_vector(ref_addresses, rdwr_longlong_item);
			}
		}
	}

	if(  file->get_OTRP_version()>=42  ) {
		uint8 temp_flags=flags;
		if(  file->is_saving() && (get_permissions() & ~((uint64)1<<get_owner()->get_player_nr())) && file->get_OTRP_version()<57  ) {
			// for old version saving.
			// we only has "all connection" flag.
			temp_flags|=HS_ALLOW_OTHER_PLAYER_CONNECTION;
		}
		file->rdwr_byte(temp_flags);
		if(  file->is_loading()  ) {
			flags=temp_flags;
		}

	}

	if(  file->get_OTRP_version() >= 59  ) {
		// full 64-bit permissions
		file->rdwr_longlong((sint64&)permissions);
		if(  file->is_loading()  ) {
			set_permissions(permissions);
		}
	}
	else if(  file->get_OTRP_version() >= 57  ||  file->is_version_atleast(124, 5)  ) {
		// OTRP v57 / standard 124.5+ used uint16
		uint16 short_perms = (uint16)(permissions & 0xFFFF);
		file->rdwr_short(short_perms);
		if(  file->is_loading()  ) {
			set_permissions((uint64)short_perms);
		}
	}
	else if(  file->is_loading()  ) {
		// Migrate from the old HS_ALLOW_OTHER_PLAYER_CONNECTION flag:
		// If it was set, all players were allowed; otherwise only the owner.
		if(  !owner  ||  owner->is_public_service()  ||  (flags & HS_ALLOW_OTHER_PLAYER_CONNECTION)  ) {
			set_permissions(~(uint64)0);
		}
		else {
			set_permissions(owner ? ((uint64)1 << owner->get_player_nr()) : ~(uint64)0);
		}
	}
	else if(  file->is_saving()  ) {
		// Migrate from the old HS_ALLOW_OTHER_PLAYER_CONNECTION flag:
		// If it was set, all players were allowed; otherwise only the owner.
		if(  !owner  ||  owner->is_public_service()  ||  (flags & HS_ALLOW_OTHER_PLAYER_CONNECTION)  ) {
			set_permissions(~(uint64)0);
		}
		else {
			set_permissions(owner ? ((uint64)1 << owner->get_player_nr()) : ~(uint64)0);
		}
	}
}



void haltestelle_t::finish_rd()
{
	reconnect_factories();

	stale_convois.clear();
	stale_lines.clear();
	// fix good destination coordinates
	for(uint32 i=0; i<goods_manager_t::get_max_catg_index(); i++) {
		if(cargo[i]) {
			cargo_queue_t * warray = cargo[i];
			for(cargo_item_t & j : *warray) {
				j->goods.finish_rd(welt);
			}
		}
	}

	// handle name for old stations which don't exist in kartenboden
	// also recover from stations without tiles (from broken savegames)
	grund_t* bd = welt->lookup(get_basis_pos3d());
	if(bd!=NULL) {

		// what kind of station here?
		recalc_station_type();

		if(  !bd->get_flag(grund_t::has_text)  ) {
			// restore label and bridges
			grund_t* bd_old = welt->lookup_kartenboden(get_basis_pos());
			if(bd_old) {
				// transfer name (if there)
				const char *name = bd->get_text();
				if(name) {
					set_name( name );
					bd_old->set_text( NULL );
				}
				else {
					set_name( "Unknown" );
				}
			}
		}
		else {
			const char *current_name = bd->get_text();
			if(  all_names.get(current_name).is_bound()  &&  fabrik_t::get_fab(get_basis_pos())==NULL  ) {
				// try to get a new name ...
				const char *new_name;
				if(  station_type & airstop  ) {
					new_name = create_name( get_basis_pos(), "Airport" );
				}
				else if(  station_type & dock  ) {
					new_name = create_name( get_basis_pos(), "Dock" );
				}
				else if(  station_type & (railstation|monorailstop|maglevstop|narrowgaugestop)  ) {
					new_name = create_name( get_basis_pos(), "BF" );
				}
				else {
					new_name = create_name( get_basis_pos(), "H" );
				}
				dbg->warning("haltestelle_t::set_name()","name already used: \'%s\' -> \'%s\'", current_name, new_name );
				bd->set_text( new_name );
				current_name = new_name;
			}
			all_names.set( current_name, self );
		}
	}

	recalc_status();
}



void haltestelle_t::book(sint64 amount, int cost_type)
{
	assert(cost_type <= MAX_HALT_COST);
	financial_history[0][cost_type] += amount;
}



void haltestelle_t::init_financial_history()
{
	for (int j = 0; j<MAX_HALT_COST; j++)
	{
		for (size_t k = MAX_MONTHS; k-- != 0;) {
			financial_history[k][j] = 0;
		}
	}
}



/**
 * Calculates a status color for status bars
 */
void haltestelle_t::recalc_status()
{
	status_color = color_idx_to_rgb(financial_history[0][HALT_CONVOIS_ARRIVED] > 0 ? COL_GREEN : COL_YELLOW);

	// since the status is ordered ...
	uint8 status_bits = 0;

	MEMZERO(overcrowded);

	uint64 total_sum = 0;
	if(get_pax_enabled()) {
		const uint32 max_ware = get_capacity(0);
		total_sum += get_ware_summe(goods_manager_t::passengers);
		if(total_sum>max_ware) {
			overcrowded[0] |= 1;
		}
		if(get_pax_unhappy() > 40 ) {
			status_bits = (total_sum>max_ware+200 || (total_sum>max_ware  &&  get_pax_unhappy()>200)) ? 2 : 1;
		}
		else if(total_sum>max_ware) {
			status_bits = total_sum>max_ware+200 ? 2 : 1;
		}
	}

	if(get_mail_enabled()) {
		const uint32 max_ware = get_capacity(1);
		const uint32 mail = get_ware_summe(goods_manager_t::mail);
		total_sum += mail;
		if(mail>max_ware) {
			status_bits |= mail>max_ware+200 ? 2 : 1;
			overcrowded[0] |= 2;
		}
	}

	// now for all goods
	if(status_color!=color_idx_to_rgb(COL_RED)  &&  get_ware_enabled()) {
		const uint32 count = goods_manager_t::get_count();
		const uint32 max_ware = get_capacity(2);
		for(  uint32 i = 3;  i < count;  i++  ) {
			goods_desc_t const* const wtyp = goods_manager_t::get_info(i);
			const uint32 ware_sum = get_ware_summe(wtyp);
			total_sum += ware_sum;
			if(ware_sum>max_ware) {
				status_bits |= ware_sum > max_ware + 32 ? 2 : 1; // for now report only serious overcrowding on transfer stops
				overcrowded[wtyp->get_index()/8] |= 1<<(wtyp->get_index()%8);
			}
		}
	}

	// take the worst color for status
	if(  status_bits  ) {
		status_color = color_idx_to_rgb(status_bits&2 ? COL_RED : COL_ORANGE);
	}
	else {
		status_color = color_idx_to_rgb((financial_history[0][HALT_WAITING]+financial_history[0][HALT_DEPARTED] == 0) ? COL_YELLOW : COL_GREEN);
	}

	financial_history[0][HALT_WAITING] = total_sum;

	// update waiting_amount_exceeds_FIFO_limit
	const uint32 fifo_limit = world()->get_settings().get_waiting_limit_for_first_come_first_serve();
	for(  uint32 i = 0;  i<goods_manager_t::get_max_catg_index();  i++  ) {
		if(  cargo[i] != NULL  ) {
			const uint32 ware_sum = get_ware_summe(goods_manager_t::get_info(i));
			waiting_amount_exceeds_FIFO_limit.set(i, ware_sum > fifo_limit);
		}
	}
}



/**
 * Draws some nice colored bars giving some status information
 */
void haltestelle_t::display_status(sint16 xpos, sint16 ypos)
{
	// we do not need to show allowed players for public halt
	const bool show_allowed_players = ((env_t::show_names & env_t::SHOW_ALLOWED_PLAYERS) != 0) && get_owner()!=welt->get_public_player();
	const bool show_waiting_bars    = (env_t::show_names & env_t::SHOW_WAITING_BARS)    != 0;

	// Count how many distinct players are permitted to stop here
	uint16 player_count = 0;
	if(  show_allowed_players  ) {
		for(  uint16 i = 0;  i < PLAYER_UNOWNED;  i++  ) {
			if(  (permissions & ((uint64)1<<i))  &&  welt->get_player(i)  ) {
				player_count++;
			}
		}
	}

	// Track permission changes for dirty-rect management
	bool players_dirty = false;
	if(  show_allowed_players  &&  permissions != last_permissions  ) {
		if(  last_player_count > 1  ) {
			// Erase the old player color strip
			const sint16 x = xpos - (last_player_count * 17 - get_tile_raster_width()) / 2;
			mark_rect_dirty_wc( x, ypos - D_WAITINGBAR_WIDTH - 1, x + last_player_count * 17, ypos );
		}
		last_permissions = permissions;
		last_player_count = player_count;
		players_dirty = true;
	}

	// Draw one colored rectangle per permitted player (only when >1 to avoid clutter on single-owner stops)
	if(  show_allowed_players  &&  player_count > 1  ) {
		sint16 x = xpos - (player_count * 17 - get_tile_raster_width()) / 2;
		for(  uint16 i = 0;  i < PLAYER_UNOWNED;  i++  ) {
			if(  (permissions & ((uint64)1<<i))  &&  welt->get_player(i)  ) {
				const PIXVAL color = color_idx_to_rgb( welt->get_player(i)->get_player_color1() + 4 );
				display_fillbox_wh_clip_rgb( x, ypos - D_WAITINGBAR_WIDTH, 16, D_WAITINGBAR_WIDTH, color, players_dirty );
				x += 17;
			}
		}
		ypos += -D_WAITINGBAR_WIDTH - 1;
	}

	if(  !show_waiting_bars  ) {
		return;
	}

	// ignore freight that cannot reach to this station
	sint16 count = 0;
	for(  uint16 i = 0;  i < goods_manager_t::get_count();  i++  ) {
		if(  i == 2  ) {
			continue; // ignore freight none
		}
		if(  gibt_ab( goods_manager_t::get_info(i) )  ) {
			count++;
		}
	}

	ypos += -D_WAITINGBAR_WIDTH - LINESPACE/6;

	if(  count != last_bar_count  ||  players_dirty  ) {
		// bars will shift x positions, mark entire station bar region dirty
		scr_coord_val max_bar_height = 0;
		for(  sint16 i = 0;  i < last_bar_count;  i++  ) {
			if(  last_bar_height[i] > max_bar_height  ) {
				max_bar_height = last_bar_height[i];
			}
		}
		const scr_coord_val x = xpos - (last_bar_count * D_WAITINGBAR_WIDTH - get_tile_raster_width()) / 2;
		mark_rect_dirty_wc( x - 1 - D_WAITINGBAR_WIDTH, ypos, x + last_bar_count * D_WAITINGBAR_WIDTH + 12 - 2, ypos - 11 );

		// reset bar heights for new count
		last_bar_height.clear();
		last_bar_height.resize( count );
		for(  sint16 i = 0;  i < count;  i++  ) {
			last_bar_height.append(0);
		}
		last_bar_count = count;
	}

	xpos -= (count * D_WAITINGBAR_WIDTH - get_tile_raster_width()) / 2;
	const int x = xpos;

	sint16 bar_height_index = 0;
	uint32 max_capacity;
	for(  uint32 i = 0;  i < goods_manager_t::get_count();  i++  ) {
		if(  i == 2  ) {
			continue; // ignore freight none
		}
		const goods_desc_t *wtyp = goods_manager_t::get_info(i);
		if(  gibt_ab( wtyp )  ) {
			if(  i < 2  ) {
				max_capacity = get_capacity(i);
			}
			else {
				max_capacity = get_capacity(2);
			}
			const uint32 sum = get_ware_summe( wtyp );
			uint32 v = min( sum, max_capacity );
			if(  max_capacity > 512  ) {
				v = 2 + (v * 128) / max_capacity;
			}
			else {
				v = (v / 4) + 2;
			}

			display_fillbox_wh_clip_rgb( xpos, ypos - v - 1, 1, v, color_idx_to_rgb( COL_GREY4 ), false );
			display_fillbox_wh_clip_rgb( xpos + 1, ypos - v - 1, D_WAITINGBAR_WIDTH - 2, v, wtyp->get_color(), false );
			display_fillbox_wh_clip_rgb( xpos + D_WAITINGBAR_WIDTH - 1, ypos - v - 1, 1, v, color_idx_to_rgb( COL_GREY1 ), false );

			// show up arrow for capped values
			if(  sum > max_capacity  ) {
				display_fillbox_wh_clip_rgb( xpos + (D_WAITINGBAR_WIDTH / 2) - 1, ypos - v - 6, 2, 4, color_idx_to_rgb( COL_WHITE ), false );
				display_fillbox_wh_clip_rgb( xpos + (D_WAITINGBAR_WIDTH / 2) - 2, ypos - v - 5, 4, 1, color_idx_to_rgb( COL_WHITE ), false );
				v += 5; // for marking dirty
			}

			if(  last_bar_height[bar_height_index] != (scr_coord_val)v  ) {
				if(  (scr_coord_val)v > last_bar_height[bar_height_index]  ) {
					// bar will be longer, mark new height dirty
					mark_rect_dirty_wc( xpos, ypos - v - 1, xpos + D_WAITINGBAR_WIDTH, ypos - 1 );
				}
				else {
					// bar will be shorter, mark old height dirty
					mark_rect_dirty_wc( xpos, ypos - last_bar_height[ bar_height_index ] - 1, xpos + D_WAITINGBAR_WIDTH, ypos - 1 );
				}
				last_bar_height[bar_height_index] = v;
			}

			bar_height_index++;
			xpos += D_WAITINGBAR_WIDTH;
		}
	}

	// status color box below
	bool dirty = false;
	if(  get_status_farbe() != last_status_color  ) {
		last_status_color = get_status_farbe();
		dirty = true;
	}
	display_fillbox_wh_clip_rgb( x - 1 - 4, ypos, count * D_WAITINGBAR_WIDTH + 12 - 2, D_WAITINGBAR_WIDTH, get_status_farbe(), dirty );
}



uint16 haltestelle_t::get_tile_coverage(const grund_t *gr)
{
	// the waytype of the building, not of the way on this tile
	waytype_t wt = invalid_wt;
	if(  const gebaeude_t *gb = gr->find<gebaeude_t>()  ) {
		wt = gb->get_tile()->get_desc()->get_finance_waytype();
		if(  wt == ignore_wt  ) {
			// no waytype building (e.g. extension)
			wt = invalid_wt;
		}
	}
	return welt->get_settings().get_station_coverage(wt);
}


uint16 haltestelle_t::get_tile_reach(const tile_t &tile)
{
	return max( tile.coverage, welt->get_settings().get_station_coverage_water() );
}


bool haltestelle_t::is_tile_covering(const tile_t &tile, koord pos)
{
	koord const d = tile.grund->get_pos().get_2d() - pos;
	sint16 const dist = max( abs(d.x), abs(d.y) );
	sint16 cov = tile.coverage;
	// sea tiles have their own coverage (rivers are not water ground)
	const grund_t *gr = welt->lookup_kartenboden(pos);
	if(  gr  &&  gr->is_water()  ) {
		cov = welt->get_settings().get_station_coverage_water();
	}
	return dist <= cov;
}


bool haltestelle_t::is_covering(koord pos) const
{
	FOR(slist_tpl<tile_t>, const& i, tiles) {
		if(  is_tile_covering(i, pos)  ) {
			return true;
		}
	}
	return false;
}


bool haltestelle_t::covers_any_tile_of(halthandle_t other) const
{
	FOR(slist_tpl<tile_t>, const& i, other->get_tiles()) {
		if(  is_covering( i.grund->get_pos().get_2d() )  ) {
			return true;
		}
	}
	return false;
}


void haltestelle_t::add_tile_coverage(const tile_t &tile, bool insert_unsorted)
{
	koord const pos = tile.grund->get_pos().get_2d();
	sint16 const reach = get_tile_reach(tile);
	for (int y = -reach; y <= reach; y++) {
		for (int x = -reach; x <= reach; x++) {
			koord p=pos+koord(x,y);
			planquadrat_t *plan = welt->access(p);
			if(  plan  &&  is_tile_covering(tile, p)  ) {
				plan->add_to_haltlist( self, insert_unsorted);
				plan->get_kartenboden()->set_flag(grund_t::dirty);
			}
		}
	}
}


void haltestelle_t::refresh_coverage()
{
	FOR(slist_tpl<tile_t>, const& i, tiles) {
		add_tile_coverage( i, false );
	}
}


void haltestelle_t::recalc_all_coverages()
{
	koord const size = welt->get_size();
	for(  sint16 y = 0;  y < size.y;  y++  ) {
		for(  sint16 x = 0;  x < size.x;  x++  ) {
			welt->access(x, y)->clear_haltlist();
		}
	}

	FOR(vector_tpl<halthandle_t>, const halt, alle_haltestellen) {
		for(  tile_t &i : halt->tiles  ) {
			i.coverage = get_tile_coverage( i.grund );
			// sorted afterwards
			halt->add_tile_coverage( i, true );
		}
	}

	for(  sint16 y = 0;  y < size.y;  y++  ) {
		for(  sint16 x = 0;  x < size.x;  x++  ) {
			welt->access(x, y)->sort_haltlist();
		}
	}

	FOR(vector_tpl<halthandle_t>, const halt, alle_haltestellen) {
		halt->reconnect_factories();
	}

	// foot path connections depend on the coverage too
	welt->set_schedule_counter();
}


bool haltestelle_t::add_grund(grund_t *gr, bool relink_factories)
{
	planquadrat_t::bump_haltlist_revision(); // tile count changed: GUIs showing distances must refresh
	assert(gr!=NULL);

	// new halt?
	if(  tiles.is_contained(gr)  ) {
		return false;
	}

	koord pos = gr->get_pos().get_2d();
	add_to_station_type( gr );
	gr->set_halt( self );
	tile_t tile( gr );
	tile.coverage = get_tile_coverage( gr );
	tiles.append( tile );

	// add to hashtable
	if (all_koords) {
		sint32 n = get_halt_key( gr->get_pos(), welt->get_size().y );
		all_koords->set( n, self );
	}

	// appends this to the ground
	// after that, the surrounding ground will know of this station
	add_tile_coverage( tile, !relink_factories );

	// since suddenly other factories may be connect to us too
	if (relink_factories) {
		reconnect_factories();
	}

	// check if we have to register line(s) and/or lineless convoy(s) which serve this halt
	vector_tpl<linehandle_t> check_line(0);

	// iterate over all permitted players' lines
	for(  uint8 i = 0;  i < MAX_PLAYER_COUNT;  i++  ) {
		player_t *player = welt->get_player(i);
		if(  player  &&  is_connection_allowed(player)  ) {
			player->simlinemgmt.get_lines(simline_t::line, &check_line);
			FOR(  vector_tpl<linehandle_t>, const j, check_line  ) {
				// only add unknown lines
				if(  !registered_lines.is_contained(j)  &&  j->count_convoys() > 0  ) {
					FOR(  minivec_tpl<schedule_entry_t>, const& k, j->get_schedule()->get_entries()  ) {
						if(  (get_stoppable_halt(k.pos, player, j->get_schedule()->get_waytype()) == self)  &&  !k.is_pass_stop()  ) {
							registered_lines.append(j);
							break;
						}
					}
				}
			}
		}
	}
	// iterate over all lineless convoys
	FOR(vector_tpl<convoihandle_t>, const cnv, welt->convoys()) {
		if(  !cnv->get_line().is_bound()  &&  is_connection_allowed(cnv->get_owner())  &&  !registered_convoys.is_contained(cnv)  ) {
			if(  const schedule_t *const schedule = cnv->get_schedule()  ) {
				FOR(  minivec_tpl<schedule_entry_t>, const& k, schedule->get_entries()  ) {
					if (  (get_stoppable_halt(k.pos, cnv->get_owner(), schedule->get_waytype()) == self)  &&  !k.is_pass_stop()  ) {
						registered_convoys.append(cnv);
						break;
					}
				}
			}
		}
	}

	// This entire loop is just for the assertion below.
	// Consider deleting the assertion --neroden
	bool grund_is_where_it_should_be = false;
	const planquadrat_t* plan = welt->access(pos);
	for(  uint8 i=0;  i < plan->get_boden_count();  i++  ) {
		const grund_t* found_gr = plan->get_boden_bei(i);
		if (found_gr == gr) {
			grund_is_where_it_should_be = true;
			break;
		}
	}
	if (  !grund_is_where_it_should_be || gr->get_halt() != self || !gr->is_halt()  ) {
		dbg->error( "haltestelle_t::add_grund()", "no ground added to (%s)", gr->get_pos().get_str() );
	}
	init_pos = tiles.front().grund->get_pos().get_2d();
	welt->set_schedule_counter();

	return true;
}



bool haltestelle_t::rem_grund(grund_t *gr)
{
	planquadrat_t::bump_haltlist_revision(); // tile count changed: GUIs showing distances must refresh
	// namen merken
	if(!gr) {
		return false;
	}

	slist_tpl<tile_t>::iterator i = std::find(tiles.begin(), tiles.end(), gr);
	if (i == tiles.end()) {
		// was not part of station => do nothing
		dbg->error("haltestelle_t::rem_grund()","removed illegal ground from halt");
		return false;
	}

	// first tile => remove name from this tile ...
	char buf[256];
	const char* station_name_to_transfer = NULL;
	if (i == tiles.begin()) {
		tstrncpy(buf, get_name(), lengthof(buf));
		station_name_to_transfer = buf;
		set_name(NULL);
	}

	// now remove tile from list
	sint16 const removed_coverage = i->coverage;
	tiles.erase(i);
	welt->set_schedule_counter();
	init_pos = tiles.empty() ? koord::invalid : tiles.front().grund->get_pos().get_2d();

	// re-add name
	if (station_name_to_transfer != NULL  &&  !tiles.empty()) {
		label_t *lb = tiles.front().grund->find<label_t>();
		delete lb;
		set_name( station_name_to_transfer );
	}

	// no longer present on this level
	gr->set_halt(halthandle_t());

	// remove from the haltlists around; tiles still covered by other station tiles
	// (also on other levels, which may have a different coverage) are re-added by remove_from_haltlist()
	{
		sint16 const cov = max( removed_coverage, welt->get_settings().get_max_station_coverage() );
		for (int y = -cov; y <= cov; y++) {
			for (int x = -cov; x <= cov; x++) {
				planquadrat_t *pl = welt->access( gr->get_pos().get_2d()+koord(x,y) );
				if(pl  &&  pl->get_haltlist_count()>0) {
					pl->remove_from_haltlist(self);
					pl->get_kartenboden()->set_flag(grund_t::dirty);
				}
			}
		}

		// factory reach may have been changed ...
		reconnect_factories();
	}

	// needs to be done, if this was a dock
	recalc_station_type();

	// remove lines eventually
	for(  size_t j = registered_lines.get_count();  j-- != 0;  ) {
		bool ok = false;
		FOR(  minivec_tpl<schedule_entry_t>, const& k, registered_lines[j]->get_schedule()->get_entries()  ) {
			if(  (get_stoppable_halt(k.pos, registered_lines[j]->get_owner(),registered_lines[j]->get_schedule()->get_waytype()) == self  )  &&  !k.is_pass_stop()  ) {
				ok = true;
				break;
			}
		}
		// need removal?
		if(!ok) {
			stale_lines.append_unique( registered_lines[j] );
			registered_lines.remove_at(j);
		}
	}

	// remove registered lineless convoys as well
	for(  size_t j = registered_convoys.get_count();  j-- != 0;  ) {
		bool ok = false;
		FOR(  minivec_tpl<schedule_entry_t>, const& k, registered_convoys[j]->get_schedule()->get_entries()  ) {
			if(  (get_stoppable_halt(k.pos, registered_convoys[j]->get_owner(),registered_convoys[j]->get_schedule()->get_waytype()) == self)  &&  !k.is_pass_stop()  ) {
				ok = true;
				break;
			}
		}
		// need removal?
		if(  !ok  ) {
			stale_convois.append_unique( registered_convoys[j] );
			registered_convoys.remove_at(j);
		}
	}

	return true;
}



bool haltestelle_t::existiert_in_welt() const
{
	return !tiles.empty();
}


/* marks a coverage area
 */
void haltestelle_t::mark_unmark_coverage(const bool mark) const
{
	// iterate over all tiles and mark the tiles they actually cover
	// (coverage depends on the building waytype, sea tiles use station_coverage_water)
	FOR(slist_tpl<tile_t>, const& i, tiles) {
		koord3d const pos = i.grund->get_pos();
		sint16 const reach = get_tile_reach(i);
		for(  sint16 y = -reach;  y <= reach;  y++  ) {
			for(  sint16 x = -reach;  x <= reach;  x++  ) {
				koord const p = pos.get_2d() + koord(x, y);
				if(  is_tile_covering(i, p)  ) {
					welt->mark_area( koord3d(p, pos.z), koord(1, 1), mark );
				}
			}
		}
	}
}



/* Find a tile where this type of vehicle could stop
 */
const grund_t *haltestelle_t::find_matching_position(const waytype_t w) const
{
	// iterate over all tiles
	FOR(slist_tpl<tile_t>, const& i, tiles) {
		if (i.grund->hat_weg(w)) {
			return i.grund;
		}
	}
	return NULL;
}



/* checks, if there is an unoccupied loading bay for this kind of thing
 */
bool haltestelle_t::find_free_position(const waytype_t w,convoihandle_t cnv,const obj_t::typ d) const
{
	// iterate over all tiles
	// for road, we have to consider passing lane.
	if(  w==road_wt  ) {
		FOR(slist_tpl<tile_t>, const& i, tiles) {
			if(  !i.reservation[0].is_bound()  ||  !i.reservation[1].is_bound()  ) {
				// possibly there is empty slots.
				grund_t* const gr = i.grund;
				assert(gr);
				if(  get_empty_lane(gr, cnv)!=0  ) {
					return true;
				}
			}
		}
		// no empty tile.
		return false;
	}
	// for other waytypes...
	FOR(slist_tpl<tile_t>, const& i, tiles) {
		if (i.reservation[0] == cnv || !i.reservation[0].is_bound()) {
			// not reserved
			grund_t* const gr = i.grund;
			assert(gr);
			// found a stop for this waytype but without object d ...
#if VERTICAL_TAKE_OFF_LANDING_ENABLED
			if(gr->hat_weg(w)  &&  !air_vehicle_t::is_tile_occupied(gr, d)) {
#else
			if(gr->hat_weg(w)  &&  gr->suche_obj(d)==NULL) {
#endif
				// not occupied
				return true;
			}
		}
	}
	return false;
}


/* reserves a position (caution: railblocks work differently!
 */
bool haltestelle_t::reserve_position(grund_t *gr,convoihandle_t cnv)
{
	slist_tpl<tile_t>::iterator i = std::find(tiles.begin(), tiles.end(), gr);
	if (i != tiles.end()) {
		if (i->reservation[0] == cnv  ||  i->reservation[1] == cnv) {
//DBG_MESSAGE("haltestelle_t::reserve_position()","gr=%d,%d already reserved by cnv=%d",gr->get_pos().x,gr->get_pos().y,cnv.get_id());
			return true;
		}
		// not reserved
		vehicle_t const& v = *cnv->front();
		// road vehicles need special process to consider passing lane.
		if(v.get_waytype()==road_wt) {
			uint8 empty_lane = get_empty_lane(gr, cnv);
			if((empty_lane&1)!=0) {
				i->reservation[0] = cnv;
				return true;
			} else if((empty_lane&2)!=0) {
				i->reservation[1] = cnv;
				return true;
			} else {
				return false;
			}
		}
		// for other vehicle types...
		if (!i->reservation[0].is_bound()) {
			grund_t* gr = i->grund;
			if(gr) {
				// found a stop for this waytype but without object d ...
#if VERTICAL_TAKE_OFF_LANDING_ENABLED
				if (gr->hat_weg(v.get_waytype()) && !air_vehicle_t::is_tile_occupied(gr, v.get_typ())) {
#else
				if (gr->hat_weg(v.get_waytype()) && !gr->suche_obj(v.get_typ())) {
#endif
					// not occupied
//DBG_MESSAGE("haltestelle_t::reserve_position()","success for gr=%i,%i cnv=%d",gr->get_pos().x,gr->get_pos().y,cnv.get_id());
					i->reservation[0] = cnv;
					return true;
				}
			}
		}
	}
//DBG_MESSAGE("haltestelle_t::reserve_position()","failed for gr=%i,%i, cnv=%d",gr->get_pos().x,gr->get_pos().y,cnv.get_id());
	return false;
}


#if VERTICAL_TAKE_OFF_LANDING_ENABLED
bool haltestelle_t::can_reserve_position_unchecked(const grund_t *gr, convoihandle_t cnv) const
{
	FOR(slist_tpl<tile_t>, const& i, tiles) {
		if(  gr==i.grund  ) {
			return !i.reservation[0].is_bound()  ||  i.reservation[0]==cnv;
		}
	}
	return false;
}


convoihandle_t haltestelle_t::get_position_reservation(const grund_t *gr) const
{
	FOR(slist_tpl<tile_t>, const& i, tiles) {
		if(  gr==i.grund  ) {
			return i.reservation[0];
		}
	}
	return convoihandle_t();
}


bool haltestelle_t::reserve_position_unchecked(grund_t *gr, convoihandle_t cnv)
{
	if(  !can_reserve_position_unchecked(gr, cnv)  ) {
		return false;
	}
	std::find(tiles.begin(), tiles.end(), gr)->reservation[0] = cnv;
	return true;
}


#endif
/** frees a reserved  position (caution: railblocks work differently!
 */
bool haltestelle_t::unreserve_position(grund_t *gr, convoihandle_t cnv)
{
	slist_tpl<tile_t>::iterator i = std::find(tiles.begin(), tiles.end(), gr);
	if (i != tiles.end()) {
		for(uint8 k=0; k<2; k++) {
			if (i->reservation[k] == cnv) {
				i->reservation[k] = convoihandle_t();
				return true;
			}
		}
	}
DBG_MESSAGE("haltestelle_t::unreserve_position()","failed for gr=%p",gr);
	return false;
}


/** can a convoi reserve this position?
 */
bool haltestelle_t::is_reservable(const grund_t *gr, convoihandle_t cnv) const
{
	FOR(slist_tpl<tile_t>, const& i, tiles) {
		if (gr == i.grund) {
			if (i.reservation[0] == cnv) {
DBG_MESSAGE("haltestelle_t::is_reservable()","gr=%d,%d already reserved by cnv=%d",gr->get_pos().x,gr->get_pos().y,cnv.get_id());
				return true;
			}
			// not reserved
			if (!i.reservation[0].is_bound()) {
				// found a stop for this waytype but without object d ...
				vehicle_t const& v = *cnv->front();
#if VERTICAL_TAKE_OFF_LANDING_ENABLED
				if (gr->hat_weg(v.get_waytype()) && !air_vehicle_t::is_tile_occupied(gr, v.get_typ())) {
#else
				if (gr->hat_weg(v.get_waytype()) && !gr->suche_obj(v.get_typ())) {
#endif
					// not occupied
					return true;
				}
			}
			return false;
		}
	}
DBG_MESSAGE("haltestelle_t::reserve_position()","failed for gr=%i,%i, cnv=%d",gr->get_pos().x,gr->get_pos().y,cnv.get_id());
	return false;
}

/* haltestelle_t::is_reservable for road vehicles
 * The returned value is a bit pattern.
 * 0 represents that the both lane is filled.
 * 1 represents that the traffic lane is empty.
 * 2 represents that the passing lane is empty.
 * 3 represents that the both lane is empty.
 * @author THLeaderH
 */
uint8 haltestelle_t::get_empty_lane(const grund_t *gr, convoihandle_t cnv) const {
	FOR(slist_tpl<tile_t>, const& i, tiles) {
		if (  gr == i.grund  ) {
			if (  i.reservation[0] == cnv  ) {
				// already reserved the traffic lane.
				return 1;
			}
			if (  i.reservation[1] == cnv  ) {
				// already reserved the passing lane.
				return 2;
			}
			// not reserved
			const strasse_t* str = dynamic_cast<strasse_t*> (gr->get_weg(road_wt));
			if(  !str  ) { return 0; }
			const overtaking_mode_t overtaking_mode = str->get_overtaking_mode();
			uint8 empty = 0;
			for (uint8 k=1; k<=2; k++) {
				if(  overtaking_mode!=halt_mode  &&  k==2  ) { break; }
				if(  !i.reservation[k-1].is_bound()  ) {
					// check whether this place is not occupied...
					// since up to 2 vehicles can exist on one tile, we have to check all objects on the tile.
					empty |= k; // raise the empty bit
					for(uint8 h=0; h<gr->get_top(); h++) {
						if(  road_vehicle_t* rv = obj_cast<road_vehicle_t> (gr->obj_bei(h))  ) {
							bool is_overtaking = rv->get_convoi()->is_overtaking();
							// If a vehicle exists on the same lane, drop the empty bit.
							if(  k==1 ? !is_overtaking : is_overtaking  ) { empty &= ~k; }
						}
						else if(  private_car_t* pc = obj_cast<private_car_t> (gr->obj_bei(h))  ) {
							bool is_overtaking = pc->is_overtaking();
							if(  k==1 ? !is_overtaking : is_overtaking  ) { empty &= ~k; }
						}
					}
				}
			}
			return empty;
		}
	}
	return 0;
}


/* deletes factory references so map rotation won't segfault
*/
void haltestelle_t::release_factory_links()
{
	FOR(slist_tpl<fabrik_t*>, const f, fab_list) {
		f->unlink_halt(self);
	}
	fab_list.clear();
}

/* check if the station given is covered by this station */
bool haltestelle_t::is_halt_covered(const halthandle_t &halt) const
{
	FOR(slist_tpl<tile_t>, const& i, halt->get_tiles()) {
		if(  gebaeude_t* const gb = i.grund->find<gebaeude_t>()  ) {
			if(  is_covering( gb->get_pos().get_2d() )  ) {
				return true;
			}
		}
	}
	return false;
}


bool haltestelle_t::is_same_departure_slot_group(convoihandle_t a, convoihandle_t b) {
	if(  !a.is_bound()  ||  !b.is_bound()  ) {
		return false;
	}
	const linehandle_t line_a = a->get_line();
	const linehandle_t line_b = b->get_line();
	return  line_a.is_bound()  &&  line_b.is_bound()  &&
		line_a->get_schedule()->get_departure_slot_group_id()==line_b->get_schedule()->get_departure_slot_group_id();
}


bool haltestelle_t::book_departure (uint32 arr_tick, uint32 dep_tick, uint32 exp_tick, convoihandle_t cnv) {
	// check if departure_slot_group_id is properly initialized.
	if(  cnv->get_line().is_bound()  &&  !cnv->get_line()->get_schedule()->get_departure_slot_group_id().is_bound()  ) {
		dbg->error("haltestelle_t::book_departure", "departure_slot_group_id is unbound for %s", cnv->get_name());
	}
	const uint8 idx = dep_tick % DST_SIZE;
	slist_tpl<departure_t>::iterator i = departure_slot_table[idx].begin();
	const uint8 stop_index = cnv->get_schedule()->get_current_stop_exluding_depot();
	const uint32 current_ticks = welt->get_ticks();
	while(  i!=departure_slot_table[idx].end()  ) {
		if(  is_first_ticks_bigger(welt->get_ticks(), i->exp_tick)  ||  !i->cnv.is_bound()  ) {
			// This entry is already obsolete. Just remove it.
			i = departure_slot_table[idx].erase(i);
			continue;
		}
		if(  is_first_ticks_bigger(i->dep_tick, current_ticks)  &&  !i->cnv->is_staying_at(self)  ) {
			// The convoy is not on this halt while the convoy is yet to depart. Handle it as an invalid.
			i = departure_slot_table[idx].erase(i);
			continue;
		}
		// The requested slot is already reserved by this convoy, or by another convoy coupled with it
		// in the same slot group. A slot of another group does not count: the train does not hold
		// a slot of its group then, and must book one.
		const bool same_train_slot = i->cnv==cnv  ||  (  i->cnv->get_most_parent_convoi()==cnv->get_most_parent_convoi()  &&  is_same_departure_slot_group(i->cnv, cnv)  );
		if(  same_train_slot  &&  (i->arr_tick==arr_tick  ||  i->dep_tick==dep_tick)  ) {
			return true;
		}
		if(
			i->dep_tick==dep_tick  &&
			is_same_departure_slot_group(i->cnv, cnv)  &&
			i->stop_index==stop_index
		) {
			// The slot is already reserved by other convoy.
			return false;
		}
		i++;
	}
	// reserve the slot.
	departure_t dep(arr_tick, dep_tick, exp_tick, stop_index, cnv);
	departure_slot_table[idx].insert(departure_slot_table[idx].begin(), dep);
	return true;
}


bool haltestelle_t::erase_departure(uint32 dep_tick, convoihandle_t cnv) {
	const uint8 idx = dep_tick % DST_SIZE;
	slist_tpl<departure_t>::iterator i = departure_slot_table[idx].begin();
	// find and remove the requested departure slot
	while(  i!=departure_slot_table[idx].end()  ) {
		// the slot may be booked by another convoy coupled with cnv in the same slot group.
		// A slot of another group belongs to that convoy only. (e.g. the parent booked its own slot
		// at the same ticks, and the child gives back its slot.)
		if(  i->dep_tick==dep_tick  &&  i->cnv.is_bound()  &&
			(  i->cnv==cnv  ||  (  i->cnv->get_most_parent_convoi()==cnv->get_most_parent_convoi()  &&  is_same_departure_slot_group(i->cnv, cnv)  )  )  ) {
			departure_slot_table[idx].erase(i);
			return true;
		}
		i++;
	}
	return false; // we cannot find the requested departure slot.
}


bool haltestelle_t::is_departure_booked(uint32 dep_tick, uint8 stop_index, linehandle_t line) const {
	const uint8 idx = dep_tick % DST_SIZE;
	slist_tpl<departure_t>::const_iterator i = departure_slot_table[idx].begin();
	while(  i!=departure_slot_table[idx].end()  ) {
		if(  i->dep_tick==dep_tick  &&  i->stop_index==stop_index  &&  i->cnv.is_bound()  &&  i->cnv->get_line()==line  ) {
			return true;
		}
		i++;
	}
	return false;
}


bool haltestelle_t::is_departure_booked_by(uint32 dep_tick, convoihandle_t cnv) const {
	const uint8 idx = dep_tick % DST_SIZE;
	slist_tpl<departure_t>::const_iterator i = departure_slot_table[idx].begin();
	while(  i!=departure_slot_table[idx].end()  ) {
		if(  i->dep_tick==dep_tick  &&  i->cnv.is_bound()  &&  i->cnv->get_most_parent_convoi()==cnv->get_most_parent_convoi()  ) {
			return true;
		}
		i++;
	}
	return false;
}


// A subroutine of calc_destination_halt.
// Returns if the schedule entry whose journey time is not registered exists.
bool unregistered_journey_time_exists(const schedule_t* schedule, player_t* player) {
	for(uint8 i=1; i<schedule->get_count()+1; i++) {
		const schedule_entry_t& this_entry = schedule->at(i%schedule->get_count());
		const schedule_entry_t& prev_entry = schedule->at(i-1);
		if(  
			this_entry.get_median_journey_time()>0  || // valid record exists
			this_entry.pos==prev_entry.pos  ||
			haltestelle_t::get_stoppable_halt(this_entry.pos, player, schedule->get_waytype())==haltestelle_t::get_stoppable_halt(prev_entry.pos, player, schedule->get_waytype())
		) {
			// valid record exists.
			continue;
		}
		return true;
	}
	return false;
}


void haltestelle_t::calc_destination_halt(inthashtable_tpl<uint16, vector_tpl<halthandle_t>> &destination_halts, const vector_tpl<reachable_halt_t> &reachable_halts, const vector_tpl<reachable_halt_t> &temp_stop_halts, const vector_tpl<uint16> &goods_category_indexes, convoihandle_t cnv) {
	// initialize destination_halts
	destination_halts.clear();
	FOR(const vector_tpl<uint16>, const& i, goods_category_indexes) {
		destination_halts.put(i);
	}

	traveler_t traveler;
	if(  cnv->get_line().is_bound()  ) {
		traveler = cnv->get_line();
	} else {
		traveler = cnv;
	}
	const schedule_t* schedule = std::visit(
		[&](const auto &t) { return t->get_schedule(); }, traveler
	);
	const bool accept_all_halts = schedule->is_temporary()  ||  unregistered_journey_time_exists(schedule, cnv->get_owner());
	FOR(const vector_tpl<uint16>, const& i, goods_category_indexes) {
		// Temporary schedule or route cost is used -> Accept all halts.
		if(  accept_all_halts  ||  !welt->get_settings().get_time_based_routing_enabled(i)  ) {
			FOR(const vector_tpl<reachable_halt_t>, const& rh, reachable_halts) {
				destination_halts.access(i)->append(rh.halt);
			}
		} else {
			FOR(const vector_tpl<reachable_halt_t>, const& rh, temp_stop_halts) {
				destination_halts.access(i)->append(rh.halt);
			}
		}
	}

	const uint32 additional_ticks_by_schedule = (uint64)schedule->get_additional_base_waiting_time() * world()->ticks_per_world_month / world()->get_settings().get_spacing_shift_divisor();
	const uint32 base_waiting_ticks = world()->get_settings().get_base_waiting_ticks(schedule->get_waytype()) + additional_ticks_by_schedule;
	FOR(const vector_tpl<uint16>, const& g_index, goods_category_indexes) {
		if(  !destination_halts.access(g_index)->empty()  ) {
			// The destination halts are already filled above.
			continue;
		}
		FOR(const vector_tpl<reachable_halt_t>, const& rh, reachable_halts) {
			connection_t connection;
			FOR(const vector_tpl<connection_t>, const& j, all_links[g_index].connections) {
				if(  j.halt==rh.halt  ) {
					connection = j;
					break;
				}
			}
			if(  !connection.halt.is_bound()  ) {
				// We cannot find the connection. We have to skip this halt.
				continue;
			}

			const bool is_fastest_traveler_valid = std::visit(
				[](const auto &v) { return v.is_bound(); }, 
				connection.best_weight_traveler
			);
			// This convoy is already calculated as the fastest traveler to the halt.
			const bool is_fastest_traveler = connection.best_weight_traveler==traveler;
			const auto is_shortest_journey = [&]() {
				// The journey time is shorter than (wait time + journey time) of the fastest route.
				// The connection weight contains the base waiting time offset, so we subtract it.
				return rh.journey_time + base_waiting_ticks < connection.weight;
			};
			
			if(  !is_fastest_traveler_valid  ||  is_fastest_traveler  ||  is_shortest_journey()  ) {
				destination_halts.access(g_index)->append(rh.halt);
			}
		}
	}
}


// Returns if the route search is needed for the given ware.
// When TBGR is enabled, the route search is needed only when the next transfer halt is not valid.
bool haltestelle_t::is_route_search_needed(const ware_t &ware) const {
	if(  !world()->get_settings().get_time_based_routing_enabled(ware.get_index())  ) {
		// Not using time based goods routing -> Always reroute
		return true;
	}
	return !is_planned_route_valid(ware);
}


bool haltestelle_t::is_route_search_needed_after_walk(const ware_t &ware) const {
	if(  !is_planned_route_valid(ware)  ) {
		return true;
	}
	// The planned route starts with another walking leg (e.g. stale route or changed links):
	// it is not allowed right after a walk, so a new route is needed.
	return is_foot_path_connection(ware.get_zwischenziel(), ware.get_desc()->get_catg_index());
}


bool haltestelle_t::is_planned_route_valid(const ware_t &ware) const {
	const halthandle_t next_transfer_halt = ware.get_zwischenziel();
	if(  !next_transfer_halt.is_bound()  ||  next_transfer_halt==self  ) {
		// The next transfer halt is not planned.
		return false;
	}
	// Check if the valid connection exists for each transfer step.
	halthandle_t transfer_halt = self;
	for(uint8 t_idx = 0; t_idx < ware.get_transit_halts().get_count(); t_idx++) {
		const halthandle_t next_transfer_halt = ware.get_transit_halts()[t_idx];
		bool connection_found = false;
		FOR(vector_tpl<connection_t>, const& i, transfer_halt->get_connections(ware.get_desc()->get_catg_index())) {
			if(  i.halt==next_transfer_halt  ) {
				// The planned next transfer halt is valid. Check the next step.
				connection_found = true;
				break;
			}
		}
		if(  !connection_found  ) {
			return false; // No available connection for this step.
		}
		transfer_halt = next_transfer_halt;
	}
	return true;
}


void haltestelle_t::extinguish_all_waiting_goods() {
	for(uint32 goods_ctg_idx=0; goods_ctg_idx<goods_manager_t::get_max_catg_index(); goods_ctg_idx++) {
		cargo_queue_t* goods_list = cargo[goods_ctg_idx];
		if(  !goods_list  ) {
			continue;
		}
		goods_list->clear();
	}
}


// TODO: Use (amount, arrived_time) type instead of halt_waiting_goods_t.
void haltestelle_t::fetch_loadable_fresh_goods(vector_tpl<loadable_fresh_goods_t>& to_array, const uint16 goods_category_index, const vector_tpl<halthandle_t>& destination_halts) {
	cargo_queue_t *wares = cargo[goods_category_index];
	if(  !wares  ||  wares->empty()  ) {
		return;
	}
	wares->fetch_loadable_fresh_goods(to_array, destination_halts);
}


bool haltestelle_t::has_goods_for_zwischenziel(const uint16 goods_category_index, const vector_tpl<halthandle_t>& zwischenziele) const {
	const cargo_queue_t *wares = cargo[goods_category_index];
	if(  !wares  ||  wares->empty()  ) {
		return false;
	}
	FOR(vector_tpl<halthandle_t>, const& zwischenziel, zwischenziele) {
		if(  wares->has_zwischenziel(zwischenziel)  ) {
			return true;
		}
	}
	return false;
}


void haltestelle_t::toggle_other_player_connection_allowed() {
	if(  flags & HS_ALLOW_OTHER_PLAYER_CONNECTION  ) {
		// Switch to per-player mode; keep all currently permitted so the user
		// can selectively restrict from this point.
		flags &= ~HS_ALLOW_OTHER_PLAYER_CONNECTION;
		uint64 allow_player_byte=0;
		for(uint8 i=0; i<MAX_PLAYER_COUNT; i++){
			if(  welt->get_player(i)  ){
				allow_player_byte|=(uint64)1<<i;
			}
		}
		set_permissions(allow_player_byte);
	}
	else {
		flags |= HS_ALLOW_OTHER_PLAYER_CONNECTION;
		set_permissions(~(uint64)0);
	}
}

bool const haltestelle_t::is_allow_unload_longer_convoy()
{
	return world()->get_settings().is_allow_unload_longer_convoy()&&((flags&HS_ALLOW_UNLOAD_LONGER_CONVOY)>0);
}
