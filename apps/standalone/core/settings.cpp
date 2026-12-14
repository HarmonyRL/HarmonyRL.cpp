#include "core/settings.hpp"

#include <cstdlib>
#include <expected>
#include <fstream>
#include <ios>
#include <sstream>
#include <string>
#include <system_error>

#include <nlohmann/json.hpp>

#include "core/paths.hpp"

// MSVC warns of std::getenv, so Windows asks Visage, which asks the shell, and _wdupenv_s.
#if defined(_WIN32)
#include <cstddef>

#include <visage/utils.h>
#endif

namespace harmonyrl::standalone {

namespace {

constexpr auto FILE_NAME = "settings.json";

#if !defined(_WIN32)
/// The folder an environment variable names, if it holds an absolute path.
std::filesystem::path folder_of(const char* variable) {
	const auto* value = std::getenv(variable);
	const auto folder = value ? path_of(value) : std::filesystem::path{};

	return folder.is_absolute() ? folder : std::filesystem::path{};
}
#endif

} // namespace

Expected<std::filesystem::path> config_dir() {
#if defined(_WIN32)
	const auto base = visage::appDataDirectory();
	const auto folder = base.empty() ? base : base / "HarmonyRL";
#elif defined(__APPLE__)
	const auto home = folder_of("HOME");
	const auto folder = home.empty() ? home : home / "Library" / "Application Support" / "HarmonyRL";
#else
	auto base = folder_of("XDG_CONFIG_HOME");
	if (const auto home = folder_of("HOME"); base.empty() && !home.empty())
		base = home / ".config";
	const auto folder = base.empty() ? base : base / "harmonyrl";
#endif

	if (folder.empty())
		return std::unexpected("Cannot find the folder for settings");

	return folder;
}

Expected<std::filesystem::path> models_dir() {
#if defined(_WIN32)
	wchar_t* value = nullptr;
	std::size_t size = 0;
	std::filesystem::path base;
	if (_wdupenv_s(&value, &size, L"LOCALAPPDATA") == 0 && value)
		base = value;
	std::free(value);

	const auto folder = base.is_absolute() ? base / "HarmonyRL" / "models" : std::filesystem::path{};
#elif defined(__APPLE__)
	const auto home = folder_of("HOME");
	const auto folder = home.empty() ? home : home / "Library" / "Application Support" / "HarmonyRL" / "models";
#else
	auto base = folder_of("XDG_DATA_HOME");
	if (const auto home = folder_of("HOME"); base.empty() && !home.empty())
		base = home / ".local" / "share";

	const auto folder = base.empty() ? base : base / "harmonyrl" / "models";
#endif

	if (folder.empty())
		return std::unexpected("Cannot find the folder for models");

	return folder;
}

Expected<Settings> load_settings() {
	const auto folder = config_dir();
	if (!folder)
		return std::unexpected(folder.error());

	const auto file = *folder / FILE_NAME;
	std::error_code error;

	if (!std::filesystem::exists(file, error) && !error)
		return Settings{};

	std::ifstream in{file, std::ios::binary};
	if (error || !in)
		return std::unexpected("Cannot read the settings in " + utf8(file));

	std::ostringstream text;
	text << in.rdbuf();

	const auto json = nlohmann::json::parse(text.str(), nullptr, false);
	const auto broken = std::unexpected("The settings in " + utf8(file) + " are broken, so none are used");
	if (!json.is_object())
		return broken;

	Settings settings;

	if (const auto models = json.find("models"); models != json.end()) {
		if (!models->is_array())
			return broken;

		for (const auto& model : *models) {
			if (!model.is_string())
				return broken;

			settings.models.push_back(path_of(model.get_ref<const std::string&>()));
		}
	}

	if (const auto last = json.find("last_model"); last != json.end()) {
		if (!last->is_string())
			return broken;

		settings.last_model = path_of(last->get_ref<const std::string&>());
	}

	return settings;
}

Expected<void> save_settings(const Settings& settings) {
	const auto folder = config_dir();
	if (!folder)
		return std::unexpected(folder.error());

	auto json = nlohmann::json::object();
	json["models"] = nlohmann::json::array();
	for (const auto& model : settings.models)
		json["models"].push_back(utf8(model));
	if (settings.last_model)
		json["last_model"] = utf8(*settings.last_model);

	const auto file = *folder / FILE_NAME;
	// A folder that cannot be made shows as the file failing to open.
	std::error_code error;
	std::filesystem::create_directories(*folder, error);

	std::ofstream out{file, std::ios::binary};
	out << json.dump(1, '\t') << '\n';
	out.close();
	if (!out)
		return std::unexpected("Cannot save the settings to " + utf8(file));

	return {};
}

} // namespace harmonyrl::standalone
