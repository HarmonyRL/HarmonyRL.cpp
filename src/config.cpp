#include "config.hpp"

#include <expected>
#include <format>
#include <fstream>
#include <string>
#include <utility>

#include <nlohmann/json.hpp>

#include "harmonyrl/models.hpp"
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

} // namespace harmonyrl::detail
