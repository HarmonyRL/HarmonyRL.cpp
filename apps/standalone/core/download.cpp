#include "core/download.hpp"

#include <algorithm>
#include <cstddef>
#include <expected>
#include <format>
#include <fstream>
#include <ios>
#include <memory>
#include <system_error>
#include <utility>

#include <curl/curl.h>

#include "core/paths.hpp"

namespace harmonyrl::standalone {

namespace {

/// The small files first, so that a refused download fails soon.
constexpr std::array<std::string_view, 5> FILES{
	"config.json", "generation_config.json", "heads.onnx", "encoder.onnx", "decoder.onnx"
};

#if !defined(_WIN32)
/// CA certificates of Debian, Ubuntu and Arch; Fedora and RHEL; openSUSE; macOS and Alpine.
constexpr std::array<std::string_view, 4> CA_BUNDLES{
	"/etc/ssl/certs/ca-certificates.crt", "/etc/pki/tls/certs/ca-bundle.crt", "/etc/ssl/ca-bundle.pem",
	"/etc/ssl/cert.pem"
};
#endif

/// A curl handle.
class Session {
public:
	Session()
		: started_(curl_global_init(CURL_GLOBAL_DEFAULT) == CURLE_OK), curl_(started_ ? curl_easy_init() : nullptr) {}
	Session(const Session&) = delete;
	Session& operator=(const Session&) = delete;
	~Session() {
		curl_easy_cleanup(curl_);
		if (started_)
			curl_global_cleanup();
	}

	CURL* get() const { return curl_; }

private:
	bool started_;
	CURL* curl_;
};

/// A file as it comes.
struct Transfer {
	std::ofstream out;
	Progress progress;
	const std::function<bool(const Progress&)>& report;
};

std::size_t write(char* data, std::size_t size, std::size_t count, void* user) {
	auto& transfer = *static_cast<Transfer*>(user);
	transfer.out.write(data, static_cast<std::streamsize>(size * count));
	transfer.progress.received += size * count;

	// Any other size makes curl fail.
	return transfer.out ? size * count : 0;
}

// `write` counts the bytes, as those curl gives here are also of the answers that redirect.
int report(void* user, curl_off_t total, curl_off_t, curl_off_t, curl_off_t) {
	auto& transfer = *static_cast<Transfer*>(user);
	transfer.progress.total = static_cast<std::uint64_t>(total);

	return transfer.report(transfer.progress) ? 0 : 1;
}

std::string page_of(std::string_view name) {
	return std::format("https://huggingface.co/CloudHolic/harmonyrl-{}", name);
}

/// Downloads `file` of model `name` to `folder` with `curl`, which `download_model` set up.
Expected<void> fetch(
	CURL* curl, std::string_view name, std::string_view file, const std::filesystem::path& folder,
	const std::function<bool(const Progress&)>& progress
) {
	const auto path = folder / file;
	Transfer transfer{
		.out = std::ofstream{path, std::ios::binary}, .progress = {.file = std::string{file}}, .report = progress
	};
	if (!transfer.out)
		return std::unexpected("Cannot write " + utf8(path));

	const auto url = std::format("{}/resolve/main/onnx/{}", page_of(name), file);
	char message[CURL_ERROR_SIZE] = {};
	if (curl_easy_setopt(curl, CURLOPT_URL, url.c_str()) != CURLE_OK
		|| curl_easy_setopt(curl, CURLOPT_WRITEDATA, &transfer) != CURLE_OK
		|| curl_easy_setopt(curl, CURLOPT_XFERINFODATA, &transfer) != CURLE_OK
		|| curl_easy_setopt(curl, CURLOPT_ERRORBUFFER, message) != CURLE_OK)
		return std::unexpected("Cannot set up curl");

	const auto code = curl_easy_perform(curl);
	long status = 0;
	const auto known = curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status) == CURLE_OK;
	transfer.out.close();

	if (code == CURLE_ABORTED_BY_CALLBACK)
		return std::unexpected("The download was stopped");
	if (code != CURLE_OK)
		return std::unexpected(
			std::format("Cannot download {}: {}", file, message[0] ? message : curl_easy_strerror(code))
		);

