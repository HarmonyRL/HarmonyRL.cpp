#include "config.hpp"

#include <expected>
#include <format>
#include <fstream>
#include <string>
#include <utility>

#include <nlohmann/json.hpp>

#include "harmonyrl/harmonyrl.hpp"
#include "harmonyrl/models.hpp"
#include "validate.hpp"
#include "vocab.hpp"

namespace harmonyrl::detail {

namespace {

std::unexpected<Error> model_file(std::string message) {
	return std::unexpected(Error{ErrorCode::model_file, std::move(message)});
}

} // namespace

Result<models::PolicyConfig> read_policy_config(const std::filesystem::path& directory) {
	const auto path = directory / "config.json";
	std::ifstream file{path};
	if (!file)
		return model_file(std::format("cannot read {}", path.string()));

	const auto config = nlohmann::json::parse(file, nullptr, false);
	if (!config.is_object())
		return model_file(std::format("{} is not a JSON object", path.string()));

	const auto head_values = config.find("head_values");
	if (head_values != config.end() && *head_values != head_values_json())
		return model_file("head_values differ from the HEAD_VALUES of this code");

	models::PolicyConfig result;
	const auto restrict_no_chord = config.find("restrict_no_chord");
	if (restrict_no_chord != config.end()) {
		if (!restrict_no_chord->is_boolean())
			return model_file(
				std::format("restrict_no_chord must be true or false, got {}", restrict_no_chord->dump())
			);

		result.restrict_no_chord = restrict_no_chord->get<bool>();
	}

	return result;
}

Result<GenerationConfig> read_generation_config(const std::filesystem::path& directory) {
	GenerationConfig result;

	const auto path = directory / "generation_config.json";
	if (!std::filesystem::exists(path))
		return result;

	std::ifstream file{path};
	if (!file)
		return model_file(std::format("cannot read {}", path.string()));

	const auto config = nlohmann::json::parse(file, nullptr, false);
	if (!config.is_object())
		return model_file(std::format("{} is not a JSON object", path.string()));

	for (const auto& [key, value] : config.items()) {
		if (key == "temperature" && value.is_number())
			result.temperature = value.get<float>();
		else if (key == "pool" && value.is_number_integer())
			result.pool = value.get<int>();
		else if (key == "max_duplicates" && value.is_number_integer())
			result.max_duplicates = value.get<int>();
		else
			return model_file(std::format("{} has an unexpected {}: {}", path.string(), key, value.dump()));
	}

	if (auto valid = validate(result); !valid)
		return model_file(std::format("{}: {}", path.string(), valid.error().message));

	return result;
}

} // namespace harmonyrl::detail
