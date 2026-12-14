#include <cstdio>
#include <filesystem>
#include <print>
#include <string>

#include <visage/app.h>
#include <visage/graphics.h>
#include <visage/utils.h>
#include <visage/windowing.h>

#include "ui/main_editor.hpp"

namespace {

/// Says why the app cannot start, and gives the exit code for it.
int fail(const std::string& reason) {
	// A Windows GUI program has no stderr, and macOS shows no box once main() returns.
#if !defined(_WIN32)
	std::println(stderr, "{}", reason);
#endif
	visage::showMessageBox("HarmonyRL cannot start", reason);

	return 1;
}

/// Opens the file named by the 1st argument, if there is one.
int run(int argc, char** argv) {
	using harmonyrl::standalone::MainEditor;

	auto editor = MainEditor::create(visage::hostExecutable().parent_path() / "resources");
	if (!editor)
		return fail(editor.error());

	if (argc > 1)
		(*editor)->open(argv[1]);
	(*editor)->show(visage::Dimension::logicalPixels(1280), visage::Dimension::logicalPixels(800));

	// show() gives no error without a display, or without a graphics driver, which leaves the window empty.
	if (const auto& renderer = visage::Renderer::instance(); !renderer.supported())
		return fail(renderer.initialized() ? renderer.errorMessage() : "No display to open a window on");
	(*editor)->runEventLoop();

	return 0;
}

} // namespace

int main(int argc, char** argv) {
	return run(argc, argv);
}
