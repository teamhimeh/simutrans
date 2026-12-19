// Run the real mode selection and CLI handoff in a signed test bundle.
// The game handles pak selection after startup returns these arguments.
#include "../engine/dataobj/pak_startup.h"
#include <cstdio>
#include <cstdlib>

using namespace pak_startup;

struct Dialogs {
	Mode pickMode(Mode initial) const {
		if (std::getenv("PAK_TEST_TRACE")) std::puts("mode");
		const char *choice = std::getenv("PAK_TEST_MODE");
		if (!choice) return initial;
		return std::string(choice) == "cancel" ? Mode::Cancel : parseMode(choice);
	}
};

int main(int argc, char **argv) try
{
	const auto bin = fs::absolute(fs::u8path(argv[0])).parent_path();
	const auto base = bin.parent_path() / "Resources/simutrans";
	if (!readable(base / "config/pak-startup.tab")) throw std::runtime_error("missing pak-startup.tab");
	Request request(argc, argv);
	request.portable = true;
	if (request.profile.empty()) {
		request.profile = bin.parent_path().parent_path().parent_path();
		request.install = request.profile;
	}
	Dialogs dialogs;
	for (const auto &arg : configure(base, request, dialogs)) std::puts(arg.c_str());
	return EXIT_SUCCESS;
}
catch (const std::exception &e) {
	std::fprintf(stderr, "%s\n", e.what());
	return EXIT_FAILURE;
}
