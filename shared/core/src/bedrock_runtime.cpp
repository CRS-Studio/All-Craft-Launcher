#include "bedrock_plan.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <fstream>
#include <limits>
#include <string>
#include <utility>

namespace acl::bedrock {

namespace {

bool valid_download_url(const std::string& url) {
  if (url.size() > 2048) {
    return false;
  }
  return url.rfind("https://", 0) == 0 || url.rfind("http://127.0.0.1", 0) == 0 || url.rfind("file://", 0) == 0;
}

bool valid_archive_type(const std::string& value) {
  return value == "file" || value == "tar.gz" || value == "dmg" || value == "none";
}

bool safe_entry_path(const std::string& value) {
  if (value.empty() || value.size() > 512 || value[0] == '/' || value.find('\\') != std::string::npos) {
    return false;
  }
  const std::filesystem::path path(value);
  if (path.is_absolute() || path.has_root_name() || path.has_root_directory()) {
    return false;
  }
  for (const auto& part : path) {
    if (part == ".." || part == ".") {
      return false;
    }
  }
  return true;
}

bool valid_launch_args(const nlohmann::json& value) {
  if (!value.is_array() || value.size() > 8) {
    return false;
  }
  for (const auto& item : value) {
    if (!item.is_string()) {
      return false;
    }
    const std::string argument = item.get<std::string>();
    if (argument.size() > 128) {
      return false;
    }
    for (const unsigned char ch : argument) {
      if (ch < 0x20 || ch == 0x7F) {
        return false;
      }
    }
  }
  return true;
}

bool valid_text(const nlohmann::json& value, std::size_t max_length) {
  if (!value.is_string()) {
    return false;
  }
  const std::string text = value.get<std::string>();
  if (text.empty() || text.size() > max_length) {
    return false;
  }
  for (const unsigned char ch : text) {
    if (ch < 0x20 || ch == 0x7F) {
      return false;
    }
  }
  return true;
}

std::string lowercase(const std::string& value) {
  std::string result = value;
  std::transform(result.begin(), result.end(), result.begin(), [](unsigned char ch) {
    return static_cast<char>(std::tolower(ch));
  });
  return result;
}

bool ends_with(const std::string& value, const std::string& suffix) {
  return value.size() >= suffix.size() && value.compare(value.size() - suffix.size(), suffix.size(), suffix) == 0;
}

bool starts_with(const std::string& value, const std::string& prefix) {
  return value.size() >= prefix.size() && value.compare(0, prefix.size(), prefix) == 0;
}

std::string trim_copy(const std::string& value) {
  std::size_t begin = 0;
  while (begin < value.size() && std::isspace(static_cast<unsigned char>(value[begin])) != 0) {
    ++begin;
  }
  std::size_t end = value.size();
  while (end > begin && std::isspace(static_cast<unsigned char>(value[end - 1])) != 0) {
    --end;
  }
  return value.substr(begin, end - begin);
}

std::string normalize_repo_url(const std::string& repo_url) {
  std::string result = repo_url;
  while (!result.empty() && result.back() == '/') {
    result.pop_back();
  }
  return result;
}

bool apply_catalog_file(const std::filesystem::path& root, const std::string& file_name, PlatformPlan& plan,
                        bool require_newer) {
  if (plan.native) {
    return false;
  }
  const std::filesystem::path path = root / "ACL" / file_name;
  std::error_code ec;
  if (!std::filesystem::is_regular_file(path, ec)) {
    return false;
  }
  std::ifstream input(path, std::ios::binary);
  if (!input.is_open()) {
    return false;
  }
  const nlohmann::json parsed = nlohmann::json::parse(input, nullptr, false);
  if (parsed.is_discarded() || !parsed.is_object()) {
    return false;
  }
  nlohmann::json section;
  if (parsed.contains("platforms") && parsed["platforms"].is_object() && parsed["platforms"].contains(plan.platform) &&
      parsed["platforms"][plan.platform].is_object()) {
    section = parsed["platforms"][plan.platform];
  } else if (parsed.contains(plan.platform) && parsed[plan.platform].is_object()) {
    section = parsed[plan.platform];
  } else {
    return false;
  }
  if (section.contains("runtimeId")) {
    if (!section["runtimeId"].is_string() || section["runtimeId"].get<std::string>() != plan.runtime.id) {
      return false;
    }
  }
  const std::string original_version = plan.runtime.version;
  const std::string original_sha = plan.runtime.packageSha256;
  RuntimePackage runtime = plan.runtime;
  bool has_url = false;
  bool has_sha = false;
  bool has_bytes = false;
  if (section.contains("version")) {
    if (!section["version"].is_string() || !valid_version_token(section["version"].get<std::string>())) {
      return false;
    }
    runtime.version = section["version"].get<std::string>();
  }
  if (section.contains("name")) {
    if (!valid_text(section["name"], 128)) {
      return false;
    }
    runtime.name = section["name"].get<std::string>();
  }
  if (section.contains("displayName")) {
    if (!valid_text(section["displayName"], 160)) {
      return false;
    }
    runtime.displayName = section["displayName"].get<std::string>();
  }
  if (section.contains("modeLabel")) {
    if (!valid_text(section["modeLabel"], 128)) {
      return false;
    }
    runtime.modeLabel = section["modeLabel"].get<std::string>();
  }
  if (section.contains("source")) {
    if (!section["source"].is_string() || !valid_download_url(section["source"].get<std::string>())) {
      return false;
    }
    runtime.source = section["source"].get<std::string>();
  }
  if (section.contains("license")) {
    if (!valid_text(section["license"], 128)) {
      return false;
    }
    runtime.license = section["license"].get<std::string>();
  }
  if (section.contains("licenseUrl")) {
    if (!section["licenseUrl"].is_string() || !valid_download_url(section["licenseUrl"].get<std::string>())) {
      return false;
    }
    runtime.licenseUrl = section["licenseUrl"].get<std::string>();
  }
  if (section.contains("summary")) {
    if (!valid_text(section["summary"], 512)) {
      return false;
    }
    runtime.summary = section["summary"].get<std::string>();
  }
  if (section.contains("notes")) {
    if (!valid_text(section["notes"], 512)) {
      return false;
    }
    runtime.notes = section["notes"].get<std::string>();
  }
  if (section.contains("packageUrl")) {
    if (!section["packageUrl"].is_string() || !valid_download_url(section["packageUrl"].get<std::string>())) {
      return false;
    }
    runtime.packageUrl = section["packageUrl"].get<std::string>();
    has_url = true;
  }
  if (section.contains("packageSha256")) {
    if (!section["packageSha256"].is_string() || !valid_sha256(section["packageSha256"].get<std::string>())) {
      return false;
    }
    runtime.packageSha256 = section["packageSha256"].get<std::string>();
    has_sha = true;
  }
  if (section.contains("packageBytes")) {
    if (!section["packageBytes"].is_number_unsigned() && !section["packageBytes"].is_number_integer()) {
      return false;
    }
    const std::int64_t bytes = section["packageBytes"].get<std::int64_t>();
    if (bytes <= 0) {
      return false;
    }
    runtime.packageBytes = static_cast<std::uint64_t>(bytes);
    has_bytes = true;
  }
  if (section.contains("installedBytes")) {
    if (!section["installedBytes"].is_number_integer() || section["installedBytes"].get<std::int64_t>() < 0) {
      return false;
    }
    runtime.installedBytes = static_cast<std::uint64_t>(section["installedBytes"].get<std::int64_t>());
  }
  if (section.contains("archiveType")) {
    if (!section["archiveType"].is_string() || !valid_archive_type(section["archiveType"].get<std::string>())) {
      return false;
    }
    runtime.archiveType = section["archiveType"].get<std::string>();
  }
  if (section.contains("archiveFileName")) {
    if (!section["archiveFileName"].is_string() || !safe_file_name(section["archiveFileName"].get<std::string>())) {
      return false;
    }
    runtime.archiveFileName = section["archiveFileName"].get<std::string>();
  }
  if (section.contains("entryRelPath")) {
    if (!section["entryRelPath"].is_string() || !safe_entry_path(section["entryRelPath"].get<std::string>())) {
      return false;
    }
    runtime.entryRelPath = section["entryRelPath"].get<std::string>();
  }
  std::vector<std::string> launch_args = plan.launchArgs;
  if (section.contains("launchArgs")) {
    if (!valid_launch_args(section["launchArgs"])) {
      return false;
    }
    launch_args.clear();
    for (const auto& item : section["launchArgs"]) {
      launch_args.push_back(item.get<std::string>());
    }
  }
  if (!valid_archive_type(runtime.archiveType) || runtime.archiveType == "none") {
    return false;
  }
  if (!has_url || !has_sha || !has_bytes || !valid_download_url(runtime.packageUrl) ||
      !valid_sha256(runtime.packageSha256) || runtime.packageBytes == 0 || !safe_file_name(runtime.archiveFileName) ||
      !safe_entry_path(runtime.entryRelPath)) {
    return false;
  }
  if (require_newer) {
    const bool newer_version = version_is_newer(runtime.version, original_version);
    const bool repacked_same_version = runtime.version == original_version &&
                                       lowercase(runtime.packageSha256) != lowercase(original_sha);
    if (!newer_version && !repacked_same_version) {
      return false;
    }
  }
  if (runtime.version != original_version && safe_file_name(runtime.id) && valid_version_token(runtime.version)) {
    plan.installSubdir = plan.platform + "-" + plan.arch + "/" + runtime.id + "-" + runtime.version;
  }
  plan.runtime = std::move(runtime);
  plan.launchArgs = std::move(launch_args);
  return true;
}

struct ParsedVersion {
  bool valid = false;
  std::vector<std::uint64_t> core;
  std::vector<std::string> prerelease;
};

bool parse_numeric_identifier(const std::string& value, std::uint64_t& number) {
  if (value.empty() || value.size() > 18) {
    return false;
  }
  std::uint64_t result = 0;
  for (const char ch : value) {
    if (ch < '0' || ch > '9') {
      return false;
    }
    result = result * 10 + static_cast<std::uint64_t>(ch - '0');
  }
  number = result;
  return true;
}

ParsedVersion parse_version(const std::string& raw) {
  ParsedVersion result;
  std::string value = trim_copy(raw);
  if (!value.empty() && (value[0] == 'v' || value[0] == 'V')) {
    value.erase(value.begin());
  }
  const std::size_t plus = value.find('+');
  if (plus != std::string::npos) {
    value = value.substr(0, plus);
  }
  if (value.empty()) {
    return result;
  }
  std::string core_text = value;
  const std::size_t dash = value.find('-');
  if (dash != std::string::npos) {
    core_text = value.substr(0, dash);
    const std::string pre_text = value.substr(dash + 1);
    if (pre_text.empty()) {
      return result;
    }
    std::size_t start = 0;
    while (start <= pre_text.size()) {
      const std::size_t dot = pre_text.find('.', start);
      const std::string token = dot == std::string::npos ? pre_text.substr(start) : pre_text.substr(start, dot - start);
      if (token.empty() || token.size() > 32) {
        return result;
      }
      for (const char ch : token) {
        const unsigned char byte = static_cast<unsigned char>(ch);
        if (std::isalnum(byte) == 0 && ch != '-') {
          return result;
        }
      }
      result.prerelease.push_back(token);
      if (dot == std::string::npos) {
        break;
      }
      start = dot + 1;
    }
  }
  std::size_t start = 0;
  while (start <= core_text.size()) {
    const std::size_t dot = core_text.find('.', start);
    const std::string token = dot == std::string::npos ? core_text.substr(start) : core_text.substr(start, dot - start);
    std::uint64_t number = 0;
    if (!parse_numeric_identifier(token, number)) {
      return result;
    }
    result.core.push_back(number);
    if (dot == std::string::npos) {
      break;
    }
    start = dot + 1;
  }
  if (result.core.empty() || result.core.size() > 4) {
    return result;
  }
  result.valid = true;
  return result;
}

int compare_prerelease(const std::vector<std::string>& left, const std::vector<std::string>& right) {
  const std::size_t count = std::min(left.size(), right.size());
  for (std::size_t index = 0; index < count; ++index) {
    std::uint64_t left_number = 0;
    std::uint64_t right_number = 0;
    const bool left_numeric = parse_numeric_identifier(left[index], left_number);
    const bool right_numeric = parse_numeric_identifier(right[index], right_number);
    if (left_numeric && right_numeric) {
      if (left_number != right_number) {
        return left_number < right_number ? -1 : 1;
      }
    } else if (left_numeric != right_numeric) {
      return left_numeric ? -1 : 1;
    } else if (left[index] != right[index]) {
      return left[index] < right[index] ? -1 : 1;
    }
  }
  if (left.size() == right.size()) {
    return 0;
  }
  return left.size() < right.size() ? -1 : 1;
}

}

std::string format_bytes(std::uint64_t bytes) {
  char buffer[64] = {};
  if (bytes >= 1024ULL * 1024ULL * 1024ULL) {
    std::snprintf(buffer, sizeof(buffer), "%.2f GB", static_cast<double>(bytes) / (1024.0 * 1024.0 * 1024.0));
  } else if (bytes >= 1024ULL * 1024ULL) {
    std::snprintf(buffer, sizeof(buffer), "%.1f MB", static_cast<double>(bytes) / (1024.0 * 1024.0));
  } else if (bytes >= 1024ULL) {
    std::snprintf(buffer, sizeof(buffer), "%.1f KB", static_cast<double>(bytes) / 1024.0);
  } else {
    std::snprintf(buffer, sizeof(buffer), "%llu B", static_cast<unsigned long long>(bytes));
  }
  return buffer;
}

bool valid_sha256(const std::string& value) {
  if (value.size() != 64) {
    return false;
  }
  for (const char ch : value) {
    const bool hex = (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f') || (ch >= 'A' && ch <= 'F');
    if (!hex) {
      return false;
    }
  }
  return true;
}

bool safe_file_name(const std::string& value) {
  if (value.empty() || value.size() > 160 || value == "." || value == "..") {
    return false;
  }
  if (value.find('/') != std::string::npos || value.find('\\') != std::string::npos) {
    return false;
  }
  for (const unsigned char ch : value) {
    if (ch < 0x20 || ch == 0x7F) {
      return false;
    }
  }
  return true;
}

bool valid_version_token(const std::string& value) {
  if (value.empty() || value.size() > 64) {
    return false;
  }
  const unsigned char first = static_cast<unsigned char>(value[0]);
  if (std::isalnum(first) == 0) {
    return false;
  }
  for (const unsigned char ch : value) {
    if (std::isalnum(ch) == 0 && ch != '.' && ch != '_' && ch != '-' && ch != '+') {
      return false;
    }
  }
  return true;
}

std::string normalize_release_version(const std::string& tag) {
  std::string value = trim_copy(tag);
  if (!value.empty() && (value[0] == 'v' || value[0] == 'V')) {
    value.erase(value.begin());
  }
  return valid_version_token(value) ? value : std::string();
}

bool version_is_newer(const std::string& candidate, const std::string& current) {
  const ParsedVersion left = parse_version(candidate);
  const ParsedVersion right = parse_version(current);
  if (!left.valid || !right.valid) {
    return false;
  }
  const std::size_t count = std::max(left.core.size(), right.core.size());
  for (std::size_t index = 0; index < count; ++index) {
    const std::uint64_t left_value = index < left.core.size() ? left.core[index] : 0;
    const std::uint64_t right_value = index < right.core.size() ? right.core[index] : 0;
    if (left_value != right_value) {
      return left_value > right_value;
    }
  }
  if (left.prerelease.empty() && right.prerelease.empty()) {
    return false;
  }
  if (left.prerelease.empty()) {
    return true;
  }
  if (right.prerelease.empty()) {
    return false;
  }
  return compare_prerelease(left.prerelease, right.prerelease) > 0;
}

std::vector<std::string> parse_release_feed_tags(const std::string& atom_xml) {
  std::vector<std::string> tags;
  const std::string marker = "<id>tag:github.com,2008:Repository/";
  std::size_t position = 0;
  while ((position = atom_xml.find(marker, position)) != std::string::npos) {
    const std::size_t repository_start = position + marker.size();
    const std::size_t slash = atom_xml.find('/', repository_start);
    if (slash == std::string::npos) {
      break;
    }
    const std::size_t close = atom_xml.find("</id>", slash);
    if (close == std::string::npos) {
      break;
    }
    const std::string tag = trim_copy(atom_xml.substr(slash + 1, close - slash - 1));
    const std::string normalized = normalize_release_version(tag);
    const ParsedVersion parsed_version = parse_version(normalized);
    if (!normalized.empty() && parsed_version.valid &&
        std::find(tags.begin(), tags.end(), tag) == tags.end() && tags.size() < 20) {
      tags.push_back(tag);
    }
    position = close + 5;
  }
  std::stable_sort(tags.begin(), tags.end(), [](const std::string& left, const std::string& right) {
    return version_is_newer(normalize_release_version(left), normalize_release_version(right));
  });
  return tags;
}

std::vector<ReleaseAsset> parse_release_assets(const std::string& html, const std::string& repo_url,
                                                const std::string& tag) {
  std::vector<ReleaseAsset> assets;
  const std::string base = normalize_repo_url(repo_url);
  if (!starts_with(base, "https://github.com/")) {
    return assets;
  }
  const std::string repo_path = base.substr(std::string("https://github.com").size());
  const std::string prefix = "/releases/download/" + tag + "/";
  const std::string expected = repo_path + prefix;
  const std::string anchor_marker = "<a href=\"";
  std::size_t position = 0;
  while ((position = html.find(anchor_marker, position)) != std::string::npos) {
    const std::size_t href_start = position + anchor_marker.size();
    const std::size_t href_end = html.find('"', href_start);
    if (href_end == std::string::npos) {
      break;
    }
    const std::string href = html.substr(href_start, href_end - href_start);
    if (starts_with(href, expected)) {
      std::string name = href.substr(expected.size());
      const std::size_t query = name.find_first_of("?#");
      if (query != std::string::npos) {
        name = name.substr(0, query);
      }
      if (safe_file_name(name)) {
        const std::size_t next_anchor = html.find("href=\"" + expected, href_end);
        const std::size_t search_end = next_anchor == std::string::npos ? html.size() : next_anchor;
        const std::size_t digest_position = html.find("sha256:", href_end);
        if (digest_position != std::string::npos && digest_position < search_end &&
            digest_position - href_end < 4000) {
          const std::size_t hex_start = digest_position + 7;
          if (hex_start + 64 <= html.size()) {
            const std::string digest = html.substr(hex_start, 64);
            if (valid_sha256(digest)) {
              const bool duplicate = std::any_of(assets.begin(), assets.end(), [&](const ReleaseAsset& item) {
                return item.name == name;
              });
              if (!duplicate) {
                assets.push_back({name, "https://github.com" + href, digest});
              }
            }
          }
        }
      }
    }
    position = href_end + 1;
  }
  return assets;
}

std::optional<ReleaseAsset> select_runtime_asset(const std::string& platform,
                                                 const std::vector<ReleaseAsset>& assets) {
  for (const auto& asset : assets) {
    const std::string lower = lowercase(asset.name);
    if (platform == "linux") {
      if (ends_with(lower, ".appimage") && (lower.find("x86_64") != std::string::npos ||
                                            lower.find("x86-64") != std::string::npos ||
                                            lower.find("amd64") != std::string::npos)) {
        return asset;
      }
    } else if (platform == "macos") {
      if (ends_with(lower, ".dmg") && lower.find("macos") != std::string::npos &&
          lower.find("arm64") != std::string::npos) {
        return asset;
      }
    }
  }
  return std::nullopt;
}

PlatformPlan detect_current_plan(const std::filesystem::path& root) {
  PlatformPlan plan;
#if defined(_WIN32)
  plan = build_windows_plan(detect_windows_environment(root));
#elif defined(__APPLE__)
  plan = build_macos_plan(detect_macos_environment(root));
#else
  plan = build_linux_plan(detect_linux_environment(root));
#endif
  apply_runtime_catalog_override(root, plan);
  std::error_code ec;
  if (!std::filesystem::exists(root / "ACL" / "runtime-catalog.json", ec)) {
    apply_runtime_latest_override(root, plan);
  }
  return plan;
}

void apply_runtime_catalog_override(const std::filesystem::path& root, PlatformPlan& plan) {
  apply_catalog_file(root, "runtime-catalog.json", plan, false);
}

void apply_runtime_latest_override(const std::filesystem::path& root, PlatformPlan& plan) {
  apply_catalog_file(root, "runtime-latest.json", plan, true);
}

}