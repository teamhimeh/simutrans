/*
 * This file is part of the Simutrans project under the Artistic License.
 * (see LICENSE.txt)
 */

#ifndef OBJ_WOLKE_H
#define OBJ_WOLKE_H


#include "simobj.h"

#include "../descriptor/skin_desc.h"
#include "../ifc/sync_steppable.h"
#include "../tpl/vector_tpl.h"
#include "../display/simimg.h"


class karte_t;
class vehicle_desc_t;


#define DEFAULT_EXHAUSTSMOKE_TIME (2497)


/**
 * smoke clouds (formerly sync_wolke_t)
 */
class wolke_t : public obj_no_info_t, public sync_steppable
{
private:
	static vector_tpl<const skin_desc_t *>all_clouds;

	uint16 insta_zeit; // clouds vanish when insta_zeit>2500 => maximum 5 images ...
	sint16 base_y_off; // since sint8 may overflow wiht larger pak sizes
	uint16 lifetime;   // since factories generate other smoke than
	uint16 uplift;
	uint8 cloud_nr;

	sint16 calc_yoff() const; // calculate the smoke height using uplift and insta_zeit

public:
	static bool register_desc(const skin_desc_t *desc);

    // Presentation only. The descriptor outlives the puff; never retain the vehicle.
    struct render_source_t {
        const vehicle_desc_t *vehicle=nullptr;
        sint8 xoff=0;
        uint8 direction=0,exit=0,steps=0;
        bool reverse=false;
    };
private:
    render_source_t render_source;
public:
    void set_render_exhaust(const vehicle_desc_t *desc,uint8 dir,uint8 exit,uint8 steps,bool reverse) {
        render_source={desc,get_xoff(),dir,exit,steps,reverse};
    }
    const render_source_t &get_render_source() const { return render_source; }
    const char *get_render_cloud() const {
        return cloud_nr<all_clouds.get_count() ? all_clouds[cloud_nr]->get_name() : nullptr;
    }
    float get_render_age() const { return lifetime ? float(insta_zeit)/lifetime : 1.f; }
    float get_render_lift() const { return float(insta_zeit)*uplift*OBJECT_OFFSET_STEPS/65536.f; }

	void * operator new(size_t s);
	void operator delete(void *p);

	wolke_t(loadsave_t *file);
	wolke_t(koord3d pos, sint8 xoff, sint8 yoff, sint16 hoff, uint16 lifetime, uint16 uplift, const skin_desc_t *cloud );
	~wolke_t();

	sync_result sync_step(uint32 delta_t) OVERRIDE;

	const char* get_name() const OVERRIDE { return "Wolke"; }
	typ get_typ() const OVERRIDE { return sync_wolke; }

	image_id get_image() const OVERRIDE { return IMG_EMPTY; }

	image_id get_front_image() const OVERRIDE;

	void rdwr(loadsave_t *file) OVERRIDE;

	void rotate90() OVERRIDE;

	/**
	* Draw foreground image
	* (everything that is in front of vehicles)
	*/
#ifdef MULTI_THREAD
	virtual void display_after( int xpos, int ypos, const sint8 clip_num ) const OVERRIDE;
#else
	virtual void display_after( int xpos, int ypos, bool is_global ) const OVERRIDE;
#endif
};


/**
 * following two classes are just for compatibility for old save games
 */
class async_wolke_t : public obj_t
{
public:
	async_wolke_t(loadsave_t *file);
	typ get_typ() const OVERRIDE { return async_wolke; }
	image_id get_image() const OVERRIDE { return IMG_EMPTY; }
};

class raucher_t : public obj_t
{
public:
	raucher_t(loadsave_t *file);
	typ get_typ() const OVERRIDE { return raucher; }
	image_id get_image() const OVERRIDE { return IMG_EMPTY; }
};

#endif
