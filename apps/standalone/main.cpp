#include <cstdio>
#include <filesystem>
#include <print>

#include <visage/app.h>
#include <visage/utils.h>

#include "ui/main_editor.hpp"

namespace {

/// Opens the file named by the 1st argument, if there is one.
int run(int argc, char** argv) {
	using harmonyrl::standalone::MainEditor;

	auto editor = MainEditor::create(visage::hostExecutable().parent_path() / "resources");
	if (!editor) {
		std::println(stderr, "{}", editor.error());
		return 1;
	}

	if (argc > 1)
		(*editor)->open(argv[1]);
	(*editor)->show(visage::Dimension::logicalPixels(1280), visage::Dimension::logicalPixels(800));
	(*editor)->runEventLoop();

	return 0;
}

} // namespace

int main(int argc, char** argv) {
	return run(argc, argv);
}
