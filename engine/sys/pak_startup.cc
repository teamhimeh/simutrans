/*
 * This file is part of the Simutrans project under the Artistic License.
 * (see LICENSE.txt)
 */
#include "simsys.h"
#include "../simmain.h"
#include "../simdebug.h"
#include "../dataobj/environment.h"
#include "../dataobj/tabfile.h"
#include "../display/simgraph.h"
#include "../gui/gui_theme.h"
#include "../dataobj/pak_startup.h"
#ifdef _WIN32
#include <SDL3/SDL_process.h>
#include <SDL3/SDL_error.h>
#endif

namespace pak_startup {
namespace {

// The Windows executable and the macOS .app both live in the writable
// installation folder. The latter's internal Resources are read-only.
static bool singleUserInstall(const fs::path &base)
{
	tabfile_t file;
	if (!file.open((base / "config/simuconf.tab").u8string().c_str()))
		throw std::runtime_error("config/simuconf.tab が見つかりません。");
	tabfileobj_t config;
	file.read(config);
	return config.get_int("singleuser_install", 0) == 1;
}

struct Dialogs {
	Mode pickMode(Mode initial) const { return chooseMode(initial); }
};

static Arguments prompt(const fs::path &base, const Request &request, Dialogs &dialogs)
{
	// No selected profile, settings, pak, OpenGL context or world yet.
	// The theme and Japanese font are part of the base installation.
	init_logging(nullptr, false, false, "Simutrans Pak 3D", nullptr);
	env_t::init();
	env_t::classic_2d = true;
	if (!check_and_set_dir(base.u8string().c_str(), "Simutrans Pak 3D", env_t::data_dir, "config/simuconf.tab"))
		throw std::runtime_error("Simutrans Pak 3D のデータが見つかりません。");
	env_t::user_dir = env_t::data_dir;
	env_t::fontname = "font/m+10r.bdf";
	const int options[2] = {};
	if (!dr_os_init(options)) throw std::runtime_error("SDLを初期化できません。");
	dr_set_screen_scale(100);
	if (!simgraph_init(scr_size(704, 460), WINDOWED)) throw std::runtime_error("起動画面を開けません。");
	dr_set_startup_title();
	env_t_rgb_to_system_colors();
	if (!gui_theme_t::themes_init("themes/themes.tab", true, false))
		throw std::runtime_error("起動画面のテーマが見つかりません。");
	Arguments result;
	try {
		result = configure(base, request, dialogs);
	}
	catch (const std::exception &error) {
		showError(error.what());
	}
	simgraph_exit();
	return result;
}

// The engine initializes its graphics backend and all global object readers
// once. Start it with the resolved profile in a clean process after the
// modal UI closes. On Unix this replaces the startup image in the same PID.
static int run(char *exe, Arguments &args, bool restart)
{
	std::vector<char *> argv{exe};
	for (auto &arg : args) argv.push_back(arg.data());
	argv.push_back(nullptr);
	if (!restart) return simu_main(int(argv.size()-1), argv.data());
#ifdef _WIN32
	SDL_Process *game = SDL_CreateProcess(argv.data(), false);
	if (!game) throw std::runtime_error(SDL_GetError());
	SDL_DestroyProcess(game);
	return EXIT_SUCCESS;
#else
	execv(exe, argv.data());
	throw std::system_error(errno, std::generic_category(), "Simutrans Pak 3D");
#endif
}

} // namespace

int start(int argc, char **argv) try
{
	// Only the packaged executable opts in. Use the installation, never
	// the caller's working directory, to locate the system resources.
	if (!argc || !argv[0]) throw std::runtime_error("起動元のパスを取得できません。");
	const auto bin = fs::u8path(argv[0]).parent_path();
#ifdef __APPLE__
	const bool bundled = bin.filename() == "MacOS" && bin.parent_path().filename() == "Contents";
	const auto install = bundled ? bin.parent_path().parent_path().parent_path() : bin;
	const auto contents = bundled ? bin.parent_path() : bin / "Simutrans Pak 3D.app/Contents";
	const auto base = contents / "Resources/simutrans";
#else
	const auto install = bin;
	const auto base = bin;
#endif
	if (!readable(base / "config/pak-startup.tab")) return simu_main(argc, argv);
	for (int i=1; i<argc; ++i) {
		const std::string arg = argv[i];
		if (arg == "-set_workdir" || arg == "-h" || arg == "-?" || arg == "-help" || arg == "--help")
			return simu_main(argc, argv);
	}
	Request request(argc, argv);
	request.portable = request.has("-singleuser") || singleUserInstall(base);
	request.install = install;
	if (request.profile.empty()) {
		if (request.portable) request.profile = install;
		else if (const char *home = dr_query_homedir()) request.profile = fs::u8path(home);
		else throw std::runtime_error("ユーザーフォルダーが見つかりません。");
	}
	Dialogs dialogs;
	if (!request.pak.empty())
		request.pak = resolveInstalled(installedPaks(install, request.profile), request.pak);
	Arguments args = request.interactive() ? prompt(base, request, dialogs) : configure(base, request, dialogs);
	if (args.empty()) return EXIT_SUCCESS;
	return run(argv[0], args, request.interactive());
}
catch (const std::exception &error) {
	std::fprintf(stderr, "%s\n", error.what());
	if (argc == 1) dr_fatal_notify(error.what());
	return EXIT_FAILURE;
}
} // namespace pak_startup
