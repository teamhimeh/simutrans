#include "../src/graphics3d/cab_shaders.h"
#include "../src/graphics3d/instance_shaders.h"
#include <algorithm>
#include <iostream>
#include <regex>
#include <string>

using namespace s3d;

int main() {
    // Some drivers recognise newer GLSL keywords even under #version 150.
    // Match whole tokens outside comments in the final strings sent to GL.
    const std::regex tokens(
        R"(//[^\n]*|/\*[\s\S]*?\*/|\b(patch|sample|precise|subroutine|buffer|shared|)"
        R"(coherent|restrict|readonly|writeonly|volatile|atomic_uint|common|partition|)"
        R"(active|filter|resource|packed|input|output)\b)");
    const struct {
        const char *name;
        std::string source;
    } shaders[] = {
        {"worldVS", worldVS}, {"worldFS", worldFS}, {"materialVS", materialVS},
        {"objectFS", objectFS}, {"shadowVS", shadowVS}, {"shadowFS", shadowFS},
        {"cabVS", cabVS}, {"cabFS", cabFS}, {"skyFS", skyFS}, {"finishFS", finishFS},
    };
    bool failed = false;
    for (const auto &[name, source] : shaders) {
        for (std::sregex_iterator it(source.begin(), source.end(), tokens), end; it != end; ++it) {
            const auto &keyword = (*it)[1];
            if (!keyword.matched) continue;
            auto line = 1 + std::count(source.begin(), keyword.first, '\n');
            std::cerr << name << ':' << line << ": reserved GLSL identifier " << keyword << '\n';
            failed = true;
        }
    }
    if (failed) return 1;
    std::cout << "Assembled GLSL keyword checks passed\n";
}
