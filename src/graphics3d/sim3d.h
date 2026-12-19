#pragma once
#include <SDL3/SDL.h>
#include <string>
#include <vector>
class karte_t;
class grund_t;
class koord;
class koord3d;
class obj_t;
class vehicle_desc_t;
namespace sim3d {
constexpr unsigned short transparent_pixel = 0xf81f;
void configure_pak(const char *models, bool prefer);
void configure_window();
bool init(SDL_Window *);
void shutdown();
// Loading screens flush the renderer while the world is being replaced.
// Keep all map access suspended until the next normal, complete world view.
class WorldChange {
  public:
    WorldChange();
    ~WorldChange();
    WorldChange(const WorldChange &) = delete;
    WorldChange &operator=(const WorldChange &) = delete;
};
void world_view(karte_t *, int lightLevel);
bool project_visible(const koord3d &, int &, int &);
bool active();
bool editing_text();
bool first_person();
void set_first_person(bool enabled);
void present(const unsigned short *pixels, int width, int height, int pitch);
bool event(const SDL_Event &);
void rotate_view(float dx, float dy);
grund_t *pick(int screenX, int screenY, int &tileX, int &tileY, bool grid);
const char *inspect_pak(int screenX, int screenY);
grund_t *minimap_ground(int screenX, int screenY);
bool project(const koord3d &, int &screenX, int &screenY);
void focus(const koord3d &);
void pan_from_minimap(const koord &, bool dragging);
bool capture(std::vector<unsigned char> &rgb, int &width, int &height);
void hud();
void world_overlays();
void set_camera(float x, float y, float z, float yaw, float pitch);
std::string camera_state();
std::string transport_state();
bool visual_option(const std::string &name, bool value);
// Render external 3D assets into the normal, clipped GUI framebuffer.
bool world_preview(const koord3d &, const obj_t *, int x, int y, int w, int h, float yaw = .75f,
                   float pitch = .40f);
bool vehicle_preview(const vehicle_desc_t *, int x, int y, int w, int h, int bearing = 0);
bool vehicle_preview(const char *descriptor, int x, int y, int w, int h, int bearing = 0);
} // namespace sim3d
