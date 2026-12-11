#include "core/dialogs.hpp"

#include <array>
#include <expected>

#include <nfd.h>

#include "core/paths.hpp"

namespace harmonyrl::standalone {

namespace {

// Windows alone needs the parent: without it, the window takes clicks while its dialog is open.
#ifdef _WIN32
constexpr auto PARENT_TYPE = NFD_WINDOW_HANDLE_TYPE_WINDOWS;
#else
constexpr auto PARENT_TYPE = NFD_WINDOW_HANDLE_TYPE_UNSET;
#endif

std::string failure() {
	const auto* reason = NFD_GetError();
	return std::string{"No file dialog: "} + (reason ? reason : "unknown error");
}

/// Runs `show` with NFD set up for it, since setting up fails where no file dialog service runs.
template <class Show>
Chosen run(Show show) {
	if (NFD_Init() != NFD_OKAY)
		return std::unexpected(failure());

	nfdu8char_t* out = nullptr;
	Chosen chosen;

	switch (show(&out)) {
	case NFD_OKAY:
		chosen = std::optional{path_of(out)};
		NFD_FreePathU8(out);
		break;
	case NFD_CANCEL:
		break;
	case NFD_ERROR:
		chosen = std::unexpected(failure());
		break;
	}

	NFD_Quit();

	return chosen;
}

} // namespace

Chosen open_dialog(void* parent) {
	static constexpr std::array FILTERS{nfdu8filteritem_t{"Lead sheet", "musicxml,xml,mid,midi"}};

	return run([&](nfdu8char_t** out) {
		nfdopendialogu8args_t args{};
		args.filterList = FILTERS.data();
		args.filterCount = FILTERS.size();
		args.parentWindow = {PARENT_TYPE, parent};

		return NFD_OpenDialogU8_With(out, &args);
	});
}

Chosen folder_dialog(void* parent) {
	return run([&](nfdu8char_t** out) {
		nfdpickfolderu8args_t args{};
		args.parentWindow = {PARENT_TYPE, parent};

		return NFD_PickFolderU8_With(out, &args);
	});
}

Chosen save_dialog(void* parent, const std::string& type, const std::filesystem::path& suggested) {
	const auto extension = utf8(suggested.extension()).substr(1);
	const std::array filters{nfdu8filteritem_t{type.c_str(), extension.c_str()}};
	const auto folder = utf8(suggested.parent_path());
	const auto name = utf8(suggested.filename());

	return run([&](nfdu8char_t** out) {
		nfdsavedialogu8args_t args{};
		args.filterList = filters.data();
		args.filterCount = filters.size();
		args.defaultPath = folder.empty() ? nullptr : folder.c_str();
		args.defaultName = name.c_str();
		args.parentWindow = {PARENT_TYPE, parent};

		return NFD_SaveDialogU8_With(out, &args);
	});
}

} // namespace harmonyrl::standalone
