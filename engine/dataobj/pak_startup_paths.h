/*
 * Filesystem policy for the Pak 3D startup screen and command line.
 * The selected pak and the source save are read-only inputs.
 */
#ifndef DATAOBJ_PAK_STARTUP_PATHS_H
#define DATAOBJ_PAK_STARTUP_PATHS_H

#include <chrono>
#include <climits>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <system_error>

namespace pak_startup {
namespace fs = std::filesystem;

inline bool readable(const fs::path &file)
{
	std::error_code ec;
	return fs::is_regular_file(file, ec) && std::ifstream(file, std::ios::binary).good();
}

inline void checkPak(const fs::path &pak)
{
	if (pak.empty()) throw std::runtime_error("pak セットを選んでください。");
	for (auto file : {"ground.Outside.pak", "config/menuconf.tab", "config/cityrules.tab"}) {
		if (!readable(pak / file)) {
			throw std::runtime_error(std::string("このフォルダーで ") + file +
				" が見つかりません。2D pak セット本体のフォルダーを選んでください。\n" + pak.u8string());
		}
	}
}

inline void checkModels(const fs::path &root)
{
	// Match the renderer: the selected pack or one immediate child.
	auto manifest = [](const fs::path &dir) {
		if (readable(dir / "models.tab") || readable(dir / "cab.tab")) return true;
		std::error_code ec;
		for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
			if (it->path().extension() == ".rules" && readable(it->path())) return true;
		}
		return false;
	};
	if (manifest(root)) return;
	std::error_code ec;
	for (fs::directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec)) {
		if (it->is_directory(ec) && manifest(it->path())) return;
	}
	throw std::runtime_error("読み込める models.tab、cab.tab または .rules がありません。\n"
		"モデルパック、またはそれらをまとめたフォルダーを選んでください。\n" + root.u8string());
}

inline std::string folded(const fs::path &name)
{
	auto text = name.u8string();
	for (char &c : text) if (c >= 'A' && c <= 'Z') c = char(c + ('a' - 'A'));
	return text;
}

inline void checkSave(const fs::path &save)
{
	if (folded(save.extension()) != ".sve" || !readable(save) || !fs::file_size(save)) {
		throw std::runtime_error("対応する .sve ファイルを選んでください。\n" + save.u8string());
	}
}

inline void checkProfile(const fs::path &profile, const fs::path &base, const fs::path &pak,
                         bool portable = false)
{
	if (profile.empty()) throw std::runtime_error("保存先を指定してください。");
	const auto dest = fs::weakly_canonical(fs::absolute(profile));
	if (dest == dest.root_path() || (fs::exists(dest) && !fs::is_directory(dest))) {
		throw std::runtime_error("保存先のフォルダーを確認してください。\n" + dest.u8string());
	}
	// A portable installation may store saves next to the executable.
	// Never allow a profile inside the pak, or a save link into its data.
	const bool inPlace = portable && fs::exists(dest) && fs::equivalent(dest, base);
	auto validate = [&](fs::path dir, bool allowBase) {
		for (; dir != dir.root_path(); dir = dir.parent_path()) {
			if (!fs::exists(dir)) continue;
			// The normal pak selector runs later, so there may be no
			// explicit pak path to compare with yet.
			const bool inPak = pak.empty() ? readable(dir / "ground.Outside.pak") : fs::equivalent(dir, pak);
			if (inPak || (!allowBase && fs::equivalent(dir, base))) {
				throw std::runtime_error("保存先にはアプリや pak の外のフォルダーを選んでください。\n" + dest.u8string());
			}
		}
	};
	validate(dest, inPlace);
	if (fs::exists(dest / "save")) {
		const auto save = fs::canonical(dest / "save");
		validate(save, inPlace && save == dest / "save");
	}
#ifdef PATH_MAX
	// dr_getcwd and env_t::data_dir accept UTF-8 bytes, including a trailing
	// separator and NUL. Reject paths the engine could silently fall back from.
	auto fits = [](const fs::path &dir) { return dir.u8string().size() + 2 < PATH_MAX; };
	if (!fits(dest) || !fits(pak) || !fits(base)) {
		throw std::runtime_error("パスが長すぎます。浅い階層のフォルダーを指定してください。");
	}
#endif
}

inline void prepareProfile(const fs::path &profile, const fs::path &base, const fs::path &pak,
                           bool includeGraphics, bool portable = false)
{
	checkProfile(profile, base, pak, portable);
	fs::create_directories(profile / "save");
	if (includeGraphics) fs::create_directories(profile / "pak3d");
}

inline const char *importGame(const fs::path &source, const fs::path &profile, bool viewer)
{
	checkSave(source);
	const auto name = viewer ? ".pak-viewer-import.sve" : ".pak-3d-import.sve";
	const auto dest = profile / "save" / name;
	if (fs::exists(dest) && fs::equivalent(source, dest)) return name;

	// Publish only a complete private copy. A failed import preserves the
	// previous cache and every user-named save, including the source.
	const auto nonce = std::chrono::steady_clock::now().time_since_epoch().count();
	fs::path tmp = dest;
	tmp += ".tmp-" + std::to_string(nonce);
	std::error_code ec;
	const bool copied = fs::copy_file(source, tmp, ec);
	if (copied) {
		fs::permissions(tmp, fs::perms::owner_write, fs::perm_options::add, ec);
		if (!ec) fs::rename(tmp, dest, ec);
		if (!ec) return name;
	}
	if (copied || ec != std::errc::file_exists) {
		std::error_code ignored;
		fs::remove(tmp, ignored);
	}
	throw std::runtime_error("セーブのコピーを作成できません。\n" + source.u8string());
}

} // namespace pak_startup
#endif
