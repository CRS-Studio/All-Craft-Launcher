#ifndef ACL_BEDROCK_PLAN_HPP
#define ACL_BEDROCK_PLAN_HPP

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace acl::bedrock {

struct HostEnvironment {
  std::string arch;
  std::string osVersion;
  bool hasVulkan = false;
  bool hasRosetta = false;
  std::uint64_t freeDiskBytes = 0;
};

struct Requirement {
  std::string id;
  std::string label;
  std::string detail;
  bool satisfied = false;
  bool required = true;
};

struct RuntimePackage {
  std::string id;
  std::string name;
  std::string displayName;
  std::string modeLabel;
  std::string version;
  std::string source;
  std::string license;
  std::string licenseUrl;
  std::string packageUrl;
  std::string packageSha256;
  std::uint64_t packageBytes = 0;
  std::uint64_t installedBytes = 0;
  std::uint64_t diskRequirementBytes = 0;
  std::string archiveType;
  std::string archiveFileName;
  std::string entryRelPath;
  std::string summary;
  std::string notes;
};

struct PlatformPlan {
  std::string platform;
  std::string arch;
  bool native = false;
  std::string mode;
  RuntimePackage runtime;
  std::vector<Requirement> requirements;
  std::string notice;
  std::string installSubdir;
  std::string wrapperFileName;
  std::vector<std::string> launchArgs;
  std::string dataDirName;

  bool compatible() const {
    for (const Requirement& requirement : requirements) {
      if (requirement.required && !requirement.satisfied) {
        return false;
      }
    }
    return true;
  }
};

HostEnvironment detect_windows_environment(const std::filesystem::path& root);
HostEnvironment detect_linux_environment(const std::filesystem::path& root);
HostEnvironment detect_macos_environment(const std::filesystem::path& root);

PlatformPlan build_windows_plan(const HostEnvironment& environment);
PlatformPlan build_linux_plan(const HostEnvironment& environment);
PlatformPlan build_macos_plan(const HostEnvironment& environment);

PlatformPlan detect_current_plan(const std::filesystem::path& root);
void apply_runtime_catalog_override(const std::filesystem::path& root, PlatformPlan& plan);
void apply_runtime_latest_override(const std::filesystem::path& root, PlatformPlan& plan);

struct ReleaseAsset {
  std::string name;
  std::string url;
  std::string sha256;
};

std::vector<std::string> parse_release_feed_tags(const std::string& atom_xml);
std::vector<ReleaseAsset> parse_release_assets(const std::string& html, const std::string& repo_url,
                                                const std::string& tag);
std::optional<ReleaseAsset> select_runtime_asset(const std::string& platform, const std::vector<ReleaseAsset>& assets);
std::string normalize_release_version(const std::string& tag);
bool version_is_newer(const std::string& candidate, const std::string& current);
bool valid_version_token(const std::string& value);

std::string format_bytes(std::uint64_t bytes);
bool valid_sha256(const std::string& value);
bool safe_file_name(const std::string& value);

}

#endif