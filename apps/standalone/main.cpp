#include <cstdio>
#include <filesystem>
#include <print>

#include <visage/app.h>
#include <visage/utils.h>

#include "main_editor.hpp"

namespace {

/// Opens the file named by the 1st argument, if there is one.
template <class Char>
int run(int argc, Char** argv) {
	using harmonyrl::standalone::MainEditor;

	auto editor = MainEditor::create(visage::hostExecutable().parent_path() / "resources");
	if (!editor) {
		std::println(stderr, "{}", editor.error());
		return 1;
	}

	if (argc > 1)
		if (const auto opened = (*editor)->open(argv[1]); !opened)
			std::println(stderr, "{}", opened.error());

	(*editor)->show(visage::Dimension::logicalPixels(1280), visage::Dimension::logicalPixels(800));
	(*editor)->runEventLoop();

	return 0;
}

} // namespace

#ifdef _WIN32
int wmain(int argc, wchar_t** argv) {
	return run(argc, argv);
}
#else
int main(int argc, char** argv) {
	return run(argc, argv);
}
#endif
