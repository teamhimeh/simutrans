# Simutrans Pak 3D architecture

The simulation lives in `engine/` and follows [OTRP-KUTAv6 v64.2](https://github.com/teamhimeh/simutrans/commit/49d21d7572054ffde2c00146528142471f59e5fd). Both projections use the same world, grounds, ways, buildings, vehicles, stops and schedules. The engine still loads the original binary pak format. The rendering data can change independently of a saved world.

## Startup and simulation

The application ships one executable per platform. A `config/pak-startup.tab` marker enables the SDL3 entry point in `engine/sys/pak_startup.cc`. The Simutrans GUI in `engine/gui/pak_startup.cc` selects the mode. The normal engine startup handles pak selection, addons, language, scenarios, saved games and world generation. See [startup and compatibility](STARTUP.md).

| Mode | Rendering | Simulation |
| --- | --- | --- |
| 2D | SDL3 presents the RGB565 framebuffer. No 3D assets or OpenGL context are required. | Regular simulation and saving. |
| 3D viewer | OpenGL draws the world with the native GUI on top. | Local traffic playback. Passenger and freight routing, cargo exchange, economic updates, growth, multiplayer and saving are disabled. |
| 3D | Same renderer as the viewer. | Regular simulation and saving. |

In the viewer, `simworld.cc` advances the clock and convoys while skipping demand and economic updates. The original signalling, route and timetable logic remains in use. Since a frozen load cannot meet a new loading target, `simconvoi.cc` uses the recorded stop duration or a bounded wait where appropriate. The viewer may therefore depart at different times from the regular simulation.

F10 changes the displayed projection during a 3D session. The session retains its launch mode and its save and network restrictions.

## Rendering data

The entry point `engine/display/sim3d.cc` compiles `src/graphics3d/sim3d.cc`. The adapter exposes its interface in `src/graphics3d/sim3d.h`. In 2D mode the view hook returns before 3D asset discovery.

- `display/simgraph16.cc` exposes the original unscaled image data. The renderer decodes transparency, company colours and lights, then projects the pixels onto geometry. Vehicle views supply the body outline and surface colours. Building layers and orientations supply walls and roofs. Missing views are approximated. See [image reconstruction](RECONSTRUCTION.md).
- `assets/pak3d/rules/` contains common geometry and drawing defaults. A pak can identify objects or describe how several tiles form a structure in its own `pak3d/rules/`. The renderer applies these [display rules](DISPLAY_RULES.md) to the selected pak. F8 opens the user directory shared by all paks.
- A matching external [OBJ mapping](PAK3D.md) replaces the corresponding vehicle or building. A mapping for one layout leaves the other layouts available for image reconstruction. F4 reloads the data. F9 compares the image-based geometry with the models while retaining image interpretation rules.
- The [cab catalogue](CAB_PACK.md) resolves the leading vehicle independently of its exterior. The application supplies four shared interiors. A pak can override a cab by vehicle ID. The cab uses metres relative to the driver's eye. The vehicle determines the cabin orientation and the camera controls the gaze. The panel and live instruments share a local transform.

## World geometry and camera

The coordinate axes are `(map x, elevation, map y)`. One horizontal tile is one world unit. Native terrain corners determine the shape of slopes. `terrain_geometry.h` compares neighbouring corners and emits an exposed wall only on the higher side, clipping at the intersection when slopes cross. Elevated ways have separate deck heights.

Ways take their type, slope and connections from the engine. `weg_t::calc_diagonal()` supplies the same topology decision used by the 2D renderer. `way_geometry.h` joins the corresponding tile edges for rails and contact wires. The image-based renderer uses the selected pak's background and foreground for canals and tramways. Transparent pixels reveal the underlying tile. Bridge surfaces, sides and piers use the bridge images. Explicit definitions in `infrastructure.tab` can supply custom geometry.

`vehiclePosition` supplies vehicle placement for drawing, picking and inspection. Road vehicles follow the engine's sub-tile steps, driving side and overtaking state. Curves join the entry and exit lanes. A tracked convoy and its camera use the same frame sample. Aircraft expose an interpolated physical altitude independently of 2D sprite offsets.

`viewport_t` uses camera projection and ray intersections to select real ground layers, buildings and vehicles. The minimap can reposition the camera. The GUI supplies route overlays from the same tile list it highlights on the minimap. Existing label, vehicle status and income display routines accept projected screen positions. Temporary road markers retain their direction mask in `zeiger_t` so a preview can show exits even when the pak lacks a direction icon.

## Frame rendering

SDL3 creates the window and OpenGL context. On Windows, `windows_gl.h` resolves functions through SDL after context creation. The OpenGL 3.2 renderer uses a multisampled framebuffer, two shadow cascades, a linear-light material shader, a procedural sky and distance fog. A shared 4×2 material atlas can supply eight independent texture layers. World and preview shaders support surface colour, roughness, metallic response, glazing and emissive lights. Arbitrary OBJ UV textures and skeletal animation are unsupported.

The renderer caches static scenery in 8×8 tile blocks. Each mesh and detail level has a static vertex buffer. Instanced draws batch placements and moving objects use the current simulation sample. The camera and each shadow cascade cull their own placements. Asset reload releases the references and GPU buffers before clearing the CPU assets.

The native RGB565 framebuffer contains toolbars, windows and lists. A magenta key marks the transparent part over the 3D world. The screenshot command captures the composite. Object-information windows use offscreen geometry previews with their own camera. The renderer copies these previews into the existing GUI clip rectangle. Reloading assets clears the preview cache.

During world destruction, loading, enlargement and generation, `sim3d::WorldChange` suspends scene access and clears tracking, picking and rendering caches. Loading screens can still present the GUI. The next complete world view supplies the new map, even when the dimensions match the old one.

## Building and testing

The [build instructions](../README.md) cover macOS arm64 and Windows x64. Both use `tools/pak3d_resources.py` to package the engine resources, common rules and generic interiors. The application package excludes gameplay paksets and save files. With `singleuser_install = 1`, settings and saves reside alongside the app or executable.

`make test` runs the automated checks without installing a gameplay pak. Tests that need game content can use separate fixtures or a user-supplied pak. See [third-party notices](../THIRD_PARTY.md) for source and licensing information.
