/*
 * This file is part of the Simutrans project under the Artistic License.
 * (see LICENSE.txt)
 */
#ifndef DATAOBJ_PAK_STARTUP_H
#define DATAOBJ_PAK_STARTUP_H

#include "pak_startup_paths.h"
#include "../gui/pak_startup.h"
#include "../pathes.h"
#include <algorithm>
#include <vector>

namespace pak_startup {
namespace fs = std::filesystem;
using Arguments = std::vector<std::string>;

// As in pakselector_t, inspect only immediate child directories containing
// ground.Outside.pak. On macOS the install location is beside the .app,
// never inside the signed Resources directory. Do not consult cwd or history.
inline std::vector<fs::path> installedPaks(const fs::path &install, const fs::path &user)
{
	std::vector<fs::path> result;
	for (const auto &root : {install, user / USER_PAK_PATH}) {
		std::error_code ec;
		for (fs::directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec)) {
			const auto &path = it->path();
			if (!readable(path / "ground.Outside.pak")) continue;
			const auto duplicate = std::find_if(result.begin(), result.end(), [&](const fs::path &other) {
				std::error_code ignored;
				return fs::equivalent(path, other, ignored);
			});
			if (duplicate == result.end()) result.push_back(path);
		}
	}
	std::stable_sort(result.begin(), result.end(), [](const fs::path &a, const fs::path &b) {
		return a.filename() < b.filename();
	});
	return result;
}

// A command line may select an installed entry by name or exact path. It
// cannot introduce a new search location or override the selected entry.
inline fs::path resolveInstalled(const std::vector<fs::path> &paks, fs::path requested)
{
	if (!requested.has_filename()) requested = requested.parent_path();
	for (const auto &pak : paks) {
		std::error_code ec;
		if (requested == pak.filename() || (requested.has_parent_path() &&
		    fs::equivalent(requested, pak, ec))) return pak;
	}
	throw std::runtime_error("設置済みのpakセットが見つかりません。\n" + requested.u8string());
}

inline Mode parseMode(const std::string &value)
{
	if (value == "2d") return Mode::Classic;
	if (value == "viewer") return Mode::Viewer;
	if (value == "3d") return Mode::Full;
	throw std::runtime_error("--mode の後に 2d、viewer、3d のいずれかを指定してください。");
}

// Parse paths while still in the caller's working directory. Explicit
// command-line runs need no startup display and no second process.
struct Request {
	fs::path install, pak, save, profile, models;
	Mode mode = Mode::Full;
	bool askMode, askPak = false, spritesOnly = false, portable = false;
	Arguments options;

	bool has(const char *key) const {
		return std::find(options.begin(), options.end(), key) != options.end();
	}
	bool interactive() const { return askMode; }

	Request(int argc, char **argv) :
		askMode(argc == 1 || (argc == 2 && std::string(argv[1]).find("-psn_") == 0))
	{
		bool explicitMode = false;
		for (int i = askMode ? argc : 1; i < argc; ++i) {
			const std::string arg = argv[i];
			auto path = [&] {
				if (++i >= argc || !argv[i][0])
					throw std::runtime_error(arg + " の後にパスを指定してください。");
				return fs::absolute(fs::u8path(argv[i]));
			};
			if (arg == "--choose-mode") askMode = true;
			else if (arg == "--mode" || arg == "-classic-2d" || arg == "-pak-viewer") {
				if (explicitMode) throw std::runtime_error("起動モードは1つだけ指定してください。");
				explicitMode = true;
				mode = arg == "--mode" ? parseMode(++i < argc ? argv[i] : "") :
				       arg == "-classic-2d" ? Mode::Classic : Mode::Viewer;
			}
			else if (arg == "--choose-pak") askPak = true;
			else if (arg == "--choose-models")
				throw std::runtime_error("3Dモデルはpakセットのpak3dフォルダーに配置してください。");
			else if (arg == "--sprites-only" || arg == "-pak-images-only") spritesOnly = true;
			else if (arg == "--pak" || arg == "-objects" || arg == "-set_pakdir") {
				if (!pak.empty() || ++i >= argc || !argv[i][0])
					throw std::runtime_error("pakセットを1つ指定してください。");
				pak = fs::u8path(argv[i]);
			}
			else if (arg == "--save") save = path();
			else if (arg == "--profile" || arg == "-set_userdir") profile = path();
			else if (arg == "--models" || arg == "-pak-models") models = path();
			else options.push_back(arg);
		}
		if (askMode && explicitMode)
			throw std::runtime_error("--choose-mode と --mode は同時に指定できません。");
		if (askPak && !pak.empty())
			throw std::runtime_error("--choose-pak と --pak は同時に指定できません。");
		if (spritesOnly && !models.empty())
			throw std::runtime_error("--models と --sprites-only は同時に指定できません。");
		checkMode();
	}

	void checkMode() const {
		if (mode == Mode::Classic && (!models.empty() || spritesOnly || has("-pak-sprites")))
			throw std::runtime_error("2Dモードでは3Dモデルや3D表示のオプションは指定できません。");
	}

	// Let the normal title screen handle new games, demos and loading.
	// Only an explicit --save imports a copy of an external save.
	Arguments finish(const fs::path &base) const {
		const bool graphics = mode != Mode::Classic;
		const bool viewer = mode == Mode::Viewer;
		if (!save.empty() || !portable || profile != install)
			prepareProfile(profile, base, pak, graphics, portable);
		Arguments args{graphics ? "-pak-sprites" : "-classic-2d"};
		if (viewer) args.emplace_back("-pak-viewer");
		args.insert(args.end(), {"-set_workdir", base.generic_u8string() + "/",
			"-set_installdir", (install.empty() ? profile : install).generic_u8string() + "/",
			"-set_userdir", profile.generic_u8string() + "/"});
		if (!pak.empty()) args.insert(args.end(), {"-set_pakdir", pak.generic_u8string()});
		if (spritesOnly) args.emplace_back("-pak-images-only");
		else if (!models.empty()) args.insert(args.end(), {"-pak-models", models.generic_u8string()});
		if (!save.empty())
			args.insert(args.end(), {"-load", importGame(save, profile, viewer), "-pause"});
		args.insert(args.end(), options.begin(), options.end());
		return args;
	}
};

// Only mode selection precedes the ordinary Simutrans startup. With no
// explicit pak, simu_main owns the original selector, addons and save flow.
template<class Dialogs>
Arguments configure(const fs::path &base, Request request, Dialogs &dialogs)
{
	if (request.askMode) {
		request.mode = dialogs.pickMode(request.mode);
		if (request.mode == Mode::Cancel) return {};
		request.checkMode();
	}
	if (!request.pak.empty()) {
		request.pak = fs::canonical(request.pak);
		checkPak(request.pak);
	}
	if (!request.models.empty()) {
		checkModels(request.models);
		request.models = fs::canonical(request.models);
	}
	if (!request.save.empty()) checkSave(request.save);
	return request.finish(base);
}
} // namespace pak_startup
#endif
