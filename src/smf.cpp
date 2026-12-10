#include "smf.hpp"

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <expected>
#include <format>
#include <string_view>
#include <utility>

#include "schema/validate.hpp"

namespace harmonyrl::detail::smf {

namespace {

constexpr std::uint8_t SYSEX = 0xF0;
constexpr std::uint8_t SYSEX_CONTINUATION = 0xF7;
constexpr std::uint8_t END_OF_TRACK = 0x2F;
/// Largest value a variable-length quantity holds.
[[maybe_unused]] constexpr std::uint32_t MAX_VARIABLE = 0x0FFFFFFF;

/// Big-endian reads that return 0 once a read passes the end, and remember that it did.
class Reader {
public:
	explicit Reader(std::span<const std::uint8_t> bytes) : bytes_{bytes} {}

	bool failed() const { return failed_; }
	bool done() const { return failed_ || position_ == bytes_.size(); }

	std::span<const std::uint8_t> take(std::size_t count) {
		if (count > bytes_.size() - position_) {
			fail();
			return {};
		}

		const auto taken = bytes_.subspan(position_, count);
		position_ += count;

		return taken;
	}

	std::uint32_t number(std::size_t width) {
		std::uint32_t value = 0;
		for (const auto byte : take(width))
			value = value << 8 | byte;

		return value;
	}

	/// A variable-length quantity: 7 bits a byte, at most 4 bytes, the high bit set on all but the last.
	std::uint32_t variable() {
		std::uint32_t value = 0;
		for (auto i = 0; i < 4; i++) {
			const auto byte = number(1);
			value = value << 7 | (byte & 0x7F);
			if ((byte & 0x80) == 0)
				return value;
		}

		fail();
		return 0;
	}

private:
	void fail() {
		failed_ = true;
		position_ = bytes_.size();
	}

	std::span<const std::uint8_t> bytes_;
	std::size_t position_ = 0;
	bool failed_ = false;
};

/// Data bytes after the status of a channel message.
std::size_t data_length(std::uint8_t status) {
	const auto kind = status & 0xF0;
	return kind == 0xC0 || kind == 0xD0 ? 1 : 2;
}

Result<std::vector<Event>> parse_track(std::span<const std::uint8_t> body, std::size_t index) {
	Reader reader{body};
	std::vector<Event> events;
	std::int64_t tick = 0;
	std::uint8_t running = 0;

	while (!reader.done()) {
		tick += reader.variable();
		auto status = static_cast<std::uint8_t>(reader.number(1));
		if (reader.failed())
			break;

		std::vector<std::uint8_t> data;
		if (status < 0x80) {
			if (running == 0)
				return file_error(std::format("MIDI track {} has a data byte without a status", index));

			data.push_back(status);
			status = running;
		}

		if (status == META) {
			const auto type = static_cast<std::uint8_t>(reader.number(1));
			const auto bytes = reader.take(reader.variable());
			events.push_back({tick, status, type, {bytes.begin(), bytes.end()}});
		} else if (status == SYSEX || status == SYSEX_CONTINUATION)
			reader.take(reader.variable());
		else if (status > SYSEX)
			return file_error(std::format("MIDI track {} has an unsupported event 0x{:02X}", index, status));
		else {
			running = status;
			while (data.size() < data_length(status))
				data.push_back(static_cast<std::uint8_t>(reader.number(1)));

			if (std::ranges::any_of(data, [](std::uint8_t byte) { return byte >= 0x80; }))
				return file_error(std::format("MIDI track {} has a status byte inside a message", index));

			events.push_back({tick, status, 0, std::move(data)});
		}
	}

	if (reader.failed())
		return file_error(std::format("MIDI track {} is cut short", index));

	return events;
}

void put_number(std::vector<std::uint8_t>& out, std::uint32_t value, int width) {
	for (auto shift = 8 * (width - 1); shift >= 0; shift -= 8)
		out.push_back(static_cast<std::uint8_t>(value >> shift));
}

void put_variable(std::vector<std::uint8_t>& out, std::uint32_t value) {
	assert(value <= MAX_VARIABLE);

	auto shift = 21;
	while (shift > 0 && value >> shift == 0)
		shift -= 7;

	for (; shift > 0; shift -= 7)
		out.push_back(static_cast<std::uint8_t>(0x80 | (value >> shift & 0x7F)));
	out.push_back(static_cast<std::uint8_t>(value & 0x7F));
}

std::vector<std::uint8_t> serialize_track(const std::vector<Event>& track) {
	std::vector<std::uint8_t> out;
	std::int64_t tick = 0;

	for (const auto& event : track) {
		assert(event.tick >= tick);

		put_variable(out, static_cast<std::uint32_t>(event.tick - tick));
		tick = event.tick;

		out.push_back(event.status);
		if (event.status == META) {
			out.push_back(event.meta_type);
			put_variable(out, static_cast<std::uint32_t>(event.data.size()));
		}
		out.insert(out.end(), event.data.begin(), event.data.end());
	}

	out.insert(out.end(), {0, META, END_OF_TRACK, 0});
	return out;
}

} // namespace

Result<File> parse(std::span<const std::uint8_t> bytes) {
	Reader file{bytes};
	if (!std::ranges::equal(file.take(4), std::string_view{"MThd"}))
		return file_error("not a Standard MIDI File");

	Reader header{file.take(file.number(4))};
	const auto format = header.number(2);
	const auto count = header.number(2);
	const auto division = header.number(2);

	if (file.failed())
		return file_error("the MIDI file is cut short");
	if (header.failed())
		return file_error("the MIDI header is too short");

	if (format > 2)
		return file_error(std::format("unsupported MIDI file format {}", format));
	if ((division & 0x8000) != 0)
		return file_error("SMPTE time division is not supported");
	if (division == 0)
		return file_error("a MIDI time division of 0 ticks");

	File result{static_cast<int>(division), {}};
	while (result.tracks.size() < count) {
		const auto id = file.take(4);
		const auto body = file.take(file.number(4));

		if (file.failed())
			return file_error("the MIDI file is cut short");
		if (!std::ranges::equal(id, std::string_view{"MTrk"}))
			continue;

		auto track = parse_track(body, result.tracks.size());
		if (!track)
			return std::unexpected(std::move(track).error());

		result.tracks.push_back(std::move(*track));
	}

	return result;
}

std::vector<std::uint8_t> serialize(const File& file) {
	std::vector<std::uint8_t> out;
	const std::string_view header = "MThd";

	out.insert(out.end(), header.begin(), header.end());
	put_number(out, 6, 4);
	put_number(out, 1, 2);
	put_number(out, static_cast<std::uint32_t>(file.tracks.size()), 2);
	put_number(out, static_cast<std::uint32_t>(file.division), 2);

	for (const auto& track : file.tracks) {
		const auto body = serialize_track(track);
		const std::string_view id = "MTrk";

		out.insert(out.end(), id.begin(), id.end());
		put_number(out, static_cast<std::uint32_t>(body.size()), 4);
		out.insert(out.end(), body.begin(), body.end());
	}

	return out;
}

} // namespace harmonyrl::detail::smf
