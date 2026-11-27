#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include "harmonyrl/error.hpp"

namespace harmonyrl::detail::smf {

inline constexpr std::uint8_t NOTE_OFF = 0x80;
inline constexpr std::uint8_t NOTE_ON = 0x90;
inline constexpr std::uint8_t PROGRAM_CHANGE = 0xC0;
inline constexpr std::uint8_t META = 0xFF;

inline constexpr std::uint8_t MARKER = 0x06;
inline constexpr std::uint8_t TEMPO = 0x51;
inline constexpr std::uint8_t TIME_SIGNATURE = 0x58;
inline constexpr std::uint8_t KEY_SIGNATURE = 0x59;

/// A channel message or a meta event, at a tick counted from the start of its track.
struct Event {
	std::int64_t tick;
	/// The status of a channel message, running status expanded, or `META`.
	std::uint8_t status;
	std::uint8_t meta_type = 0;
	std::vector<std::uint8_t> data = {};
};

/// A Standard MIDI File, with ticks per quarter note.
struct File {
	int division;
	std::vector<std::vector<Event>> tracks;
};

/// The tracks of a Standard MIDI File, without its sysex events.
Result<File> parse(std::span<const std::uint8_t> bytes);

/// The bytes of `file` as a format 1 Standard MIDI File, each track in tick order and ending with End of Track.
std::vector<std::uint8_t> serialize(const File& file);

} // namespace harmonyrl::detail::smf