	if (!known)
		return std::unexpected(std::format("Cannot tell how Hugging Face answered for {}", file));
	if (status == 401 || status == 403)
		return std::unexpected(
			std::format("Hugging Face refused the download. Accept the terms at {}, and check the token", page_of(name))
		);
	if (status != 200)
		return std::unexpected(std::format("Hugging Face answered {} for {}", status, file));
	if (!transfer.out)
		return std::unexpected("Cannot write " + utf8(path));

	return {};
}

} // namespace

std::filesystem::path model_folder(const std::filesystem::path& models_dir, std::string_view name) {
	return models_dir / std::format("harmonyrl-{}", name);
}

Expected<std::filesystem::path> download_model(
	std::string_view name, const std::string& token, const std::filesystem::path& models_dir,
	const std::function<bool(const Progress&)>& progress
) {
	if (token.empty())
		return std::unexpected("Paste an access token from https://huggingface.co/settings/tokens");

	// It goes in a header, where a line break would start another.
	if (!std::ranges::all_of(token, [](unsigned char c) { return c > ' ' && c < 0x7f; }))
		return std::unexpected("The access token has characters that no token has");

#if !defined(_WIN32)
	const auto ca = std::ranges::find_if(CA_BUNDLES, [](std::string_view file) {
		std::error_code error;
		return std::filesystem::exists(file, error);
	});
	if (ca == CA_BUNDLES.end())
		return std::unexpected("No CA certificates found");
#endif

	const auto folder = model_folder(models_dir, name);
	auto part = folder;
	part += ".part";

	const auto failed = [&part](std::string reason) -> Expected<std::filesystem::path> {
		std::error_code error;
		std::filesystem::remove_all(part, error);
		if (error)
			reason += "; cannot remove " + utf8(part);

		return std::unexpected(std::move(reason));
	};

	std::error_code error;
	std::filesystem::remove_all(part, error);
	if (!error)
		std::filesystem::create_directories(part, error);
	if (error)
		return failed("Cannot make the folder " + utf8(part));

	const Session session;
	auto* curl = session.get();
	const auto header = "Authorization: Bearer " + token;
	const std::unique_ptr<curl_slist, decltype(&curl_slist_free_all)> headers{
		curl_slist_append(nullptr, header.c_str()), curl_slist_free_all
	};
	if (!curl || !headers)
		return failed("Cannot start curl");

	// Redirects go to other hosts, which curl gives no Authorization header. A connection that stays silent for a
	// minute is given up on.
	if (curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers.get()) != CURLE_OK
		|| curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L) != CURLE_OK
		|| curl_easy_setopt(curl, CURLOPT_PROTOCOLS_STR, "https") != CURLE_OK
		|| curl_easy_setopt(curl, CURLOPT_REDIR_PROTOCOLS_STR, "https") != CURLE_OK
		|| curl_easy_setopt(curl, CURLOPT_USERAGENT, "HarmonyRL") != CURLE_OK
		|| curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write) != CURLE_OK
		|| curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, report) != CURLE_OK
		|| curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L) != CURLE_OK
		|| curl_easy_setopt(curl, CURLOPT_LOW_SPEED_LIMIT, 1L) != CURLE_OK
		|| curl_easy_setopt(curl, CURLOPT_LOW_SPEED_TIME, 60L) != CURLE_OK
#if !defined(_WIN32)
		|| curl_easy_setopt(curl, CURLOPT_CAINFO, std::string{*ca}.c_str()) != CURLE_OK
#endif
	)
		return failed("Cannot set up curl");

	for (const auto file : FILES)
		if (auto fetched = fetch(curl, name, file, part, progress); !fetched)
			return failed(fetched.error());

	std::filesystem::remove_all(folder, error);
	if (error)
		return failed("Cannot replace the model in " + utf8(folder));

	std::filesystem::rename(part, folder, error);
	if (error)
		return failed("Cannot move the model to " + utf8(folder));

	return folder;
}

} // namespace harmonyrl::standalone
