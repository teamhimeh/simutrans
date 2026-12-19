#!/usr/bin/env python3
"""Compile focused regression checks from the real keybinding/file functions.

Run with Python 3 and a C++17 compiler, e.g. --cxx g++. No pakset is needed.
The harness links the real Unicode decoder and extracts the production functions
so the failure-cleanup and UTF-8 tests exercise the implementation being reviewed.
"""
import argparse
from pathlib import Path
import subprocess
import tempfile


def definition(source, signature):
    start = source.index(signature)
    opening = source.index("{", start)
    depth, end = 1, opening + 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[start:end]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cxx", default="g++")
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[1]
    menu = (root / "simmenu.cc").read_text(encoding="utf-8")
    system = (root / "sys/simsys.cc").read_text(encoding="utf-8")
    strings = (root / "utils/simstring.cc").read_text(encoding="utf-8")
    parts = [r'''#include <cstdio>
#include <cstdlib>
#include <cerrno>
#include <cctype>
#include <cassert>
#include <string>
#include <filesystem>
#include <iostream>
#include <vector>
#include <algorithm>
#include <sys/stat.h>
#include "unicode.h"
#include "simevent.h"
#ifdef _WIN32
#include <windows.h>
void dr_fatal_notify(const char *) { std::abort(); }
''', definition(system, "class U16View") + ";\n#endif"]
    for signature in ["FILE *dr_fopen (", "int dr_stat(", "int dr_mkdir(", "int dr_remove(", "int dr_rename("]:
        parts.append(definition(system, signature))
    parts.extend([
        definition(strings, "char const* strstart("),
        definition(menu, "static utf32 str_to_key("),
        "std::string shortcut_menu_path, shortcut_default_path, shortcut_profile_dir;",
        definition(menu, "bool read_shortcut_file("),
        r'''bool fail_write = false;
size_t checked_fwrite(const void *data, size_t size, size_t count, FILE *file) {
    return fail_write ? 0 : std::fwrite(data, size, count, file);
}
#define fwrite checked_fwrite
''',
        definition(menu, "bool write_shortcut_file("),
        "#undef fwrite",
        definition(menu, "bool ensure_shortcut_backup()"),
        definition(menu, "size_t shortcut_field("),
        definition(menu, "unsigned shortcut_key_field("),
        definition(menu, "bool shortcut_has_key("),
        definition(menu, "std::pair<uint16, uint8> shortcut_from_value("),
        definition(menu, "std::string shortcut_to_value("),
        """struct tool_t {
            uint16 command_key; uint8 command_flags;
            struct lookup_t : std::vector<tool_t *> {
                void insert_at(size_t i, tool_t *t) { insert(begin() + i, t); }
                void append(tool_t *t) { push_back(t); }
            };
            static inline lookup_t char_to_tool;
            static bool reload_shortcuts();
            static bool reset_shortcuts();
        };""",
        definition(menu, "struct shortcut_t") + ";",
        definition(menu, "struct shortcut_source_t") + ";",
        "std::vector<shortcut_t> shortcuts; std::vector<shortcut_source_t> shortcut_sources;",
        definition(menu, "std::string shortcut_profile_id("),
        definition(menu, "bool load_profile_shortcuts("),
        definition(menu, "bool save_profile_shortcuts("),
        definition(menu, "bool save_shortcuts("),
        definition(menu, "static bool compare_tool("),
        definition(menu, "void rebuild_shortcuts("),
        "bool load_shortcut_values(const std::string &, bool) { std::abort(); }",
        definition(menu, "bool tool_t::reload_shortcuts("),
        definition(menu, "bool tool_t::reset_shortcuts("),
        r'''int main() {
    for (const char *name : {"ascii", u8"日本語のフォルダ"}) {
        const auto dir = std::filesystem::u8path(name);
        std::filesystem::create_directories(dir);
        shortcut_menu_path = (dir / "menuconf.tab").u8string();
        shortcut_default_path = (dir / "menuconf.default.tab").u8string();
        const std::string original = u8"# 日本語の説明\r\ngeneral_tool[0]=0,0,9,あ\r\n";
        assert(write_shortcut_file(shortcut_menu_path, original));
        assert(ensure_shortcut_backup());
        std::string data;
        assert(read_shortcut_file(shortcut_default_path, data) && data == original);
        const auto backup = std::filesystem::u8path(shortcut_default_path);
        const auto time = std::filesystem::last_write_time(backup);
        assert(write_shortcut_file(shortcut_menu_path, "changed"));
        assert(ensure_shortcut_backup());
        assert(read_shortcut_file(shortcut_default_path, data) && data == original);
        assert(std::filesystem::last_write_time(backup) == time);

        // Failed writes and failed replacement must both remove the UTF-8 .tmp path.
        fail_write = true;
        assert(!write_shortcut_file(shortcut_menu_path, "not saved"));
        fail_write = false;
        assert(!std::filesystem::exists(std::filesystem::u8path(shortcut_menu_path + ".tmp")));
        assert(read_shortcut_file(shortcut_menu_path, data) && data == "changed");
        const auto blocked = dir / "blocked.tab";
        std::filesystem::create_directory(blocked);
        assert(!write_shortcut_file(blocked.u8string(), "not saved"));
        assert(std::filesystem::is_directory(blocked));
        assert(!std::filesystem::exists(dir / "blocked.tab.tmp"));

        std::filesystem::remove(backup);
        std::filesystem::create_directory(backup);
        assert(!ensure_shortcut_backup());
        assert(std::filesystem::is_directory(backup));
    }
    uint8 flags;
    assert(str_to_key(u8"あ", &flags) == 0x3042 && flags == 0);
    assert(str_to_key(u8"あ,parameter", &flags) == 0x3042);
    assert(str_to_key(u8"漢 # 日本語", &flags) == 0x6f22);
    assert(str_to_key(u8"^あ", &flags) == 0x3042 && flags == 2);
    assert(str_to_key(u8"+あ", &flags) == 0x3042 && flags == 1);
    assert(str_to_key(u8"^+あ", &flags) == 0x3042 && flags == 3);
    assert(str_to_key(u8"§", &flags) == 0xa7);
    assert(str_to_key("a", &flags) == 'a');
    assert(str_to_key("^A", &flags) == 1 && flags == 2);
    assert(str_to_key("F15", &flags) == SIM_KEY_F15);
    assert(str_to_key("COMMA", &flags) == ',');
    assert(shortcut_to_value(']', 0) == "]");
    assert(shortcut_to_value(']', 1) == "+]");
    assert(shortcut_to_value(1, 2) == "^A");
    assert(shortcut_to_value(1, 3) == "^+A");
    assert(shortcut_to_value(SIM_KEY_F15, 2) == "^F15");
    assert(shortcut_to_value(SIM_KEY_SPACE, 0) == "SPACE");
    assert(shortcut_to_value(',', 0) == "COMMA");
    assert(shortcut_to_value(0x3042, 0) == u8"あ");
    assert(shortcut_to_value(0, 0).empty());
    // Check every printable ASCII character, including prefix/field delimiters.
    for (uint16 code = 1; code <= SIM_KEY_UPRIGHT; code++) {
        for (uint8 modifiers = 0; modifiers < 4; modifiers++) {
            const auto encoded = shortcut_to_value(code, modifiers);
            const auto decoded = shortcut_from_value("general_tool[0]", "0,0,9," + encoded);
            assert(decoded.first == code && decoded.second == modifiers);
            const auto toolbar = shortcut_from_value("toolbar[0][0]", "tool,0," + encoded + ",parameter");
            if (toolbar.first != code || toolbar.second != modifiers) {
                std::cerr << "Toolbar round trip failed: key=" << code << " flags=" << int(modifiers) << " encoded=" << encoded << '\n';
            }
            assert(toolbar.first == code && toolbar.second == modifiers);
        }
    }
    for (uint8 modifiers = 0; modifiers < 4; modifiers++) {
        const auto value = "0,0,9," + shortcut_to_value(0x3042, modifiers);
        const auto key = shortcut_from_value("general_tool[0]", value);
        assert(key.first == 0x3042 && key.second == modifiers);
    }
    // Reassigning an existing #93 must rewrite only the edited field as ].
    std::filesystem::create_directory("save-test");
    shortcut_menu_path = "save-test/menuconf.tab";
    shortcut_default_path = "save-test/menuconf.default.tab";
    const std::string original = u8"# 日本語の説明\r\ngeneral_tool[0]=0,0,9,#93\r\nother=value\r\n";
    assert(write_shortcut_file(shortcut_menu_path, original));
    assert(ensure_shortcut_backup());
    tool_t tool = {']', 0};
    shortcuts.emplace_back(&tool, "general_tool[0]");
    assert(save_shortcuts(&tool));
    std::string saved;
    assert(read_shortcut_file(shortcut_menu_path, saved));
    assert(saved == u8"# 日本語の説明\r\ngeneral_tool[0]=0,0,9,]\r\nother=value\r\n");
    tool.command_key = 0;
    assert(save_shortcuts(&tool));
    assert(read_shortcut_file(shortcut_menu_path, saved));
    assert(saved == u8"# 日本語の説明\r\ngeneral_tool[0]=0,0,9,\r\nother=value\r\n");
    assert(read_shortcut_file(shortcut_default_path, saved) && saved == original);
    // Signed bundles supply defaults only. Opening the tab must not create a backup.
    const auto bundle = std::filesystem::u8path(u8"鉄道.app/Contents/Resources/pak/config");
    std::filesystem::create_directories(bundle);
    shortcut_menu_path = (bundle / "menuconf.tab").u8string();
    shortcut_default_path = (bundle / "menuconf.default.tab").u8string();
    assert(write_shortcut_file(shortcut_menu_path, original));
    shortcut_profile_dir = u8"日本語のフォルダ/keybindings-pak/";
    tool_t slope{}, untouched{};
    shortcuts.emplace_back(&slope, "toolbar[1][2]");
    shortcuts.emplace_back(&untouched, "simple_tool[2]");
    shortcuts[0].default_key = ']';
    shortcuts[1].default_key = 's';
    shortcuts[2].default_key = 'x';
    shortcuts[0].profile_id = shortcut_profile_id(shortcuts[0].name, "0,0,9,#93");
    shortcuts[1].profile_id = shortcut_profile_id(shortcuts[1].name, "general_tool[4],10,s,36 #south");
    shortcuts[2].profile_id = shortcut_profile_id(shortcuts[2].name, "3,x");
    assert(tool_t::reload_shortcuts() && tool.command_key == ']');
    assert(!std::filesystem::exists(std::filesystem::u8path(shortcut_profile_dir)));
    tool = {0x3042, 1};
    slope = {0, 0};
    assert(save_shortcuts(&slope));
    // A new menu can change the toolbar position, icon and default bindings.
    shortcuts[1].profile_id = shortcut_profile_id("toolbar[1][3]", "general_tool[4],20,b,36");
    shortcuts[1].default_key = 'b';
    shortcuts[2].default_key = 'y';
    tool = slope = {'?', 0};
    fail_write = true;
    assert(!save_shortcuts(&tool));
    fail_write = false;
    assert(tool_t::reload_shortcuts());
    assert(tool.command_key == 0x3042 && tool.command_flags == 1);
    assert(slope.command_key == 0 && untouched.command_key == 'y');
    shortcuts[2].default_key = 0x3042;
    std::swap(shortcuts[0], shortcuts[2]);
    assert(tool_t::reload_shortcuts() && tool_t::char_to_tool.front() == &tool);
    shortcuts[1].profile_id = shortcut_profile_id("toolbar[1][2]", "general_tool[4],10,b,72");
    assert(tool_t::reload_shortcuts() && slope.command_key == 'b');
    assert(tool_t::reset_shortcuts());
    assert(tool_t::reload_shortcuts() && tool.command_key == ']' && tool.command_flags == 0);
    shortcut_profile_dir = (bundle / "keybindings-pak").u8string() + "/";
    assert(!save_shortcuts(&tool));
    assert(!std::filesystem::exists(bundle / "keybindings-pak"));
    assert(!std::filesystem::exists(bundle / "menuconf.default.tab"));
    assert(read_shortcut_file(shortcut_menu_path, saved) && saved == original);
    std::cout << "Unicode paths, cleanup, backups, UTF-8 keys and signed bundle overrides: PASS\n";
}
'''])
    assert "ensure_shortcut_backup()" not in definition(menu, "bool tool_t::read_menu(")
    assert "ensure_shortcut_backup()" not in definition(menu, "bool save_shortcuts(")
    with tempfile.TemporaryDirectory(prefix="keybindings-unicode-") as temporary:
        directory = Path(temporary)
        source, binary = directory / "test.cc", directory / "test.exe"
        source.write_text("\n".join(parts), encoding="utf-8")
        subprocess.run([args.cxx, "-std=c++17", "-I", str(root), str(source),
                        str(root / "unicode.cc"), "-o", str(binary)], check=True)
        subprocess.run([str(binary)], cwd=directory, check=True)


if __name__ == "__main__":
    main()
