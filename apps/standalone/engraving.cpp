#include "engraving.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <fstream>
#include <ios>
#include <map>
#include <optional>
#include <random>
#include <regex>
#include <sstream>
#include <string_view>
#include <system_error>
#include <tuple>
#include <utility>

#include <harmonyrl/render.hpp>
#include <nlohmann/json.hpp>
#include <toolkit.h>

namespace harmonyrl::standalone {

namespace {

constexpr std::size_t BARS_PER_LINE = 4;

/// Every line at 1 scale, spaced in proportion to time, with no page around it.
constexpr std::string_view VEROVIO_OPTIONS = R"({
	"inputFrom": "musicxml", "breaks": "none", "spacingNonLinear": 1.0, "spacingLinear": 0.1, "scale": 40,
	"header": "none", "footer": "none", "adjustPageWidth": true, "adjustPageHeight": true,
	"pageMarginLeft": 0, "pageMarginRight": 0, "pageMarginTop": 0, "pageMarginBottom": 0
})";

/// A note or rest drawn at `x` px, `t` 8th notes from the start of the sheet.
struct Anchor {
	double t;
	double x;
};

/// A bar whose slope waits for the ones fitted, with the 1 time it has a note at.
struct Pending {
	std::size_t line;
	std::size_t bar;
	Anchor anchor;
};

/// `path` in UTF-8.
std::string utf8(const std::filesystem::path& path) {
	const auto text = path.u8string();
	return {reinterpret_cast<const char*>(text.data()), text.size()};
}

/// `sheet` as MusicXML, through a temporary file since the library writes only files.
Expected<std::string> musicxml_of(const LeadSheet& sheet) {
	std::error_code error;
	const auto folder = std::filesystem::temp_directory_path(error);
	if (error)
		return std::unexpected(std::format("no folder for temporary files: {}", error.message()));

	std::random_device random;
	const auto path =
		folder / std::format("harmonyrl-{:08x}{:08x}.musicxml", std::uint32_t{random()}, std::uint32_t{random()});
	if (auto written = write_lead_sheet(sheet, path); !written)
		return std::unexpected(written.error().message);

	std::ostringstream text;
	const auto read = static_cast<bool>(text << std::ifstream{path, std::ios::binary}.rdbuf());
	if (!std::filesystem::remove(path, error))
		return std::unexpected(std::format("cannot remove a temporary file: {}", error.message()));
	if (!read)
		return std::unexpected("cannot read back the sheet written for Verovio");

	return text.str();
}

/// Times in 8th notes of the notes and rests that start, by Verovio id.
Expected<std::map<std::string, double>> onset_times(const std::string& timemap) {
	const auto entries = nlohmann::json::parse(timemap, nullptr, false);
	if (entries.is_discarded() || !entries.is_array())
		return std::unexpected("Verovio gave no timemap");

	std::map<std::string, double> result;
	for (const auto& entry : entries)
		if (entry.contains("on"))
			for (const auto& id : entry["on"])
				result[id.get<std::string>()] = 2 * entry["qstamp"].get<double>();

	return result;
}

/// The number `pattern` captures in `text`, if it is there.
std::optional<double> number(const std::string& text, const std::regex& pattern) {
	if (std::smatch found; std::regex_search(text, found, pattern))
		return std::stod(found[1]);
	return std::nullopt;
}

std::optional<double> median(std::vector<double> values) {
	if (values.empty())
		return std::nullopt;

	const auto middle = values.begin() + static_cast<std::ptrdiff_t>(values.size() / 2);
	std::ranges::nth_element(values, middle);

	return *middle;
}

/// The least-squares line through `anchors`, or none if they are all at 1 time.
std::optional<std::pair<double, double>> fit(const std::vector<Anchor>& anchors, int start) {
	const auto n = static_cast<double>(anchors.size());
	auto t_sum = 0.0;
	auto x_sum = 0.0;
	auto tt_sum = 0.0;
	auto tx_sum = 0.0;

	for (const auto& [t, x] : anchors) {
		t_sum += t - start;
		x_sum += x;
		tt_sum += (t - start) * (t - start);
		tx_sum += (t - start) * x;
	}

	const auto spread = n * tt_sum - t_sum * t_sum;
	if (spread <= 0)
		return std::nullopt;

	const auto slope = (n * tx_sum - t_sum * x_sum) / spread;
	return std::pair{slope, (x_sum - slope * t_sum) / n};
}

} // namespace

