#include "ingest/chords.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <mutex>
#include <tuple>
#include <utility>
#include <vector>

#include "harmonyrl/pitch.hpp"
#include "render/symbol.hpp"
#include "schema/pitch_class.hpp"
#include "schema/validate.hpp"
#include "schema/vocab.hpp"

namespace harmonyrl::detail {

namespace {

/// Most suspended, added, omitted, and altered tones a chord read from a score may have.
constexpr int MAX_EXTRAS = 3;

/// A root degree with its applied degree and borrowed mode, as value indices of their heads.
struct Function {
	std::int64_t degree;
	std::int64_t applied;
	std::int64_t borrowed;

	auto operator<=>(const Function&) const = default;
};

/// Value indices of the type, suspension, add, omit, alteration, and inversion heads.
using Quality = std::array<std::int64_t, 6>;

/// A bass and the pitch classes of a chord above its root, packed as bass * 4096 + their bits.
using Sound = int;

/// Every sound of 1 function and number of extras with the 1st chord found for it, in the order they were found.
struct Sounds {
	std::vector<std::pair<Sound, RawChord>> items;
	std::map<Sound, std::size_t> index;
};

Sound sound_of(int bass, std::bitset<12> intervals) {
	return bass << 12 | static_cast<int>(intervals.to_ulong());
}

std::bitset<12> above(std::bitset<12> pitch_classes, int root) {
	std::bitset<12> result;

	for (auto pc = 0; pc < 12; pc++)
		if (pitch_classes[pc])
			result[pitch_class(pc - root)] = true;

	return result;
}

std::optional<RawChord> chord_of(const Function& function, const Quality& quality) {
	ChordValues values;
	values.fill(0);

	const auto set = [&](Head head, std::int64_t value) { values[static_cast<std::size_t>(head)] = value; };
	set(Head::root, function.degree);
	set(Head::applied, function.applied);
	set(Head::borrowed, function.borrowed);
	set(Head::type, quality[0]);
	set(Head::suspensions, quality[1]);
	set(Head::adds, quality[2]);
	set(Head::omits, quality[3]);
	set(Head::alterations, quality[4]);
	set(Head::inversion, quality[5]);

	auto chord = *event_of(values).chord;
	if (!validate(chord))
		return std::nullopt;

	return chord;
}

int extras_of(const RawChord& chord) {
	return static_cast<int>(
		chord.suspensions.size() + chord.adds.size() + chord.omits.size() + chord.alterations.size()
	);
}

/// Qualities with `extras` suspended, added, omitted, and altered tones, by type, then inversion, then head values.
const std::vector<Quality>& qualities(int extras) {
	static const auto table = [] {
		std::array<std::vector<Quality>, MAX_EXTRAS + 1> modifiers;
		for (std::int64_t suspensions = 0; suspensions < head_size(Head::suspensions); suspensions++)
			for (std::int64_t adds = 0; adds < head_size(Head::adds); adds++)
				for (std::int64_t omits = 0; omits < head_size(Head::omits); omits++)
					for (std::int64_t alterations = 0; alterations < head_size(Head::alterations); alterations++) {
						const Quality quality{0, suspensions, adds, omits, alterations, 0};
						if (const auto count = extras_of(*chord_of({1, 0, 0}, quality)); count <= MAX_EXTRAS)
							modifiers[count].push_back(quality);
					}

		std::array<std::vector<Quality>, MAX_EXTRAS + 1> result;
		for (auto count = 0; count <= MAX_EXTRAS; count++)
			for (std::int64_t type = 0; type < head_size(Head::type); type++)
				for (std::int64_t inversion = 0; inversion < head_size(Head::inversion); inversion++)
					for (auto quality : modifiers[count]) {
						quality[0] = type;
						quality[5] = inversion;
						result[count].push_back(quality);
					}

		return result;
	}();

	return table[extras];
}

int root_of(const Function& function, Mode mode) {
	return chord_pitch_classes(*chord_of(function, {}), Key{0, mode}).bass;
}

/// Plain functions first: diatonic, V/ and viio/, then borrowed from major or minor, other modes, other applied.
std::pair<int, std::int64_t> rank(const Function& function) {
	constexpr std::array<std::int64_t, 3> plain{0, 5, 7};
	const auto major = static_cast<std::int64_t>(Mode::major) + 1;
	const auto minor = static_cast<std::int64_t>(Mode::minor) + 1;

	if (const auto found = std::ranges::find(plain, function.applied); function.borrowed == 0 && found != plain.end())
		return {0, found - plain.begin()};
	if (function.applied == 0 && (function.borrowed == major || function.borrowed == minor))
		return {1, 0};
	if (function.applied == 0)
		return {2, 0};
	return {3, function.applied};
}

/// Functions whose root is `root` semitones above the tonic, plainest first.
const std::vector<Function>& functions(Mode mode, int root) {
	static std::map<std::pair<Mode, int>, std::vector<Function>> cache;
	auto [found, inserted] = cache.try_emplace({mode, root});
	if (!inserted)
		return found->second;

	auto& result = found->second;
	for (std::int64_t degree = 1; degree <= 7; degree++)
		for (std::int64_t applied = 0; applied < head_size(Head::applied); applied++)
			for (std::int64_t borrowed = 0; borrowed < head_size(Head::borrowed); borrowed++)
				if (const Function function{degree, applied, borrowed}; root_of(function, mode) == root)
					result.push_back(function);

	std::ranges::stable_sort(result, {}, rank);
	return result;
}

const Sounds& sounds(Mode mode, const Function& function, int extras) {
	static std::map<std::tuple<Mode, Function, int>, Sounds> cache;
	auto [found, inserted] = cache.try_emplace({mode, function, extras});
	if (!inserted)
		return found->second;

	auto& result = found->second;
	const Key key{0, mode};
	const auto root = root_of(function, mode);

	for (const auto& quality : qualities(extras)) {
		auto chord = chord_of(function, quality);
		if (!chord)
			continue;

		const auto [bass, pitch_classes] = chord_pitch_classes(*chord, key);
		const auto sound = sound_of(pitch_class(bass - root), above(pitch_classes, root));

		if (result.index.try_emplace(sound, result.items.size()).second)
			result.items.emplace_back(sound, std::move(*chord));
	}

	return result;
}

} // namespace

SymbolChord chord_from_sound(
	int root, int bass, std::bitset<12> intervals, const Key& key, std::string_view root_name,
	std::optional<std::string_view> bass_name
) {
	// The tables are built as they are first needed, and files may be read on several threads.
	static std::mutex mutex;
	const std::scoped_lock lock{mutex};

	const auto target_bass = pitch_class(bass - root);
	const auto target = sound_of(target_bass, intervals);
	const auto& candidates = functions(key.mode, pitch_class(root - key.tonic));

	// Of the chords that sound it, the 1st spelled as written, so that it reads back under the name it was written.
	const RawChord* first = nullptr;
	for (auto extras = 0; extras <= MAX_EXTRAS; extras++)
		for (const auto& function : candidates) {
			const auto& found = sounds(key.mode, function, extras);
			const auto hit = found.index.find(target);
			if (hit == found.index.end())
				continue;

			const auto& chord = found.items[hit->second].second;
			const auto names = pitch_names(spelling_key(chord, key));
			if (names[root] == root_name && (!bass_name || names[bass] == *bass_name))
				return {chord, true};
			if (!first)
				first = &chord;
		}

	if (first)
		return {*first, true};

	// Else the closest: the same bass, then the most pitch classes shared, then the fewest extras.
	const RawChord* closest = nullptr;
	std::tuple<bool, double, int> best;
	for (auto extras = 0; extras <= MAX_EXTRAS; extras++)
		for (const auto& function : candidates)
			for (const auto& [sound, chord] : sounds(key.mode, function, extras).items) {
				const std::bitset<12> tones(sound & 0xFFF);
				const auto shared =
					static_cast<double>((tones & intervals).count()) / static_cast<double>((tones | intervals).count());
				const std::tuple score{sound >> 12 == target_bass, shared, -extras};

				if (!closest || score > best) {
					closest = &chord;
					best = score;
				}
			}

	return {*closest, false};
}

} // namespace harmonyrl::detail
