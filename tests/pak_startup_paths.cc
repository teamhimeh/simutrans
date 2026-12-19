#include "../engine/dataobj/pak_startup_paths.h"
#include <cassert>
#include <iostream>

using namespace pak_startup;

static void write(const fs::path &path, const char *text)
{
	fs::create_directories(path.parent_path());
	std::ofstream(path, std::ios::binary) << text;
}

static std::string read(const fs::path &path)
{
	std::ifstream stream(path, std::ios::binary);
	assert(stream);
	return std::string(std::istreambuf_iterator<char>(stream), {});
}

template<class Fn> static void rejects(Fn fn)
{
	try { fn(); }
	catch (const std::exception &) { return; }
	assert(false && "invalid startup input accepted");
}

int main()
{
	const auto root = fs::temp_directory_path() /
		("pak-startup-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
	if (!fs::create_directory(root)) return 1;
	const auto base = root / "simutrans";
	const auto pak = root / fs::u8path("日本語 A/pak");
	const auto profile = root / "profile";
	write(base / "config/simuconf.tab", "defaults");
	write(base / "pak3d/cabs/cab.tab", "cab");
	write(base / "pak/ground.Outside.pak", "local");
	write(pak / "config/cityrules.tab", "");
	write(pak / "config/menuconf.tab", "");
	rejects([&] { checkPak(pak); });
	write(pak / "ground.Outside.pak", "external");
	checkPak(pak);
	rejects([&] { checkPak({}); });
	const auto addon = root / "models/train";
	write(addon / "cabs/cab.tab", "rail");
	checkModels(addon);
	rejects([&] { checkModels(root / "models"); });
	write(addon / "style.rules", "");
	checkModels(root / "models");
	write(root / "models.tab", "");
	checkModels(root);
	rejects([&] { prepareProfile({}, base, {}, true); });
	rejects([&] { prepareProfile(base, base, pak, true); });
	for (bool portable : {false, true}) {
		rejects([&] { prepareProfile(pak, base, pak, true, portable); });
		rejects([&] { prepareProfile(pak / "output", base, pak, true, portable); });
		rejects([&] { prepareProfile(base / "output", base, pak, true, portable); });
	}
	assert(!fs::exists(pak / "output") && !fs::exists(base / "output") && !fs::exists(profile));
	assert(!fs::exists(pak / "save") && !fs::exists(base / "save"));
#ifndef _WIN32
	// Redirecting save/ to a pak or the installation's config/ must not
	// bypass the normal checks, including in a portable installation.
	const auto linked = root / "linked";
	fs::create_directories(linked);
	fs::create_directory_symlink(pak, linked / "save");
	rejects([&] { prepareProfile(linked, base, pak, true); });
	rejects([&] { prepareProfile(linked, base, {}, true, true); });
	assert(!fs::exists(linked / "pak3d"));
	for (const auto &protectedDir : {base / "pak", base / "config"}) {
		fs::create_directory_symlink(protectedDir, base / "save");
		rejects([&] { prepareProfile(base, base, {}, true, true); });
		fs::remove(base / "save");
	}
#endif
	// Windows uses the executable directory. On macOS, the writable
	// directory beside the .app is separate from the signed resources.
	prepareProfile(base, base, {}, true, true);
	prepareProfile(base, base, base / "pak", false, true);
	assert(fs::is_directory(base / "save"));
	assert(read(base / "config/simuconf.tab") == "defaults");
	assert(read(base / "pak3d/cabs/cab.tab") == "cab");
	assert(read(base / "pak/ground.Outside.pak") == "local");
	assert(!fs::exists(base / "pak/save"));
	prepareProfile(pak.parent_path(), base, {}, false, true);
	assert(fs::is_directory(pak.parent_path() / "save"));
	assert(!fs::exists(pak / "save") && !fs::exists(pak.parent_path() / "pak3d"));
	prepareProfile(profile, base, {}, false);
	assert(fs::is_directory(profile / "save") && !fs::exists(profile / "pak3d"));
	prepareProfile(profile, base, pak, true);
	assert(fs::is_directory(profile / "pak3d"));
	write(profile / "autosave-pak.sve", "resume");
	const auto source = root / fs::u8path("元ファイル.SVE");
	const auto named = profile / "save" / source.filename();
	write(source, "one");
	write(named, "user");
	auto normal = profile / "save" / importGame(source, profile, false);
	assert(read(normal) == "one" && !fs::equivalent(normal, source));
	write(source, "two");
	auto viewer = profile / "save" / importGame(source, profile, true);
	assert(read(viewer) == "two" && read(normal) == "one");
	assert(normal == profile / "save" / importGame(source, profile, false));
	assert(normal == profile / "save" / importGame(normal, profile, false));
	assert(read(normal) == "two" && read(source) == "two" && read(named) == "user");
	assert(read(profile / "autosave-pak.sve") == "resume");
	write(root / "empty.sve", "");
	rejects([&] { importGame(root / "empty.sve", profile, false); });
	rejects([&] { checkSave(root / "models.tab"); });
	assert(read(normal) == "two");
	// A directory occupying the import slot must be left untouched; no
	// temporary save should remain after the failed rename.
	fs::remove(normal);
	write(normal / "keep", "user");
	rejects([&] { importGame(source, profile, false); });
	assert(read(normal / "keep") == "user" && read(source) == "two");
	for (const auto &item : fs::directory_iterator(profile / "save")) {
		assert(item.path() == named || item.path() == viewer || item.path() == normal);
	}
	fs::remove_all(root);
	std::cout << "Pak startup paths, portable profiles and save imports passed\n";
}
