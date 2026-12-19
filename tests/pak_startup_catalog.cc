// Exercise discovery and CLI selection without starting SDL or using real paks.
#include "../engine/dataobj/pak_startup.h"
#include <cassert>
#include <iostream>

using namespace pak_startup;
using Catalog = std::vector<fs::path>;

static void addPak(const fs::path &dir)
{
	fs::create_directories(dir / "config");
	for (const char *file : {"ground.Outside.pak", "config/menuconf.tab", "config/cityrules.tab"}) {
		std::ofstream output(dir / file);
		output << "test";
		assert(output);
	}
}

template<class Fn> static void rejects(Fn fn)
{
	try { fn(); }
	catch (const std::runtime_error &) { return; }
	assert(false && "uninstalled or ambiguous option was accepted");
}

static Request cli(Arguments args)
{
	std::vector<char *> argv;
	for (auto &arg : args) argv.push_back(arg.data());
	return Request(int(argv.size()), argv.data());
}

int main()
{
	const auto root = fs::temp_directory_path() /
		("pak-catalog-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
	if (!fs::create_directory(root)) return 1;
	const auto install = root / "installation";
	const auto user = root / "profile";
	const auto personal = user / "simutrans";
	const auto scan = [&] { return installedPaks(install, user); };

	// No implicit pak64 and no writes when the locations are missing.
	assert(scan().empty());
	assert(!fs::exists(install) && !fs::exists(user));
	rejects([&] { resolveInstalled(scan(), "pak"); });
	assert(cli({"simutrans"}).interactive());
	assert(!cli({"simutrans", "--mode", "viewer"}).interactive());

	const auto outside = root / "elsewhere" / "sample";
	const auto nested = install / "subfolder" / "sample";
	addPak(outside);
	addPak(nested);
	addPak(install / "Game.app/Contents/Resources/simutrans/pak");
	addPak(user / "wrong-level");
	addPak(personal / "too" / "deep");
	fs::create_directories(install / "fake" / "ground.Outside.pak");
	std::ofstream(install / "loose.pak") << "not a directory";
	fs::create_directories(install / "pak3d");
	std::ofstream(install / "pak3d" / "models.tab") << "models only";
	assert(scan().empty());

	// Refresh after installing a single external pack, then a user pack.
	const auto local = install / "sample";
	const auto named = personal / fs::u8path("A 日本語");
	addPak(local);
	assert(scan() == Catalog{local});
	addPak(named);
	const auto list = scan();
	assert((list == Catalog{named, local}));
	assert(resolveInstalled(list, named.filename()) == named);
	assert(resolveInstalled(list, "sample/") == local);
	assert(resolveInstalled(list, local / "") == local);
	assert(resolveInstalled(list, named / ".") == named);
	rejects([&] { resolveInstalled(list, outside); }); // same basename, wrong path
	rejects([&] { resolveInstalled(list, nested); });
	rejects([&] { resolveInstalled(list, "unknown"); });
	rejects([&] { resolveInstalled(list, {}); });

	// Keep both installations under the same name. Bare names prefer the
	// installation directory. Supplying a path disambiguates the user copy.
	const auto other = personal / local.filename();
	addPak(other);
	const auto both = scan();
	assert((both == Catalog{named, local, other}));
	for (const char *flag : {"--pak", "-objects", "-set_pakdir"}) {
		const auto byName = cli({"simutrans", flag, "sample"});
		assert(!byName.interactive() && byName.pak == "sample");
		assert(resolveInstalled(both, byName.pak) == local);
		const auto byPath = cli({"simutrans", flag, other.u8string()});
		assert(resolveInstalled(both, byPath.pak) == other);
		rejects([&] { resolveInstalled(both, cli({"simutrans", flag, outside.u8string()}).pak); });
	}
	rejects([] { cli({"simutrans", "--pak"}); });
	rejects([] { cli({"simutrans", "--pak", "sample", "-objects", "other"}); });
	rejects([] { cli({"simutrans", "--choose-pak", "--pak", "sample"}); });

	// Installing a link makes the target available. An alias of an existing
	// installation is not listed twice, and a stale link disappears on rescan.
#ifndef _WIN32
	const auto linked = install / "linked";
	const auto alias = personal / "alias";
	fs::create_directory_symlink(outside, linked);
	fs::create_directory_symlink(local, alias);
	const auto links = scan();
	assert((links == Catalog{named, linked, local, other}));
	assert(resolveInstalled(links, "linked") == linked);
	assert(resolveInstalled(links, outside) == linked);
	assert(resolveInstalled(links, alias) == local);
	fs::rename(outside, root / "moved");
	assert(scan() == both);
#endif
	fs::remove(local / "ground.Outside.pak");
	assert((scan() == Catalog{named, other}));
	assert(resolveInstalled(scan(), "sample") == other);

	fs::remove_all(root);
	std::cout << "Pak startup catalog, refresh, duplicate names, CLI and links passed\n";
}
