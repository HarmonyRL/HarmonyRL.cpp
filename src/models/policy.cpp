#include "harmonyrl/models.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <initializer_list>
#include <limits>
#include <optional>
#include <utility>

#include <onnxruntime_cxx_api.h>

#include "models/config.hpp"
#include "models/features.hpp"
#include "models/onnx.hpp"
#include "models/random.hpp"
#include "schema/validate.hpp"
#include "schema/vocab.hpp"

namespace harmonyrl::models {

struct ChordPolicy::Graphs {
	detail::Graph encoder;
	detail::Graph decoder;
	detail::Graph heads;
};

namespace {

using detail::ChordValues;
using detail::Head;
using detail::HEAD_COUNT;
using detail::IGNORE;

constexpr std::array ENCODER_INPUTS{"pitch_classes", "onset",     "octave",    "bar_position",
									"beat_strength", "mode",      "key_start", "frame_mask",
									"beats_per_bar", "beat_unit", "section",   "tempo"};
constexpr std::array DECODER_INPUTS{"frames", "frame_mask", "starts", "values", "event_mask"};
constexpr std::array HEADS_INPUTS{"states", "values"};
constexpr std::array<const char*, HEAD_COUNT> LOGITS{"logits_root",    "logits_applied",     "logits_borrowed",
													 "logits_type",    "logits_suspensions", "logits_adds",
													 "logits_omits",   "logits_alterations", "logits_inversion",
													 "logits_duration"};

/// Start and head values of each event of 1 harmonization, as the decoder reads them.
struct Events {
	std::vector<std::int64_t> starts;
	std::vector<ChordValues> values;
};

template <class T>
Ort::Value tensor(std::initializer_list<std::int64_t> shape) {
	Ort::AllocatorWithDefaultOptions allocator;
	return Ort::Value::CreateTensor<T>(allocator, shape.begin(), shape.size());
}

template <class T>
std::span<T> elements(Ort::Value& value) {
	return {value.GetTensorMutableData<T>(), value.GetTensorTypeAndShapeInfo().GetElementCount()};
}

template <class T>
std::span<const T> elements(const Ort::Value& value) {
	return {value.GetTensorData<T>(), value.GetTensorTypeAndShapeInfo().GetElementCount()};
}

template <class T>
Ort::Value filled(std::span<const T> values, std::initializer_list<std::int64_t> shape) {
	auto value = tensor<T>(shape);
	std::ranges::copy(values, elements<T>(value).begin());
	return value;
}

Ort::Value all_true(std::initializer_list<std::int64_t> shape) {
	auto value = tensor<bool>(shape);
	std::ranges::fill(elements<bool>(value), true);
	return value;
}

Result<void> check(std::span<const ChordEvent> events) {
	for (const auto& event : events)
		if (auto valid = detail::validate(event); !valid)
			return valid;

	return {};
}

/// Frame states of `melody`, 1 x frames x dim.
Result<Ort::Value> encode(const detail::Graph& encoder, const Melody& melody) {
	const auto features = detail::melody_features(melody);
	const std::int64_t frames = melody.length;
	const std::array inputs{
		filled<float>(features.pitch_classes, {1, frames, 12}),
		filled<std::int64_t>(features.onset, {1, frames}),
		filled<std::int64_t>(features.octave, {1, frames}),
		filled<std::int64_t>(features.bar_position, {1, frames}),
		filled<std::int64_t>(features.beat_strength, {1, frames}),
		filled<std::int64_t>(features.mode, {1, frames}),
		filled<std::int64_t>(features.key_start, {1, frames}),
		all_true({1, frames}),
		filled<std::int64_t>({&features.beats_per_bar, 1}, {1}),
		filled<std::int64_t>({&features.beat_unit, 1}, {1}),
		filled<std::int64_t>({&features.section, 1}, {1}),
		filled<std::int64_t>({&features.tempo, 1}, {1}),
	};

	auto outputs = encoder.run(ENCODER_INPUTS, inputs, std::array{"frames"});
	if (!outputs)
		return std::unexpected(outputs.error());

	return std::move(outputs->front());
}

/// Decoder states of every event in `rows`, rows x the most events x dim, each event seeing the ones before.
Result<Ort::Value> decode(const detail::Graph& decoder, const Ort::Value& frames, std::span<const Events> rows) {
	const auto shape = frames.GetTensorTypeAndShapeInfo().GetShape();
	const auto length = shape[1];
	const auto dim = shape[2];
	const auto size = static_cast<std::int64_t>(rows.size());

	auto width = std::int64_t(0);
	for (const auto& row : rows)
		width = std::max(width, static_cast<std::int64_t>(row.starts.size()));

	std::array inputs{
		tensor<float>({size, length, dim}),  all_true({size, length}),
		tensor<std::int64_t>({size, width}), tensor<std::int64_t>({size, width, HEAD_COUNT}),
		tensor<bool>({size, width}),
	};

	const auto frame_values = elements<float>(frames);
	auto starts = elements<std::int64_t>(inputs[2]);
	auto values = elements<std::int64_t>(inputs[3]);
	auto event_mask = elements<bool>(inputs[4]);

	std::ranges::fill(starts, 0);
	std::ranges::fill(values, IGNORE);
	std::ranges::fill(event_mask, false);

	for (std::size_t b = 0; b < rows.size(); b++) {
		std::ranges::copy(frame_values, elements<float>(inputs[0]).begin() + b * frame_values.size());

		const auto& row = rows[b];
		for (std::size_t e = 0; e < row.starts.size(); e++) {
			const auto at = b * width + e;
			starts[at] = row.starts[e];

			std::ranges::copy(row.values[e], values.begin() + at * HEAD_COUNT);
			event_mask[at] = true;
		}
	}

	auto outputs = decoder.run(DECODER_INPUTS, inputs, std::array{"states"});
	if (!outputs)
		return std::unexpected(outputs.error());

	return std::move(outputs->front());
}

/// Unmasked logits of the heads `outputs` names for `states` (rows x dim), given the heads before each in `values`.
Result<std::vector<Ort::Value>> logits(
	const detail::Graph& heads, std::span<const float> states, std::span<const ChordValues> values,
	std::span<const char* const> outputs
) {
	const auto rows = static_cast<std::int64_t>(values.size());
	const auto dim = static_cast<std::int64_t>(states.size()) / rows;
	const std::array inputs{
		filled<float>(states, {rows, dim}),
		filled<std::int64_t>({values.front().data(), values.size() * HEAD_COUNT}, {rows, HEAD_COUNT}),
	};

	return heads.run(HEADS_INPUTS, inputs, outputs);
}

Error inference(const Ort::Exception& error) {
	return {ErrorCode::inference, error.what()};
}

} // namespace

ChordPolicy::ChordPolicy(PolicyConfig config, std::unique_ptr<const Graphs> graphs)
	: config_{config}, graphs_{std::move(graphs)} {}

ChordPolicy::ChordPolicy(ChordPolicy&&) noexcept = default;
ChordPolicy& ChordPolicy::operator=(ChordPolicy&&) noexcept = default;
ChordPolicy::~ChordPolicy() = default;

Result<ChordPolicy> ChordPolicy::from_pretrained(const std::filesystem::path& directory) {
	auto config = detail::read_policy_config(directory);
	if (!config)
		return std::unexpected(config.error());

	auto encoder = detail::Graph::open(directory / "encoder.onnx");
	if (!encoder)
		return std::unexpected(encoder.error());

	auto decoder = detail::Graph::open(directory / "decoder.onnx");
	if (!decoder)
		return std::unexpected(decoder.error());

	auto heads = detail::Graph::open(directory / "heads.onnx");
	if (!heads)
		return std::unexpected(heads.error());

	return ChordPolicy{
		*config, std::make_unique<const Graphs>(std::move(*encoder), std::move(*decoder), std::move(*heads))
	};
}

Result<std::vector<std::vector<ChordEvent>>> ChordPolicy::generate(
	const Melody& melody, std::span<const ChordEvent> prefix, int count, const GenerateOptions& options,
	std::mt19937_64& rng
) const {
	if (auto valid = detail::validate(melody); !valid)
		return std::unexpected(valid.error());
	if (auto valid = check(prefix); !valid)
		return std::unexpected(valid.error());
	if (count < 1)
		return detail::invalid(std::format("count must be at least 1, got {}", count));
	if (!(options.temperature > 0))
		return detail::invalid(std::format("temperature must be positive, got {}", options.temperature));

	auto opening = detail::prefix_targets(melody, prefix, config_.restrict_no_chord);
	if (!opening)
		return std::unexpected(opening.error());

	struct Draft {
		Events history;
		std::vector<ChordEvent> events;
		int position;
	};

	auto position = 0;
	for (const auto& event : prefix)
		position += event.duration;

	std::vector<Draft> drafts(
		count, Draft{{opening->starts, opening->values}, {prefix.begin(), prefix.end()}, position}
	);
	const auto limit = detail::no_chord_limit(melody);

	try {
		const auto frames = encode(graphs_->encoder, melody);
		if (!frames)
			return std::unexpected(frames.error());

		while (true) {
			std::vector<Draft*> active;
			for (auto& draft : drafts)
				if (draft.position < melody.length)
					active.push_back(&draft);

			if (active.empty())
				break;

			std::vector<Events> rows;
			for (const auto* draft : active) {
				auto& row = rows.emplace_back(draft->history);
				row.starts.push_back(draft->position);
				row.values.emplace_back().fill(IGNORE);
			}

			const auto states = decode(graphs_->decoder, *frames, rows);
			if (!states)
				return std::unexpected(states.error());

			const auto shape = states->GetTensorTypeAndShapeInfo().GetShape();
			const auto width = static_cast<std::size_t>(shape[1]);
			const auto dim = static_cast<std::size_t>(shape[2]);
			const auto all_states = elements<float>(*states);

			std::vector<float> current(active.size() * dim);
			for (std::size_t r = 0; r < active.size(); r++) {
				const auto last = r * width + rows[r].starts.size() - 1;
				std::ranges::copy(all_states.subspan(last * dim, dim), current.begin() + r * dim);
			}

			std::vector<ChordValues> chosen(active.size());
			for (auto& values : chosen)
				values.fill(IGNORE);

			for (std::size_t h = 0; h < HEAD_COUNT; h++) {
				const auto head = static_cast<Head>(h);
				std::vector<std::size_t> predicted;

				for (std::size_t r = 0; r < active.size(); r++)
					if (head == Head::root || head == Head::duration
						|| chosen[r][static_cast<std::size_t>(Head::root)] != 0)
						predicted.push_back(r);

				if (predicted.empty())
					continue;

				std::vector<float> predicted_states;
				std::vector<ChordValues> predicted_values;

				for (const auto r : predicted) {
					const auto row = std::span{current}.subspan(r * dim, dim);
					predicted_states.insert(predicted_states.end(), row.begin(), row.end());
					predicted_values.push_back(chosen[r]);
				}

				const auto outputs = logits(graphs_->heads, predicted_states, predicted_values, std::array{LOGITS[h]});
				if (!outputs)
					return std::unexpected(outputs.error());

				const auto size = static_cast<std::size_t>(detail::head_size(head));
				const auto all_logits = elements<float>(outputs->front());

				for (std::size_t i = 0; i < predicted.size(); i++) {
					const auto r = predicted[i];
					const auto& draft = *active[r];

					std::optional<int> no_chord_room;
					if (config_.restrict_no_chord)
						no_chord_room = draft.events.empty() ? limit : 0;

					const auto previous_no_chord = !draft.events.empty() && !draft.events.back().chord;
					const auto mask = detail::allowed(
						head, chosen[r], previous_no_chord, melody.length - draft.position, no_chord_room
					);

					std::vector<float> scores(all_logits.begin() + i * size, all_logits.begin() + (i + 1) * size);
					for (std::size_t v = 0; v < size; v++)
						if (!mask[v])
							scores[v] = -std::numeric_limits<float>::infinity();

					chosen[r][h] =
						options.greedy ? detail::argmax(scores) : detail::sample(scores, options.temperature, rng);
				}
			}

			for (std::size_t r = 0; r < active.size(); r++) {
				auto& draft = *active[r];
				draft.history.starts.push_back(draft.position);
				draft.history.values.push_back(chosen[r]);
				draft.events.push_back(detail::event_of(chosen[r]));
				draft.position += draft.events.back().duration;
			}
		}
	} catch (const Ort::Exception& error) {
		return std::unexpected(inference(error));
	}

	std::vector<std::vector<ChordEvent>> results;
	for (auto& draft : drafts)
		results.push_back(std::move(draft.events));

	return results;
}

Result<std::vector<double>>
ChordPolicy::log_probs(const Melody& melody, std::span<const std::vector<ChordEvent>> harmonizations) const {
	if (auto valid = detail::validate(melody); !valid)
		return std::unexpected(valid.error());

	std::vector<detail::EventTargets> targets;
	for (const auto& events : harmonizations) {
		if (auto valid = check(events); !valid)
			return std::unexpected(valid.error());

		auto target = detail::prefix_targets(melody, events, config_.restrict_no_chord);
		if (!target)
			return std::unexpected(target.error());

		targets.push_back(std::move(*target));
	}

	std::vector<double> sums(targets.size(), 0.0);
	if (std::ranges::all_of(targets, [](const auto& target) { return target.starts.empty(); }))
		return sums;

	try {
		const auto frames = encode(graphs_->encoder, melody);
		if (!frames)
			return std::unexpected(frames.error());

		std::vector<Events> rows;
		for (const auto& target : targets)
			rows.push_back({target.starts, target.values});

		const auto states = decode(graphs_->decoder, *frames, rows);
		if (!states)
			return std::unexpected(states.error());

		const auto shape = states->GetTensorTypeAndShapeInfo().GetShape();
		const auto width = static_cast<std::size_t>(shape[1]);
		const auto dim = static_cast<std::size_t>(shape[2]);
		const auto all_states = elements<float>(*states);

		std::vector<float> event_states;
		std::vector<ChordValues> event_values;

		for (std::size_t b = 0; b < rows.size(); b++) {
			const auto row = all_states.subspan(b * width * dim, rows[b].starts.size() * dim);
			event_states.insert(event_states.end(), row.begin(), row.end());
			event_values.insert(event_values.end(), rows[b].values.begin(), rows[b].values.end());
		}

		const auto outputs = logits(graphs_->heads, event_states, event_values, LOGITS);
		if (!outputs)
			return std::unexpected(outputs.error());

		for (std::size_t h = 0; h < HEAD_COUNT; h++) {
			const auto size = static_cast<std::size_t>(detail::head_size(static_cast<Head>(h)));
			const auto all_logits = elements<float>((*outputs)[h]);
			auto n = std::size_t{0};

			for (std::size_t b = 0; b < targets.size(); b++) {
				for (std::size_t e = 0; e < targets[b].starts.size(); e++, n++) {
					const auto value = targets[b].values[e][h];
					if (value == IGNORE)
						continue;

					const auto scores = all_logits.subspan(n * size, size);
					const auto& masks = targets[b].masks[h];
					auto largest = -std::numeric_limits<double>::infinity();

					for (std::size_t v = 0; v < size; v++)
						if (masks[e * size + v])
							largest = std::max(largest, static_cast<double>(scores[v]));

					auto total = 0.0;
					for (std::size_t v = 0; v < size; v++)
						if (masks[e * size + v])
							total += std::exp(scores[v] - largest);

					sums[b] += scores[value] - largest - std::log(total);
				}
			}
		}
	} catch (const Ort::Exception& error) {
		return std::unexpected(inference(error));
	}

	return sums;
}

} // namespace harmonyrl::models