float EngravedLine::x_of(Fraction t) const {
	const auto end = bars.back().start + bars.back().length;
	const auto at = std::clamp(t.to_double(), static_cast<double>(bars.front().start), static_cast<double>(end));
	const auto found = std::ranges::find_if(bars, [&](const EngravedBar& bar) { return at < bar.start + bar.length; });
	const auto& bar = found == bars.end() ? bars.back() : *found;

	return static_cast<float>(bar.intercept + bar.slope * (at - bar.start));
}

struct Engraver::Impl {
	vrv::Toolkit toolkit{false};
};

Engraver::Engraver(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
Engraver::Engraver(Engraver&& other) noexcept = default;
Engraver& Engraver::operator=(Engraver&& other) noexcept = default;
Engraver::~Engraver() = default;

Expected<Engraver> Engraver::create(const std::filesystem::path& resources) {
	auto impl = std::make_unique<Impl>();
	if (!impl->toolkit.SetResourcePath(utf8(resources / "verovio")))
		return std::unexpected(std::format("no Verovio data in {}", utf8(resources / "verovio")));
	if (!impl->toolkit.SetOptions(std::string{VEROVIO_OPTIONS}))
		return std::unexpected("Verovio refused its options");

	return Engraver{std::move(impl)};
}

Expected<std::vector<EngravedLine>> Engraver::engrave(const LeadSheet& sheet) {
	auto shown = sheet;
	shown.title.reset();

	for (auto& part : shown.parts) {
		part.chords.reset();
		part.melody.tempo.reset();
		part.melody.section.reset();
	}

	auto xml = musicxml_of(shown);
	if (!xml)
		return std::unexpected(xml.error());

	// Hidden, or Verovio leaves room on the 1st line for a part name drawn as text, which Visage cannot draw.
	static constexpr std::string_view PART_NAME = "<part-name>";
	for (auto at = xml->find(PART_NAME); at != std::string::npos; at = xml->find(PART_NAME, at + 1))
		xml->replace(at, PART_NAME.size(), R"(<part-name print-object="no">)");

	auto& toolkit = impl_->toolkit;
	if (!toolkit.LoadData(*xml))
		return std::unexpected("Verovio cannot read the melody");

	const auto onsets = onset_times(toolkit.RenderToTimemap(R"({"includeMeasures": true, "includeRests": true})"));
	if (!onsets)
		return std::unexpected(onsets.error());

	// Bars across the parts, which last whole bars.
	std::vector<EngravedBar> bars;
	std::vector<int> part_of;
	auto offset = 0;

	for (std::size_t part = 0; part < sheet.parts.size(); part++) {
		const auto& melody = sheet.parts[part].melody;
		const auto bar = melody.meter.bar_eighths();

		for (auto at = 0; at < melody.length; at += bar) {
			bars.push_back({static_cast<int>(bars.size()), offset + at, bar, 0, 0, 0, 0});
			part_of.push_back(static_cast<int>(part));
		}

		offset += melody.length;
	}

	static const std::regex width{R"re(<svg width="([\d.]+)px")re"};
	static const std::regex height{R"re(<svg width="[\d.]+px" height="([\d.]+)px")re"};
	static const std::regex view_width{R"re(viewBox="0 0 ([\d.]+) )re"};
	static const std::regex margin{R"re(class="page-margin" transform="translate\(([\d.]+),)re"};
	static const std::regex staff{R"re(class="staff">\s*<path d="M([\d.]+) [\d.]+ L([\d.]+) )re"};
	static const std::regex element{
		R"re(<g id="([^"]+)" class="(?:note|rest)">\s*(?:<g class="notehead">\s*)?<use [^>]*translate\(([\d.]+),)re"
	};

	std::vector<EngravedLine> lines;
	std::vector<Pending> pending;
	std::vector<std::optional<double>> line_slopes;
	std::vector<double> sheet_slopes;

	for (std::size_t first = 0; first < bars.size();) {
		auto last = first + 1;
		while (last < bars.size() && last - first < BARS_PER_LINE && part_of[last] == part_of[first])
			last++;

		if (!toolkit.Select(std::format(R"({{"measureRange": "{}-{}"}})", first + 1, last)))
			return std::unexpected(std::format("Verovio cannot select bars {} to {}", first + 1, last));

		toolkit.RedoLayout();

		EngravedLine line{toolkit.RenderToSVG(1), 0, 0, part_of[first], {bars.begin() + first, bars.begin() + last}};
		const auto line_width = number(line.svg, width);
		const auto line_height = number(line.svg, height);
		const auto inner_width = number(line.svg, view_width);
		const auto left = number(line.svg, margin);
		if (!line_width || !line_height || !inner_width || !left)
			return std::unexpected(std::format("Verovio drew bars {} to {} without a page size", first + 1, last));

		line.width = static_cast<float>(*line_width);
		line.height = static_cast<float>(*line_height);
		const auto px = [&](const std::string& value) {
			return (std::stod(value) + *left) * *line_width / *inner_width;
		};

		// The measures of the line, each from its tag to the next.
		std::vector<std::size_t> measures;
		for (auto at = line.svg.find(R"(class="measure")"); at != std::string::npos;
			 at = line.svg.find(R"(class="measure")", at + 1))
			measures.push_back(at);

		if (measures.size() != line.bars.size())
			return std::unexpected(
				std::format("Verovio drew {} bars for bars {} to {}", measures.size(), first + 1, last)
			);

		measures.push_back(line.svg.size());

		std::vector<double> slopes;

		for (std::size_t index = 0; index < line.bars.size(); index++) {
			auto& bar = line.bars[index];
			const auto begin = line.svg.cbegin() + static_cast<std::ptrdiff_t>(measures[index]);
			const auto end = line.svg.cbegin() + static_cast<std::ptrdiff_t>(measures[index + 1]);

			std::smatch found;
			if (!std::regex_search(begin, end, found, staff))
				return std::unexpected(std::format("Verovio drew no staff in bar {}", bar.index + 1));

			bar.x0 = static_cast<float>(px(found[1]));
			bar.x1 = static_cast<float>(px(found[2]));

			std::vector<Anchor> anchors;
			std::optional<Anchor> first_drawn;

			for (std::sregex_iterator it{begin, end, element}; it != std::sregex_iterator{}; it++) {
				const auto x = px((*it)[2]);
				if (!first_drawn)
					first_drawn = Anchor{static_cast<double>(bar.start), x};
				if (const auto onset = onsets->find((*it)[1]); onset != onsets->end())
					anchors.push_back(Anchor{onset->second, x});
			}

			// A bar where nothing starts holds only the end of a tied note, drawn from the bar's start.
			if (anchors.empty() && first_drawn)
				anchors.push_back(*first_drawn);
			if (anchors.empty())
				return std::unexpected(std::format("Verovio drew nothing in bar {}", bar.index + 1));

			if (const auto line_fit = fit(anchors, bar.start)) {
				std::tie(bar.slope, bar.intercept) = *line_fit;
				slopes.push_back(bar.slope);
			} else
				pending.push_back({lines.size(), index, anchors.front()});
		}

		lines.push_back(std::move(line));
		sheet_slopes.insert(sheet_slopes.end(), slopes.begin(), slopes.end());
		line_slopes.push_back(median(std::move(slopes)));
		first = last;
	}

	// A bar with notes at 1 time takes the slope of the other bars in its line, or else in the sheet.
	const auto sheet_slope = median(std::move(sheet_slopes));
	for (const auto& [line, index, anchor] : pending) {
		auto& bar = lines[line].bars[index];
		const auto slope = line_slopes[line] ? line_slopes[line] : sheet_slope;

		// With no other bar to go by, the note fills the bar up to its right end.
		bar.slope = slope.value_or((bar.x1 - anchor.x) / (bar.start + bar.length - anchor.t));
		bar.intercept = anchor.x - bar.slope * (anchor.t - bar.start);
	}

	return lines;
}

} // namespace harmonyrl::standalone
