#ifdef _WIN32
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#endif

#include <acl_api.h>

#include "bedrock_plan.hpp"
#include "platform_info.hpp"

#include <nlohmann/json.hpp>
#include "zip_icon.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iomanip>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <numeric>
#include <random>
#include <regex>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#ifndef _WIN32
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/resource.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#if defined(__linux__)
#include <dirent.h>
#endif
#else
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <iphlpapi.h>
#include <objbase.h>
#include <unknwn.h>
#include <winioctl.h>
#include <tlhelp32.h>
#endif

#ifndef ACL_CORE_VERSION
#define ACL_CORE_VERSION "0.1.0"
#endif

struct PendingAuthorization {
  std::string verifier;
  std::string state;
  std::string redirectUri;
  std::string clientId;
  long long expiresAt = 0;
};

struct JavaLaunchState {
  std::mutex mutex;
  long long pid = -1;
  std::string version;
  bool exited = false;
  int exitCode = 0;
};

struct AclCore {
  std::string root;
  std::string java_dir_override;
  std::string bedrock_dir_override;
  std::string runtime_dir_override;
  std::mutex mutex;
  AclEventSink sink = nullptr;
  void* sink_user_data = nullptr;
  std::atomic<std::uint64_t> sequence{0};
  std::optional<PendingAuthorization> pendingAuthorization;
  std::string activeJavaVersion;
  std::string activeJavaMcVersion;
  std::string activeJavaLoader;
  std::string activeJavaLoaderVersion;
  int activeJavaModCount = 0;
  long long activeJavaPid = -1;
  long long activeJavaStartedAt = 0;
  std::string activeJavaAccountId;
  std::shared_ptr<struct JavaLaunchState> activeJavaLaunch;
};

std::atomic<bool> g_java_install_busy{false};
std::atomic<bool> g_java_install_cancel{false};
std::atomic<bool> g_bedrock_install_busy{false};
std::atomic<bool> g_bedrock_install_cancel{false};
std::atomic<bool> g_resource_install_busy{false};
std::atomic<bool> g_resource_install_cancel{false};
std::atomic<bool> g_download_task_busy{false};

struct GlobalDownloadTaskGuard {
  ~GlobalDownloadTaskGuard() { g_download_task_busy.store(false); }
};

bool begin_global_download_task() { return !g_download_task_busy.exchange(true); }

extern "C" std::string sha256_file_hex(const std::filesystem::path& path, bool& ok);

bool server_verify_sha256(const std::filesystem::path& file, const std::string& expected) {
  if (expected.empty()) return true;
  bool ok = false;
  std::string actual = sha256_file_hex(file, ok);
  std::string wanted = expected;
  for (char& c : actual) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  for (char& c : wanted) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return ok && actual == wanted;
}

namespace {

constexpr int32_t kOk = 0;
constexpr int32_t kInvalidArgument = 1001;
constexpr int32_t kInvalidJson = 1002;
constexpr int32_t kNotInitialized = 1003;
constexpr int32_t kInternalError = 1004;
constexpr int32_t kNotImplemented = 1005;
constexpr int32_t kConfigWriteFailed = 2001;
constexpr int32_t kDirCreateFailed = 2002;
constexpr int32_t kConfigInvalid = 2003;
constexpr int32_t kVersionNotFound = 3001;
constexpr int32_t kVersionNotSelected = 3002;
constexpr int32_t kSkinNotFound = 3003;
constexpr int32_t kMicrosoftAccountRequired = 4001;
constexpr int32_t kJavaNotFound = 5001;
constexpr int32_t kVersionMetadataInvalid = 5002;
constexpr int32_t kLaunchFailed = 5003;
constexpr int32_t kBedrockNotInstalled = 5004;
constexpr int32_t kCompatibilityLayerRequired = 5005;
constexpr int32_t kCompatibilityUnsupported = 5006;
constexpr int32_t kCompatibilityInstallFailed = 5007;
constexpr int32_t kCompatibilitySetupRequired = 5008;
constexpr int32_t kFilesIncomplete = 5011;
constexpr int32_t kInstallBusy = 5012;
constexpr int32_t kNetworkError = 6001;
constexpr int32_t kOAuthNotConfigured = 4002;
constexpr int32_t kMicrosoftAuthFailed = 4003;
constexpr int32_t kMicrosoftProfileMissing = 4004;
constexpr int32_t kDownloadFailed = 6002;
constexpr int32_t kHashMismatch = 6003;
constexpr int32_t kCancelledError = 6004;
constexpr int32_t kRoomNotFound = 8001;
constexpr int32_t kFriendNotFound = 8002;
constexpr int32_t kLanScanFailed = 8004;
constexpr int32_t kServerNotAvailable = 9001;
constexpr int32_t kServerPrepareFailed = 9002;
constexpr int32_t kEulaNotAccepted = 9003;
constexpr int32_t kServerAlreadyRunning = 9004;
constexpr int32_t kServerNotRunning = 9005;
constexpr int32_t kWorldNotFound = 9006;
constexpr int32_t kWorldBackupFailed = 9007;
constexpr int32_t kWorldRestoreFailed = 9008;
constexpr int32_t kServerStartFailed = 9006;
constexpr int32_t kServerBackupFailed = 9007;
constexpr int32_t kPortUnavailable = 9008;
constexpr int32_t kServerLoaderUnsupported = 9009;
constexpr int32_t kServerStopFailed = 9010;
constexpr int32_t kFriendNotLoggedIn = 8100;
constexpr int32_t kFriendAccountNotFound = 8101;
constexpr int32_t kFriendAuthFailed = 8102;
constexpr int32_t kFriendAlreadyAdded = 8103;
constexpr int32_t kFriendSelf = 8104;
constexpr int32_t kFriendRequestNotFound = 8105;
constexpr int32_t kFriendInviteNotFound = 8106;
constexpr int32_t kFriendGameNotRunning = 8107;
constexpr int32_t kFriendRoomRequired = 8108;
constexpr int32_t kFriendStorageFailed = 8109;
constexpr int32_t kFriendRequestExists = 8110;
constexpr int32_t kFriendJoinRequestNotFound = 8112;
constexpr int32_t kCloudUnavailable = 8120;
constexpr int32_t kCloudRejected = 8121;
constexpr int32_t kCloudRateLimited = 8122;
constexpr const char* kDefaultOAuthClientId = "ff17b208-0c8f-4003-9070-5a2e102caf62";
constexpr const char* kRetiredLegacyOAuthClientId = "00000000402b5328";

namespace fs = std::filesystem;

struct AppConfig {
  std::string edition = "java";
  std::string startupEdition = "last";
  std::string lastEdition = "java";
  std::string skinId = "steve";
  std::string offlineUsername = "Player";
  std::string capeId;
  std::string bedrockCapeId;
  std::string selectedJavaVersion;
  std::string selectedBedrockVersion;
  int memoryMb = 2048;
  bool memoryAuto = true;
  std::string javaPath;
  std::string javaDir;
  std::string bedrockDir;
  std::string runtimeDir;
  std::string jvmArgs;
  std::string gameArgs;
  bool autoDownloadJava = true;
  bool disableJavaLaunchWrapper = false;
  bool disableLwjglUnsafeAgent = false;
  bool useHighPerformanceGpu = true;
  std::string gameLanguage = "zh_cn";
  bool versionIsolation = true;
  std::string versionIsolationMode = "all";
  std::string processPriority = "normal";
  int downloadSpeedLimitKbps = 0;
  bool showSnapshots = false;
  bool minimizeOnLaunch = false;
  bool minimizeOnClose = true;
  std::string windowMode = "default";
  int windowWidth = 854;
  int windowHeight = 480;
  bool verifyBeforeLaunch = false;
  bool showAprilFools = true;
  bool showLegacyVersions = true;
  bool autoSelectAfterInstall = true;
  int downloadConcurrency = 64;
  int downloadConcurrencyRevision = 2;
  std::string downloadSource = "auto";
  bool animationsEnabled = true;
  bool transparencyEnabled = true;
  std::string updateChannel = "stable";
  bool autoCheckUpdates = true;
  int backupRetention = 5;
  int offlineLaunchCount = 0;
  bool offlineLaunchPromptMuted = false;
  std::string oauthClientId = kDefaultOAuthClientId;
  std::string theme = "white";
  std::string backgroundImage;
  std::string iconTheme = "fluent";
};

bool apply_game_language(const fs::path& game_dir, const std::string& language);

struct CapeInfo {
  std::string id;
  std::string alias;
  std::string url;
  bool active = false;
};

struct AccountData {
  bool linked = false;
  std::string id;
  std::string name;
  std::string accessToken;
  std::string refreshToken;
  long long expiresAt = 0;
  std::string skinUrl;
  std::string skinVariant = "CLASSIC";
  std::string xuid;
  bool bedrockOwned = true;
  std::vector<CapeInfo> capes;
};

struct SkinInfo {
  std::string id;
  std::string name;
  std::string model;
  bool official = true;
  std::string source = "offline";
  std::string sourceLabel;
  std::string sourceUrl;
  std::string author;
  std::string remoteId;
  SkinInfo(std::string id_value, std::string name_value, std::string model_value, bool official_value = true,
           std::string source_value = "offline", std::string source_label_value = "",
           std::string source_url_value = "", std::string author_value = "", std::string remote_id_value = "")
      : id(std::move(id_value)),
        name(std::move(name_value)),
        model(std::move(model_value)),
        official(official_value),
        source(std::move(source_value)),
        sourceLabel(std::move(source_label_value)),
        sourceUrl(std::move(source_url_value)),
        author(std::move(author_value)),
        remoteId(std::move(remote_id_value)) {}
};

struct CustomSkin {
  std::string id;
  std::string name;
  std::string model;
  std::string source = "offline";
  std::string sourceLabel;
  std::string sourceUrl;
  std::string author;
  std::string remoteId;
  CustomSkin(std::string id_value, std::string name_value, std::string model_value)
      : id(std::move(id_value)), name(std::move(name_value)), model(std::move(model_value)) {}
};

SkinInfo custom_skin_info(const CustomSkin& skin) {
  SkinInfo info(skin.id, skin.name, skin.model, false, skin.source.empty() ? "offline" : skin.source,
                skin.sourceLabel, skin.sourceUrl, skin.author, skin.remoteId);
  return info;
}

const std::array<SkinInfo, 9> kSkins = {{
    {"steve", "史蒂夫", "wide"},
    {"alex", "艾莉克斯", "slim"},
    {"ari", "阿里", "wide"},
    {"kai", "凯", "wide"},
    {"noor", "努尔", "slim"},
    {"sunny", "桑尼", "wide"},
    {"zuri", "祖里", "wide"},
    {"efe", "埃菲", "slim"},
    {"makena", "马肯娜", "slim"},
}};

const std::vector<std::pair<std::string, std::string>> kDirectorySpec = {
    {"acl", "ACL"},
    {"aclCache", "ACL/cache"},
    {"aclLogs", "ACL/logs"},
    {"runtimeHome", "ACL/runtimes"},
    {"javaHome", ".minecraft-Java"},
    {"javaVersions", ".minecraft-Java/versions"},
    {"javaServers", ".minecraft-Java/servers"},
    {"javaLibraries", ".minecraft-Java/libraries"},
    {"javaAssets", ".minecraft-Java/assets"},
    {"bedrockHome", ".minecraft-Bedrock"},
    {"bedrockVersions", ".minecraft-Bedrock/versions"},
    {"bedrockData", ".minecraft-Bedrock/com.mojang"},
    {"bedrockWorlds", ".minecraft-Bedrock/com.mojang/minecraftWorlds"},
    {"bedrockBehaviorPacks", ".minecraft-Bedrock/com.mojang/behavior_packs"},
    {"bedrockResourcePacks", ".minecraft-Bedrock/com.mojang/resource_packs"},
    {"bedrockSkinPacks", ".minecraft-Bedrock/com.mojang/skin_packs"},
    {"bedrockLogs", ".minecraft-Bedrock/logs"},
};

AclResult make_result(int32_t code, std::string payload) {
  char* buffer = static_cast<char*>(std::malloc(payload.size() + 1));
  if (buffer == nullptr) {
    return {kInternalError, nullptr};
  }
  std::memcpy(buffer, payload.c_str(), payload.size() + 1);
  return {code, buffer};
}

std::string clean_utf8_text(std::string_view input, std::size_t max_bytes = static_cast<std::size_t>(-1)) {
  std::string out;
  out.reserve(std::min(input.size(), max_bytes));
  for (std::size_t index = 0; index < input.size();) {
    const unsigned char first = static_cast<unsigned char>(input[index]);
    std::size_t length = 1;
    if (first < 0x80) {
      length = 1;
    } else if ((first & 0xE0) == 0xC0) {
      length = 2;
    } else if ((first & 0xF0) == 0xE0) {
      length = 3;
    } else if ((first & 0xF8) == 0xF0) {
      length = 4;
    } else {
      ++index;
      continue;
    }
    if (index + length > input.size()) {
      break;
    }
    bool valid = true;
    if (length == 2 && first < 0xC2) {
      valid = false;
    } else if (length == 3) {
      const unsigned char second = static_cast<unsigned char>(input[index + 1]);
      if ((first == 0xE0 && second < 0xA0) || (first == 0xED && second >= 0xA0)) {
        valid = false;
      }
    } else if (length == 4) {
      const unsigned char second = static_cast<unsigned char>(input[index + 1]);
      if (first > 0xF4 || (first == 0xF0 && second < 0x90) || (first == 0xF4 && second >= 0x90)) {
        valid = false;
      }
    }
    for (std::size_t offset = 1; valid && offset < length; ++offset) {
      if ((static_cast<unsigned char>(input[index + offset]) & 0xC0) != 0x80) {
        valid = false;
      }
    }
    if (!valid) {
      ++index;
      continue;
    }
    if (out.size() + length > max_bytes) {
      break;
    }
    out.append(input.data() + index, length);
    index += length;
  }
  return out;
}

AclResult success(nlohmann::json data) {
  nlohmann::json envelope = {
      {"apiVersion", 1},
      {"ok", true},
      {"data", std::move(data)},
      {"error", nullptr},
  };
  return make_result(kOk, envelope.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace));
}

AclResult failure(int32_t code, std::string_view error_code, std::string_view message) {
  nlohmann::json envelope = {
      {"apiVersion", 1},
      {"ok", false},
      {"data", nullptr},
      {"error", {{"code", error_code}, {"message", message}}},
  };
  return make_result(code, envelope.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace));
}

bool parse_object(const char* request_json, nlohmann::json& output, AclResult& error) {
  if (request_json == nullptr) {
    error = failure(kInvalidJson, "INVALID_JSON", "request must be a JSON object");
    return false;
  }
  nlohmann::json parsed = nlohmann::json::parse(request_json, nullptr, false);
  if (parsed.is_discarded()) {
    error = failure(kInvalidJson, "INVALID_JSON", "request is not valid JSON");
    return false;
  }
  if (!parsed.is_object()) {
    error = failure(kInvalidArgument, "INVALID_ARGUMENT", "request must be a JSON object");
    return false;
  }
  output = std::move(parsed);
  return true;
}

bool reject_unknown_keys(const nlohmann::json& request, std::initializer_list<std::string_view> allowed, AclResult& error) {
  for (auto it = request.begin(); it != request.end(); ++it) {
    bool known = false;
    for (std::string_view key : allowed) {
      if (it.key() == key) {
        known = true;
        break;
      }
    }
    if (!known) {
      error = failure(kInvalidArgument, "INVALID_ARGUMENT", "unknown request field: " + it.key());
      return false;
    }
  }
  return true;
}

std::string path_utf8(const fs::path& path) {
#ifdef _WIN32
  const auto value = path.u8string();
  return std::string(value.begin(), value.end());
#else
  return path.string();
#endif
}

std::string path_generic_utf8(const fs::path& path) {
#ifdef _WIN32
  const auto value = path.generic_u8string();
  return std::string(value.begin(), value.end());
#else
  return path.generic_string();
#endif
}

fs::path path_from_utf8(const std::string& value) {
#ifdef _WIN32
  return fs::path(std::u8string(value.begin(), value.end()));
#else
  return fs::path(value);
#endif
}

std::string default_root() {
  std::error_code ec;
  fs::path current = fs::current_path(ec);
  if (ec) {
    return ".";
  }
  return path_utf8(current);
}

void emit_event(AclCore* core, std::string_view type, nlohmann::json payload) {
  AclEventSink sink = nullptr;
  void* user_data = nullptr;
  {
    std::lock_guard<std::mutex> lock(core->mutex);
    sink = core->sink;
    user_data = core->sink_user_data;
  }
  if (sink == nullptr) {
    return;
  }
  const std::uint64_t sequence = core->sequence.fetch_add(1, std::memory_order_relaxed) + 1;
  nlohmann::json event = {
      {"seq", sequence},
      {"type", type},
      {"payload", std::move(payload)},
  };
  const std::string serialized = event.dump();
  sink(user_data, serialized.c_str());
}

fs::path root_path(const AclCore* core) {
#ifdef _WIN32
  const std::string& value = core->root;
  return fs::path(std::u8string(value.begin(), value.end()));
#else
  return fs::path(core->root);
#endif
}

fs::path acl_dir(const AclCore* core) {
  return root_path(core) / "ACL";
}

fs::path config_file(const AclCore* core) {
  return acl_dir(core) / "config.json";
}

fs::path java_dir(const AclCore* core) {
  if (!core->java_dir_override.empty()) {
    return path_from_utf8(core->java_dir_override);
  }
  return root_path(core) / ".minecraft-Java";
}

bool valid_version_directory_name(const std::string& value) {
  if (value.empty() || value.size() > 160 || value == "." || value == "..") {
    return false;
  }
  for (const char ch : value) {
    if (ch == '/' || ch == '\\' || ch == '\0' || ch == ':' || ch == '*' || ch == '?' || ch == '"' || ch == '<' ||
        ch == '>' || ch == '|') {
      return false;
    }
  }
  return true;
}

std::string lowercase_ascii(std::string value);

bool valid_version_isolation_mode(const std::string& mode) {
  return mode == "off" || mode == "moddable" || mode == "non_release" || mode == "moddable_non_release" || mode == "all";
}

bool read_java_version_metadata_file(const fs::path& dir, nlohmann::json& metadata, fs::path* metadata_path_out = nullptr) {
  std::error_code ec;
  std::vector<fs::path> candidates;
  for (const auto& child : fs::directory_iterator(dir, ec)) {
    if (ec) {
      break;
    }
    if (child.is_regular_file(ec) && child.path().extension() == ".json") {
      candidates.push_back(child.path());
    }
  }
  std::sort(candidates.begin(), candidates.end(), [](const fs::path& left, const fs::path& right) {
    return path_utf8(left.filename()) < path_utf8(right.filename());
  });
  for (const auto& candidate : candidates) {
    std::ifstream input(candidate, std::ios::binary);
    if (!input) {
      continue;
    }
    nlohmann::json parsed = nlohmann::json::parse(input, nullptr, false);
    if (parsed.is_discarded() || !parsed.is_object()) {
      continue;
    }
    const bool has_id = parsed.contains("id") && parsed["id"].is_string() && !parsed["id"].get<std::string>().empty();
    const bool has_main = parsed.contains("mainClass") && parsed["mainClass"].is_string() && !parsed["mainClass"].get<std::string>().empty();
    const bool has_inherit = parsed.contains("inheritsFrom") && parsed["inheritsFrom"].is_string();
    if (!has_id && !has_main && !has_inherit) {
      continue;
    }
    metadata = std::move(parsed);
    if (metadata_path_out != nullptr) {
      *metadata_path_out = candidate;
    }
    return true;
  }
  return false;
}

fs::path java_version_dir_by_id(const AclCore* core, const std::string& id, nlohmann::json* metadata_out = nullptr,
                                fs::path* metadata_path_out = nullptr) {
  const fs::path fallback = java_dir(core) / "versions" / path_from_utf8(id);
  if (!valid_version_directory_name(id)) {
    return fallback;
  }
  const fs::path versions_dir = java_dir(core) / "versions";
  std::error_code ec;
  std::vector<fs::path> dirs;
  for (const auto& entry : fs::directory_iterator(versions_dir, ec)) {
    if (ec) {
      break;
    }
    if (!entry.is_directory(ec)) {
      continue;
    }
    const std::string folder = path_utf8(entry.path().filename());
    if (folder.empty() || folder[0] == '.') {
      continue;
    }
    dirs.push_back(entry.path());
  }
  std::sort(dirs.begin(), dirs.end(), [](const fs::path& left, const fs::path& right) {
    return path_utf8(left.filename()) < path_utf8(right.filename());
  });
  const fs::path direct = versions_dir / path_from_utf8(id);
  if (fs::is_directory(direct, ec)) {
    nlohmann::json metadata;
    fs::path metadata_path;
    if (read_java_version_metadata_file(direct, metadata, &metadata_path) &&
        metadata.value("id", "") == id) {
      if (metadata_out != nullptr) {
        *metadata_out = std::move(metadata);
      }
      if (metadata_path_out != nullptr) {
        *metadata_path_out = metadata_path;
      }
      return direct;
    }
  }
  for (const auto& dir : dirs) {
    nlohmann::json metadata;
    fs::path metadata_path;
    if (!read_java_version_metadata_file(dir, metadata, &metadata_path)) {
      continue;
    }
    if (metadata.value("id", "") != id) {
      continue;
    }
    if (metadata_out != nullptr) {
      *metadata_out = std::move(metadata);
    }
    if (metadata_path_out != nullptr) {
      *metadata_path_out = metadata_path;
    }
    return dir;
  }
  return fallback;
}

bool version_should_isolate(const AclCore* core, const AppConfig& config, const std::string& version) {
  const std::string mode = valid_version_isolation_mode(config.versionIsolationMode) ? config.versionIsolationMode
                                                                                       : (config.versionIsolation ? "all" : "off");
  if (mode == "off" || !valid_version_directory_name(version)) {
    return false;
  }
  if (mode == "all") {
    return true;
  }
  const fs::path version_dir = java_version_dir_by_id(core, version);
  nlohmann::json metadata;
  if (!read_java_version_metadata_file(version_dir, metadata)) {
    return false;
  }
  bool moddable = false;
  bool non_release = false;
  if (!metadata.is_discarded() && metadata.is_object()) {
    const std::string loader = lowercase_ascii(metadata.value("aclLoader", ""));
    moddable = !loader.empty() && loader != "vanilla";
    const std::string type = lowercase_ascii(metadata.value("type", "release"));
    non_release = type != "release";
  }
  if (mode == "moddable") {
    return moddable;
  }
  if (mode == "non_release") {
    return non_release;
  }
  return moddable || non_release;
}

fs::path version_game_dir(const AclCore* core, const AppConfig& config, const std::string& version) {
  if (!version_should_isolate(core, config, version)) {
    return java_dir(core);
  }
  const fs::path resolved = java_version_dir_by_id(core, version);
  if (fs::is_directory(resolved)) {
    return resolved;
  }
  return java_dir(core) / "versions" / path_from_utf8(version);
}

fs::path current_version_game_dir(const AclCore* core, const AppConfig& config) {
  return version_game_dir(core, config, config.selectedJavaVersion);
}

fs::path world_backup_root(const AclCore* core, const AppConfig& config) {
  fs::path root = acl_dir(core) / "backups" / "worlds";
  if (version_should_isolate(core, config, config.selectedJavaVersion)) {
    root = acl_dir(core) / "backups" / "versions" / path_from_utf8(config.selectedJavaVersion) / "worlds";
  }
  return root;
}

fs::path bedrock_dir(const AclCore* core) {
  if (!core->bedrock_dir_override.empty()) {
    return path_from_utf8(core->bedrock_dir_override);
  }
  return root_path(core) / ".minecraft-Bedrock";
}

fs::path bedrock_runtime_root(const AclCore* core) {
  if (!core->runtime_dir_override.empty()) {
    return path_from_utf8(core->runtime_dir_override);
  }
  return acl_dir(core) / "runtimes";
}

void apply_path_overrides(AclCore* core, const AppConfig& config) {
  core->java_dir_override = config.javaDir;
  core->bedrock_dir_override = config.bedrockDir;
  core->runtime_dir_override = config.runtimeDir;
}

bool prepare_storage_directory(const fs::path& path, const std::string& label, std::string& error_message) {
  std::error_code ec;
  fs::create_directories(path, ec);
  if (ec || !fs::is_directory(path, ec)) {
    error_message = "无法创建" + label + "：" + path_utf8(path);
    return false;
  }
  const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
  const fs::path probe = path / (".acl-write-check-" + std::to_string(stamp));
  std::ofstream output(probe, std::ios::binary | std::ios::trunc);
  if (!output.is_open()) {
    error_message = "无法写入" + label + "：" + path_utf8(path);
    return false;
  }
  output.close();
  fs::remove(probe, ec);
  return true;
}

constexpr std::size_t kMaxBackgroundImageBytes = 2 * 1024 * 1024;

bool valid_theme(const std::string& theme) {
  return theme == "white" || theme == "red" || theme == "amber" || theme == "ink" || theme == "green" ||
         theme == "violet" || theme == "sky";
}

bool valid_icon_theme(const std::string& theme) {
  return theme == "fluent" || theme == "color";
}

bool valid_background_image(const std::string& value) {
  if (value.empty()) {
    return true;
  }
  if (value.size() > kMaxBackgroundImageBytes) {
    return false;
  }
  const std::string prefixes[] = {"data:image/png;base64,", "data:image/jpeg;base64,", "data:image/webp;base64,"};
  std::size_t offset = std::string::npos;
  for (const auto& prefix : prefixes) {
    if (value.rfind(prefix, 0) == 0) {
      offset = prefix.size();
      break;
    }
  }
  if (offset == std::string::npos || offset >= value.size()) {
    return false;
  }
  for (std::size_t index = offset; index < value.size(); ++index) {
    const unsigned char ch = static_cast<unsigned char>(value[index]);
    const bool allowed = (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '+' ||
                         ch == '/' || ch == '=';
    if (!allowed) {
      return false;
    }
  }
  return true;
}

constexpr std::size_t kMaxJvmArgsLength = 512;

bool valid_config_token(const std::string& value, std::initializer_list<const char*> allowed) {
  for (const char* item : allowed) {
    if (value == item) {
      return true;
    }
  }
  return false;
}

bool valid_jvm_args(const std::string& value) {
  if (value.size() > kMaxJvmArgsLength) {
    return false;
  }
  char quote = '\0';
  for (const unsigned char ch : value) {
    if (ch == '\0' || ch == '\r' || ch == '\n') {
      return false;
    }
    if (ch < 0x20 && ch != '\t') {
      return false;
    }
    if (quote != '\0') {
      if (static_cast<char>(ch) == quote) {
        quote = '\0';
      }
      continue;
    }
    if (ch == '"' || ch == '\'') {
      quote = static_cast<char>(ch);
    }
  }
  return quote == '\0';
}

std::vector<std::string> split_jvm_args(const std::string& value) {
  std::vector<std::string> tokens;
  std::string current;
  char quote = '\0';
  bool active = false;
  for (const char ch : value) {
    if (quote != '\0') {
      if (ch == quote) {
        quote = '\0';
      } else {
        current.push_back(ch);
      }
      active = true;
      continue;
    }
    if (ch == '"' || ch == '\'') {
      quote = ch;
      active = true;
      continue;
    }
    if (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n') {
      if (active && !current.empty()) {
        tokens.push_back(current);
        current.clear();
      }
      active = false;
      continue;
    }
    current.push_back(ch);
    active = true;
  }
  if (active && !current.empty()) {
    tokens.push_back(current);
  }
  return tokens;
}

int initial_heap_mb_for(int allocated_memory_mb) {
  const int heap = std::max(512, allocated_memory_mb);
  int initial = static_cast<int>(std::clamp(heap / 4, 512, 1536));
  initial = (initial / 128) * 128;
  initial = std::max(512, initial);
  return std::min(initial, heap);
}

std::vector<std::string> client_jvm_performance_args(int allocated_memory_mb, int java_major,
                                                      const std::string& custom_jvm_args) {
  const std::vector<std::string> custom = split_jvm_args(custom_jvm_args);
  auto has_prefix = [&](const std::string& prefix) {
    for (const auto& token : custom) {
      if (token.rfind(prefix, 0) == 0) {
        return true;
      }
    }
    return false;
  };
  std::vector<std::string> args;
  const bool custom_gc = has_prefix("-XX:+Use") || has_prefix("-XX:-Use");
  if (!custom_gc && java_major >= 8) {
    const int region_mb = allocated_memory_mb >= 12288 ? 16 : allocated_memory_mb >= 2048 ? 8 : 4;
    args.push_back("-XX:+UseG1GC");
    args.push_back("-XX:+ParallelRefProcEnabled");
    args.push_back("-XX:+DisableExplicitGC");
    args.push_back("-XX:+UnlockExperimentalVMOptions");
    args.push_back("-XX:MaxGCPauseMillis=200");
    args.push_back("-XX:G1NewSizePercent=30");
    args.push_back("-XX:G1MaxNewSizePercent=40");
    args.push_back("-XX:G1HeapRegionSize=" + std::to_string(region_mb) + "M");
    args.push_back("-XX:G1ReservePercent=20");
    args.push_back("-XX:G1HeapWastePercent=5");
    args.push_back("-XX:G1MixedGCCountTarget=4");
    args.push_back("-XX:InitiatingHeapOccupancyPercent=15");
    args.push_back("-XX:G1MixedGCLiveThresholdPercent=90");
    args.push_back("-XX:G1RSetUpdatingPauseTimePercent=5");
    args.push_back("-XX:SurvivorRatio=32");
    args.push_back("-XX:MaxTenuringThreshold=1");
    args.push_back("-Dusing.aikars.flags=https://mcflags.emc.gs");
    args.push_back("-Daikars.new.flags=true");
    if (java_major >= 11) {
      args.push_back("-XX:+UseStringDeduplication");
    }
    args.push_back("-XX:+PerfDisableSharedMem");
    args.push_back("-XX:-OmitStackTraceInFastThrow");
  }
  return args;
}

nlohmann::json config_to_json(const AppConfig& config) {
  return {
      {"edition", config.edition},
      {"startupEdition", config.startupEdition},
      {"lastEdition", config.lastEdition},
      {"skinId", config.skinId},
      {"offlineUsername", config.offlineUsername},
      {"capeId", config.capeId},
      {"bedrockCapeId", config.bedrockCapeId},
      {"selectedJavaVersion", config.selectedJavaVersion},
      {"selectedBedrockVersion", config.selectedBedrockVersion},
      {"memoryMb", config.memoryMb},
      {"memoryAuto", config.memoryAuto},
      {"javaPath", config.javaPath},
      {"javaDir", config.javaDir},
      {"bedrockDir", config.bedrockDir},
      {"runtimeDir", config.runtimeDir},
      {"jvmArgs", config.jvmArgs},
      {"gameArgs", config.gameArgs},
      {"autoDownloadJava", config.autoDownloadJava},
      {"disableJavaLaunchWrapper", config.disableJavaLaunchWrapper},
      {"disableLwjglUnsafeAgent", config.disableLwjglUnsafeAgent},
      {"useHighPerformanceGpu", config.useHighPerformanceGpu},
      {"gameLanguage", config.gameLanguage},
      {"versionIsolation", config.versionIsolation},
      {"versionIsolationMode", config.versionIsolationMode},
      {"processPriority", config.processPriority},
      {"downloadSpeedLimitKbps", config.downloadSpeedLimitKbps},
      {"showSnapshots", config.showSnapshots},
      {"minimizeOnLaunch", config.minimizeOnLaunch},
      {"minimizeOnClose", config.minimizeOnClose},
      {"windowMode", config.windowMode},
      {"windowWidth", config.windowWidth},
      {"windowHeight", config.windowHeight},
      {"verifyBeforeLaunch", config.verifyBeforeLaunch},
      {"showAprilFools", config.showAprilFools},
      {"showLegacyVersions", config.showLegacyVersions},
      {"autoSelectAfterInstall", config.autoSelectAfterInstall},
      {"downloadConcurrency", config.downloadConcurrency},
      {"downloadConcurrencyRevision", config.downloadConcurrencyRevision},
      {"downloadSource", config.downloadSource},
      {"animationsEnabled", config.animationsEnabled},
      {"transparencyEnabled", config.transparencyEnabled},
      {"updateChannel", config.updateChannel},
      {"autoCheckUpdates", config.autoCheckUpdates},
      {"backupRetention", config.backupRetention},
      {"offlineLaunchCount", config.offlineLaunchCount},
      {"offlineLaunchPromptMuted", config.offlineLaunchPromptMuted},
      {"oauthClientId", config.oauthClientId},
      {"theme", config.theme},
      {"backgroundImage", config.backgroundImage},
      {"iconTheme", config.iconTheme},
  };
}

struct DownloadMirrorDefinition;
const DownloadMirrorDefinition* find_download_mirror(const std::string& id);

AppConfig config_from_json(const nlohmann::json& value) {
  AppConfig config;
  if (!value.is_object()) {
    return config;
  }
  if (value.contains("edition") && value["edition"].is_string()) {
    const std::string edition = value["edition"].get<std::string>();
    if (edition == "java" || edition == "bedrock") {
      config.edition = edition;
    }
  }
  if (value.contains("startupEdition") && value["startupEdition"].is_string()) {
    const std::string startup_edition = value["startupEdition"].get<std::string>();
    if (startup_edition == "last" || startup_edition == "java" || startup_edition == "bedrock") {
      config.startupEdition = startup_edition;
    }
  }
  if (value.contains("lastEdition") && value["lastEdition"].is_string()) {
    const std::string last_edition = value["lastEdition"].get<std::string>();
    if (last_edition == "java" || last_edition == "bedrock") {
      config.lastEdition = last_edition;
    }
  } else if (config.edition == "java" || config.edition == "bedrock") {
    config.lastEdition = config.edition;
  }
  if (value.contains("skinId") && value["skinId"].is_string()) {
    const std::string skin_id = value["skinId"].get<std::string>();
    if (skin_id.rfind("offline-", 0) == 0 && skin_id.size() <= 64) {
      bool valid = true;
      for (const unsigned char ch : skin_id) {
        if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '-')) {
          valid = false;
          break;
        }
      }
      if (valid) {
        config.skinId = skin_id;
      }
    } else {
      for (const auto& skin : kSkins) {
        if (skin.id == skin_id) {
          config.skinId = skin_id;
          break;
        }
      }
    }
  }
  if (value.contains("offlineUsername") && value["offlineUsername"].is_string()) {
    const std::string offline_name = value["offlineUsername"].get<std::string>();
    bool valid = offline_name.size() >= 3 && offline_name.size() <= 48;
    for (const unsigned char ch : offline_name) {
      if (ch < 0x80 && !((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '_')) {
        valid = false;
        break;
      }
    }
    if (valid) {
      config.offlineUsername = offline_name;
    }
  }
  if (value.contains("capeId") && value["capeId"].is_string()) {
    const std::string cape_id = value["capeId"].get<std::string>();
    if (cape_id.empty()) {
      config.capeId.clear();
    } else if (cape_id.size() <= 64 && (cape_id.rfind("builtin-", 0) == 0 || cape_id.rfind("offline-", 0) == 0)) {
      bool valid = true;
      for (const unsigned char ch : cape_id) {
        if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '-')) {
          valid = false;
          break;
        }
      }
      if (valid) {
        config.capeId = cape_id;
      }
    }
  }
  if (value.contains("bedrockCapeId") && value["bedrockCapeId"].is_string()) {
    const std::string cape_id = value["bedrockCapeId"].get<std::string>();
    if (cape_id.empty()) {
      config.bedrockCapeId.clear();
    } else if (cape_id.size() <= 64 &&
               (cape_id.rfind("offline-", 0) == 0 || cape_id.rfind("builtin-", 0) == 0)) {
      bool valid = true;
      for (const unsigned char ch : cape_id) {
        if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '-')) {
          valid = false;
          break;
        }
      }
      if (valid) {
        config.bedrockCapeId = cape_id;
      }
    }
  }
  if (value.contains("selectedJavaVersion") && value["selectedJavaVersion"].is_string()) {
    config.selectedJavaVersion = value["selectedJavaVersion"].get<std::string>();
  }
  if (value.contains("selectedBedrockVersion") && value["selectedBedrockVersion"].is_string()) {
    config.selectedBedrockVersion = value["selectedBedrockVersion"].get<std::string>();
  }
  if (value.contains("memoryMb") && value["memoryMb"].is_number_integer()) {
    const int memory = value["memoryMb"].get<int>();
    if (memory >= 512 && memory <= 65536) {
      config.memoryMb = memory;
    }
  }
  if (value.contains("memoryAuto") && value["memoryAuto"].is_boolean()) {
    config.memoryAuto = value["memoryAuto"].get<bool>();
  } else if (value.contains("memoryMb")) {
    config.memoryAuto = false;
  }
  if (value.contains("javaPath") && value["javaPath"].is_string()) {
    config.javaPath = value["javaPath"].get<std::string>();
  }
  if (value.contains("javaDir") && value["javaDir"].is_string()) {
    config.javaDir = value["javaDir"].get<std::string>();
  }
  if (value.contains("bedrockDir") && value["bedrockDir"].is_string()) {
    config.bedrockDir = value["bedrockDir"].get<std::string>();
  }
  if (value.contains("runtimeDir") && value["runtimeDir"].is_string()) {
    config.runtimeDir = value["runtimeDir"].get<std::string>();
  }
  if (value.contains("jvmArgs") && value["jvmArgs"].is_string()) {
    const std::string jvm_args = value["jvmArgs"].get<std::string>();
    if (valid_jvm_args(jvm_args)) {
      config.jvmArgs = jvm_args;
    }
  }
  if (value.contains("gameArgs") && value["gameArgs"].is_string()) {
    const std::string game_args = value["gameArgs"].get<std::string>();
    if (valid_jvm_args(game_args)) {
      config.gameArgs = game_args;
    }
  }
  if (value.contains("autoDownloadJava") && value["autoDownloadJava"].is_boolean()) {
    config.autoDownloadJava = value["autoDownloadJava"].get<bool>();
  }
  if (value.contains("disableJavaLaunchWrapper") && value["disableJavaLaunchWrapper"].is_boolean()) {
    config.disableJavaLaunchWrapper = value["disableJavaLaunchWrapper"].get<bool>();
  }
  if (value.contains("disableLwjglUnsafeAgent") && value["disableLwjglUnsafeAgent"].is_boolean()) {
    config.disableLwjglUnsafeAgent = value["disableLwjglUnsafeAgent"].get<bool>();
  }
  if (value.contains("useHighPerformanceGpu") && value["useHighPerformanceGpu"].is_boolean()) {
    config.useHighPerformanceGpu = value["useHighPerformanceGpu"].get<bool>();
  }
  if (value.contains("gameLanguage") && value["gameLanguage"].is_string()) {
    const std::string language = value["gameLanguage"].get<std::string>();
    if (valid_config_token(language, {"zh_cn", "zh_tw", "en_us"})) {
      config.gameLanguage = language;
    }
  }
  if (value.contains("versionIsolation") && value["versionIsolation"].is_boolean()) {
    config.versionIsolation = value["versionIsolation"].get<bool>();
    config.versionIsolationMode = config.versionIsolation ? "all" : "off";
  }
  if (value.contains("versionIsolationMode") && value["versionIsolationMode"].is_string()) {
    const std::string mode = value["versionIsolationMode"].get<std::string>();
    if (valid_version_isolation_mode(mode)) {
      config.versionIsolationMode = mode;
      config.versionIsolation = mode != "off";
    }
  }
  if (value.contains("processPriority") && value["processPriority"].is_string()) {
    const std::string priority = value["processPriority"].get<std::string>();
    if (valid_config_token(priority, {"low", "below_normal", "normal", "above_normal", "high"})) {
      config.processPriority = priority;
    }
  }
  if (value.contains("downloadSpeedLimitKbps") && value["downloadSpeedLimitKbps"].is_number_integer()) {
    const long long limit = value["downloadSpeedLimitKbps"].get<long long>();
    if (limit >= 0 && limit <= 102400) {
      config.downloadSpeedLimitKbps = static_cast<int>(limit);
    }
  }
  if (value.contains("showSnapshots") && value["showSnapshots"].is_boolean()) {
    config.showSnapshots = value["showSnapshots"].get<bool>();
  }
  if (value.contains("minimizeOnLaunch") && value["minimizeOnLaunch"].is_boolean()) {
    config.minimizeOnLaunch = value["minimizeOnLaunch"].get<bool>();
  }
  if (value.contains("minimizeOnClose") && value["minimizeOnClose"].is_boolean()) {
    config.minimizeOnClose = value["minimizeOnClose"].get<bool>();
  }
  if (value.contains("windowMode") && value["windowMode"].is_string()) {
    const std::string mode = value["windowMode"].get<std::string>();
    if (mode == "default" || mode == "custom" || mode == "fullscreen") {
      config.windowMode = mode;
    }
  }
  if (value.contains("windowWidth") && value["windowWidth"].is_number_integer()) {
    const int width = value["windowWidth"].get<int>();
    if (width >= 320 && width <= 7680) {
      config.windowWidth = width;
    }
  }
  if (value.contains("windowHeight") && value["windowHeight"].is_number_integer()) {
    const int height = value["windowHeight"].get<int>();
    if (height >= 240 && height <= 4320) {
      config.windowHeight = height;
    }
  }
  if (value.contains("verifyBeforeLaunch") && value["verifyBeforeLaunch"].is_boolean()) {
    config.verifyBeforeLaunch = value["verifyBeforeLaunch"].get<bool>();
  }
  if (value.contains("showAprilFools") && value["showAprilFools"].is_boolean()) {
    config.showAprilFools = value["showAprilFools"].get<bool>();
  }
  if (value.contains("showLegacyVersions") && value["showLegacyVersions"].is_boolean()) {
    config.showLegacyVersions = value["showLegacyVersions"].get<bool>();
  }
  if (value.contains("autoSelectAfterInstall") && value["autoSelectAfterInstall"].is_boolean()) {
    config.autoSelectAfterInstall = value["autoSelectAfterInstall"].get<bool>();
  }
  if (value.contains("downloadConcurrency") && value["downloadConcurrency"].is_number_integer()) {
    const int concurrency = value["downloadConcurrency"].get<int>();
    if (concurrency >= 1 && concurrency <= 128) {
      config.downloadConcurrency = concurrency;
    }
  }
  if (value.contains("downloadConcurrencyRevision") && value["downloadConcurrencyRevision"].is_number_integer()) {
    config.downloadConcurrencyRevision = value["downloadConcurrencyRevision"].get<int>();
  } else if (config.downloadConcurrency == 12) {
    config.downloadConcurrency = 64;
    config.downloadConcurrencyRevision = 2;
  }
  if (value.contains("downloadSource") && value["downloadSource"].is_string()) {
    const std::string download_source = value["downloadSource"].get<std::string>();
    if (download_source == "auto" || find_download_mirror(download_source) != nullptr) {
      config.downloadSource = download_source;
    } else {
      config.downloadSource = "auto";
    }
  }
  if (value.contains("animationsEnabled") && value["animationsEnabled"].is_boolean()) {
    config.animationsEnabled = value["animationsEnabled"].get<bool>();
  }
  if (value.contains("transparencyEnabled") && value["transparencyEnabled"].is_boolean()) {
    config.transparencyEnabled = value["transparencyEnabled"].get<bool>();
  }
  if (value.contains("updateChannel") && value["updateChannel"].is_string()) {
    const std::string channel = value["updateChannel"].get<std::string>();
    if (channel == "stable" || channel == "beta") {
      config.updateChannel = channel;
    }
  }
  if (value.contains("autoCheckUpdates") && value["autoCheckUpdates"].is_boolean()) {
    config.autoCheckUpdates = value["autoCheckUpdates"].get<bool>();
  }
  if (value.contains("backupRetention") && value["backupRetention"].is_number_integer()) {
    const int retention = value["backupRetention"].get<int>();
    if (retention >= 0 && retention <= 20) {
      config.backupRetention = retention;
    }
  }
  if (value.contains("offlineLaunchCount") && value["offlineLaunchCount"].is_number_integer()) {
    const int count = value["offlineLaunchCount"].get<int>();
    if (count >= 0 && count <= 1000000) {
      config.offlineLaunchCount = count;
    }
  }
  if (value.contains("offlineLaunchPromptMuted") && value["offlineLaunchPromptMuted"].is_boolean()) {
    config.offlineLaunchPromptMuted = value["offlineLaunchPromptMuted"].get<bool>();
  }
  if (value.contains("oauthClientId") && value["oauthClientId"].is_string()) {
    const std::string saved_client_id = value["oauthClientId"].get<std::string>();
    if (!saved_client_id.empty() && saved_client_id != kRetiredLegacyOAuthClientId) {
      config.oauthClientId = saved_client_id;
    }
  }
  if (value.contains("theme") && value["theme"].is_string()) {
    const std::string theme = value["theme"].get<std::string>();
    if (valid_theme(theme)) {
      config.theme = theme;
    }
  }
  if (value.contains("backgroundImage") && value["backgroundImage"].is_string()) {
    const std::string background_image = value["backgroundImage"].get<std::string>();
    if (valid_background_image(background_image)) {
      config.backgroundImage = background_image;
    }
  }
  if (value.contains("iconTheme") && value["iconTheme"].is_string()) {
    const std::string icon_theme = value["iconTheme"].get<std::string>();
    if (valid_icon_theme(icon_theme)) {
      config.iconTheme = icon_theme;
    }
  }
  return config;
}

fs::path accounts_file(const AclCore* core) {
  return acl_dir(core) / "accounts.json";
}

std::string normalize_mojang_texture_url(std::string url);

AccountData account_from_json_value(const nlohmann::json& value) {
  AccountData account;
  if (!value.is_object()) {
    return account;
  }
  account.id = value.value("id", "");
  account.name = value.value("name", "");
  account.accessToken = value.value("accessToken", "");
  account.refreshToken = value.value("refreshToken", "");
  account.expiresAt = value.value("expiresAt", 0LL);
  account.skinUrl = normalize_mojang_texture_url(value.value("skinUrl", ""));
  account.skinVariant = value.value("skinVariant", "CLASSIC");
  if (account.skinVariant != "SLIM") {
    account.skinVariant = "CLASSIC";
  }
  account.xuid = value.value("xuid", "");
  account.bedrockOwned = value.value("bedrockOwned", true);
  account.capes.clear();
  if (value.contains("capes") && value["capes"].is_array()) {
    for (const auto& item : value["capes"]) {
      if (!item.is_object() || !item.contains("id") || !item["id"].is_string()) {
        continue;
      }
      CapeInfo cape;
      cape.id = item["id"].get<std::string>();
      cape.alias = item.value("alias", "");
      cape.url = item.value("url", "");
      cape.active = item.value("active", false);
      if (!cape.id.empty()) {
        account.capes.push_back(cape);
      }
    }
  }
  account.linked = !account.id.empty() && !account.name.empty() && !account.accessToken.empty();
  return account;
}

nlohmann::json account_to_json_value(const AccountData& account) {
  nlohmann::json value = {
      {"id", account.id},
      {"name", account.name},
      {"accessToken", account.accessToken},
      {"refreshToken", account.refreshToken},
      {"expiresAt", account.expiresAt},
      {"skinUrl", account.skinUrl},
      {"skinVariant", account.skinVariant},
      {"xuid", account.xuid},
      {"bedrockOwned", account.bedrockOwned},
      {"capes", nlohmann::json::array()},
  };
  for (const auto& cape : account.capes) {
    value["capes"].push_back({{"id", cape.id}, {"alias", cape.alias}, {"url", cape.url}, {"active", cape.active}});
  }
  return value;
}

AccountData load_account(const AclCore* core) {
  std::ifstream input(accounts_file(core), std::ios::binary);
  if (!input) {
    return AccountData{};
  }
  nlohmann::json parsed = nlohmann::json::parse(input, nullptr, false);
  if (parsed.is_discarded() || !parsed.is_object() || !parsed.contains("microsoft") || !parsed["microsoft"].is_object()) {
    return AccountData{};
  }
  return account_from_json_value(parsed["microsoft"]);
}

std::vector<AccountData> load_saved_accounts(const AclCore* core) {
  std::vector<AccountData> accounts;
  std::ifstream input(accounts_file(core), std::ios::binary);
  if (input) {
    nlohmann::json parsed = nlohmann::json::parse(input, nullptr, false);
    if (!parsed.is_discarded() && parsed.is_object() && parsed.contains("savedAccounts") && parsed["savedAccounts"].is_array()) {
      for (const auto& item : parsed["savedAccounts"]) {
        AccountData saved = account_from_json_value(item);
        if (!saved.linked) {
          continue;
        }
        bool exists = false;
        for (auto& existing : accounts) {
          if (existing.id == saved.id) {
            existing = saved;
            exists = true;
            break;
          }
        }
        if (!exists) {
          accounts.push_back(saved);
        }
      }
    }
  }
  const AccountData active = load_account(core);
  if (active.linked) {
    bool exists = false;
    for (auto& existing : accounts) {
      if (existing.id == active.id) {
        existing = active;
        exists = true;
        break;
      }
    }
    if (!exists) {
      accounts.insert(accounts.begin(), active);
    }
  }
  return accounts;
}

bool write_accounts_file(const AclCore* core, const AccountData& active, const std::vector<AccountData>& saved,
                         std::string& error_message) {
  std::error_code ec;
  fs::create_directories(acl_dir(core), ec);
  if (ec) {
    error_message = "failed to create account directory";
    return false;
  }
  const fs::path target = accounts_file(core);
  const fs::path temp = acl_dir(core) / "accounts.json.tmp";
  nlohmann::json value = {{"microsoft", account_to_json_value(active)}, {"savedAccounts", nlohmann::json::array()}};
  for (const auto& account : saved) {
    if (!account.linked) {
      continue;
    }
    value["savedAccounts"].push_back(account_to_json_value(account));
  }
  {
    std::ofstream output(temp, std::ios::binary | std::ios::trunc);
    if (!output) {
      error_message = "failed to open account file";
      return false;
    }
    output << value.dump(2);
    if (!output.good()) {
      error_message = "failed to write account file";
      return false;
    }
  }
#ifndef _WIN32
  fs::permissions(temp, fs::perms::owner_read | fs::perms::owner_write, fs::perm_options::replace, ec);
#endif
  fs::remove(target, ec);
  ec.clear();
  fs::rename(temp, target, ec);
  if (ec) {
    error_message = "failed to replace account file";
    return false;
  }
  return true;
}

bool save_account(const AclCore* core, const AccountData& account, std::string& error_message) {
  std::vector<AccountData> saved = load_saved_accounts(core);
  if (account.linked) {
    bool updated = false;
    for (auto& item : saved) {
      if (item.id == account.id) {
        item = account;
        updated = true;
        break;
      }
    }
    if (!updated) {
      if (saved.size() >= 10) {
        error_message = "最多支持10个账户管理";
        return false;
      }
      saved.insert(saved.begin(), account);
    }
  }
  return write_accounts_file(core, account, saved, error_message);
}

std::string normalize_mojang_texture_url(std::string url) {
  static const std::string kHttp = "http://textures.minecraft.net/";
  static const std::string kHttps = "https://textures.minecraft.net/";
  if (url.rfind(kHttp, 0) == 0) {
    url = kHttps + url.substr(kHttp.size());
  }
  return url;
}

nlohmann::json account_public_json(const AccountData& account) {
  if (!account.linked) {
    return nlohmann::json::object();
  }
  nlohmann::json capes = nlohmann::json::array();
  for (const auto& cape : account.capes) {
    capes.push_back({{"id", cape.id}, {"alias", cape.alias}, {"url", normalize_mojang_texture_url(cape.url)}, {"active", cape.active}});
  }
  return {
      {"id", account.id},
      {"name", account.name},
      {"expiresAt", account.expiresAt},
      {"skinUrl", account.skinUrl},
      {"skinVariant", account.skinVariant},
      {"xuid", account.xuid},
      {"bedrockOwned", account.bedrockOwned},
      {"capes", capes},
  };
}

std::string png_data_url(const fs::path& path);

fs::path microsoft_account_skin_path(const AclCore* core, const std::string& account_id) {
  std::string safe_id;
  safe_id.reserve(account_id.size());
  for (const char ch : account_id) {
    if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '-') {
      safe_id.push_back(ch);
    }
  }
  if (safe_id.empty()) {
    return {};
  }
  return acl_dir(core) / "skins" / "accounts" / (safe_id + ".png");
}

nlohmann::json microsoft_profile_json(const AclCore* core, const AccountData& account) {
  if (!account.linked) {
    return {{"linked", false}, {"skin", nullptr}, {"capes", nlohmann::json::array()}, {"activeCapeId", ""}};
  }
  nlohmann::json skin = nullptr;
  const std::string data_url = png_data_url(acl_dir(core) / "skins" / "microsoft.png");
  if (!data_url.empty()) {
    skin = {
        {"id", "microsoft"},
        {"name", account.name},
        {"model", account.skinVariant == "SLIM" ? "slim" : "wide"},
        {"face", data_url},
        {"texture", data_url},
        {"source", "microsoft"},
        {"sourceLabel", "微软账号"},
        {"editable", false},
    };
  }
  nlohmann::json capes = nlohmann::json::array();
  std::string active_cape_id;
  for (const auto& cape : account.capes) {
    capes.push_back({{"id", cape.id}, {"alias", cape.alias}, {"url", normalize_mojang_texture_url(cape.url)}, {"active", cape.active}});
    if (cape.active && active_cape_id.empty()) {
      active_cape_id = cape.id;
    }
  }
  return {{"linked", true}, {"skin", skin}, {"capes", capes}, {"activeCapeId", active_cape_id}};
}

nlohmann::json accounts_status_json(const AclCore* core, const AppConfig& config) {
  const AccountData account = load_account(core);
  const bool oauth_configured = !config.oauthClientId.empty();
  std::string reason;
  if (account.linked) {
    reason = "已登录微软账号";
  } else if (!oauth_configured) {
    reason = "微软登录不可用";
  } else {
    reason = "在浏览器中登录微软账号";
  }
  nlohmann::json official = nlohmann::json::array();
  nlohmann::json profiles = nlohmann::json::array();
  const std::vector<AccountData> saved_accounts = load_saved_accounts(core);
  for (const auto& saved : saved_accounts) {
    if (!saved.linked) {
      continue;
    }
    const bool active = account.linked && saved.id == account.id;
    std::string skin_face = png_data_url(microsoft_account_skin_path(core, saved.id));
    if (skin_face.empty() && active) {
      skin_face = png_data_url(acl_dir(core) / "skins" / "microsoft.png");
    }
    profiles.push_back({{"id", saved.id},
                        {"name", saved.name},
                        {"active", active},
                        {"bedrockOwned", saved.bedrockOwned},
                        {"skinFace", skin_face}});
    if (active) {
      official.push_back({{"id", account.id}, {"name", account.name}, {"type", "microsoft"}});
    }
  }
  return {
      {"microsoft",
       {
           {"linked", account.linked},
           {"loginAvailable", oauth_configured},
           {"oauthConfigured", oauth_configured},
           {"reason", reason},
           {"account", account_public_json(account)},
           {"profile", microsoft_profile_json(core, account)},
           {"profiles", profiles},
       }},
      {"official", official},
      {"offline", nlohmann::json::array()},
  };
}

bool load_config(const AclCore* core, AppConfig& config, AclResult& error);

void migrate_legacy_skin_storage(const AclCore* core);

bool ensure_directories(const AclCore* core, nlohmann::json& dirs, std::string& error_message) {
  AppConfig directory_config;
  AclResult config_error{};
  if (!load_config(core, directory_config, config_error)) {
    directory_config = AppConfig{};
  }
  dirs = nlohmann::json::array();
  for (const auto& spec : kDirectorySpec) {
    fs::path path = root_path(core) / spec.second;
    if (spec.first == "runtimeHome") {
      path = bedrock_runtime_root(core);
    } else if (spec.second == ".minecraft-Java") {
      path = java_dir(core);
    } else if (spec.second.rfind(".minecraft-Java", 0) == 0) {
      path = java_dir(core) / spec.second.substr(std::string(".minecraft-Java").size() + 1);
    } else if (spec.second == ".minecraft-Bedrock") {
      path = bedrock_dir(core);
    } else if (spec.second.rfind(".minecraft-Bedrock", 0) == 0) {
      path = bedrock_dir(core) / spec.second.substr(std::string(".minecraft-Bedrock").size() + 1);
    }
    std::error_code ec;
    fs::create_directories(path, ec);
    if (ec || !fs::is_directory(path)) {
      error_message = "failed to create directory: " + path_utf8(path);
      return false;
    }
    dirs.push_back({{"id", spec.first}, {"path", path_utf8(path)}});
  }
  migrate_legacy_skin_storage(core);
  {
    std::error_code legacy_ec;
    fs::remove_all(java_dir(core) / ".acl-base", legacy_ec);
  }
  const std::string selected = directory_config.selectedJavaVersion;
  if (valid_version_directory_name(selected)) {
    const fs::path game_dir = version_game_dir(core, directory_config, selected);
    const std::vector<std::pair<std::string, std::string>> version_dirs = {
        {"javaSaves", "saves"},
        {"javaMods", "mods"},
        {"javaResourcePacks", "resourcepacks"},
        {"javaShaderPacks", "shaderpacks"},
        {"javaLogs", "logs"},
    };
    for (const auto& item : version_dirs) {
      const fs::path path = game_dir / item.second;
      std::error_code ec;
      fs::create_directories(path, ec);
      if (ec || !fs::is_directory(path)) {
        error_message = "failed to create directory: " + path_utf8(path);
        return false;
      }
      dirs.push_back({{"id", item.first}, {"path", path_utf8(path)}});
    }
  }
  return true;
}

bool load_config(const AclCore* core, AppConfig& config, AclResult& error) {
  std::error_code ec;
  fs::create_directories(acl_dir(core), ec);
  if (ec) {
    error = failure(kDirCreateFailed, "DIR_CREATE_FAILED", "failed to create ACL directory");
    return false;
  }
  const fs::path file = config_file(core);
  if (!fs::exists(file)) {
    config = AppConfig{};
    if (!fs::create_directories(acl_dir(core), ec)) {
      if (ec) {
        error = failure(kConfigWriteFailed, "CONFIG_WRITE_FAILED", "failed to create configuration directory");
        return false;
      }
    }
    std::ofstream output(file, std::ios::binary);
    if (!output) {
      error = failure(kConfigWriteFailed, "CONFIG_WRITE_FAILED", "failed to create configuration file");
      return false;
    }
    output << config_to_json(config).dump(2);
    return true;
  }
  std::ifstream input(file, std::ios::binary);
  if (!input) {
    error = failure(kConfigInvalid, "CONFIG_INVALID", "failed to read configuration file");
    return false;
  }
  nlohmann::json parsed = nlohmann::json::parse(input, nullptr, false);
  if (parsed.is_discarded() || !parsed.is_object()) {
    error = failure(kConfigInvalid, "CONFIG_INVALID", "configuration file is not valid JSON");
    return false;
  }
  config = config_from_json(parsed);
  return true;
}

bool save_config(const AclCore* core, const AppConfig& config, std::string& error_message) {
  std::error_code ec;
  fs::create_directories(acl_dir(core), ec);
  if (ec) {
    error_message = "failed to create ACL directory";
    return false;
  }
  const fs::path file = config_file(core);
  const fs::path temp = acl_dir(core) / "config.json.tmp";
  {
    std::ofstream output(temp, std::ios::binary | std::ios::trunc);
    if (!output) {
      error_message = "failed to open temporary configuration file";
      return false;
    }
    output << config_to_json(config).dump(2);
    if (!output.good()) {
      error_message = "failed to write configuration file";
      return false;
    }
  }
  fs::remove(file, ec);
  ec.clear();
  fs::rename(temp, file, ec);
  if (ec) {
    error_message = "failed to replace configuration file";
    return false;
  }
  return true;
}

bool valid_edition(const std::string& edition) {
  return edition == "java" || edition == "bedrock";
}

std::string base64_encode_std(const std::uint8_t* data, std::size_t size);
bool base64_decode_std(const std::string& input, std::vector<std::uint8_t>& output);
bool run_curl_download(const std::string& url, const fs::path& target, std::string& error_message, int speed_limit_kbps, const std::string& referer = "");

fs::path custom_skins_index_path(const AclCore* core) {
  return acl_dir(core) / "skins" / "custom.json";
}

fs::path custom_skins_dir(const AclCore* core) {
  return acl_dir(core) / "skins";
}

bool valid_custom_skin_id(const std::string& id) {
  if (id.rfind("offline-", 0) != 0 || id.size() > 64) {
    return false;
  }
  for (const unsigned char ch : id) {
    if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '-')) {
      return false;
    }
  }
  return true;
}

std::vector<CustomSkin> load_custom_skins(const AclCore* core) {
  std::vector<CustomSkin> result;
  std::error_code ec;
  const fs::path index_path = custom_skins_index_path(core);
  if (!fs::exists(index_path, ec)) {
    return result;
  }
  std::ifstream input(index_path, std::ios::binary);
  nlohmann::json parsed = nlohmann::json::parse(input, nullptr, false);
  if (parsed.is_discarded() || !parsed.is_object() || !parsed.contains("skins") || !parsed["skins"].is_array()) {
    return result;
  }
  for (const auto& item : parsed["skins"]) {
    if (!item.is_object()) {
      continue;
    }
    const std::string id = item.value("id", "");
    const std::string name = item.value("name", "");
    const std::string model = item.value("model", "wide");
    if (!valid_custom_skin_id(id) || name.empty() || name.size() > 48 || (model != "wide" && model != "slim")) {
      continue;
    }
    if (!fs::exists(custom_skins_dir(core) / (id + ".png"), ec)) {
      continue;
    }
    CustomSkin skin{id, name, model};
    if (item.contains("source") && item["source"].is_string()) {
      const std::string source = item["source"].get<std::string>();
      if (source == "library") {
        skin.source = "library";
      }
    }
    if (item.contains("sourceLabel") && item["sourceLabel"].is_string()) {
      skin.sourceLabel = item["sourceLabel"].get<std::string>();
    }
    if (item.contains("sourceUrl") && item["sourceUrl"].is_string()) {
      skin.sourceUrl = item["sourceUrl"].get<std::string>();
    }
    if (item.contains("author") && item["author"].is_string()) {
      skin.author = item["author"].get<std::string>();
    }
    if (item.contains("remoteId") && item["remoteId"].is_string()) {
      skin.remoteId = item["remoteId"].get<std::string>();
    }
    result.push_back(skin);
  }
  return result;
}

bool save_custom_skins(const AclCore* core, const std::vector<CustomSkin>& skins, std::string& error_message) {
  std::error_code ec;
  const fs::path dir = custom_skins_dir(core);
  fs::create_directories(dir, ec);
  if (ec) {
    error_message = "failed to create custom skin directory";
    return false;
  }
  nlohmann::json payload = {{"skins", nlohmann::json::array()}};
  for (const auto& skin : skins) {
    nlohmann::json item = {{"id", skin.id}, {"name", skin.name}, {"model", skin.model}, {"source", skin.source.empty() ? "offline" : skin.source}};
    if (!skin.sourceLabel.empty()) {
      item["sourceLabel"] = skin.sourceLabel;
    }
    if (!skin.sourceUrl.empty()) {
      item["sourceUrl"] = skin.sourceUrl;
    }
    if (!skin.author.empty()) {
      item["author"] = skin.author;
    }
    if (!skin.remoteId.empty()) {
      item["remoteId"] = skin.remoteId;
    }
    payload["skins"].push_back(std::move(item));
  }
  const fs::path index_path = custom_skins_index_path(core);
  const fs::path temp_path = path_utf8(index_path) + ".tmp";
  {
    std::ofstream output(temp_path, std::ios::binary | std::ios::trunc);
    if (!output) {
      error_message = "failed to open custom skin index";
      return false;
    }
    output << payload.dump(2) << '\n';
    if (!output) {
      error_message = "failed to write custom skin index";
      return false;
    }
  }
  fs::rename(temp_path, index_path, ec);
  if (ec) {
    fs::remove(index_path, ec);
    ec.clear();
    fs::rename(temp_path, index_path, ec);
  }
  if (ec) {
    fs::remove(temp_path, ec);
    error_message = "failed to replace custom skin index";
    return false;
  }
  return true;
}

std::string png_data_url(const fs::path& path) {
  std::ifstream input(path, std::ios::binary);
  if (!input) {
    return {};
  }
  std::string bytes((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
  if (bytes.empty()) {
    return {};
  }
  return "data:image/png;base64," +
         base64_encode_std(reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size());
}

std::optional<SkinInfo> find_skin(const AclCore* core, const std::string& id) {
  for (const auto& skin : kSkins) {
    if (skin.id == id) {
      return SkinInfo{skin.id, skin.name, skin.model, true};
    }
  }
  for (const auto& skin : load_custom_skins(core)) {
    if (skin.id == id) {
      return custom_skin_info(skin);
    }
  }
  return std::nullopt;
}

nlohmann::json skin_to_json(const AclCore* core, const SkinInfo& skin) {
  if (skin.official) {
    return {
        {"id", skin.id},
        {"name", skin.name},
        {"model", skin.model},
        {"source", "official"},
        {"editable", false},
        {"face", "/skins/" + skin.id + "-face.png"},
        {"texture", "/skins/" + skin.id + ".png"},
    };
  }
  const std::string data_url = png_data_url(custom_skins_dir(core) / (skin.id + ".png"));
  const std::string source = skin.source.empty() ? "offline" : skin.source;
  return {
      {"id", skin.id},
      {"name", skin.name},
      {"model", skin.model},
      {"source", source},
      {"sourceLabel", skin.sourceLabel.empty() ? (source == "library" ? "皮肤站" : "自定义导入") : skin.sourceLabel},
      {"sourceUrl", skin.sourceUrl},
      {"author", skin.author},
      {"remoteId", skin.remoteId},
      {"editable", true},
      {"face", data_url},
      {"texture", data_url},
  };
}

std::string lowercase_ascii(std::string value);
std::string trim_ascii(const std::string& value);

struct JavaVersionProfile {
  std::string loader = "vanilla";
  std::string loaderVersion;
  std::string mcVersion;
  int modCount = 0;
};

int count_enabled_java_mods(const fs::path& mods_dir) {
  int count = 0;
  std::error_code ec;
  if (!fs::is_directory(mods_dir, ec)) {
    return count;
  }
  for (const auto& entry : fs::directory_iterator(mods_dir, ec)) {
    if (ec) {
      break;
    }
    if (!entry.is_regular_file(ec)) {
      continue;
    }
    const std::string name = path_utf8(entry.path().filename());
    if (name.empty() || name[0] == '.') {
      continue;
    }
    const std::string lower = lowercase_ascii(name);
    if (lower.size() > 4 && lower.compare(lower.size() - 4, 4, ".jar") == 0) {
      ++count;
    }
  }
  return count;
}

std::string infer_loader_from_text(const std::string& text) {
  const std::string lower = lowercase_ascii(text);
  if (lower.find("neoforge") != std::string::npos) {
    return "neoforge";
  }
  if (lower.find("quilt") != std::string::npos) {
    return "quilt";
  }
  if (lower.find("fabric") != std::string::npos) {
    return "fabric";
  }
  if (lower.find("forge") != std::string::npos) {
    return "forge";
  }
  return "vanilla";
}

std::string infer_loader_from_metadata(const std::string& id, const nlohmann::json& metadata) {
  std::string haystack = id + " " + metadata.value("mainClass", "");
  if (metadata.contains("libraries") && metadata["libraries"].is_array()) {
    for (const auto& library : metadata["libraries"]) {
      if (library.is_object()) {
        haystack += " " + library.value("name", "");
      }
    }
  }
  return infer_loader_from_text(haystack);
}

std::string infer_base_version(const AclCore* core, const std::string& id, const nlohmann::json& metadata) {
  for (const char* key : {"aclBaseVersion", "inheritsFrom", "clientVersion"}) {
    if (metadata.contains(key) && metadata[key].is_string()) {
      std::string value = trim_ascii(metadata[key].get<std::string>());
      if (!value.empty() && value != id && infer_loader_from_text(value) == "vanilla") {
        return value;
      }
    }
  }
  const fs::path versions_dir = java_dir(core) / "versions";
  std::error_code ec;
  std::string best;
  if (fs::is_directory(versions_dir, ec)) {
    const std::string lower_id = lowercase_ascii(id);
    for (const auto& entry : fs::directory_iterator(versions_dir, ec)) {
      if (ec) {
        break;
      }
      if (!entry.is_directory(ec)) {
        continue;
      }
      const std::string folder = path_utf8(entry.path().filename());
      if (folder.empty() || folder[0] == '.') {
        continue;
      }
      nlohmann::json candidate_meta;
      if (!read_java_version_metadata_file(entry.path(), candidate_meta)) {
        continue;
      }
      const std::string stored_loader = lowercase_ascii(candidate_meta.value("aclLoader", ""));
      if (!stored_loader.empty() && stored_loader != "vanilla") {
        continue;
      }
      std::string candidate = trim_ascii(candidate_meta.value("id", ""));
      if (candidate.empty()) {
        candidate = folder;
      }
      const std::string lower_candidate = lowercase_ascii(candidate);
      if (infer_loader_from_text(lower_candidate) != "vanilla") {
        continue;
      }
      if (lower_id == lower_candidate) {
        return candidate;
      }
      if (lower_id.find(lower_candidate) != std::string::npos && candidate.size() > best.size()) {
        best = candidate;
      }
    }
  }
  return best.empty() ? id : best;
}

JavaVersionProfile inspect_java_version_profile_at(const AclCore* core, const std::string& id, const fs::path& version_dir,
                                                   const nlohmann::json& metadata) {
  JavaVersionProfile profile;
  profile.mcVersion = id;
  AppConfig profile_config;
  AclResult profile_error{};
  fs::path mods_dir = java_dir(core) / "mods";
  if (load_config(core, profile_config, profile_error)) {
    mods_dir = version_game_dir(core, profile_config, id) / "mods";
  }
  profile.modCount = count_enabled_java_mods(mods_dir);
  if (metadata.is_discarded() || !metadata.is_object()) {
    return profile;
  }
  if (metadata.contains("aclLoader") && metadata["aclLoader"].is_string()) {
    const std::string stored = lowercase_ascii(metadata["aclLoader"].get<std::string>());
    if (stored == "vanilla" || stored == "fabric" || stored == "forge" || stored == "quilt" || stored == "neoforge") {
      profile.loader = stored;
    }
  } else {
    profile.loader = infer_loader_from_metadata(id, metadata);
  }
  if (metadata.contains("aclLoaderVersion") && metadata["aclLoaderVersion"].is_string()) {
    profile.loaderVersion = metadata["aclLoaderVersion"].get<std::string>();
  }
  profile.mcVersion = infer_base_version(core, id, metadata);
  (void)version_dir;
  return profile;
}

std::string version_meta_key(const std::string& edition, const std::string& id) {
  return edition + "::" + id;
}

nlohmann::json load_version_meta_map(const AclCore* core) {
  std::ifstream input(acl_dir(core) / "version_meta.json", std::ios::binary);
  if (!input) {
    return nlohmann::json::object();
  }
  nlohmann::json parsed = nlohmann::json::parse(input, nullptr, false);
  if (parsed.is_discarded() || !parsed.is_object()) {
    return nlohmann::json::object();
  }
  return parsed;
}

nlohmann::json version_meta_entry(const nlohmann::json& map, const std::string& edition, const std::string& id) {
  const std::string key = version_meta_key(edition, id);
  nlohmann::json entry = {{"name", ""}, {"description", ""}, {"favorite", false}, {"icon", ""}, {"category", ""}};
  if (map.contains(key) && map[key].is_object()) {
    const nlohmann::json& saved = map[key];
    entry["name"] = saved.value("name", "");
    entry["description"] = saved.value("description", "");
    entry["favorite"] = saved.value("favorite", false);
    entry["icon"] = saved.value("icon", "");
    entry["category"] = saved.value("category", "");
  }
  return entry;
}

void attach_version_meta(nlohmann::json& item, const nlohmann::json& map, const std::string& edition, const std::string& id) {
  const nlohmann::json entry = version_meta_entry(map, edition, id);
  item["customName"] = entry["name"];
  item["description"] = entry["description"];
  item["favorite"] = entry["favorite"];
  item["icon"] = entry["icon"];
  item["category"] = entry["category"];
}

bool write_text_atomic_full(const fs::path& target, const std::string& content, std::string& error_message) {
  std::error_code ec;
  fs::create_directories(target.parent_path(), ec);
  if (ec) {
    error_message = "failed to create directory";
    return false;
  }
  const fs::path temp = target.parent_path() / (path_utf8(target.filename()) + ".tmp");
  {
    std::ofstream output(temp, std::ios::binary | std::ios::trunc);
    if (!output) {
      error_message = "failed to open file";
      return false;
    }
    output << content;
    if (!output.good()) {
      error_message = "failed to write file";
      return false;
    }
  }
  fs::remove(target, ec);
  ec.clear();
  fs::rename(temp, target, ec);
  if (ec) {
    error_message = "failed to replace file";
    return false;
  }
  return true;
}

nlohmann::json scan_java_versions(const AclCore* core) {
  nlohmann::json versions = nlohmann::json::array();
  const nlohmann::json meta_map = load_version_meta_map(core);
  const fs::path versions_dir = java_dir(core) / "versions";
  std::error_code ec;
  if (!fs::is_directory(versions_dir, ec)) {
    return versions;
  }
  std::vector<fs::path> version_dirs;
  for (const auto& entry : fs::directory_iterator(versions_dir, ec)) {
    if (ec) {
      break;
    }
    if (!entry.is_directory(ec)) {
      continue;
    }
    const std::string folder = path_utf8(entry.path().filename());
    if (folder.empty() || folder[0] == '.') {
      continue;
    }
    version_dirs.push_back(entry.path());
  }
  std::sort(version_dirs.begin(), version_dirs.end(), [](const fs::path& left, const fs::path& right) {
    return path_utf8(left.filename()) < path_utf8(right.filename());
  });
  std::set<std::string> seen_ids;
  for (const auto& version_dir : version_dirs) {
    std::error_code marker_ec;
    if (fs::exists(version_dir / ".acl-base-only", marker_ec)) {
      fs::remove_all(version_dir, marker_ec);
      continue;
    }
    const std::string folder = path_utf8(version_dir.filename());
    nlohmann::json parsed;
    fs::path metadata_path;
    if (!read_java_version_metadata_file(version_dir, parsed, &metadata_path)) {
      continue;
    }
    std::string id = trim_ascii(parsed.value("id", ""));
    if (id.empty()) {
      id = folder;
    }
    if (id.empty() || id[0] == '.' || !valid_version_directory_name(id) || seen_ids.count(id) > 0) {
      continue;
    }
    std::string type = "release";
    if (parsed.contains("type") && parsed["type"].is_string()) {
      type = parsed["type"].get<std::string>();
    }
    std::string release_time;
    if (parsed.contains("releaseTime") && parsed["releaseTime"].is_string()) {
      release_time = parsed["releaseTime"].get<std::string>();
    }
    bool has_jar = false;
    for (const auto& child : fs::directory_iterator(version_dir, ec)) {
      if (child.is_regular_file(ec) && child.path().extension() == ".jar") {
        has_jar = true;
        break;
      }
    }
    const JavaVersionProfile profile = inspect_java_version_profile_at(core, id, version_dir, parsed);
    nlohmann::json item = {
        {"id", id},
        {"folder", folder},
        {"edition", "java"},
        {"type", type},
        {"releaseTime", release_time},
        {"hasJar", has_jar},
        {"loader", profile.loader},
        {"loaderVersion", profile.loaderVersion},
        {"mcVersion", profile.mcVersion},
        {"modCount", profile.modCount},
    };
    attach_version_meta(item, meta_map, "java", id);
    versions.push_back(std::move(item));
    seen_ids.insert(id);
  }
  std::sort(versions.begin(), versions.end(), [](const nlohmann::json& left, const nlohmann::json& right) {
    const std::string left_time = left.value("releaseTime", "");
    const std::string right_time = right.value("releaseTime", "");
    if (left_time != right_time) {
      return left_time > right_time;
    }
    return left.value("id", "") > right.value("id", "");
  });
  return versions;
}

int run_shell_command(const std::string& command);

bool text_ends_with_case_insensitive(const std::string& value, const std::string& suffix) {
  if (suffix.size() > value.size()) {
    return false;
  }
  const std::size_t offset = value.size() - suffix.size();
  for (std::size_t index = 0; index < suffix.size(); ++index) {
    const unsigned char left = static_cast<unsigned char>(value[offset + index]);
    const unsigned char right = static_cast<unsigned char>(suffix[index]);
    if (std::tolower(left) != std::tolower(right)) {
      return false;
    }
  }
  return true;
}

[[maybe_unused]] void open_bedrock_store_install_page() {
#ifdef _WIN32
  run_shell_command("powershell.exe -NoProfile -NonInteractive -Command \"Start-Process 'ms-windows-store://downloadandinstall?ProductId=9NBLGGH2JHXJ'\" >NUL 2>NUL");
#endif
}

#ifdef _WIN32
std::string registry_bedrock_appx_version_uncached(const std::string& family_name) {
  for (const char ch : family_name) {
    const bool ok = (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
                    ch == '_' || ch == '.' || ch == '-';
    if (!ok) {
      return {};
    }
  }
  const std::size_t underscore = family_name.find('_');
  const std::string package_name =
      underscore == std::string::npos ? (family_name.empty() ? "Microsoft.MinecraftUWP" : family_name) : family_name.substr(0, underscore);
  std::error_code ec;
  const fs::path temp_dir = fs::temp_directory_path(ec);
  if (ec) {
    return {};
  }
  static std::atomic<unsigned long long> counter{0};
  const auto stamp = static_cast<unsigned long long>(
      std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count());
  const std::string stem = "acl-bedrock-appx-" + std::to_string(stamp) + "-" + std::to_string(counter.fetch_add(1));
  const fs::path script = temp_dir / (stem + ".ps1");
  const fs::path output = temp_dir / (stem + ".txt");
  auto quote_single = [](const std::string& value) {
    std::string quoted;
    for (const char ch : value) {
      if (ch == '\'') {
        quoted += "''";
      } else {
        quoted.push_back(ch);
      }
    }
    return quoted;
  };
  const std::string script_text =
      "$ErrorActionPreference = 'SilentlyContinue'\r\n"
      "$pkg = Get-AppxPackage -Name '" + quote_single(package_name) + "' | Where-Object { " +
      (family_name.empty() ? "true" : "$_.PackageFamilyName -eq '" + quote_single(family_name) + "'") +
      " } | Sort-Object Version -Descending | Select-Object -First 1\r\n"
      "if ($pkg) { [System.IO.File]::WriteAllText('" + quote_single(path_utf8(output)) + "', $pkg.Version.ToString()) }\r\n";
  {
    std::ofstream writer(script, std::ios::binary | std::ios::trunc);
    if (!writer) {
      return {};
    }
    writer.write(script_text.data(), static_cast<std::streamsize>(script_text.size()));
    if (!writer.good()) {
      return {};
    }
  }
  const std::string command = "powershell.exe -NoProfile -NonInteractive -ExecutionPolicy Bypass -File \"" + path_utf8(script) +
                              "\" >NUL 2>NUL";
  run_shell_command(command);
  std::string version;
  {
    std::ifstream reader(output, std::ios::binary);
    if (reader) {
      version.assign(std::istreambuf_iterator<char>(reader), std::istreambuf_iterator<char>());
      version = trim_ascii(version);
    }
  }
  fs::remove(script, ec);
  fs::remove(output, ec);
  return version;
}

std::string registered_bedrock_appx_version(const std::string& family_name, bool refresh = false) {
  static std::mutex cache_mutex;
  static std::map<std::string, std::pair<long long, std::string>> cache;
  const long long now_ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
  const std::string cache_key = family_name.empty() ? "Microsoft.MinecraftUWP" : family_name;
  {
    std::lock_guard<std::mutex> lock(cache_mutex);
    const auto found = cache.find(cache_key);
    if (!refresh && found != cache.end() && now_ms - found->second.first < 4000) {
      return found->second.second;
    }
  }
  const std::string version = registry_bedrock_appx_version_uncached(family_name);
  {
    std::lock_guard<std::mutex> lock(cache_mutex);
    cache[cache_key] = {now_ms, version};
  }
  return version;
}

[[maybe_unused]] std::string register_bedrock_folder_if_present(const fs::path& dir, const std::string& family_name) {
  const std::vector<fs::path> manifests = {
      dir / "AppxManifest.xml",
      dir / "game" / "AppxManifest.xml",
      dir / "Minecraft.Windows.exe",
  };
  fs::path manifest;
  std::error_code ec;
  for (const auto& candidate : manifests) {
    if (candidate.filename() == "Minecraft.Windows.exe") {
      const fs::path beside = candidate.parent_path() / "AppxManifest.xml";
      if (fs::is_regular_file(beside, ec)) {
        manifest = beside;
        break;
      }
      continue;
    }
    if (fs::is_regular_file(candidate, ec)) {
      manifest = candidate;
      break;
    }
  }
  if (manifest.empty()) {
    return {};
  }
  const fs::path temp_dir = fs::temp_directory_path(ec);
  if (ec) {
    return {};
  }
  static std::atomic<unsigned long long> counter{0};
  const auto stamp = static_cast<unsigned long long>(
      std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count());
  const std::string stem = "acl-bedrock-register-" + std::to_string(stamp) + "-" + std::to_string(counter.fetch_add(1));
  const fs::path script = temp_dir / (stem + ".ps1");
  const fs::path manifest_dir = manifest.parent_path();
  auto quote_ps = [](const std::string& value) {
    std::string quoted;
    for (const char ch : value) {
      if (ch == '\'') quoted += "''";
      else quoted.push_back(ch);
    }
    return quoted;
  };
  const std::string script_text =
      "$ErrorActionPreference = 'Stop'\r\n"
      "$manifest = '" + quote_ps(path_utf8(manifest)) + "'\r\n"
      "$targetDir = (Resolve-Path -LiteralPath '" + quote_ps(path_utf8(manifest_dir)) + "').Path.TrimEnd('\\')\r\n"
      "[xml]$m = [System.IO.File]::ReadAllText($manifest, [System.Text.Encoding]::UTF8)\r\n"
      "$pkgName = [string]$m.Package.Identity.GetAttribute('Name')\r\n"
      "$existing = Get-AppxPackage -Name $pkgName -ErrorAction SilentlyContinue\r\n"
      "foreach ($p in $existing) {\r\n"
      "  $loc = ''\r\n"
      "  if ($p.InstallLocation) { $loc = $p.InstallLocation.TrimEnd('\\') }\r\n"
      "  if ($loc -ne $targetDir) { Remove-AppxPackage -Package $p.PackageFullName -PreserveApplicationData -ErrorAction SilentlyContinue }\r\n"
      "}\r\n"
      "Add-AppxPackage -Register $manifest -ForceUpdateFromAnyVersion -ForceApplicationShutdown\r\n";
  {
    std::ofstream writer(script, std::ios::binary | std::ios::trunc);
    if (!writer) {
      return {};
    }
    writer.write(script_text.data(), static_cast<std::streamsize>(script_text.size()));
    if (!writer.good()) {
      return {};
    }
  }
  run_shell_command("powershell.exe -NoProfile -NonInteractive -ExecutionPolicy Bypass -File \"" + path_utf8(script) + "\" >NUL 2>NUL");
  fs::remove(script, ec);
  return registered_bedrock_appx_version(family_name, true);
}

bool install_bedrock_appx_package(const fs::path& package_path, const std::string& family_name, std::string& error_message,
                                  const std::string& expected_version = "") {
  std::error_code ec;
  if (!fs::is_regular_file(package_path, ec)) {
    error_message = "基岩版安装包不存在";
    return false;
  }
  const fs::path temp_dir = fs::temp_directory_path(ec);
  if (ec) {
    error_message = "无法创建临时目录";
    return false;
  }
  static std::atomic<unsigned long long> counter{0};
  const auto stamp = static_cast<unsigned long long>(
      std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count());
  const std::string stem = "acl-bedrock-install-" + std::to_string(stamp) + "-" + std::to_string(counter.fetch_add(1));
  const fs::path script = temp_dir / (stem + ".ps1");
  const fs::path output = temp_dir / (stem + ".txt");
  auto quote_single = [](const std::string& value) {
    std::string quoted;
    for (const char ch : value) {
      if (ch == '\'') {
        quoted += "''";
      } else {
        quoted.push_back(ch);
      }
    }
    return quoted;
  };
  const std::string family = family_name.empty() ? "Microsoft.MinecraftUWP_8wekyb3d8bbwe" : family_name;
  const std::string expected_override = quote_single(trim_ascii(expected_version));
  const std::string script_text =
      "$ErrorActionPreference = 'Stop'\r\n"
      "try {\r\n"
      "  $package = '" + quote_single(path_utf8(package_path)) + "'\r\n"
      "  $family = '" + quote_single(family) + "'\r\n"
      "  $expected = '" + expected_override + "'\r\n"
      "  if (-not $expected) {\r\n"
      "    $leaf = [System.IO.Path]::GetFileName($package)\r\n"
      "    if ($leaf -match '_(\\d+(?:\\.\\d+)+)_') { $expected = $Matches[1] }\r\n"
      "  }\r\n"
      "  $pkgName = $family.Split('_')[0]\r\n"
      "  $existing = Get-AppxPackage -Name $pkgName -ErrorAction SilentlyContinue | Where-Object { $_.PackageFamilyName -eq $family } | Sort-Object Version -Descending | Select-Object -First 1\r\n"
      "  if (-not ($existing -and $expected -and $existing.Version.ToString().StartsWith($expected))) {\r\n"
      "    try {\r\n"
      "      Add-AppxPackage -Path $package -ForceUpdateFromAnyVersion -ForceApplicationShutdown -ErrorAction Stop\r\n"
      "    } catch {\r\n"
      "      if ($existing -and $existing.IsDevelopmentMode) {\r\n"
      "        Remove-AppxPackage -Package $existing.PackageFullName -ErrorAction SilentlyContinue\r\n"
      "        Add-AppxPackage -Path $package -ForceUpdateFromAnyVersion -ForceApplicationShutdown -ErrorAction Stop\r\n"
      "      } else {\r\n"
      "        throw\r\n"
      "      }\r\n"
      "    }\r\n"
      "  }\r\n"
      "  $after = Get-AppxPackage -Name $pkgName -ErrorAction SilentlyContinue | Where-Object { $_.PackageFamilyName -eq $family } | Sort-Object Version -Descending | Select-Object -First 1\r\n"
      "  if (-not $after) { throw '安装后未找到已注册的基岩版应用包' }\r\n"
      "  if ($expected -and -not $after.Version.ToString().StartsWith($expected)) { throw ('安装后的版本不匹配：' + $after.Version.ToString() + '，需要 ' + $expected) }\r\n"
      "  [System.IO.File]::WriteAllText('" + quote_single(path_utf8(output)) + "', 'OK', [System.Text.Encoding]::UTF8)\r\n"
      "} catch {\r\n"
      "  $message = $_.Exception.Message\r\n"
      "  if ($_.Exception.InnerException) { $message = $message + ': ' + $_.Exception.InnerException.Message }\r\n"
      "  [System.IO.File]::WriteAllText('" + quote_single(path_utf8(output)) + "', $message, [System.Text.Encoding]::UTF8)\r\n"
      "  exit 1\r\n"
      "}\r\n";
  {
    std::ofstream writer(script, std::ios::binary | std::ios::trunc);
    if (!writer) {
      error_message = "无法写入安装脚本";
      return false;
    }
    static const char kBom[] = "\xEF\xBB\xBF";
    writer.write(kBom, 3);
    writer.write(script_text.data(), static_cast<std::streamsize>(script_text.size()));
    if (!writer.good()) {
      error_message = "无法写入安装脚本";
      return false;
    }
  }
  fs::remove(output, ec);
  const std::string command = "powershell.exe -NoProfile -NonInteractive -ExecutionPolicy Bypass -File \"" +
                              path_utf8(script) + "\" >NUL 2>NUL";
  const int status = run_shell_command(command.c_str());
  std::string message;
  {
    std::ifstream reader(output, std::ios::binary);
    if (reader) {
      message.assign(std::istreambuf_iterator<char>(reader), std::istreambuf_iterator<char>());
      if (message.size() >= 3 && static_cast<unsigned char>(message[0]) == 0xEF &&
          static_cast<unsigned char>(message[1]) == 0xBB && static_cast<unsigned char>(message[2]) == 0xBF) {
        message.erase(0, 3);
      }
      message = trim_ascii(message);
    }
  }
  fs::remove(script, ec);
  fs::remove(output, ec);
  if (status == 0 && (message == "OK" || message.rfind("OK", 0) == 0)) {
    return true;
  }
  error_message = message.empty() ? ("安装失败（退出码 " + std::to_string(status) + "）") : message;
  return false;
}
#endif

#ifdef _WIN32
bool bedrock_registered_version_matches(const std::string& registered, const std::string& expected) {
  if (registered.empty()) {
    return false;
  }
  if (expected.empty()) {
    return true;
  }
  return registered.rfind(expected, 0) == 0 || expected.rfind(registered, 0) == 0;
}
#endif

nlohmann::json scan_bedrock_versions(const AclCore* core) {
  nlohmann::json versions = nlohmann::json::array();
  const nlohmann::json meta_map = load_version_meta_map(core);
  const fs::path versions_dir = bedrock_dir(core) / "versions";
  std::error_code ec;
  if (!fs::is_directory(versions_dir, ec)) {
    return versions;
  }
  for (const auto& entry : fs::directory_iterator(versions_dir, ec)) {
    if (ec) {
      break;
    }
    if (!entry.is_directory(ec)) {
      continue;
    }
    const std::string folder = path_utf8(entry.path().filename());
    if (folder.empty() || folder[0] == '.') {
      continue;
    }
    std::string id = folder;
    std::string type = "release";
    std::string release_time;
    bool recognized = false;
    bool runtime_managed = false;
    bool direct_install = false;
    bool store_install = false;
    std::string gdk_version;
    std::string package_name;
    std::uint64_t package_bytes = 0;
    std::string family_name;
    std::string application_id = "App";
    const fs::path metadata_path = entry.path() / "version.json";
    if (fs::exists(metadata_path, ec)) {
      std::ifstream input(metadata_path, std::ios::binary);
      nlohmann::json parsed = nlohmann::json::parse(input, nullptr, false);
      if (!parsed.is_discarded() && parsed.is_object()) {
        recognized = true;
        runtime_managed = parsed.value("runtimeManaged", false);
        direct_install = parsed.value("directInstall", false);
        store_install = parsed.value("storeInstall", false);
        gdk_version = parsed.value("gdkVersion", "");
        package_name = parsed.value("package", "");
        package_bytes = parsed.value("packageBytes", static_cast<std::uint64_t>(0));
        family_name = parsed.value("packageFamilyName", "");
        application_id = parsed.value("applicationId", "App");
        if (parsed.contains("id") && parsed["id"].is_string()) {
          id = parsed["id"].get<std::string>();
        }
        if (parsed.contains("type") && parsed["type"].is_string()) {
          type = parsed["type"].get<std::string>();
        }
        if (parsed.contains("releaseTime") && parsed["releaseTime"].is_string()) {
          release_time = parsed["releaseTime"].get<std::string>();
        }
      }
    }
    bool has_executable = false;
    for (const auto& child : fs::directory_iterator(entry.path(), ec)) {
      if (child.is_regular_file(ec) && child.path().filename() == "Minecraft.Windows.exe") {
        has_executable = true;
        recognized = true;
        break;
      }
    }
    std::error_code extracted_ec;
    if (fs::is_regular_file(entry.path() / "game" / "AppxManifest.xml", extracted_ec) ||
        fs::is_regular_file(entry.path() / "AppxManifest.xml", extracted_ec)) {
      has_executable = true;
      recognized = true;
    }
    [[maybe_unused]] const bool extracted_gdk_game =
        fs::is_regular_file(entry.path() / "game" / "Minecraft.Windows.exe", extracted_ec) &&
        fs::is_regular_file(entry.path() / "game" / "AppxManifest.xml", extracted_ec);
    if (direct_install && !package_name.empty()) {
      if (store_install || text_ends_with_case_insensitive(package_name, ".msixvc")) {
        store_install = true;
#ifdef _WIN32
        has_executable = extracted_gdk_game ||
                         bedrock_registered_version_matches(registered_bedrock_appx_version(family_name, false), gdk_version);
#else
        has_executable = false;
#endif
      } else {
        std::error_code size_ec;
        const fs::path package_path = entry.path() / package_name;
        const bool package_ok = fs::is_regular_file(package_path, size_ec) &&
                                (package_bytes == 0 || fs::file_size(package_path, size_ec) == package_bytes);
        if (package_ok) {
          has_executable = true;
          recognized = true;
        }
      }
      recognized = true;
    }
    if (!recognized) {
      continue;
    }
    nlohmann::json item = {
        {"id", id},
        {"edition", "bedrock"},
        {"type", type},
        {"releaseTime", release_time},
        {"hasExecutable", has_executable},
        {"runtimeManaged", runtime_managed},
        {"directInstall", direct_install},
        {"storeInstall", store_install},
    };
    if (direct_install) {
      item["gdkVersion"] = gdk_version;
      item["packageName"] = package_name;
      item["packageBytes"] = package_bytes;
      item["packageFamilyName"] = family_name;
      item["applicationId"] = application_id;
    }
    attach_version_meta(item, meta_map, "bedrock", id);
    versions.push_back(std::move(item));
  }
  std::sort(versions.begin(), versions.end(), [](const nlohmann::json& left, const nlohmann::json& right) {
    return left.value("id", "") > right.value("id", "");
  });
  return versions;
}

nlohmann::json scan_versions(const AclCore* core, const std::string& edition) {
  return edition == "java" ? scan_java_versions(core) : scan_bedrock_versions(core);
}

bool version_exists(const nlohmann::json& versions, const std::string& id) {
  for (const auto& version : versions) {
    if (version.value("id", "") == id) {
      return true;
    }
  }
  return false;
}

#ifndef _WIN32
std::string shell_quote_single(const std::string& value) {
  std::string result = "'";
  for (const char ch : value) {
    if (ch == '\'') {
      result += "'\\''";
    } else {
      result += ch;
    }
  }
  result += "'";
  return result;
}
#else
std::string shell_quote_double(const std::string& value) {
  std::string result = "\"";
  for (const char ch : value) {
    if (ch == '"') {
      result += "\\\"";
    } else {
      result += ch;
    }
  }
  result += "\"";
  return result;
}
#endif

int run_shell_command(const std::string& command);

constexpr const char* kOfficialDownloadManifestUrl = "https://piston-meta.mojang.com/mc/game/version_manifest_v2.json";

std::vector<std::string> ordered_download_sources(const AclCore* core, bool allow_probe = true);
std::string rewrite_download_url(const std::string& url, const std::string& source);
bool valid_url(const std::string& value);

bool valid_official_manifest_json(const nlohmann::json& manifest) {
  if (!manifest.is_object() || !manifest.contains("versions") || !manifest["versions"].is_array() ||
      !manifest.contains("latest") || !manifest["latest"].is_object() ||
      !manifest["latest"].contains("release") || !manifest["latest"]["release"].is_string() ||
      manifest["versions"].empty()) {
    return false;
  }
  for (const auto& item : manifest["versions"]) {
    if (!item.is_object() || !item.contains("id") || !item["id"].is_string() || item["id"].get<std::string>().empty()) {
      return false;
    }
    if (item.contains("url") && !item["url"].is_string()) {
      return false;
    }
    if (item.contains("sha1") && !item["sha1"].is_string()) {
      return false;
    }
  }
  return true;
}

bool fetch_manifest(const AclCore* core, std::string& error_message) {
  const fs::path cache_dir = acl_dir(core) / "cache";
  std::error_code ec;
  fs::create_directories(cache_dir, ec);
  if (ec) {
    error_message = "failed to create cache directory";
    return false;
  }
  const fs::path target = cache_dir / "version_manifest_v2.json";
  std::vector<std::string> urls;
  for (const auto& source : ordered_download_sources(core, false)) {
    const std::string url = rewrite_download_url(kOfficialDownloadManifestUrl, source);
    if (valid_url(url) && std::find(urls.begin(), urls.end(), url) == urls.end()) {
      urls.push_back(url);
    }
  }
  if (urls.empty()) {
    error_message = "failed to download java version manifest";
    return false;
  }
  
  
  
  struct ManifestRaceState {
    std::mutex mutex;
    bool claimed = false;
    bool success = false;
    std::atomic<int> finished{0};
  };
  auto state = std::make_shared<ManifestRaceState>();
  static std::atomic<std::uint64_t> race_serial{0};
  const std::uint64_t serial = race_serial.fetch_add(1) + 1;
  const std::string target_text = path_utf8(target);
  const int total = static_cast<int>(urls.size());
  for (int index = 0; index < total; ++index) {
    const std::string url = urls[static_cast<std::size_t>(index)];
    const fs::path temp_path =
        path_from_utf8(target_text + ".race-" + std::to_string(serial) + "-" + std::to_string(index));
    std::thread([state, url, temp_path, target_path = target]() {
      std::error_code local_ec;
      fs::remove(temp_path, local_ec);
      local_ec.clear();
#ifdef _WIN32
      const std::string command = "curl -fsSL --connect-timeout 3 --max-time 12 -o " +
                                  shell_quote_double(path_utf8(temp_path)) + " " + shell_quote_double(url) +
                                  " >NUL 2>NUL";
#else
      const std::string command = "curl -fsSL --connect-timeout 3 --max-time 12 -o " +
                                  shell_quote_single(path_utf8(temp_path)) + " " + shell_quote_single(url) +
                                  " >/dev/null 2>&1";
#endif
      const int status = run_shell_command(command.c_str());
      bool valid = status == 0 && fs::exists(temp_path, local_ec) && fs::file_size(temp_path, local_ec) > 0;
      if (valid) {
        std::ifstream manifest_input(temp_path, std::ios::binary);
        const nlohmann::json manifest = nlohmann::json::parse(manifest_input, nullptr, false);
        valid = valid_official_manifest_json(manifest);
      }
      if (valid) {
        std::lock_guard<std::mutex> lock(state->mutex);
        if (!state->claimed) {
          fs::remove(target_path, local_ec);
          local_ec.clear();
          fs::rename(temp_path, target_path, local_ec);
          if (local_ec) {
            local_ec.clear();
            fs::copy_file(temp_path, target_path, fs::copy_options::overwrite_existing, local_ec);
          }
          state->claimed = true;
          state->success = !local_ec;
        }
      }
      fs::remove(temp_path, local_ec);
      state->finished.fetch_add(1, std::memory_order_release);
    }).detach();
  }
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(13);
  for (;;) {
    {
      std::lock_guard<std::mutex> lock(state->mutex);
      if (state->claimed) {
        if (state->success) {
          return true;
        }
        break;
      }
    }
    if (state->finished.load(std::memory_order_acquire) >= total ||
        std::chrono::steady_clock::now() >= deadline) {
      break;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(15));
  }
  error_message = "failed to download java version manifest";
  return false;
}

#ifdef _WIN32
std::wstring utf8_to_wide(const std::string& value) {
  if (value.empty()) {
    return {};
  }
  const int size = MultiByteToWideChar(CP_UTF8, 0, value.data(), static_cast<int>(value.size()), nullptr, 0);
  if (size <= 0) {
    return {};
  }
  std::wstring wide(static_cast<std::size_t>(size), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, value.data(), static_cast<int>(value.size()), wide.data(), size);
  return wide;
}

std::string wide_to_utf8(const std::wstring& value) {
  if (value.empty()) {
    return {};
  }
  const int size = WideCharToMultiByte(CP_UTF8, 0, value.data(), static_cast<int>(value.size()), nullptr, 0, nullptr, nullptr);
  if (size <= 0) {
    return {};
  }
  std::string utf8(static_cast<std::size_t>(size), '\0');
  WideCharToMultiByte(CP_UTF8, 0, value.data(), static_cast<int>(value.size()), utf8.data(), size, nullptr, nullptr);
  return utf8;
}

std::wstring quote_windows_argument(const std::wstring& argument) {
  if (argument.find_first_of(L" \t\"") == std::wstring::npos) {
    return argument;
  }
  std::wstring quoted = L"\"";
  for (const wchar_t ch : argument) {
    if (ch == L'"') {
      quoted += L"\\\"";
    } else {
      quoted += ch;
    }
  }
  quoted += L"\"";
  return quoted;
}
#endif

#ifdef _WIN32
std::mutex g_curl_proxy_mutex;
std::string g_curl_proxy_http;
std::string g_curl_proxy_https;

std::string curl_proxy_url(std::string raw) {
  raw = trim_ascii(raw);
  if (raw.empty()) {
    return {};
  }
  std::string lower = raw;
  std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
  if (lower.rfind("socks://", 0) == 0) {
    return "socks5h://" + raw.substr(8);
  }
  if (raw.find("://") == std::string::npos) {
    return "http://" + raw;
  }
  return raw;
}

void split_curl_proxy_server(const std::string& raw, std::string& http_url, std::string& https_url) {
  http_url.clear();
  https_url.clear();
  std::string http_part;
  std::string https_part;
  std::string socks_part;
  if (raw.find('=') != std::string::npos) {
    std::size_t start = 0;
    while (start < raw.size()) {
      const std::size_t end = raw.find(';', start);
      const std::string token = trim_ascii(raw.substr(start, end == std::string::npos ? std::string::npos : end - start));
      const std::size_t eq = token.find('=');
      if (eq != std::string::npos) {
        std::string key = trim_ascii(token.substr(0, eq));
        std::transform(key.begin(), key.end(), key.begin(), [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
        const std::string value = trim_ascii(token.substr(eq + 1));
        if (key == "http") {
          http_part = value;
        } else if (key == "https") {
          https_part = value;
        } else if (key == "socks") {
          socks_part = value;
        }
      }
      if (end == std::string::npos) {
        break;
      }
      start = end + 1;
    }
  } else {
    http_part = raw;
    https_part = raw;
  }
  const std::string socks = curl_proxy_url(socks_part);
  std::string http = curl_proxy_url(http_part);
  std::string https = curl_proxy_url(https_part);
  if (http.empty()) {
    http = !https.empty() ? https : socks;
  }
  if (https.empty()) {
    https = !http.empty() ? http : socks;
  }
  http_url = http;
  https_url = https;
}

std::wstring read_registry_string(HKEY key, const wchar_t* name) {
  DWORD type = 0;
  DWORD size = 0;
  if (RegQueryValueExW(key, name, nullptr, &type, nullptr, &size) != ERROR_SUCCESS || size == 0 ||
      (type != REG_SZ && type != REG_EXPAND_SZ)) {
    return {};
  }
  std::wstring value(size / sizeof(wchar_t), L'\0');
  if (RegQueryValueExW(key, name, nullptr, &type, reinterpret_cast<LPBYTE>(value.data()), &size) != ERROR_SUCCESS) {
    return {};
  }
  while (!value.empty() && value.back() == L'\0') {
    value.pop_back();
  }
  return value;
}

std::string read_environment_utf8(const wchar_t* name) {
  const DWORD needed = GetEnvironmentVariableW(name, nullptr, 0);
  if (needed <= 1) {
    return {};
  }
  std::wstring value(needed, L'\0');
  const DWORD written = GetEnvironmentVariableW(name, value.data(), needed);
  if (written == 0 || written >= needed) {
    return {};
  }
  value.resize(written);
  return wide_to_utf8(value);
}

void set_environment_utf8(const wchar_t* name, const std::string& value) {
  if (value.empty()) {
    SetEnvironmentVariableW(name, nullptr);
    return;
  }
  const std::wstring wide = utf8_to_wide(value);
  SetEnvironmentVariableW(name, wide.c_str());
}

void sync_windows_system_proxy() {
  std::lock_guard<std::mutex> lock(g_curl_proxy_mutex);
  const std::string current_http = read_environment_utf8(L"http_proxy");
  const std::string current_https = read_environment_utf8(L"https_proxy");
  const bool self_http = current_http.empty() || current_http == g_curl_proxy_http;
  const bool self_https = current_https.empty() || current_https == g_curl_proxy_https;
  if (!self_http || !self_https) {
    return;
  }
  std::string http_proxy;
  std::string https_proxy;
  HKEY key = nullptr;
  if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Internet Settings", 0, KEY_READ, &key) == ERROR_SUCCESS) {
    DWORD enabled = 0;
    DWORD type = 0;
    DWORD size = sizeof(enabled);
    if (RegQueryValueExW(key, L"ProxyEnable", nullptr, &type, reinterpret_cast<LPBYTE>(&enabled), &size) == ERROR_SUCCESS && enabled != 0) {
      const std::string server = trim_ascii(wide_to_utf8(read_registry_string(key, L"ProxyServer")));
      if (!server.empty()) {
        split_curl_proxy_server(server, http_proxy, https_proxy);
      }
    }
    RegCloseKey(key);
  }
  if (http_proxy == g_curl_proxy_http && https_proxy == g_curl_proxy_https) {
    return;
  }
  set_environment_utf8(L"http_proxy", http_proxy);
  set_environment_utf8(L"https_proxy", https_proxy);
  g_curl_proxy_http = http_proxy;
  g_curl_proxy_https = https_proxy;
}
#endif

int run_shell_command_cancellable(const std::string& command, const std::atomic<bool>* cancel_flag, bool* cancelled_out) {
  if (cancelled_out != nullptr) {
    *cancelled_out = false;
  }
  if (command.empty()) {
    return -1;
  }
#ifdef _WIN32
  sync_windows_system_proxy();
  std::wstring command_line = L"cmd.exe /D /S /C \"" + utf8_to_wide(command) + L"\"";
  std::vector<wchar_t> buffer(command_line.begin(), command_line.end());
  buffer.push_back(L'\0');
  STARTUPINFOW startup{};
  startup.cb = sizeof(startup);
  PROCESS_INFORMATION process{};
  if (!CreateProcessW(nullptr, buffer.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &startup, &process)) {
    return -1;
  }
  HANDLE job = CreateJobObjectW(nullptr, nullptr);
  if (job != nullptr) {
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (!SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof(limits)) ||
        !AssignProcessToJobObject(job, process.hProcess)) {
      CloseHandle(job);
      job = nullptr;
    }
  }
  DWORD wait = WaitForSingleObject(process.hProcess, 80);
  while (wait == WAIT_TIMEOUT) {
    if (cancel_flag != nullptr && cancel_flag->load()) {
      if (job != nullptr) {
        TerminateJobObject(job, 1);
      } else {
        TerminateProcess(process.hProcess, 1);
      }
      WaitForSingleObject(process.hProcess, 1000);
      if (job != nullptr) {
        CloseHandle(job);
      }
      CloseHandle(process.hThread);
      CloseHandle(process.hProcess);
      if (cancelled_out != nullptr) {
        *cancelled_out = true;
      }
      return -1;
    }
    wait = WaitForSingleObject(process.hProcess, 80);
  }
  DWORD exit_code = 1;
  GetExitCodeProcess(process.hProcess, &exit_code);
  if (job != nullptr) {
    CloseHandle(job);
  }
  CloseHandle(process.hThread);
  CloseHandle(process.hProcess);
  return static_cast<int>(exit_code);
#else
  pid_t pid = fork();
  if (pid == 0) {
    setpgid(0, 0);
    execl("/bin/sh", "sh", "-c", command.c_str(), static_cast<char*>(nullptr));
    _exit(127);
  }
  if (pid < 0) {
    return -1;
  }
  int status = 0;
  for (;;) {
    pid_t waited = waitpid(pid, &status, WNOHANG);
    if (waited == pid) {
      break;
    }
    if (waited < 0) {
      if (errno == EINTR) {
        continue;
      }
      return -1;
    }
    if (cancel_flag != nullptr && cancel_flag->load()) {
      kill(-pid, SIGTERM);
      std::this_thread::sleep_for(std::chrono::milliseconds(40));
      kill(-pid, SIGKILL);
      waitpid(pid, &status, 0);
      if (cancelled_out != nullptr) {
        *cancelled_out = true;
      }
      return -1;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(80));
  }
  if (WIFEXITED(status)) {
    return WEXITSTATUS(status);
  }
  return -1;
#endif
}

int run_shell_command(const std::string& command) {
  return run_shell_command_cancellable(command, nullptr, nullptr);
}

std::string default_java_executable() {
#ifdef _WIN32
  const DWORD needed = GetEnvironmentVariableW(L"JAVA_HOME", nullptr, 0);
  if (needed > 1) {
    std::wstring java_home(needed, L'\0');
    const DWORD written = GetEnvironmentVariableW(L"JAVA_HOME", java_home.data(), needed);
    if (written > 0 && written < needed) {
      java_home.resize(written);
      std::error_code ec;
      const fs::path candidate = fs::path(java_home) / L"bin" / L"java.exe";
      if (fs::exists(candidate, ec)) {
        return wide_to_utf8(candidate.wstring());
      }
    }
  }
  wchar_t found[MAX_PATH] = {};
  const DWORD length = SearchPathW(nullptr, L"java.exe", nullptr, MAX_PATH, found, nullptr);
  if (length > 0 && length < MAX_PATH) {
    return wide_to_utf8(std::wstring(found, length));
  }
  return "java.exe";
#else
  const char* java_home = std::getenv("JAVA_HOME");
  if (java_home != nullptr && java_home[0] != '\0') {
    return path_utf8((fs::path(java_home) / "bin" / "java"));
  }
  return "java";
#endif
}

std::string maven_path_from_name(const std::string& name) {
  std::vector<std::string> parts;
  std::stringstream stream(name);
  std::string item;
  while (std::getline(stream, item, ':')) {
    parts.push_back(item);
  }
  if (parts.size() < 3) {
    return {};
  }
  const std::string& group = parts[0];
  const std::string& artifact = parts[1];
  const std::string& version = parts[2];
  std::string file_name = artifact + "-" + version;
  if (parts.size() >= 4 && !parts[3].empty()) {
    file_name += "-" + parts[3];
  }
  file_name += ".jar";
  std::string path = group;
  std::replace(path.begin(), path.end(), '.', '/');
  return path + "/" + artifact + "/" + version + "/" + file_name;
}

bool rules_allow(const nlohmann::json& rules);

bool safe_relative_path(const std::string& value);
bool valid_sha1(const std::string& value);
bool valid_url(const std::string& url);
std::string lowercase_ascii(std::string value);
bool refresh_account_if_needed(AclCore* core, const AppConfig& config, AccountData& account, AclResult& error);
extern "C" bool cache_microsoft_skin(AclCore* core, const AccountData& account);
extern "C" std::string microsoft_api_base();
extern "C" bool refresh_microsoft_profile(AclCore* core, AccountData& account, AclResult& error);

enum class DownloadMirrorKind { Official, BmclapiStyle, MavenOnly };

struct DownloadMirrorDefinition {
  const char* id;
  const char* label;
  DownloadMirrorKind kind;
  const char* base;
};

const std::vector<DownloadMirrorDefinition>& download_mirrors() {
  static const std::vector<DownloadMirrorDefinition> mirrors = {
      {"official", "官方源", DownloadMirrorKind::Official, ""},
      {"bmclapi", "BMCLAPI", DownloadMirrorKind::BmclapiStyle, "https://bmclapi2.bangbang93.com"},
  };
  return mirrors;
}

const DownloadMirrorDefinition* find_download_mirror(const std::string& id) {
  for (const auto& mirror : download_mirrors()) {
    if (id == mirror.id) {
      return &mirror;
    }
  }
  return nullptr;
}

std::string rewrite_download_url_with_mirror(const std::string& url, const DownloadMirrorDefinition& mirror) {
  if (mirror.kind == DownloadMirrorKind::BmclapiStyle) {
    const std::string base(mirror.base);
    const std::pair<const char*, const char*> mappings[] = {
        {"https://libraries.minecraft.net/", "/maven/"},
        {"https://maven.fabricmc.net/", "/maven/"},
        {"https://maven.quiltmc.org/repository/release/", "/maven/"},
        {"https://maven.minecraftforge.net/", "/maven/"},
        {"https://files.minecraftforge.net/maven/", "/maven/"},
        {"https://maven.neoforged.net/releases/", "/maven/"},
        {"https://meta.fabricmc.net/", "/fabric-meta/"},
        {"https://resources.download.minecraft.net/", "/assets/"},
        {"https://piston-meta.mojang.com/", "/"},
        {"https://piston-data.mojang.com/", "/"},
        {"https://launchermeta.mojang.com/", "/"},
        {"https://launcher.mojang.com/", "/"},
    };
    for (const auto& mapping : mappings) {
      const std::string prefix(mapping.first);
      if (url.rfind(prefix, 0) == 0) {
        return base + mapping.second + url.substr(prefix.size());
      }
    }
  } else if (mirror.kind == DownloadMirrorKind::MavenOnly) {
    const std::string base(mirror.base);
    const char* prefixes[] = {
        "https://libraries.minecraft.net/",
        "https://maven.fabricmc.net/",
        "https://maven.quiltmc.org/repository/release/",
        "https://maven.minecraftforge.net/",
        "https://files.minecraftforge.net/maven/",
        "https://maven.neoforged.net/releases/",
    };
    for (const char* prefix_value : prefixes) {
      const std::string prefix(prefix_value);
      if (url.rfind(prefix, 0) == 0) {
        return base + "/" + url.substr(prefix.size());
      }
    }
    return {};
  }
  return url;
}

bool mirror_supports_full_download(const DownloadMirrorDefinition& mirror) {
  return mirror.kind != DownloadMirrorKind::MavenOnly;
}

std::string rewrite_download_url(const std::string& url, const std::string& source) {
  const DownloadMirrorDefinition* mirror = find_download_mirror(source);
  if (mirror == nullptr) {
    return url;
  }
  return rewrite_download_url_with_mirror(url, *mirror);
}

struct DownloadSourceItem {
  std::string id;
  std::string label;
  bool available = false;
  long long latencyMs = -1;
  double speedBytesPerSecond = 0.0;
};

struct DownloadSourceProbe {
  std::string mode = "auto";
  std::string resolved = "official";
  long long latencyMs = -1;
  double speedBytesPerSecond = 0.0;
  bool fallback = false;
  bool valid = false;
  bool anyAvailable = false;
  std::chrono::steady_clock::time_point probedAt{};
  std::vector<DownloadSourceItem> sources;
  std::vector<std::string> ranking;
};

struct DownloadEndpointProbe {
  bool ok = false;
  long long latencyMs = -1;
  double speedBytesPerSecond = 0.0;
};

DownloadEndpointProbe probe_download_endpoint_parallel(const std::string& url, int max_time_seconds, int parts,
                                                       std::uint64_t part_bytes);

DownloadEndpointProbe probe_download_endpoint(const std::string& url, bool range, int max_time_seconds,
                                              bool expect_manifest, std::uint64_t range_bytes = 1024ULL * 1024ULL) {
  DownloadEndpointProbe result;
  static std::atomic<std::uint64_t> probe_counter{0};
  const std::uint64_t tag = probe_counter.fetch_add(1) + 1;
  std::error_code ec;
  const fs::path temp_root = fs::temp_directory_path();
  const fs::path body_path = temp_root / ("acl-mirror-probe-" + std::to_string(tag) + ".bin");
  const fs::path status_path = temp_root / ("acl-mirror-probe-" + std::to_string(tag) + ".txt");
  fs::remove(body_path, ec);
  fs::remove(status_path, ec);
#ifdef _WIN32
  const std::string quoted_body = shell_quote_double(path_utf8(body_path));
  const std::string quoted_status = shell_quote_double(path_utf8(status_path));
  const std::string quoted_url = shell_quote_double(url);
  const std::string redirect_stderr = " 2>NUL";
#else
  const std::string quoted_body = shell_quote_single(path_utf8(body_path));
  const std::string quoted_status = shell_quote_single(path_utf8(status_path));
  const std::string quoted_url = shell_quote_single(url);
  const std::string redirect_stderr = " 2>/dev/null";
#endif
  const std::uint64_t safe_range = std::max<std::uint64_t>(1, range_bytes);
  const std::string range_flag = range ? (" --range 0-" + std::to_string(safe_range - 1)) : "";
  const std::string command =
      "curl -sS -L --connect-timeout 3 --max-time " + std::to_string(max_time_seconds) + range_flag + " -o " +
      quoted_body + " -w \"%{http_code} %{size_download} %{time_starttransfer} %{time_total} %{speed_download}\" " +
      quoted_url + " > " + quoted_status + redirect_stderr;
  const auto started = std::chrono::steady_clock::now();
  run_shell_command(command.c_str());
  const long long elapsed_ms = static_cast<long long>(
      std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - started).count());
  int status_code = 0;
  long long reported_size = 0;
  double first_byte_seconds = 0.0;
  double total_seconds = 0.0;
  double curl_speed = 0.0;
  std::ifstream status_input(status_path);
  if (status_input) {
    status_input >> status_code >> reported_size >> first_byte_seconds >> total_seconds >> curl_speed;
  }
  std::uint64_t body_size = 0;
  if (fs::is_regular_file(body_path, ec)) {
    body_size = fs::file_size(body_path, ec);
  }
  bool ok = (status_code == 200 || status_code == 206) && body_size > 0;
  if (ok && expect_manifest) {
    std::ifstream manifest_input(body_path, std::ios::binary);
    nlohmann::json manifest = nlohmann::json::parse(manifest_input, nullptr, false);
    ok = !manifest.is_discarded() && manifest.is_object() && manifest.contains("versions") &&
         manifest["versions"].is_array() && manifest.contains("latest");
  }
  fs::remove(body_path, ec);
  fs::remove(status_path, ec);
  result.ok = ok;
  if (ok) {
    const double elapsed_seconds = std::max(0.05, static_cast<double>(elapsed_ms) / 1000.0);
    if (first_byte_seconds > 0.0) {
      result.latencyMs = static_cast<long long>(std::llround(first_byte_seconds * 1000.0));
    } else {
      result.latencyMs = elapsed_ms;
    }
    
    
    const double measured_total = total_seconds > 0.0 ? total_seconds : elapsed_seconds;
    double transfer_seconds = measured_total - std::max(0.0, first_byte_seconds);
    if (transfer_seconds < 0.05) {
      transfer_seconds = std::max(0.05, measured_total);
    }
    const double measured_bytes =
        static_cast<double>(std::max<std::uint64_t>(body_size, static_cast<std::uint64_t>(std::max(0LL, reported_size))));
    result.speedBytesPerSecond = measured_bytes / std::max(0.05, transfer_seconds);
    if (result.speedBytesPerSecond <= 0.0 && curl_speed > 0.0) {
      result.speedBytesPerSecond = curl_speed;
    }
  } else {
    result.latencyMs = elapsed_ms;
  }
  return result;
}

std::string mirror_speed_probe_url(const DownloadMirrorDefinition& mirror) {
  return rewrite_download_url_with_mirror(
      "https://resources.download.minecraft.net/b6/b6955f323aa2f2eb7f6b480c9d2f053f6a314b50", mirror);
}

constexpr int kDownloadProbeAlgorithm = 5;
constexpr long long kDownloadProbeAutoTtlSeconds = 30 * 60;
constexpr long long kDownloadProbeManualTtlSeconds = 5 * 60;
constexpr long long kDownloadProbeFailureTtlSeconds = 20;
constexpr long long kDownloadProbeStaleMaxSeconds = 7 * 24 * 60 * 60;

std::mutex g_download_probe_mutex;
std::map<std::string, DownloadSourceProbe> g_download_probe_cache;

long long unix_time_seconds() {
  return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
}

long long download_probe_ttl_seconds(const DownloadSourceProbe& probe) {
  if (probe.mode == "auto") {
    return probe.anyAvailable ? kDownloadProbeAutoTtlSeconds : kDownloadProbeFailureTtlSeconds;
  }
  return probe.anyAvailable ? kDownloadProbeManualTtlSeconds : kDownloadProbeFailureTtlSeconds;
}

fs::path download_probe_cache_path(const AclCore* core, const std::string& mode) {
  return acl_dir(core) / "cache" / ("download_source_probe_" + mode + ".json");
}

nlohmann::json download_probe_cache_json(const DownloadSourceProbe& probe) {
  nlohmann::json sources = nlohmann::json::array();
  for (const auto& item : probe.sources) {
    sources.push_back({
        {"id", item.id},
        {"label", item.label},
        {"available", item.available},
        {"latencyMs", item.latencyMs},
        {"speedBytesPerSecond", item.speedBytesPerSecond},
    });
  }
  return {
      {"algorithm", kDownloadProbeAlgorithm},
      {"mode", probe.mode},
      {"probedAtEpoch", unix_time_seconds()},
      {"resolved", probe.resolved},
      {"fallback", probe.fallback},
      {"anyAvailable", probe.anyAvailable},
      {"ranking", probe.ranking},
      {"sources", sources},
  };
}

bool parse_download_probe_cache(const fs::path& path, const std::string& mode, DownloadSourceProbe& out,
                                long long& age_seconds) {
  std::ifstream input(path, std::ios::binary);
  if (!input) {
    return false;
  }
  const nlohmann::json payload = nlohmann::json::parse(input, nullptr, false);
  if (payload.is_discarded() || !payload.is_object()) {
    return false;
  }
  if (payload.value("algorithm", 0) != kDownloadProbeAlgorithm || payload.value("mode", "") != mode) {
    return false;
  }
  long long probed_at = payload.value("probedAtEpoch", 0LL);
  if (probed_at <= 0) {
    return false;
  }
  const long long now_epoch = unix_time_seconds();
  if (probed_at > now_epoch + 300) {
    probed_at = now_epoch;
  }
  age_seconds = std::max(0LL, now_epoch - probed_at);
  DownloadSourceProbe loaded;
  loaded.mode = mode;
  loaded.resolved = payload.value("resolved", "official");
  loaded.fallback = payload.value("fallback", false);
  loaded.anyAvailable = payload.value("anyAvailable", false);
  loaded.valid = true;
  if (payload.contains("ranking") && payload["ranking"].is_array()) {
    for (const auto& entry : payload["ranking"]) {
      if (entry.is_string()) {
        loaded.ranking.push_back(entry.get<std::string>());
      }
    }
  }
  if (payload.contains("sources") && payload["sources"].is_array()) {
    for (const auto& entry : payload["sources"]) {
      if (!entry.is_object() || !entry.contains("id") || !entry["id"].is_string()) {
        continue;
      }
      DownloadSourceItem item;
      item.id = entry["id"].get<std::string>();
      item.label = entry.value("label", item.id);
      item.available = entry.value("available", false);
      item.latencyMs = entry.value("latencyMs", -1LL);
      item.speedBytesPerSecond = entry.value("speedBytesPerSecond", 0.0);
      if (item.id == loaded.resolved) {
        loaded.latencyMs = item.latencyMs;
        loaded.speedBytesPerSecond = item.speedBytesPerSecond;
      }
      loaded.sources.push_back(std::move(item));
    }
  }
  if (loaded.sources.empty() || loaded.ranking.empty()) {
    return false;
  }
  loaded.probedAt = std::chrono::steady_clock::now() - std::chrono::seconds(age_seconds);
  out = std::move(loaded);
  return true;
}

void save_download_probe_cache(const AclCore* core, const DownloadSourceProbe& probe) {
  if (core == nullptr) {
    return;
  }
  std::error_code ec;
  const fs::path path = download_probe_cache_path(core, probe.mode);
  fs::create_directories(path.parent_path(), ec);
  if (ec) {
    return;
  }
  const fs::path temp_path = path_utf8(path) + ".tmp";
  {
    std::ofstream output(temp_path, std::ios::binary | std::ios::trunc);
    if (!output) {
      return;
    }
    output << download_probe_cache_json(probe).dump();
    if (!output.good()) {
      output.close();
      fs::remove(temp_path, ec);
      return;
    }
  }
  fs::remove(path, ec);
  ec.clear();
  fs::rename(temp_path, path, ec);
  if (ec) {
    fs::remove(temp_path, ec);
  }
}

DownloadSourceProbe peek_cached_download_source_probe(const AclCore* core, const std::string& mode) {
  const auto now = std::chrono::steady_clock::now();
  {
    std::lock_guard<std::mutex> lock(g_download_probe_mutex);
    const auto found = g_download_probe_cache.find(mode);
    if (found != g_download_probe_cache.end() && found->second.valid) {
      const long long age =
          std::chrono::duration_cast<std::chrono::seconds>(now - found->second.probedAt).count();
      if (age < kDownloadProbeStaleMaxSeconds) {
        return found->second;
      }
    }
  }
  if (core == nullptr) {
    return DownloadSourceProbe{};
  }
  DownloadSourceProbe loaded;
  long long age_seconds = 0;
  if (!parse_download_probe_cache(download_probe_cache_path(core, mode), mode, loaded, age_seconds) ||
      age_seconds >= kDownloadProbeStaleMaxSeconds) {
    return DownloadSourceProbe{};
  }
  {
    std::lock_guard<std::mutex> lock(g_download_probe_mutex);
    g_download_probe_cache[mode] = loaded;
  }
  return loaded;
}

std::vector<std::string> default_download_source_order(const std::string& mode) {
  std::vector<std::string> order;
  auto add_unique = [&](const std::string& id) {
    if (!id.empty() && find_download_mirror(id) != nullptr &&
        std::find(order.begin(), order.end(), id) == order.end()) {
      order.push_back(id);
    }
  };
  if (mode == "official") {
    add_unique("official");
    add_unique("bmclapi");
  } else if (mode == "bmclapi") {
    add_unique("bmclapi");
    add_unique("official");
  } else {
    add_unique("bmclapi");
    add_unique("official");
  }
  if (order.empty()) {
    add_unique("official");
  }
  return order;
}

DownloadSourceProbe probe_download_sources(const AclCore* core, const std::string& mode, bool refresh) {
  const auto now = std::chrono::steady_clock::now();
  if (!refresh) {
    {
      std::lock_guard<std::mutex> lock(g_download_probe_mutex);
      const auto found = g_download_probe_cache.find(mode);
      if (found != g_download_probe_cache.end() && found->second.valid) {
        const long long age =
            std::chrono::duration_cast<std::chrono::seconds>(now - found->second.probedAt).count();
        if (age < download_probe_ttl_seconds(found->second)) {
          return found->second;
        }
      }
    }
    if (core != nullptr) {
      DownloadSourceProbe loaded;
      long long age_seconds = 0;
      if (parse_download_probe_cache(download_probe_cache_path(core, mode), mode, loaded, age_seconds) &&
          age_seconds < download_probe_ttl_seconds(loaded)) {
        std::lock_guard<std::mutex> lock(g_download_probe_mutex);
        g_download_probe_cache[mode] = loaded;
        return loaded;
      }
    }
  }
#ifdef _WIN32
  sync_windows_system_proxy();
#endif
  DownloadSourceProbe result;
  result.mode = mode;
  const auto& mirrors = download_mirrors();
  std::vector<DownloadSourceItem> items(mirrors.size());
  for (size_t i = 0; i < mirrors.size(); ++i) {
    items[i].id = mirrors[i].id;
    items[i].label = mirrors[i].label;
    items[i].available = false;
    items[i].latencyMs = -1;
    items[i].speedBytesPerSecond = 0.0;
  }
  
  
  
  
  auto measure_mirror = [&](const DownloadMirrorDefinition& mirror) {
    
    
    
    return probe_download_endpoint_parallel(mirror_speed_probe_url(mirror), 4, 4, 1024ULL * 1024ULL);
  };
  if (mode == "auto") {
    std::vector<std::thread> probe_workers;
    probe_workers.reserve(mirrors.size());
    for (size_t i = 0; i < mirrors.size(); ++i) {
      probe_workers.emplace_back([&, i]() {
        DownloadEndpointProbe speed_probe = measure_mirror(mirrors[i]);
        if (speed_probe.ok) {
          items[i].available = true;
          items[i].latencyMs = speed_probe.latencyMs;
          items[i].speedBytesPerSecond = speed_probe.speedBytesPerSecond;
        }
      });
    }
    for (auto& worker : probe_workers) {
      worker.join();
    }
  } else {
    for (size_t i = 0; i < mirrors.size(); ++i) {
      if (mirrors[i].id != mode) {
        continue;
      }
      DownloadEndpointProbe speed_probe = measure_mirror(mirrors[i]);
      if (speed_probe.ok) {
        items[i].available = true;
        items[i].latencyMs = speed_probe.latencyMs;
        items[i].speedBytesPerSecond = speed_probe.speedBytesPerSecond;
      } else if (mirror_supports_full_download(mirrors[i])) {
        DownloadEndpointProbe manifest_probe =
            probe_download_endpoint(rewrite_download_url_with_mirror(kOfficialDownloadManifestUrl, mirrors[i]), true,
                                    5, false, 1024ULL * 1024ULL);
        if (manifest_probe.ok) {
          items[i].available = true;
          items[i].latencyMs = manifest_probe.latencyMs;
        }
      }
      break;
    }
  }
  result.sources = items;
  std::vector<std::string> ranking;
  ranking.reserve(items.size());
  for (const auto& item : items) {
    ranking.push_back(item.id);
  }
  std::stable_sort(ranking.begin(), ranking.end(), [&](const std::string& left_id, const std::string& right_id) {
    const DownloadSourceItem* left = nullptr;
    const DownloadSourceItem* right = nullptr;
    for (const auto& item : items) {
      if (item.id == left_id) {
        left = &item;
      }
      if (item.id == right_id) {
        right = &item;
      }
    }
    if (left == nullptr || right == nullptr) {
      return left_id < right_id;
    }
    if (left->available != right->available) {
      return left->available;
    }
    if (left->speedBytesPerSecond != right->speedBytesPerSecond) {
      return left->speedBytesPerSecond > right->speedBytesPerSecond;
    }
    if (left->latencyMs != right->latencyMs) {
      if (left->latencyMs < 0) {
        return false;
      }
      if (right->latencyMs < 0) {
        return true;
      }
      return left->latencyMs < right->latencyMs;
    }
    return left->id < right->id;
  });
  auto move_front = [&](std::string id) {
    auto it = std::find(ranking.begin(), ranking.end(), id);
    if (it != ranking.end()) {
      ranking.erase(it);
      ranking.insert(ranking.begin(), std::move(id));
    }
  };
  auto item_available = [&](const std::string& id) {
    for (const auto& item : items) {
      if (item.id == id && item.available) {
        return true;
      }
    }
    return false;
  };
  const bool any_available = std::any_of(items.begin(), items.end(), [](const DownloadSourceItem& item) {
    return item.available;
  });
  if (mode == "official") {
    result.resolved = "official";
    move_front("official");
  } else if (mode != "auto") {
    if (item_available(mode)) {
      result.resolved = mode;
      move_front(mode);
    } else {
      result.fallback = true;
      result.resolved = "official";
      for (const auto& id : ranking) {
        const DownloadMirrorDefinition* mirror = find_download_mirror(id);
        if (mirror == nullptr || !mirror_supports_full_download(*mirror)) {
          continue;
        }
        if (item_available(id)) {
          result.resolved = id;
          break;
        }
      }
      if (result.resolved == "official" && !any_available) {
        move_front("official");
      }
    }
  } else if (any_available) {
    result.resolved = "official";
    for (const auto& id : ranking) {
      const DownloadMirrorDefinition* mirror = find_download_mirror(id);
      if (mirror == nullptr || !mirror_supports_full_download(*mirror)) {
        continue;
      }
      if (item_available(id)) {
        result.resolved = id;
        move_front(id);
        break;
      }
    }
  } else {
    result.resolved = "official";
    move_front("official");
  }
  result.ranking = ranking;
  for (const auto& item : items) {
    if (item.id == result.resolved) {
      result.latencyMs = item.latencyMs;
      result.speedBytesPerSecond = item.speedBytesPerSecond;
    }
  }
  result.anyAvailable = any_available;
  result.valid = true;
  result.probedAt = now;
  {
    std::lock_guard<std::mutex> lock(g_download_probe_mutex);
    g_download_probe_cache[mode] = result;
  }
  save_download_probe_cache(core, result);
  return result;
}

std::vector<std::string> ordered_download_sources(const AclCore* core, bool allow_probe) {
  const char* override_base = std::getenv("ACL_ASSET_BASE_URL");
  if (override_base != nullptr && override_base[0] != '\0') {
    return {"official"};
  }
  AppConfig config;
  AclResult error{};
  if (!load_config(core, config, error)) {
    return default_download_source_order("auto");
  }
  const std::string mode = config.downloadSource.empty() ? "auto" : config.downloadSource;
  DownloadSourceProbe probe = peek_cached_download_source_probe(core, mode);
  if (mode == "auto" && allow_probe) {
    bool fresh = probe.valid && !probe.ranking.empty();
    if (fresh) {
      const long long age =
          std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - probe.probedAt).count();
      fresh = age < download_probe_ttl_seconds(probe);
    }
    if (!fresh) {
      
      
      
      probe = probe_download_sources(core, mode, false);
    }
  }
  std::vector<std::string> ordered;
  auto add_unique = [&](const std::string& id) {
    if (!id.empty() && std::find(ordered.begin(), ordered.end(), id) == ordered.end()) {
      ordered.push_back(id);
    }
  };
  if (probe.valid && !probe.ranking.empty()) {
    add_unique(probe.resolved.empty() ? "official" : probe.resolved);
    for (const auto& id : probe.ranking) {
      const DownloadMirrorDefinition* mirror = find_download_mirror(id);
      if (mirror == nullptr || !mirror_supports_full_download(*mirror)) {
        continue;
      }
      for (const auto& item : probe.sources) {
        if (item.id == id && item.available) {
          add_unique(id);
          break;
        }
      }
    }
    add_unique("official");
  }
  for (const auto& id : default_download_source_order(mode)) {
    add_unique(id);
  }
  return ordered;
}

std::vector<std::string> candidate_download_urls(const std::string& url, const std::vector<std::string>& sources) {
  std::vector<std::string> urls;
  if (!valid_url(url)) {
    return urls;
  }
  const char* override_base = std::getenv("ACL_ASSET_BASE_URL");
  if (override_base != nullptr && override_base[0] != '\0') {
    urls.push_back(url);
    return urls;
  }
  for (const auto& source : sources) {
    const std::string rewritten = rewrite_download_url(url, source);
    if (valid_url(rewritten) && std::find(urls.begin(), urls.end(), rewritten) == urls.end()) {
      urls.push_back(rewritten);
    }
  }
  if (urls.empty()) {
    urls.push_back(url);
  }
  return urls;
}

nlohmann::json download_source_probe_json(const DownloadSourceProbe& probe) {
  nlohmann::json sources = nlohmann::json::array();
  for (const auto& item : probe.sources) {
    sources.push_back({
        {"id", item.id},
        {"label", item.label},
        {"available", item.available},
        {"latencyMs", item.latencyMs},
        {"speedBytesPerSecond", item.speedBytesPerSecond},
    });
  }
  return {
      {"mode", probe.mode},
      {"resolved", probe.resolved},
      {"fallback", probe.fallback},
      {"latencyMs", probe.latencyMs},
      {"speedBytesPerSecond", probe.speedBytesPerSecond},
      {"sources", sources},
  };
}

struct SystemMemoryInfo {
  long long totalMb = 0;
  long long availableMb = 0;
};

struct ResolvedJavaRuntime {
  bool ok = false;
  std::string executable;
  int major = 0;
  int requiredMajor = 0;
  std::string source;
  std::string version;
  std::string component;
  bool downloaded = false;
};

int recommended_memory_mb_from_total(long long total_mb) {
  if (total_mb <= 0) {
    return 2048;
  }
  if (total_mb >= 30000) {
    return 10240;
  }
  if (total_mb >= 22000) {
    return 8192;
  }
  if (total_mb >= 15000) {
    return 5120;
  }
  if (total_mb >= 11000) {
    return 4096;
  }
  if (total_mb >= 7600) {
    return 3072;
  }
  if (total_mb >= 5800) {
    return 2048;
  }
  if (total_mb >= 3800) {
    return 1536;
  }
  if (total_mb >= 2800) {
    return 1024;
  }
  const long long memory = (total_mb * 34) / 100;
  return static_cast<int>(std::clamp<long long>(memory, 512, 1024));
}

int recommended_memory_mb_for(const SystemMemoryInfo& memory) {
  if (memory.totalMb <= 0) {
    return 2048;
  }
  const int ceiling = recommended_memory_mb_from_total(memory.totalMb);
  long long available = memory.availableMb > 0 ? memory.availableMb : (memory.totalMb * 55) / 100;
  const long long reserve = std::max<long long>(768, (memory.totalMb * 28) / 100);
  long long usable = available - reserve;
  if (usable < 512) {
    usable = std::max<long long>(512, available * 55 / 100);
  }
  long long target = std::min<long long>(usable, ceiling);
  target = std::clamp<long long>(target, 512, 65536);
  target = (target / 64) * 64;
  if (target < 512) {
    target = 512;
  }
  return static_cast<int>(target);
}

SystemMemoryInfo read_system_memory() {
  SystemMemoryInfo info;
#ifdef _WIN32
  MEMORYSTATUSEX status{};
  status.dwLength = sizeof(status);
  if (GlobalMemoryStatusEx(&status)) {
    info.totalMb = static_cast<long long>(status.ullTotalPhys / (1024ULL * 1024ULL));
    info.availableMb = static_cast<long long>(status.ullAvailPhys / (1024ULL * 1024ULL));
  }
#elif defined(__APPLE__)
  FILE* pipe = popen("sysctl -n hw.memsize", "r");
  if (pipe != nullptr) {
    long long bytes = 0;
    if (fscanf(pipe, "%lld", &bytes) != 1) {
      bytes = 0;
    }
    pclose(pipe);
    info.totalMb = bytes / (1024LL * 1024LL);
    info.availableMb = (info.totalMb * 55) / 100;
  }
#else
  std::ifstream input("/proc/meminfo");
  long long total_kb = 0;
  long long available_kb = 0;
  long long free_kb = 0;
  std::string line;
  while (std::getline(input, line)) {
    auto read_kb = [&](const std::string& prefix) -> long long {
      if (line.rfind(prefix, 0) != 0) {
        return -1;
      }
      std::istringstream stream(line.substr(prefix.size()));
      long long value = 0;
      stream >> value;
      return value;
    };
    const long long total_value = read_kb("MemTotal:");
    const long long available_value = read_kb("MemAvailable:");
    const long long free_value = read_kb("MemFree:");
    if (total_value >= 0) {
      total_kb = total_value;
    }
    if (available_value >= 0) {
      available_kb = available_value;
    }
    if (free_value >= 0) {
      free_kb = free_value;
    }
  }
  info.totalMb = total_kb / 1024;
  info.availableMb = (available_kb > 0 ? available_kb : free_kb) / 1024;
#endif
  return info;
}

int effective_memory_mb(const AppConfig& config) {
  const SystemMemoryInfo memory = read_system_memory();
  if (config.memoryAuto) {
    if (memory.totalMb <= 0) {
      return std::clamp(config.memoryMb, 512, 65536);
    }
    return std::clamp(recommended_memory_mb_for(memory), 512, 65536);
  }
  int requested = std::clamp(config.memoryMb, 512, 65536);
  if (memory.totalMb <= 0) {
    return requested;
  }
  const long long available = memory.availableMb > 0 ? memory.availableMb : (memory.totalMb * 55) / 100;
  const long long reserve = std::max<long long>(768, (memory.totalMb * 6) / 100);
  long long usable = available - reserve;
  if (usable < 512) {
    usable = 512;
  }
  usable = (usable / 64) * 64;
  usable = std::clamp<long long>(usable, 512, 65536);
  return static_cast<int>(std::min<long long>(requested, usable));
}

ResolvedJavaRuntime resolve_java_runtime_for_version(AclCore* core, const AppConfig& config, const nlohmann::json& metadata,
                                                     const std::string& version_id, bool allow_download, int32_t& error_code,
                                                     std::string& error_key, std::string& error_message);

nlohmann::json verify_java_installation(AclCore* core, const std::string& id, bool& healthy, std::string& error_message,
                                       bool fast = false);

bool skin_png_bytes_valid(const std::vector<std::uint8_t>& bytes) {
  static const std::uint8_t signature[8] = {0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A};
  if (bytes.size() < 33 || bytes.size() > 512 * 1024) {
    return false;
  }
  if (!std::equal(std::begin(signature), std::end(signature), bytes.begin())) {
    return false;
  }
  if (bytes[12] != 'I' || bytes[13] != 'H' || bytes[14] != 'D' || bytes[15] != 'R') {
    return false;
  }
  const std::uint32_t width = (static_cast<std::uint32_t>(bytes[16]) << 24) |
                              (static_cast<std::uint32_t>(bytes[17]) << 16) |
                              (static_cast<std::uint32_t>(bytes[18]) << 8) | static_cast<std::uint32_t>(bytes[19]);
  const std::uint32_t height = (static_cast<std::uint32_t>(bytes[20]) << 24) |
                               (static_cast<std::uint32_t>(bytes[21]) << 16) |
                               (static_cast<std::uint32_t>(bytes[22]) << 8) | static_cast<std::uint32_t>(bytes[23]);
  return width == 64 && (height == 64 || height == 32);
}

void migrate_legacy_skin_storage(const AclCore* core) {
  std::error_code ec;
  const fs::path legacy_dir = acl_dir(core) / "skin";
  if (!fs::exists(legacy_dir, ec)) {
    return;
  }
  const fs::path skins_dir = acl_dir(core) / "skins";
  fs::create_directories(skins_dir, ec);
  for (const char* name : {"current.png", "model.txt"}) {
    const fs::path source = legacy_dir / name;
    const fs::path destination = skins_dir / name;
    std::error_code item_ec;
    if (fs::is_regular_file(source, item_ec) && !fs::exists(destination, item_ec)) {
      item_ec.clear();
      fs::rename(source, destination, item_ec);
      if (item_ec) {
        item_ec.clear();
        fs::copy_file(source, destination, fs::copy_options::overwrite_existing, item_ec);
      }
    }
  }
  fs::remove_all(legacy_dir, ec);
}

fs::path java_skin_storage_dir(const AclCore* core) {
  migrate_legacy_skin_storage(core);
  return acl_dir(core) / "skins";
}

bool write_binary_file(const fs::path& path, const std::vector<std::uint8_t>& bytes) {
  std::error_code ec;
  fs::create_directories(path.parent_path(), ec);
  if (ec) {
    return false;
  }
  std::ofstream output(path, std::ios::binary | std::ios::trunc);
  if (!output) {
    return false;
  }
  output.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
  return output.good();
}

#include "cape_assets.inc"
#include "cape_provider_jar.inc"

bool selected_cape_png_bytes(const AclCore* core, const AppConfig& config, std::vector<std::uint8_t>& bytes) {
  const std::string id = config.capeId;
  if (id.empty()) {
    return false;
  }
  if (id.rfind("builtin-", 0) == 0) {
    for (const auto& asset : kCapeAssets) {
      if (id == asset.id) {
        return base64_decode_std(asset.base64, bytes) && bytes.size() > 67;
      }
    }
    return false;
  }
  if (id.rfind("offline-", 0) == 0) {
    std::ifstream input(acl_dir(core) / "capes" / (id + ".png"), std::ios::binary);
    if (!input) {
      return false;
    }
    bytes.assign(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
    return bytes.size() > 67;
  }
  return false;
}

bool apply_java_cape_pack(const AclCore* core, const AppConfig& config, const fs::path& game_dir,
                          const std::string& version, const std::string& main_class,
                          const std::string& owner_name, const std::string& owner_id) {
  const std::string lower_version = lowercase_ascii(version);
  const std::string lower_main = lowercase_ascii(main_class);
  const bool fabric_like = lower_main.find("fabric") != std::string::npos ||
                           lower_main.find("quilt") != std::string::npos ||
                           lower_version.find("fabric") != std::string::npos ||
                           lower_version.find("quilt") != std::string::npos;
  if (!fabric_like) {
    return true;
  }
  int major = 0;
  int minor = 0;
  const bool parsed = std::sscanf(version.c_str(), "%d.%d", &major, &minor) == 2;
  const bool supported_version = (parsed && major >= 26) || lower_version.find("26.4") != std::string::npos ||
                                 lower_main.find("26.4") != std::string::npos;
  if (!supported_version) {
    return true;
  }
  std::error_code ec;
  const fs::path mods_dir = game_dir / "mods";
  const fs::path provider_dir = game_dir / "config" / "cape-provider";
  const fs::path legacy_dir = provider_dir / "cape";
  const fs::path custom_dir = provider_dir / "simple-custom" / "acl";
  const fs::path jar_path = mods_dir / "cape-provider-6.1.0.jar";
  std::vector<std::uint8_t> bytes;
  if (!selected_cape_png_bytes(core, config, bytes)) {
    fs::remove(jar_path, ec);
    fs::remove(legacy_dir / "cape.png", ec);
    fs::remove(custom_dir / "cape.png", ec);
    return true;
  }
  fs::create_directories(mods_dir, ec);
  if (ec) {
    return false;
  }
  std::vector<std::uint8_t> jar(kCapeProviderJar, kCapeProviderJar + kCapeProviderJarSize);
  bool jar_ok = false;
  std::error_code size_ec;
  if (fs::is_regular_file(jar_path, size_ec) && fs::file_size(jar_path, size_ec) == jar.size() && !size_ec) {
    jar_ok = true;
  }
  if (!jar_ok && !write_binary_file(jar_path, jar)) {
    return false;
  }
  std::string owners_text;
  if (!owner_name.empty()) {
    owners_text += owner_name + "\n";
  }
  if (owner_id.size() == 32) {
    owners_text += owner_id.substr(0, 8) + "-" + owner_id.substr(8, 4) + "-" + owner_id.substr(12, 4) + "-" +
                   owner_id.substr(16, 4) + "-" + owner_id.substr(20, 12) + "\n";
  } else if (!owner_id.empty()) {
    owners_text += owner_id + "\n";
  }
  fs::create_directories(legacy_dir, ec);
  fs::create_directories(custom_dir, ec);
  if (ec) {
    return false;
  }
  if (!write_binary_file(legacy_dir / "cape.png", bytes) || !write_binary_file(custom_dir / "cape.png", bytes)) {
    return false;
  }
  if (!write_binary_file(legacy_dir / "owners.txt", std::vector<std::uint8_t>(owners_text.begin(), owners_text.end()))) {
    return false;
  }
  if (!write_binary_file(custom_dir / "owners.txt", std::vector<std::uint8_t>(owners_text.begin(), owners_text.end()))) {
    return false;
  }
  if (!write_binary_file(custom_dir / "name.txt", std::vector<std::uint8_t>({'A', 'C', 'L'}))) {
    return false;
  }
  const std::string provider_config =
      "{\"activeProviderIds\":[\"Default\",\"local-simple-fs-acl\"],\"useDefaultProvider\":true,"
      "\"onlyLoadForSelf\":false,\"enableElytraTexture\":true,\"animatedCapesHandling\":\"ON\","
      "\"loadProvidersFromMods\":true,\"loadSimpleLocalProvidersFromFilesystem\":true,"
      "\"activateExternalProvidersOnInitialLoad\":true,\"useRealPlayerOnlineValidation\":false,"
      "\"validateProfile\":false}";
  if (!write_binary_file(provider_dir / "config.json", std::vector<std::uint8_t>(provider_config.begin(), provider_config.end()))) {
    return false;
  }
  const fs::path textures_dir = provider_dir / "texture-cache";
  fs::remove_all(textures_dir, ec);
  bool has_fabric_api = false;
  for (const auto& entry : fs::directory_iterator(mods_dir, ec)) {
    const std::string name = lowercase_ascii(path_utf8(entry.path().filename()));
    if ((name.find("fabric-api") != std::string::npos || name.find("fabric_api") != std::string::npos) &&
        name.size() > 4 && name.substr(name.size() - 4) == ".jar") {
      has_fabric_api = true;
      break;
    }
  }
  if (!has_fabric_api) {
    const fs::path fabric_api_path = mods_dir / "fabric-api-0.170.1+26.4.1.jar";
    std::string download_error;
    if (!run_curl_download(
            "https://cdn.modrinth.com/data/P7dR8mSH/versions/PBs6hru1/fabric-api-0.170.1%2B26.4.1.jar",
            path_utf8(fabric_api_path), download_error, 0)) {
      fs::remove(fabric_api_path, ec);
    }
  }
  return true;
}

int java_resource_pack_format_for_version(const std::string& version) {
  int major = 0;
  int minor = 0;
  int patch = 0;
  if (std::sscanf(version.c_str(), "%d.%d.%d", &major, &minor, &patch) < 2) {
    return 15;
  }
  if (major >= 2) {
    return 104;
  }
  if (major != 1) {
    return 15;
  }
  if (minor >= 21) {
    return 46;
  }
  switch (minor) {
    case 20:
      return 15;
    case 19:
      return 9;
    case 18:
      return 8;
    case 17:
      return 7;
    case 16:
      return 6;
    case 15:
      return 5;
    case 13:
    case 14:
      return 4;
    case 11:
    case 12:
      return 3;
    case 9:
    case 10:
      return 2;
    default:
      return 1;
  }
}

bool apply_java_skin_pack(const AclCore* core, const fs::path& game_dir, const std::string& version) {
  std::error_code ec;
  const fs::path stored = java_skin_storage_dir(core) / "current.png";
  if (!fs::is_regular_file(stored, ec)) {
    return true;
  }
  std::ifstream input(stored, std::ios::binary);
  std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
  if (!skin_png_bytes_valid(bytes)) {
    return true;
  }
  const fs::path pack_dir = game_dir / "resourcepacks" / "ACL-Skin";
  const fs::path assets = pack_dir / "assets" / "minecraft" / "textures" / "entity";
  if (!write_binary_file(assets / "steve.png", bytes) || !write_binary_file(assets / "alex.png", bytes) ||
      !write_binary_file(assets / "player" / "wide" / "steve.png", bytes) ||
      !write_binary_file(assets / "player" / "slim" / "alex.png", bytes)) {
    return false;
  }
  const int pack_format = java_resource_pack_format_for_version(version);
  const std::string meta = pack_format >= 100
      ? "{\n  \"pack\": {\n    \"min_format\": " + std::to_string(pack_format) + ",\n    \"max_format\": 9999,\n    \"description\": \"ACL Skin\"\n  }\n}\n"
      : "{\n  \"pack\": {\n    \"pack_format\": " + std::to_string(pack_format) + ",\n    \"supported_formats\": {\"min_inclusive\": 1, \"max_inclusive\": 9999},\n    \"description\": \"ACL Skin\"\n  }\n}\n";
  {
    std::ofstream output(pack_dir / "pack.mcmeta", std::ios::binary | std::ios::trunc);
    output << meta;
  }
  const fs::path options_path = game_dir / "options.txt";
  std::vector<std::string> lines;
  bool has_options = fs::is_regular_file(options_path, ec);
  if (has_options) {
    std::ifstream options_input(options_path, std::ios::binary);
    std::string line;
    while (std::getline(options_input, line)) {
      if (!line.empty() && line.back() == '\r') {
        line.pop_back();
      }
      lines.push_back(line);
    }
  }
  bool found_packs = false;
  for (auto& line : lines) {
    if (line.rfind("resourcePacks:", 0) != 0) {
      continue;
    }
    found_packs = true;
    if (line.find("file/ACL-Skin") != std::string::npos) {
      break;
    }
    const std::size_t open = line.find('[');
    const std::size_t close = line.rfind(']');
    if (open == std::string::npos || close == std::string::npos || close < open) {
      line = "resourcePacks:[\"file/ACL-Skin\"]";
      break;
    }
    const std::string inner = line.substr(open + 1, close - open - 1);
    const bool empty = trim_ascii(inner).empty();
    const std::string addition = empty ? "\"file/ACL-Skin\"" : ",\"file/ACL-Skin\"";
    line.insert(close, addition);
    break;
  }
  if (!found_packs) {
    lines.push_back("resourcePacks:[\"file/ACL-Skin\"]");
  }
  fs::create_directories(game_dir, ec);
  std::ofstream options_output(options_path, std::ios::binary | std::ios::trunc);
  if (!options_output) {
    return false;
  }
  for (const auto& line : lines) {
    options_output << line << "\n";
  }
  return true;
}

bool valid_server_port(const std::string& port_text, int& port) {
  if (port_text.empty() || port_text.size() > 5) {
    return false;
  }
  for (const char ch : port_text) {
    if (ch < '0' || ch > '9') {
      return false;
    }
  }
  port = std::atoi(port_text.c_str());
  return port >= 1 && port <= 65535;
}

bool valid_server_address(const std::string& value, std::string* host_out = nullptr, int* port_out = nullptr) {
  if (value.empty() || value.size() > 255) {
    return false;
  }
  for (const unsigned char ch : value) {
    if (ch <= 32 || ch >= 127 || ch == '"' || ch == '\'' || ch == '/' || ch == '\\' || ch == '`') {
      return false;
    }
  }
  std::string host;
  std::string port_text = "25565";
  if (value[0] == '[') {
    const std::size_t close = value.find(']');
    if (close == std::string::npos || close == 1) {
      return false;
    }
    host = value.substr(1, close - 1);
    for (const char ch : host) {
      if (!((ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f') || (ch >= 'A' && ch <= 'F') || ch == ':' || ch == '.')) {
        return false;
      }
    }
    if (close + 1 < value.size()) {
      if (value[close + 1] != ':') {
        return false;
      }
      port_text = value.substr(close + 2);
    }
  } else {
    const std::size_t first_colon = value.find(':');
    if (first_colon != std::string::npos && value.find(':', first_colon + 1) != std::string::npos) {
      return false;
    }
    host = first_colon == std::string::npos ? value : value.substr(0, first_colon);
    if (first_colon != std::string::npos) {
      port_text = value.substr(first_colon + 1);
    }
    if (host.empty() || host.size() > 253) {
      return false;
    }
    bool has_alnum = false;
    for (const unsigned char ch : host) {
      const bool allowed = (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
                           ch == '.' || ch == '-' || ch == '_';
      if (!allowed) {
        return false;
      }
      if ((ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z')) {
        has_alnum = true;
      }
    }
    if (!has_alnum) {
      return false;
    }
  }
  int port = 25565;
  if (!valid_server_port(port_text, port)) {
    return false;
  }
  if (host_out != nullptr) {
    *host_out = host;
  }
  if (port_out != nullptr) {
    *port_out = port;
  }
  return true;
}

bool is_loopback_server_address(const std::string& value) {
  std::string host;
  if (!valid_server_address(value, &host, nullptr)) {
    return false;
  }
  const std::string lower = lowercase_ascii(host);
  return lower == "127.0.0.1" || lower == "localhost" || lower == "::1";
}

std::optional<nlohmann::json> prepare_java_request(AclCore* core, const nlohmann::json& request, AclResult& error,
                                                  const AppConfig* config_override = nullptr) {
  AppConfig config;
  if (config_override != nullptr) {
    config = *config_override;
  } else if (!load_config(core, config, error)) {
    return std::nullopt;
  }
  if (config.selectedJavaVersion.empty()) {
    error = failure(kVersionNotSelected, "VERSION_NOT_SELECTED", "Java version is not selected");
    return std::nullopt;
  }
  AccountData account = load_account(core);
  if (!refresh_account_if_needed(core, config, account, error)) {
    return std::nullopt;
  }
  std::string username = account.linked ? account.name : config.offlineUsername;
  std::string uuid = account.linked ? account.id : "00000000000000000000000000000000";
  std::string access_token = account.linked ? account.accessToken : "0";
  std::string user_type = account.linked ? "msa" : "legacy";
  if (request.contains("username")) {
    if (!request["username"].is_string()) {
      error = failure(kInvalidArgument, "INVALID_ARGUMENT", "username must be a string");
      return std::nullopt;
    }
    username = request["username"].get<std::string>();
    if (username.empty() || username.size() > 32) {
      error = failure(kInvalidArgument, "INVALID_ARGUMENT", "username must be 1 to 32 characters");
      return std::nullopt;
    }
    for (const unsigned char ch : username) {
      if (ch < 33 || ch > 126 || ch == '/' || ch == '\\' || ch == '"') {
        error = failure(kInvalidArgument, "INVALID_ARGUMENT", "username must be printable ASCII without separators");
        return std::nullopt;
      }
    }
    uuid = "00000000000000000000000000000000";
    access_token = "0";
    user_type = "legacy";
  }
  std::string quick_play_multiplayer;
  if (request.contains("quickPlayMultiplayer")) {
    if (!request["quickPlayMultiplayer"].is_string()) {
      error = failure(kInvalidArgument, "INVALID_ARGUMENT", "quickPlayMultiplayer must be a string");
      return std::nullopt;
    }
    quick_play_multiplayer = trim_ascii(request["quickPlayMultiplayer"].get<std::string>());
    if (!quick_play_multiplayer.empty() && !valid_server_address(quick_play_multiplayer)) {
      error = failure(kInvalidArgument, "INVALID_ARGUMENT", "服务器地址格式无效");
      return std::nullopt;
    }
    if (!quick_play_multiplayer.empty() && !is_loopback_server_address(quick_play_multiplayer) && !account.linked) {
      error = failure(kMicrosoftAccountRequired, "MICROSOFT_ACCOUNT_REQUIRED", "加入外部服务器需要先登录微软正版账号");
      return std::nullopt;
    }
  }
  std::string quick_play_singleplayer_request;
  if (request.contains("quickPlaySingleplayer")) {
    if (!request["quickPlaySingleplayer"].is_string()) {
      error = failure(kInvalidArgument, "INVALID_ARGUMENT", "quickPlaySingleplayer must be a string");
      return std::nullopt;
    }
    quick_play_singleplayer_request = trim_ascii(request["quickPlaySingleplayer"].get<std::string>());
    if (quick_play_singleplayer_request.size() > 160) {
      error = failure(kInvalidArgument, "INVALID_ARGUMENT", "quickPlaySingleplayer is too long");
      return std::nullopt;
    }
  }
  const std::string version = config.selectedJavaVersion;
  nlohmann::json resolved_metadata;
  fs::path metadata_path;
  const fs::path version_dir = java_version_dir_by_id(core, version, &resolved_metadata, &metadata_path);
  if (metadata_path.empty()) {
    metadata_path = version_dir / (version + ".json");
  }
  std::error_code ec;
  if (!fs::exists(metadata_path, ec)) {
    error = failure(kVersionMetadataInvalid, "VERSION_METADATA_INVALID", "Java version metadata is missing");
    return std::nullopt;
  }
  nlohmann::json metadata = resolved_metadata;
  if (metadata.is_discarded() || !metadata.is_object()) {
    std::ifstream input(metadata_path, std::ios::binary);
    metadata = nlohmann::json::parse(input, nullptr, false);
  }
  if (metadata.is_discarded() || !metadata.is_object()) {
    error = failure(kVersionMetadataInvalid, "VERSION_METADATA_INVALID", "Java version metadata is invalid JSON");
    return std::nullopt;
  }
  if (!metadata.contains("mainClass") || !metadata["mainClass"].is_string() ||
      metadata["mainClass"].get<std::string>().empty()) {
    error = failure(kVersionMetadataInvalid, "VERSION_METADATA_INVALID", "Java version metadata has no mainClass");
    return std::nullopt;
  }
  if (config.verifyBeforeLaunch) {
    bool files_healthy = false;
    std::string verify_error;
    verify_java_installation(core, version, files_healthy, verify_error);
    if (!files_healthy) {
      error = failure(kFilesIncomplete, "FILES_INCOMPLETE", "版本文件不完整，请在工具检测中修复");
      return std::nullopt;
    }
  }
  const std::string main_class = metadata["mainClass"].get<std::string>();
  std::vector<std::string> classpath;
  if (metadata.contains("libraries") && metadata["libraries"].is_array()) {
    for (const auto& library : metadata["libraries"]) {
      if (!library.is_object()) {
        continue;
      }
      if (library.contains("rules") && !rules_allow(library["rules"])) {
        continue;
      }
      std::string relative_path;
      if (library.contains("downloads") && library["downloads"].is_object() && library["downloads"].contains("artifact") &&
          library["downloads"]["artifact"].is_object() && library["downloads"]["artifact"].contains("path") &&
          library["downloads"]["artifact"]["path"].is_string()) {
        relative_path = library["downloads"]["artifact"]["path"].get<std::string>();
      } else if (library.contains("name") && library["name"].is_string()) {
        relative_path = maven_path_from_name(library["name"].get<std::string>());
      }
      if (relative_path.empty()) {
        continue;
      }
      const fs::path full_path = java_dir(core) / "libraries" / relative_path;
      classpath.push_back(path_utf8(full_path));
    }
  }
  classpath.push_back(path_utf8((version_dir / (version + ".jar"))));
#ifdef _WIN32
  const char separator = ';';
#else
  const char separator = ':';
#endif
  std::string joined_classpath;
  for (std::size_t index = 0; index < classpath.size(); ++index) {
    if (index > 0) {
      joined_classpath += separator;
    }
    joined_classpath += classpath[index];
  }
  std::string asset_index = "legacy";
  if (metadata.contains("assetIndex") && metadata["assetIndex"].is_object() && metadata["assetIndex"].contains("id") &&
      metadata["assetIndex"]["id"].is_string()) {
    asset_index = metadata["assetIndex"]["id"].get<std::string>();
  }
  const fs::path game_dir = version_game_dir(core, config, version);
  std::string quick_play_singleplayer;
  if (!quick_play_singleplayer_request.empty()) {
    if (quick_play_singleplayer_request == "__latest__") {
      std::error_code saves_ec;
      const fs::path saves_dir = game_dir / "saves";
      fs::file_time_type newest_time{};
      bool found_newest = false;
      if (fs::is_directory(saves_dir, saves_ec)) {
        for (const auto& entry_item : fs::directory_iterator(saves_dir, saves_ec)) {
          if (saves_ec) break;
          if (!entry_item.is_directory(saves_ec)) continue;
          const fs::path level_dat = entry_item.path() / "level.dat";
          std::error_code level_ec;
          if (!fs::is_regular_file(level_dat, level_ec)) continue;
          const auto write_time = fs::last_write_time(level_dat, level_ec);
          if (level_ec) continue;
          if (!found_newest || write_time > newest_time) {
            newest_time = write_time;
            found_newest = true;
            quick_play_singleplayer = path_utf8(entry_item.path().filename());
          }
        }
      }
      if (quick_play_singleplayer.empty()) {
        error = failure(kInvalidArgument, "NO_SINGLEPLAYER_SAVE", "没有找到可自动进入的单人存档，请先在游戏中创建一个存档");
        return std::nullopt;
      }
    } else {
      if (!safe_relative_path(quick_play_singleplayer_request) ||
          quick_play_singleplayer_request.find('/') != std::string::npos ||
          quick_play_singleplayer_request.find('\\') != std::string::npos ||
          quick_play_singleplayer_request == "." || quick_play_singleplayer_request == "..") {
        error = failure(kInvalidArgument, "INVALID_ARGUMENT", "quickPlaySingleplayer is invalid");
        return std::nullopt;
      }
      std::error_code save_ec;
      if (!fs::is_regular_file(game_dir / "saves" / path_from_utf8(quick_play_singleplayer_request) / "level.dat", save_ec)) {
        error = failure(kInvalidArgument, "NO_SINGLEPLAYER_SAVE", "指定的单人存档不存在，请先在游戏中创建一个存档");
        return std::nullopt;
      }
      quick_play_singleplayer = quick_play_singleplayer_request;
    }
  }
  const fs::path assets_dir = java_dir(core) / "assets";
  const fs::path natives_dir = version_dir / "natives";
  int32_t java_error_code = kOk;
  std::string java_error_key;
  std::string java_error_message;
  const ResolvedJavaRuntime runtime = resolve_java_runtime_for_version(core, config, metadata, version, config.autoDownloadJava,
                                                                       java_error_code, java_error_key, java_error_message);
  if (!runtime.ok) {
    error = failure(java_error_code != kOk ? java_error_code : kJavaNotFound,
                    java_error_key.empty() ? "JAVA_NOT_FOUND" : java_error_key,
                    java_error_message.empty() ? "Java runtime is not available" : java_error_message);
    return std::nullopt;
  }
  apply_game_language(game_dir, config.gameLanguage);
  const std::string executable = runtime.executable;
  const int allocated_memory_mb = effective_memory_mb(config);
  const std::vector<std::string> auto_jvm_args =
      client_jvm_performance_args(allocated_memory_mb, runtime.major, config.jvmArgs);
  nlohmann::json args = nlohmann::json::array();
  bool custom_memory_args = false;
  for (const auto& token : split_jvm_args(config.jvmArgs)) {
    if (token == "-Xmx" || token == "-Xms" || token.rfind("-Xmx", 0) == 0 || token.rfind("-Xms", 0) == 0) {
      custom_memory_args = true;
      break;
    }
  }
  if (!custom_memory_args) {
    args.push_back("-Xmx" + std::to_string(allocated_memory_mb) + "m");
    args.push_back("-Xms" + std::to_string(initial_heap_mb_for(allocated_memory_mb)) + "m");
  }
  std::string log4j_argument = "-Dlog4j.configurationFile=${path}";
  if (metadata.contains("logging") && metadata["logging"].is_object() && metadata["logging"].contains("client") &&
      metadata["logging"]["client"].is_object()) {
    const auto& logging_client = metadata["logging"]["client"];
    if (logging_client.contains("argument") && logging_client["argument"].is_string()) {
      log4j_argument = logging_client["argument"].get<std::string>();
    }
    if (logging_client.contains("file") && logging_client["file"].is_object()) {
      const std::string log_id = logging_client["file"].value("id", "");
      const fs::path log_path = java_dir(core) / "assets" / "log_configs" / log_id;
      std::error_code log_ec;
      if (!log_id.empty() && safe_relative_path(log_id) && fs::exists(log_path, log_ec)) {
        const std::size_t log_pos = log4j_argument.find("${path}");
        if (log_pos != std::string::npos) {
          log4j_argument.replace(log_pos, 7, path_utf8(log_path));
        }
        args.push_back(log4j_argument);
      }
    }
  }
  const std::string version_type = metadata.value("type", "release");
  bool used_manifest_arguments = false;
  if (metadata.contains("arguments") && metadata["arguments"].is_object()) {
    std::vector<std::pair<std::string, std::string>> replacements = {
        {"${natives_directory}", path_utf8(natives_dir)},
        {"${launcher_name}", "All craft launcher"},
        {"${launcher_version}", ACL_CORE_VERSION},
        {"${classpath}", joined_classpath},
        {"${classpath_separator}", std::string(1, separator)},
        {"${library_directory}", path_utf8((java_dir(core) / "libraries"))},
        {"${version_name}", version},
        {"${game_directory}", path_utf8(game_dir)},
        {"${assets_root}", path_utf8(assets_dir)},
        {"${assets_index_name}", asset_index},
        {"${auth_player_name}", username},
        {"${auth_uuid}", uuid},
        {"${auth_access_token}", access_token},
        {"${clientid}", ""},
        {"${auth_xuid}", account.xuid},
        {"${user_type}", user_type},
        {"${version_type}", version_type},
        {"${resolution_width}", std::to_string(config.windowWidth)},
        {"${resolution_height}", std::to_string(config.windowHeight)},
        {"${quickPlayPath}", ""},
        {"${quickPlaySingleplayer}", quick_play_singleplayer},
        {"${quickPlayMultiplayer}", ""},
        {"${quickPlayRealms}", ""},
    };
    auto replace_placeholders = [&](std::string value) {
      for (const auto& pair : replacements) {
        std::size_t position = 0;
        while ((position = value.find(pair.first, position)) != std::string::npos) {
          value.replace(position, pair.first.size(), pair.second);
          position += pair.second.size();
        }
      }
      return value;
    };
    auto append_argument_list = [&](const nlohmann::json& list, std::vector<std::string>& output) {
      if (!list.is_array()) {
        return;
      }
      for (const auto& entry : list) {
        if (entry.is_string()) {
          output.push_back(replace_placeholders(entry.get<std::string>()));
          continue;
        }
        if (!entry.is_object()) {
          continue;
        }
        if (entry.contains("rules") && !rules_allow(entry["rules"])) {
          continue;
        }
        if (!entry.contains("value")) {
          continue;
        }
        if (entry["value"].is_string()) {
          output.push_back(replace_placeholders(entry["value"].get<std::string>()));
        } else if (entry["value"].is_array()) {
          for (const auto& value : entry["value"]) {
            if (value.is_string()) {
              output.push_back(replace_placeholders(value.get<std::string>()));
            }
          }
        }
      }
    };
    std::vector<std::string> jvm_arguments;
    append_argument_list(metadata["arguments"].value("jvm", nlohmann::json::array()), jvm_arguments);
    bool has_classpath = false;
    for (const auto& argument : jvm_arguments) {
      if (argument == "-cp" || argument == "-classpath") {
        has_classpath = true;
      }
    }
    if (!has_classpath) {
      jvm_arguments.push_back("-cp");
      jvm_arguments.push_back(joined_classpath);
    }
    for (const auto& auto_arg : auto_jvm_args) {
      jvm_arguments.push_back(auto_arg);
    }
    for (const auto& extra : split_jvm_args(config.jvmArgs)) {
      jvm_arguments.push_back(extra);
    }
    if (config.disableJavaLaunchWrapper) {
      jvm_arguments.push_back("-Djava.launch.wrapper=false");
    }
    if (config.disableLwjglUnsafeAgent) {
      jvm_arguments.push_back("-Dorg.lwjgl.system.unsafeAgent=false");
    }
    for (const auto& argument : jvm_arguments) {
      args.push_back(argument);
    }
    args.push_back(main_class);
    std::vector<std::string> game_arguments;
    append_argument_list(metadata["arguments"].value("game", nlohmann::json::array()), game_arguments);
    for (const auto& argument : game_arguments) {
      args.push_back(argument);
    }
    used_manifest_arguments = !game_arguments.empty();
  }
  if (!used_manifest_arguments) {
    args.push_back("-Djava.library.path=" + path_utf8(natives_dir));
    args.push_back("-cp");
    args.push_back(joined_classpath);
    for (const auto& auto_arg : auto_jvm_args) {
      args.push_back(auto_arg);
    }
    for (const auto& extra : split_jvm_args(config.jvmArgs)) {
      args.push_back(extra);
    }
    if (config.disableJavaLaunchWrapper) {
      args.push_back("-Djava.launch.wrapper=false");
    }
    if (config.disableLwjglUnsafeAgent) {
      args.push_back("-Dorg.lwjgl.system.unsafeAgent=false");
    }
    args.push_back(main_class);
    args.push_back("--username");
    args.push_back(username);
    args.push_back("--version");
    args.push_back(version);
    args.push_back("--gameDir");
    args.push_back(path_utf8(game_dir));
    args.push_back("--assetsDir");
    args.push_back(path_utf8(assets_dir));
    args.push_back("--assetIndex");
    args.push_back(asset_index);
    args.push_back("--uuid");
    args.push_back(uuid);
    args.push_back("--accessToken");
    args.push_back(access_token);
    args.push_back("--userType");
    args.push_back(user_type);
  }
  for (const auto& extra : split_jvm_args(config.gameArgs)) {
    args.push_back(extra);
  }
  if (!quick_play_singleplayer.empty()) {
    bool has_quick_play_singleplayer = false;
    for (const auto& argument : args) {
      if (argument.is_string() && argument.get<std::string>() == "--quickPlaySingleplayer") {
        has_quick_play_singleplayer = true;
        break;
      }
    }
    if (!has_quick_play_singleplayer) {
      args.push_back("--quickPlaySingleplayer");
      args.push_back(quick_play_singleplayer);
    }
  }
  if (!quick_play_multiplayer.empty()) {
    args.push_back("--quickPlayMultiplayer");
    args.push_back(quick_play_multiplayer);
  }
  auto has_window_argument = [&](const std::string& flag) {
    for (const auto& argument : args) {
      if (argument.is_string() && argument.get<std::string>() == flag) {
        return true;
      }
    }
    return false;
  };
  if (config.windowMode == "fullscreen") {
    if (!has_window_argument("--fullscreen")) {
      args.push_back("--fullscreen");
    }
  } else if (config.windowMode == "custom") {
    if (!has_window_argument("--width")) {
      args.push_back("--width");
      args.push_back(std::to_string(config.windowWidth));
    }
    if (!has_window_argument("--height")) {
      args.push_back("--height");
      args.push_back(std::to_string(config.windowHeight));
    }
  }
  if (request.contains("username")) {
    apply_java_cape_pack(core, config, game_dir, version, main_class, username, uuid);
    apply_java_skin_pack(core, game_dir, version);
  }
  return nlohmann::json{
      {"executable", executable},
      {"args", args},
      {"workingDirectory", path_utf8(game_dir)},
      {"gameDirectory", path_utf8(game_dir)},
      {"version", version},
      {"memoryMb", allocated_memory_mb},
      {"memoryAuto", config.memoryAuto},
      {"javaMajor", runtime.major},
      {"requiredJavaMajor", runtime.requiredMajor},
      {"javaSource", runtime.source},
      {"javaComponent", runtime.component},
      {"javaDownloaded", runtime.downloaded},
      {"classpath", classpath},
      {"windowMode", config.windowMode},
      {"windowWidth", config.windowWidth},
      {"windowHeight", config.windowHeight},
      {"verifyBeforeLaunch", config.verifyBeforeLaunch},
      {"processPriority", config.processPriority},
      {"gameLanguage", config.gameLanguage},
      {"quickPlaySingleplayer", quick_play_singleplayer},
  };
}

#ifndef _WIN32
long long spawn_detached(const std::string& executable, const std::vector<std::string>& args, const std::string& working_directory,
                         std::string& error_message) {
  std::vector<std::string> storage = args;
  std::vector<char*> argv;
  argv.push_back(const_cast<char*>(executable.c_str()));
  for (auto& item : storage) {
    argv.push_back(item.data());
  }
  argv.push_back(nullptr);
  const pid_t pid = fork();
  if (pid < 0) {
    error_message = "failed to fork Java process";
    return -1;
  }
  if (pid == 0) {
    setsid();
    const int null_fd = ::open("/dev/null", O_RDWR);
    if (null_fd >= 0) {
      dup2(null_fd, STDIN_FILENO);
      dup2(null_fd, STDOUT_FILENO);
      dup2(null_fd, STDERR_FILENO);
      if (null_fd > STDERR_FILENO) {
        ::close(null_fd);
      }
    }
    if (!working_directory.empty()) {
      if (chdir(working_directory.c_str()) != 0) {
        _exit(126);
      }
    }
    execvp(executable.c_str(), argv.data());
    _exit(127);
  }
  return static_cast<long long>(pid);
}
#endif

#ifdef _WIN32
long long spawn_detached(const std::string& executable, const std::vector<std::string>& args, const std::string& working_directory,
                         std::string& error_message) {
  std::wstring command_line = quote_windows_argument(utf8_to_wide(executable));
  for (const auto& arg : args) {
    command_line += L" ";
    command_line += quote_windows_argument(utf8_to_wide(arg));
  }
  std::vector<wchar_t> command_buffer(command_line.begin(), command_line.end());
  command_buffer.push_back(L'\0');
  const std::wstring executable_wide = utf8_to_wide(executable);
  const std::wstring working_wide = utf8_to_wide(working_directory);
  STARTUPINFOW startup{};
  startup.cb = sizeof(startup);
  PROCESS_INFORMATION process{};
  const DWORD create_flags = CREATE_NO_WINDOW | CREATE_NEW_PROCESS_GROUP;
  const bool has_directory = executable_wide.find(L'\\') != std::wstring::npos || executable_wide.find(L'/') != std::wstring::npos ||
                             (executable_wide.size() > 1 && executable_wide[1] == L':');
  const BOOL created = CreateProcessW(has_directory ? executable_wide.c_str() : nullptr, command_buffer.data(), nullptr, nullptr, FALSE,
                                      create_flags, nullptr, working_directory.empty() ? nullptr : working_wide.c_str(), &startup,
                                      &process);
  if (!created) {
    error_message = "failed to start Java process";
    return -1;
  }
  CloseHandle(process.hThread);
  CloseHandle(process.hProcess);
  return static_cast<long long>(process.dwProcessId);
}
#endif

void apply_windows_gpu_preference(const std::string& executable, bool high_performance) {
#ifdef _WIN32
  const std::wstring key_path = L"Software\\Microsoft\\DirectX\\UserGpuPreferences";
  if (!high_performance) {
    HKEY existing = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, key_path.c_str(), 0, KEY_SET_VALUE | KEY_WOW64_64KEY, &existing) == ERROR_SUCCESS) {
      const std::wstring name = utf8_to_wide(executable);
      RegDeleteValueW(existing, name.c_str());
      RegCloseKey(existing);
    }
    return;
  }
  HKEY key = nullptr;
  if (RegCreateKeyExW(HKEY_CURRENT_USER, key_path.c_str(), 0, nullptr, 0, KEY_SET_VALUE | KEY_WOW64_64KEY, nullptr, &key, nullptr) !=
      ERROR_SUCCESS) {
    return;
  }
  const std::wstring name = utf8_to_wide(executable);
  const std::wstring value = L"GpuPreference=2;";
  RegSetValueExW(key, name.c_str(), 0, REG_SZ, reinterpret_cast<const BYTE*>(value.c_str()),
                 static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t)));
  RegCloseKey(key);
#else
  (void)executable;
  (void)high_performance;
#endif
}

void apply_process_priority(long long pid, const std::string& priority) {
  if (pid <= 0 || priority.empty() || priority == "normal") {
    return;
  }
#ifdef _WIN32
  DWORD priority_class = NORMAL_PRIORITY_CLASS;
  if (priority == "low") {
    priority_class = IDLE_PRIORITY_CLASS;
  } else if (priority == "below_normal") {
    priority_class = BELOW_NORMAL_PRIORITY_CLASS;
  } else if (priority == "above_normal") {
    priority_class = ABOVE_NORMAL_PRIORITY_CLASS;
  } else if (priority == "high") {
    priority_class = HIGH_PRIORITY_CLASS;
  } else {
    return;
  }
  HANDLE process = OpenProcess(PROCESS_SET_INFORMATION, FALSE, static_cast<DWORD>(pid));
  if (process != nullptr) {
    SetPriorityClass(process, priority_class);
    CloseHandle(process);
  }
#else
  int nice_value = 0;
  if (priority == "low") {
    nice_value = 10;
  } else if (priority == "below_normal") {
    nice_value = 5;
  } else if (priority == "above_normal") {
    nice_value = -5;
  } else if (priority == "high") {
    nice_value = -10;
  } else {
    return;
  }
  errno = 0;
  setpriority(PRIO_PROCESS, static_cast<id_t>(pid), nice_value);
#endif
}

#ifdef _WIN32
using AclSetProcessInformationFn = BOOL(WINAPI*)(HANDLE, int, LPVOID, DWORD);

AclSetProcessInformationFn resolve_set_process_information() {
  HMODULE kernel = GetModuleHandleW(L"kernel32.dll");
  if (kernel == nullptr) {
    return nullptr;
  }
  FARPROC procedure = GetProcAddress(kernel, "SetProcessInformation");
  AclSetProcessInformationFn function = nullptr;
  static_assert(sizeof(function) == sizeof(procedure));
  std::memcpy(&function, &procedure, sizeof(function));
  return function;
}

struct AclPowerThrottlingState {
  ULONG Version;
  ULONG ControlMask;
  ULONG StateMask;
};

void optimize_windows_game_process(long long pid, const std::string& priority, bool high_performance_gpu = false) {
  if (pid <= 0) {
    return;
  }
  DWORD priority_class = ABOVE_NORMAL_PRIORITY_CLASS;
  if (priority == "low") {
    priority_class = IDLE_PRIORITY_CLASS;
  } else if (priority == "below_normal") {
    priority_class = BELOW_NORMAL_PRIORITY_CLASS;
  } else if (priority == "above_normal") {
    priority_class = ABOVE_NORMAL_PRIORITY_CLASS;
  } else if (priority == "high") {
    priority_class = HIGH_PRIORITY_CLASS;
  } else if (priority == "normal") {
    priority_class = ABOVE_NORMAL_PRIORITY_CLASS;
  }
  HANDLE process = OpenProcess(PROCESS_SET_INFORMATION | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, static_cast<DWORD>(pid));
  if (process == nullptr) {
    return;
  }
  SetPriorityClass(process, priority_class);
  const auto set_process_information = resolve_set_process_information();
  if (set_process_information != nullptr) {
    ULONG memory_priority = 5;
    set_process_information(process, 0, &memory_priority, sizeof(memory_priority));
    AclPowerThrottlingState throttling{1, 5, 0};
    set_process_information(process, 4, &throttling, sizeof(throttling));
  }
  if (high_performance_gpu) {
    wchar_t image_path[32768] = {0};
    DWORD image_length = static_cast<DWORD>(sizeof(image_path) / sizeof(image_path[0]));
    if (QueryFullProcessImageNameW(process, 0, image_path, &image_length)) {
      apply_windows_gpu_preference(wide_to_utf8(std::wstring(image_path, image_length)), true);
    }
  }
  CloseHandle(process);
}

void trim_current_process_working_set() {
  SetProcessWorkingSetSize(GetCurrentProcess(), static_cast<SIZE_T>(-1), static_cast<SIZE_T>(-1));
}
#else
void optimize_windows_game_process(long long pid, const std::string& priority, bool high_performance_gpu = false) {
  (void)pid;
  (void)priority;
  (void)high_performance_gpu;
}

void trim_current_process_working_set() {}
#endif

std::string to_lower_ascii(std::string value) {
  for (char& ch : value) {
    if (ch >= 'A' && ch <= 'Z') {
      ch = static_cast<char>(ch - 'A' + 'a');
    }
  }
  return value;
}

std::string trim_ascii(const std::string& value) {
  std::size_t begin = 0;
  while (begin < value.size() && (value[begin] == ' ' || value[begin] == '\n' || value[begin] == '\r' || value[begin] == '\t')) {
    ++begin;
  }
  std::size_t end = value.size();
  while (end > begin && (value[end - 1] == ' ' || value[end - 1] == '\n' || value[end - 1] == '\r' || value[end - 1] == '\t')) {
    --end;
  }
  return value.substr(begin, end - begin);
}

std::string url_encode(const std::string& value) {
  static const char* kHex = "0123456789ABCDEF";
  std::string encoded;
  encoded.reserve(value.size() * 2);
  for (const unsigned char ch : value) {
    const bool unreserved = (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') ||
                            ch == '-' || ch == '_' || ch == '.' || ch == '~';
    if (unreserved) {
      encoded += static_cast<char>(ch);
    } else {
      encoded += '%';
      encoded += kHex[ch >> 4];
      encoded += kHex[ch & 0x0F];
    }
  }
  return encoded;
}

[[maybe_unused]] std::string curl_config_escape(const std::string& value) {
  std::string escaped;
  escaped.reserve(value.size() + 8);
  for (const char ch : value) {
    if (ch == '\\' || ch == '"') {
      escaped += '\\';
    }
    escaped += ch;
  }
  return escaped;
}

std::string hex_encode(const std::uint8_t* data, std::size_t size) {
  static const char* kHex = "0123456789abcdef";
  std::string output;
  output.reserve(size * 2);
  for (std::size_t index = 0; index < size; ++index) {
    output += kHex[data[index] >> 4];
    output += kHex[data[index] & 0x0F];
  }
  return output;
}

std::array<std::uint8_t, 20> sha1_bytes(std::string_view input) {
  std::uint32_t h0 = 0x67452301;
  std::uint32_t h1 = 0xEFCDAB89;
  std::uint32_t h2 = 0x98BADCFE;
  std::uint32_t h3 = 0x10325476;
  std::uint32_t h4 = 0xC3D2E1F0;
  auto left_rotate = [](std::uint32_t value, std::uint32_t bits) {
    return (value << bits) | (value >> (32 - bits));
  };
  const std::uint64_t bit_length = static_cast<std::uint64_t>(input.size()) * 8;
  std::string message(input);
  message.push_back(static_cast<char>(0x80));
  while ((message.size() % 64) != 56) {
    message.push_back(static_cast<char>(0));
  }
  for (int shift = 56; shift >= 0; shift -= 8) {
    message.push_back(static_cast<char>((bit_length >> shift) & 0xFF));
  }
  for (std::size_t offset = 0; offset < message.size(); offset += 64) {
    std::uint32_t words[80] = {};
    for (int index = 0; index < 16; ++index) {
      const auto* block = reinterpret_cast<const unsigned char*>(message.data() + offset + index * 4);
      words[index] = (static_cast<std::uint32_t>(block[0]) << 24) | (static_cast<std::uint32_t>(block[1]) << 16) |
                     (static_cast<std::uint32_t>(block[2]) << 8) | static_cast<std::uint32_t>(block[3]);
    }
    for (int index = 16; index < 80; ++index) {
      words[index] = left_rotate(words[index - 3] ^ words[index - 8] ^ words[index - 14] ^ words[index - 16], 1);
    }
    std::uint32_t a = h0;
    std::uint32_t b = h1;
    std::uint32_t c = h2;
    std::uint32_t d = h3;
    std::uint32_t e = h4;
    for (int index = 0; index < 80; ++index) {
      std::uint32_t f = 0;
      std::uint32_t k = 0;
      if (index < 20) {
        f = (b & c) | ((~b) & d);
        k = 0x5A827999;
      } else if (index < 40) {
        f = b ^ c ^ d;
        k = 0x6ED9EBA1;
      } else if (index < 60) {
        f = (b & c) | (b & d) | (c & d);
        k = 0x8F1BBCDC;
      } else {
        f = b ^ c ^ d;
        k = 0xCA62C1D6;
      }
      const std::uint32_t temp = left_rotate(a, 5) + f + e + k + words[index];
      e = d;
      d = c;
      c = left_rotate(b, 30);
      b = a;
      a = temp;
    }
    h0 += a;
    h1 += b;
    h2 += c;
    h3 += d;
    h4 += e;
  }
  std::array<std::uint8_t, 20> digest{};
  const std::uint32_t words[5] = {h0, h1, h2, h3, h4};
  for (int index = 0; index < 5; ++index) {
    digest[index * 4] = static_cast<std::uint8_t>((words[index] >> 24) & 0xFF);
    digest[index * 4 + 1] = static_cast<std::uint8_t>((words[index] >> 16) & 0xFF);
    digest[index * 4 + 2] = static_cast<std::uint8_t>((words[index] >> 8) & 0xFF);
    digest[index * 4 + 3] = static_cast<std::uint8_t>(words[index] & 0xFF);
  }
  return digest;
}

std::string sha1_hex(std::string_view input) {
  const auto digest = sha1_bytes(input);
  return hex_encode(digest.data(), digest.size());
}

std::string base64url_encode(const std::uint8_t* data, std::size_t size) {
  static const char* kTable = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
  std::string output;
  output.reserve(((size + 2) / 3) * 4);
  for (std::size_t index = 0; index < size; index += 3) {
    const std::uint32_t first = data[index];
    const std::uint32_t second = index + 1 < size ? data[index + 1] : 0;
    const std::uint32_t third = index + 2 < size ? data[index + 2] : 0;
    const std::uint32_t chunk = (first << 16) | (second << 8) | third;
    output += kTable[(chunk >> 18) & 0x3F];
    output += kTable[(chunk >> 12) & 0x3F];
    if (index + 1 < size) {
      output += kTable[(chunk >> 6) & 0x3F];
    }
    if (index + 2 < size) {
      output += kTable[chunk & 0x3F];
    }
  }
  return output;
}

std::string base64_encode_std(const std::uint8_t* data, std::size_t size) {
  static const char* kTable = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string output;
  output.reserve(((size + 2) / 3) * 4);
  for (std::size_t index = 0; index < size; index += 3) {
    const std::uint32_t first = data[index];
    const std::uint32_t second = index + 1 < size ? data[index + 1] : 0;
    const std::uint32_t third = index + 2 < size ? data[index + 2] : 0;
    const std::uint32_t chunk = (first << 16) | (second << 8) | third;
    output += kTable[(chunk >> 18) & 0x3F];
    output += kTable[(chunk >> 12) & 0x3F];
    output += index + 1 < size ? kTable[(chunk >> 6) & 0x3F] : '=';
    output += index + 2 < size ? kTable[chunk & 0x3F] : '=';
  }
  return output;
}

bool base64_decode_std(const std::string& input, std::vector<std::uint8_t>& output) {
  output.clear();
  if (input.empty() || input.size() % 4 != 0 || input.size() > 8 * 1024 * 1024) {
    return false;
  }
  auto value_of = [](unsigned char ch) -> int {
    if (ch >= 'A' && ch <= 'Z') return ch - 'A';
    if (ch >= 'a' && ch <= 'z') return ch - 'a' + 26;
    if (ch >= '0' && ch <= '9') return ch - '0' + 52;
    if (ch == '+') return 62;
    if (ch == '/') return 63;
    return -1;
  };
  output.reserve((input.size() / 4) * 3);
  for (std::size_t index = 0; index < input.size(); index += 4) {
    const bool last = index + 4 == input.size();
    const int a = value_of(static_cast<unsigned char>(input[index]));
    const int b = value_of(static_cast<unsigned char>(input[index + 1]));
    const int c = input[index + 2] == '=' ? 0 : value_of(static_cast<unsigned char>(input[index + 2]));
    const int d = input[index + 3] == '=' ? 0 : value_of(static_cast<unsigned char>(input[index + 3]));
    if (a < 0 || b < 0 || c < 0 || d < 0) {
      return false;
    }
    if (!last && (input[index + 2] == '=' || input[index + 3] == '=')) {
      return false;
    }
    if (input[index + 2] == '=' && input[index + 3] != '=') {
      return false;
    }
    const std::uint32_t chunk = (static_cast<std::uint32_t>(a) << 18) | (static_cast<std::uint32_t>(b) << 12) |
                                (static_cast<std::uint32_t>(c) << 6) | static_cast<std::uint32_t>(d);
    output.push_back(static_cast<std::uint8_t>((chunk >> 16) & 0xFF));
    if (input[index + 2] != '=') {
      output.push_back(static_cast<std::uint8_t>((chunk >> 8) & 0xFF));
    }
    if (input[index + 3] != '=') {
      output.push_back(static_cast<std::uint8_t>(chunk & 0xFF));
    }
  }
  return true;
}

std::array<std::uint8_t, 32> sha256_bytes(std::string_view input) {
  static constexpr std::array<std::uint32_t, 64> kRound = {
      0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
      0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
      0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
      0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
      0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
      0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
      0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
      0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
  std::uint32_t hash[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
                           0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
  auto rotate_right = [](std::uint32_t value, std::uint32_t bits) {
    return (value >> bits) | (value << (32 - bits));
  };
  const std::uint64_t bit_length = static_cast<std::uint64_t>(input.size()) * 8;
  std::string message(input);
  message.push_back(static_cast<char>(0x80));
  while ((message.size() % 64) != 56) {
    message.push_back(static_cast<char>(0));
  }
  for (int shift = 56; shift >= 0; shift -= 8) {
    message.push_back(static_cast<char>((bit_length >> shift) & 0xFF));
  }
  for (std::size_t offset = 0; offset < message.size(); offset += 64) {
    std::uint32_t words[64] = {};
    for (int index = 0; index < 16; ++index) {
      const auto* block = reinterpret_cast<const unsigned char*>(message.data() + offset + index * 4);
      words[index] = (static_cast<std::uint32_t>(block[0]) << 24) | (static_cast<std::uint32_t>(block[1]) << 16) |
                     (static_cast<std::uint32_t>(block[2]) << 8) | static_cast<std::uint32_t>(block[3]);
    }
    for (int index = 16; index < 64; ++index) {
      const std::uint32_t s0 =
          rotate_right(words[index - 15], 7) ^ rotate_right(words[index - 15], 18) ^ (words[index - 15] >> 3);
      const std::uint32_t s1 = rotate_right(words[index - 2], 17) ^ rotate_right(words[index - 2], 19) ^ (words[index - 2] >> 10);
      words[index] = words[index - 16] + s0 + words[index - 7] + s1;
    }
    std::uint32_t a = hash[0];
    std::uint32_t b = hash[1];
    std::uint32_t c = hash[2];
    std::uint32_t d = hash[3];
    std::uint32_t e = hash[4];
    std::uint32_t f = hash[5];
    std::uint32_t g = hash[6];
    std::uint32_t h = hash[7];
    for (int index = 0; index < 64; ++index) {
      const std::uint32_t s1 = rotate_right(e, 6) ^ rotate_right(e, 11) ^ rotate_right(e, 25);
      const std::uint32_t ch = (e & f) ^ ((~e) & g);
      const std::uint32_t temp1 = h + s1 + ch + kRound[index] + words[index];
      const std::uint32_t s0 = rotate_right(a, 2) ^ rotate_right(a, 13) ^ rotate_right(a, 22);
      const std::uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
      const std::uint32_t temp2 = s0 + maj;
      h = g;
      g = f;
      f = e;
      e = d + temp1;
      d = c;
      c = b;
      b = a;
      a = temp1 + temp2;
    }
    hash[0] += a;
    hash[1] += b;
    hash[2] += c;
    hash[3] += d;
    hash[4] += e;
    hash[5] += f;
    hash[6] += g;
    hash[7] += h;
  }
  std::array<std::uint8_t, 32> digest{};
  for (int index = 0; index < 8; ++index) {
    digest[index * 4] = static_cast<std::uint8_t>((hash[index] >> 24) & 0xFF);
    digest[index * 4 + 1] = static_cast<std::uint8_t>((hash[index] >> 16) & 0xFF);
    digest[index * 4 + 2] = static_cast<std::uint8_t>((hash[index] >> 8) & 0xFF);
    digest[index * 4 + 3] = static_cast<std::uint8_t>(hash[index] & 0xFF);
  }
  return digest;
}

std::string random_pkce_token(std::size_t byte_count) {
  std::random_device device;
  const std::uint64_t clock = static_cast<std::uint64_t>(
      std::chrono::high_resolution_clock::now().time_since_epoch().count());
  std::uint64_t seed = clock ^ (static_cast<std::uint64_t>(device()) << 32) ^ static_cast<std::uint64_t>(device());
  seed ^= static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(&seed));
  std::mt19937_64 generator(seed);
  std::vector<std::uint8_t> bytes(byte_count);
  for (auto& item : bytes) {
    item = static_cast<std::uint8_t>(generator() & 0xFF);
  }
  return base64url_encode(bytes.data(), bytes.size());
}

bool valid_loopback_redirect(const std::string& uri) {
  const std::string localhost_prefix = "http://localhost:";
  const std::string loopback_prefix = "http://127.0.0.1:";
  std::string port;
  if (uri.rfind(localhost_prefix, 0) == 0) {
    port = uri.substr(localhost_prefix.size());
  } else if (uri.rfind(loopback_prefix, 0) == 0) {
    port = uri.substr(loopback_prefix.size());
  } else {
    return false;
  }
  if (port.empty() || port.size() > 5) {
    return false;
  }
  for (const char ch : port) {
    if (ch < '0' || ch > '9') {
      return false;
    }
  }
  return port != "0";
}

bool file_has_expected_size(const fs::path& path, std::uint64_t expected_size) {
  if (expected_size == 0) {
    return false;
  }
  std::error_code ec;
  return fs::exists(path, ec) && fs::is_regular_file(path, ec) && fs::file_size(path, ec) == expected_size;
}

bool sha1_file(const fs::path& path, std::string& digest_hex) {
  std::error_code size_ec;
  const std::uintmax_t size = fs::file_size(path, size_ec);
  if (size_ec) {
    return false;
  }
  std::ifstream input(path, std::ios::binary);
  if (!input) {
    return false;
  }
  std::string content(static_cast<std::size_t>(size), '\0');
  if (size > 0) {
    input.read(content.data(), static_cast<std::streamsize>(size));
    if (!input) {
      return false;
    }
  }
  digest_hex = sha1_hex(content);
  return true;
}

std::uint64_t directory_total_bytes(const fs::path& path) {
  std::error_code ec;
  if (!fs::exists(path, ec)) {
    return 0;
  }
  if (fs::is_regular_file(path, ec)) {
    return fs::file_size(path, ec);
  }
  std::uint64_t total = 0;
  for (const auto& entry : fs::recursive_directory_iterator(path, fs::directory_options::skip_permission_denied, ec)) {
    if (ec) {
      ec.clear();
      continue;
    }
    if (entry.is_regular_file(ec)) {
      const auto size = entry.file_size(ec);
      if (!ec) {
        total += size;
      }
    }
  }
  return total;
}

bool valid_url(const std::string& url) {
  const std::string lower = to_lower_ascii(url);
  return lower.rfind("https://", 0) == 0 || lower.rfind("http://127.0.0.1", 0) == 0 || lower.rfind("file://", 0) == 0;
}

bool valid_sha1(const std::string& value) {
  if (value.size() != 40) {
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

bool safe_relative_path(const std::string& value) {
  if (value.empty() || value.size() > 512) {
    return false;
  }
  const fs::path path(value);
  if (path.is_absolute() || path.has_root_name() || path.has_root_directory()) {
    return false;
  }
  for (const auto& part : path) {
    if (part == "..") {
      return false;
    }
  }
  return true;
}

bool run_curl_download(const std::string& url, const fs::path& target, std::string& error_message, int speed_limit_kbps = 0, const std::string& referer) {
  if (!valid_url(url)) {
    error_message = "download URL is not allowed";
    return false;
  }
  std::error_code ec;
  fs::create_directories(target.parent_path(), ec);
  if (ec) {
    error_message = "failed to create download directory";
    return false;
  }
  const fs::path part = path_utf8(target) + ".part";
  if (to_lower_ascii(url).rfind("file://", 0) == 0) {
    fs::remove(part, ec);
    std::string local_path = url.substr(7);
    if (local_path.rfind("localhost/", 0) == 0) {
      local_path = local_path.substr(9);
    }
    std::string decoded;
    decoded.reserve(local_path.size());
    const auto hex_digit = [](char ch) -> int {
      if (ch >= '0' && ch <= '9') {
        return ch - '0';
      }
      if (ch >= 'a' && ch <= 'f') {
        return ch - 'a' + 10;
      }
      if (ch >= 'A' && ch <= 'F') {
        return ch - 'A' + 10;
      }
      return -1;
    };
    for (std::size_t index = 0; index < local_path.size(); ++index) {
      if (local_path[index] == '%' && index + 2 < local_path.size()) {
        const int high = hex_digit(local_path[index + 1]);
        const int low = hex_digit(local_path[index + 2]);
        if (high >= 0 && low >= 0) {
          decoded.push_back(static_cast<char>(high * 16 + low));
          index += 2;
          continue;
        }
      }
      decoded.push_back(local_path[index]);
    }
#ifdef _WIN32
    if (decoded.size() >= 3 && decoded[0] == '/' &&
        ((decoded[1] >= 'A' && decoded[1] <= 'Z') || (decoded[1] >= 'a' && decoded[1] <= 'z')) && decoded[2] == ':') {
      decoded.erase(decoded.begin());
    }
#endif
    std::ifstream local_input(decoded, std::ios::binary);
    if (!local_input.is_open()) {
      error_message = "failed to open local file: " + url;
      return false;
    }
    std::ofstream local_output(part, std::ios::binary | std::ios::trunc);
    if (!local_output.is_open()) {
      error_message = "failed to create local download file";
      return false;
    }
    local_output << local_input.rdbuf();
    local_input.close();
    local_output.close();
    if (!local_output.good()) {
      fs::remove(part, ec);
      error_message = "failed to copy local file";
      return false;
    }
    fs::remove(target, ec);
    ec.clear();
    fs::rename(part, target, ec);
    if (ec) {
      fs::remove(part, ec);
      error_message = "failed to finalize downloaded file";
      return false;
    }
    return true;
  }
  const int single_rate_limit = std::clamp(speed_limit_kbps, 0, 102400);
  const std::string single_rate_flag =
      single_rate_limit > 0 ? " --limit-rate " + std::to_string(single_rate_limit) + "K" : "";
#ifdef _WIN32
  const std::string referer_flag = referer.empty() ? "" : " -e " + shell_quote_double(referer);
  const std::string command = "curl -fsSL -C - --retry 3 --retry-delay 1 --connect-timeout 15 --max-time 900" +
                              single_rate_flag + referer_flag + " -o " + shell_quote_double(path_utf8(part)) + " " +
                              shell_quote_double(url) + " >NUL 2>NUL";
#else
  const std::string referer_flag = referer.empty() ? "" : " -e " + shell_quote_single(referer);
  const std::string command = "curl -fsSL -C - --retry 3 --retry-delay 1 --connect-timeout 15 --max-time 900" +
                              single_rate_flag + referer_flag + " -o " + shell_quote_single(path_utf8(part)) + " " +
                              shell_quote_single(url) + " >/dev/null 2>&1";
#endif
  const int status = run_shell_command(command.c_str());
  if (status != 0 || !fs::exists(part, ec)) {
    error_message = "download failed: " + url;
    return false;
  }
  const std::uintmax_t part_bytes = fs::file_size(part, ec);
  if (ec != std::error_code{}) {
    error_message = "failed to inspect downloaded file";
    return false;
  }
  fs::remove(target, ec);
  ec.clear();
  if (part_bytes == 0) {
    fs::remove(part, ec);
    error_message = "download returned an empty file: " + url;
    return false;
  }
  fs::rename(part, target, ec);
  if (ec) {
    error_message = "failed to finalize downloaded file";
    return false;
  }
  return true;
}

bool run_resource_curl_download(AclCore* core, const std::string& url, const fs::path& part, std::string& error_message,
                                  int speed_limit_kbps, const std::string& project_id, const std::string& version_id,
                                  const std::string& kind, std::uint64_t expected_size, double start_percent) {
  if (!valid_url(url)) {
    error_message = "download URL is not allowed";
    return false;
  }
  std::error_code ec;
  fs::create_directories(part.parent_path(), ec);
  fs::remove(part, ec);
  const int rate_limit = std::clamp(speed_limit_kbps, 0, 102400);
  const std::string rate_flag = rate_limit > 0 ? " --limit-rate " + std::to_string(rate_limit) + "K" : "";
#ifdef _WIN32
  const std::string command = "curl -fsSL --retry 2 --retry-delay 1 --connect-timeout 15 --max-time 900" + rate_flag +
                              " -o " + shell_quote_double(path_utf8(part)) + " " + shell_quote_double(url) + " >NUL 2>NUL";
#else
  const std::string command = "curl -fsSL --retry 2 --retry-delay 1 --connect-timeout 15 --max-time 900" + rate_flag +
                              " -o " + shell_quote_single(path_utf8(part)) + " " + shell_quote_single(url) + " >/dev/null 2>&1";
#endif
  std::atomic<int> exit_status{0};
  std::atomic<bool> finished{false};
  std::atomic<bool> cancelled{false};
  std::thread worker([&]() {
    bool flag = false;
    const int status = run_shell_command_cancellable(command, &g_resource_install_cancel, &flag);
    exit_status.store(status, std::memory_order_relaxed);
    cancelled.store(flag, std::memory_order_relaxed);
    finished.store(true, std::memory_order_release);
  });
  const auto started_at = std::chrono::steady_clock::now();
  while (!finished.load(std::memory_order_acquire)) {
    std::this_thread::sleep_for(std::chrono::milliseconds(400));
    if (finished.load(std::memory_order_acquire)) {
      break;
    }
    const auto now = std::chrono::steady_clock::now();
    const double elapsed = std::max(0.05, std::chrono::duration<double>(now - started_at).count());
    std::uintmax_t current = 0;
    std::error_code size_ec;
    if (fs::exists(part, size_ec)) {
      current = fs::file_size(part, size_ec);
      if (size_ec) current = 0;
    }
    const std::uint64_t downloaded = static_cast<std::uint64_t>(current);
    const double speed = static_cast<double>(downloaded) / elapsed;
    double percent = 0.0;
    if (expected_size > 0) {
      percent = start_percent + (99.0 - start_percent) * std::min(1.0, static_cast<double>(downloaded) / static_cast<double>(expected_size));
    } else {
      percent = std::min(95.0, start_percent + std::min(40.0, static_cast<double>(downloaded) / (64.0 * 1024.0)));
    }
    emit_event(core, "resource.install.progress",
               {{"projectId", project_id}, {"versionId", version_id}, {"kind", kind}, {"phase", "downloading"},
                {"percent", percent}, {"downloadedBytes", downloaded},
                {"totalBytes", expected_size > 0 ? expected_size : static_cast<std::uint64_t>(0)},
                {"speedBytesPerSecond", speed}, {"label", "正在下载资源"}});
  }
  worker.join();
  if (cancelled.load(std::memory_order_relaxed) || g_resource_install_cancel.load()) {
    fs::remove(part, ec);
    error_message = "CANCELLED";
    return false;
  }
  if (exit_status.load(std::memory_order_relaxed) != 0 || !fs::exists(part, ec)) {
    fs::remove(part, ec);
    error_message = "download failed: " + url;
    return false;
  }
  const std::uintmax_t bytes = fs::file_size(part, ec);
  if (ec || bytes == 0) {
    fs::remove(part, ec);
    error_message = "download returned an empty file: " + url;
    return false;
  }
  emit_event(core, "resource.install.progress",
             {{"projectId", project_id}, {"versionId", version_id}, {"kind", kind}, {"phase", "verifying"},
              {"percent", 99.0}, {"downloadedBytes", static_cast<std::uint64_t>(bytes)},
              {"totalBytes", expected_size > 0 ? expected_size : static_cast<std::uint64_t>(bytes)},
              {"speedBytesPerSecond", 0.0}, {"label", "正在校验资源"}});
  return true;
}

bool file_matches_sha1(const fs::path& path, const std::string& expected_sha1, std::uint64_t expected_size) {
  std::error_code ec;
  if (!fs::exists(path, ec) || !fs::is_regular_file(path, ec)) {
    return false;
  }
  if (expected_size > 0 && fs::file_size(path, ec) != expected_size) {
    return false;
  }
  if (!expected_sha1.empty()) {
    std::string digest;
    if (!sha1_file(path, digest) || to_lower_ascii(digest) != to_lower_ascii(expected_sha1)) {
      return false;
    }
  }
  return true;
}

#ifdef _WIN32
[[maybe_unused]] std::string resource_reuse_env_path(const wchar_t* name) {
  const DWORD needed = GetEnvironmentVariableW(name, nullptr, 0);
  if (needed == 0) {
    return {};
  }
  std::wstring value(needed, L'\0');
  const DWORD written = GetEnvironmentVariableW(name, value.data(), needed);
  if (written == 0 || written >= needed) {
    return {};
  }
  value.resize(written);
  return wide_to_utf8(value);
}
#endif

#ifdef _WIN32
#pragma pack(push, 1)
struct AclMountPointReparseBuffer {
  DWORD reparse_tag;
  WORD reparse_data_length;
  WORD reserved;
  WORD substitute_name_offset;
  WORD substitute_name_length;
  WORD print_name_offset;
  WORD print_name_length;
  WCHAR path_buffer[1];
};
#pragma pack(pop)
#endif

bool create_directory_redirect(const fs::path& link, const fs::path& target) {
#ifdef _WIN32
  if (GetFileAttributesW(link.c_str()) != INVALID_FILE_ATTRIBUTES) {
    return false;
  }
  std::error_code canon_ec;
  fs::path absolute_target = fs::weakly_canonical(target, canon_ec);
  if (canon_ec) {
    absolute_target = fs::absolute(target, canon_ec);
  }
  if (canon_ec) {
    return false;
  }
  const std::wstring print_name = absolute_target.native();
  const std::wstring substitute_name = L"\\??\\" + print_name;
  if (!CreateDirectoryW(link.c_str(), nullptr)) {
    return false;
  }
  const std::size_t path_chars = substitute_name.size() + 1 + print_name.size() + 1;
  const std::size_t data_length = 8 + path_chars * sizeof(WCHAR);
  if (data_length > MAXIMUM_REPARSE_DATA_BUFFER_SIZE) {
    RemoveDirectoryW(link.c_str());
    return false;
  }
  std::vector<unsigned char> buffer(sizeof(DWORD) + sizeof(WORD) * 2 + data_length, 0);
  auto* reparse = reinterpret_cast<AclMountPointReparseBuffer*>(buffer.data());
  reparse->reparse_tag = IO_REPARSE_TAG_MOUNT_POINT;
  reparse->reparse_data_length = static_cast<WORD>(data_length);
  reparse->reserved = 0;
  reparse->substitute_name_offset = 0;
  reparse->substitute_name_length = static_cast<WORD>(substitute_name.size() * sizeof(WCHAR));
  reparse->print_name_offset = static_cast<WORD>((substitute_name.size() + 1) * sizeof(WCHAR));
  reparse->print_name_length = static_cast<WORD>(print_name.size() * sizeof(WCHAR));
  std::memcpy(reparse->path_buffer, substitute_name.c_str(), (substitute_name.size() + 1) * sizeof(WCHAR));
  std::memcpy(reparse->path_buffer + substitute_name.size() + 1, print_name.c_str(),
              (print_name.size() + 1) * sizeof(WCHAR));
  HANDLE handle = CreateFileW(link.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                              FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_BACKUP_SEMANTICS, nullptr);
  if (handle == INVALID_HANDLE_VALUE) {
    RemoveDirectoryW(link.c_str());
    return false;
  }
  DWORD returned = 0;
  const BOOL ok = DeviceIoControl(handle, FSCTL_SET_REPARSE_POINT, buffer.data(),
                                  static_cast<DWORD>(buffer.size()), nullptr, 0, &returned, nullptr);
  CloseHandle(handle);
  if (!ok) {
    RemoveDirectoryW(link.c_str());
    return false;
  }
  return true;
#else
  std::error_code ec;
  fs::path absolute_target = fs::weakly_canonical(target, ec);
  if (ec) {
    absolute_target = fs::absolute(target, ec);
  }
  if (ec) {
    return false;
  }
  fs::create_directory_symlink(absolute_target, link, ec);
  return !ec;
#endif
}

bool list_directory_file_names(const fs::path& dir, std::set<std::string>& names) {
  std::error_code ec;
  fs::directory_iterator iterator(dir, fs::directory_options::skip_permission_denied, ec);
  if (ec) {
    return false;
  }
  const fs::directory_iterator end;
  while (iterator != end) {
    const fs::directory_entry& entry = *iterator;
    std::error_code type_ec;
    if (entry.is_regular_file(type_ec) && !type_ec) {
      names.insert(lowercase_ascii(path_utf8(entry.path().filename())));
    }
    iterator.increment(ec);
    if (ec) {
      return false;
    }
  }
  return true;
}

std::vector<fs::path> collect_resource_reuse_roots(const AclCore* core) {
  std::vector<fs::path> roots;
  const char* disable_reuse = std::getenv("ACL_DISABLE_RESOURCE_REUSE");
  if (disable_reuse != nullptr && disable_reuse[0] == '1') {
    return roots;
  }
  std::error_code ec;
  const fs::path own = java_dir(core);
  if (!fs::is_directory(own, ec)) {
    return roots;
  }
  bool has_installed_version = false;
  const fs::path versions_root = own / "versions";
  for (const auto& entry : fs::directory_iterator(versions_root, fs::directory_options::skip_permission_denied, ec)) {
    if (ec) {
      break;
    }
    std::error_code type_ec;
    if (entry.is_directory(type_ec) && !type_ec && fs::is_regular_file(entry.path() / "version.json", type_ec)) {
      has_installed_version = true;
      break;
    }
  }
  if (!has_installed_version) {
    return roots;
  }
  fs::path canonical = fs::weakly_canonical(own, ec);
  if (!ec) {
    roots.push_back(canonical);
  } else {
    roots.push_back(own);
  }
  return roots;
}

bool try_link_reused_file(const fs::path& source, const fs::path& target, const std::string& sha1, std::uint64_t size,
                          std::uint64_t& reused_bytes, bool verify_sha1 = true) {
  std::error_code ec;
  if (!fs::is_regular_file(source, ec) || ec) {
    return false;
  }
  if (!target.empty() && fs::is_regular_file(target, ec) && !ec) {
    std::error_code same_ec;
    if (fs::equivalent(source, target, same_ec) && !same_ec) {
      reused_bytes += size > 0 ? size : static_cast<std::uint64_t>(fs::file_size(target, same_ec));
      return true;
    }
  }
  const std::uint64_t source_size = size > 0 ? size : 0;
  if (source_size > 0) {
    std::error_code size_ec;
    if (!fs::exists(source, size_ec) || fs::file_size(source, size_ec) != source_size) {
      return false;
    }
  }
  if ((source_size == 0 || verify_sha1) && !file_matches_sha1(source, sha1, source_size)) {
    return false;
  }
  const fs::path parent = target.parent_path();
  if (!parent.empty()) {
    std::error_code dir_ec;
    if (!fs::is_directory(parent, dir_ec)) {
      static std::mutex reuse_dir_mutex;
      std::lock_guard<std::mutex> lock(reuse_dir_mutex);
      fs::create_directories(parent, ec);
      if (ec) {
        return false;
      }
    }
  }
  ec.clear();
  fs::create_hard_link(source, target, ec);
  if (ec) {
    ec.clear();
    fs::remove(target, ec);
    ec.clear();
    fs::create_hard_link(source, target, ec);
  }
  if (ec) {
    ec.clear();
    fs::copy_file(source, target, fs::copy_options::overwrite_existing, ec);
    if (ec) {
      std::error_code clean_ec;
      fs::remove(target, clean_ec);
      return false;
    }
  }
  std::uint64_t reused_size = source_size;
  if (reused_size == 0) {
    std::error_code size_ec;
    const std::uintmax_t actual = fs::file_size(target, size_ec);
    if (size_ec) {
      return false;
    }
    reused_size = static_cast<std::uint64_t>(actual);
  }
  reused_bytes += reused_size;
  return true;
}

bool try_reuse_relative_file(const std::vector<fs::path>& roots, const std::string& relative, const fs::path& target,
                             const std::string& sha1, std::uint64_t size, std::uint64_t& reused_bytes,
                             bool verify_sha1 = false) {
  if (relative.empty()) {
    return false;
  }
  const fs::path relative_path = path_from_utf8(relative);
  for (const auto& root : roots) {
    if (try_link_reused_file(root / relative_path, target, sha1, size, reused_bytes, verify_sha1)) {
      return true;
    }
  }
  return false;
}

bool try_reuse_client_jar(const std::vector<fs::path>& roots, const std::string& id, const fs::path& target,
                          const std::string& sha1, std::uint64_t size, std::uint64_t& reused_bytes) {
  if (try_reuse_relative_file(roots, "versions/" + id + "/" + id + ".jar", target, sha1, size, reused_bytes, false)) {
    return true;
  }
  struct VersionJarCandidate {
    fs::path jar;
    bool same_base = false;
  };
  const std::string id_lower = lowercase_ascii(id);
  std::vector<VersionJarCandidate> candidates;
  for (const auto& root : roots) {
    std::error_code ec;
    const fs::path versions = root / "versions";
    if (!fs::is_directory(versions, ec)) {
      continue;
    }
    int inspected = 0;
    fs::directory_iterator iterator(versions, fs::directory_options::skip_permission_denied, ec);
    for (const auto& entry : iterator) {
      if (ec || inspected >= 64) {
        break;
      }
      if (!entry.is_directory(ec)) {
        continue;
      }
      ++inspected;
      const std::string folder = path_utf8(entry.path().filename());
      const std::string folder_lower = lowercase_ascii(folder);
      const bool same_base = folder_lower == id_lower ||
                             ((folder_lower.rfind(id_lower + "-", 0) == 0 || folder_lower.rfind(id_lower + "_", 0) == 0) &&
                              folder_lower.size() > id_lower.size() + 1);
      candidates.push_back({entry.path() / path_from_utf8(folder + ".jar"), same_base});
    }
  }
  std::stable_sort(candidates.begin(), candidates.end(),
                   [](const VersionJarCandidate& left, const VersionJarCandidate& right) {
                     return left.same_base && !right.same_base;
                   });
  for (const auto& candidate : candidates) {
    if (try_link_reused_file(candidate.jar, target, sha1, size, reused_bytes, !candidate.same_base)) {
      return true;
    }
  }
  return false;
}

bool ensure_verified_file(const std::string& url, const fs::path& target, const std::string& expected_sha1, std::uint64_t expected_size,
                          bool& downloaded, std::string& error_message, int speed_limit_kbps = 0) {
  downloaded = false;
  if (file_matches_sha1(target, expected_sha1, expected_size)) {
    return true;
  }
  if (!run_curl_download(url, target, error_message, speed_limit_kbps)) {
    return false;
  }
  if (!expected_sha1.empty() || expected_size > 0) {
    if (!file_matches_sha1(target, expected_sha1, expected_size)) {
      std::error_code remove_ec;
      fs::remove(target, remove_ec);
      fs::remove(path_utf8(target) + ".part", remove_ec);
      error_message = "downloaded file failed SHA-1 or size verification: " + path_utf8(target.filename());
      return false;
    }
  }
  downloaded = true;
  return true;
}

struct LibraryDownload {
  std::string relative_path;
  std::string url;
  std::string sha1;
  std::uint64_t size = 0;
  bool native = false;
};

bool rules_allow(const nlohmann::json& rules) {
  if (!rules.is_array() || rules.empty()) {
    return true;
  }
  bool allowed = false;
  std::string host_os = "linux";
#if defined(_WIN32)
  host_os = "windows";
#elif defined(__APPLE__)
  host_os = "osx";
#endif
  std::string host_arch = "x86_64";
#if defined(__aarch64__) || defined(_M_ARM64)
  host_arch = "arm64";
#endif
  for (const auto& rule : rules) {
    if (!rule.is_object()) {
      continue;
    }
    bool matches = true;
    if (rule.contains("os") && rule["os"].is_object()) {
      const auto& os = rule["os"];
      if (os.contains("name") && os["name"].is_string() && os["name"].get<std::string>() != host_os) {
        matches = false;
      }
      if (os.contains("arch") && os["arch"].is_string()) {
        const std::string required_arch = os["arch"].get<std::string>();
        if (required_arch == "x86") {
          matches = false;
        } else if (required_arch != host_arch) {
          matches = false;
        }
      }
    }
    if (rule.contains("features") && rule["features"].is_object()) {
      for (auto it = rule["features"].begin(); it != rule["features"].end(); ++it) {
        if (it.value().is_boolean() && it.value().get<bool>()) {
          matches = false;
        }
      }
    }
    if (matches) {
      const std::string action = rule.value("action", "allow");
      allowed = action != "disallow" && action != "deny";
    }
  }
  return allowed;
}

bool collect_library_downloads(const nlohmann::json& metadata, std::vector<LibraryDownload>& libraries, std::string& error_message) {
  if (!metadata.contains("libraries") || !metadata["libraries"].is_array()) {
    return true;
  }
  for (const auto& library : metadata["libraries"]) {
    if (!library.is_object()) {
      continue;
    }
    if (library.contains("rules") && !rules_allow(library["rules"])) {
      continue;
    }
    if (!library.contains("downloads") || !library["downloads"].is_object()) {
      continue;
    }
    const auto& downloads = library["downloads"];
    if (downloads.contains("artifact") && downloads["artifact"].is_object()) {
      const auto& artifact = downloads["artifact"];
      const std::string path = artifact.value("path", "");
      const std::string url = artifact.value("url", "");
      if (!safe_relative_path(path) || !valid_url(url)) {
        error_message = "library metadata contains an unsafe path or URL";
        return false;
      }
      LibraryDownload item;
      item.relative_path = path;
      item.url = url;
      item.sha1 = artifact.value("sha1", "");
      item.size = artifact.value("size", 0ULL);
      const std::string name = library.value("name", "");
      item.native = name.find(":natives-") != std::string::npos || path.find("-natives-") != std::string::npos;
      libraries.push_back(std::move(item));
    }
    if (library.contains("natives") && library["natives"].is_object() && downloads.contains("classifiers") &&
        downloads["classifiers"].is_object()) {
      std::string native_os = "linux";
#ifdef _WIN32
      native_os = "windows";
#elif defined(__APPLE__)
      native_os = "osx";
#endif
      const std::string classifier = library["natives"].value(native_os, "");
      if (!classifier.empty() && downloads["classifiers"].contains(classifier) &&
          downloads["classifiers"][classifier].is_object()) {
        const auto& artifact = downloads["classifiers"][classifier];
        const std::string path = artifact.value("path", "");
        const std::string url = artifact.value("url", "");
        if (safe_relative_path(path) && valid_url(url)) {
          LibraryDownload item;
          item.relative_path = path;
          item.url = url;
          item.sha1 = artifact.value("sha1", "");
          item.size = artifact.value("size", 0ULL);
          item.native = true;
          libraries.push_back(std::move(item));
        }
      }
    }
  }
  return true;
}

struct BatchTask {
  std::string url;
  std::string target;
  std::string sha1;
  std::uint64_t size = 0;
  bool native = false;
  std::string alt_url{};
  std::vector<std::string> extra_urls{};
};

std::vector<std::string> task_download_urls(const BatchTask& task) {
  std::vector<std::string> urls;
  if (!task.url.empty()) {
    urls.push_back(task.url);
  }
  if (!task.alt_url.empty() && std::find(urls.begin(), urls.end(), task.alt_url) == urls.end()) {
    urls.push_back(task.alt_url);
  }
  for (const auto& url : task.extra_urls) {
    if (!url.empty() && std::find(urls.begin(), urls.end(), url) == urls.end()) {
      urls.push_back(url);
    }
  }
  return urls;
}

[[maybe_unused]] bool task_advance_url(BatchTask& task) {
  std::vector<std::string> urls = task_download_urls(task);
  if (urls.size() <= 1) {
    return false;
  }
  task.url = urls[1];
  task.alt_url.clear();
  task.extra_urls.clear();
  for (std::size_t index = 2; index < urls.size(); ++index) {
    task.extra_urls.push_back(urls[index]);
  }
  return true;
}

void set_task_download_urls(BatchTask& task, const std::string& original_url, const std::vector<std::string>& sources) {
  std::vector<std::string> urls = candidate_download_urls(original_url, sources);
  if (urls.empty()) {
    task.url = original_url;
    return;
  }
  task.url = urls[0];
  if (urls.size() > 1) {
    task.alt_url = urls[1];
    for (std::size_t index = 2; index < urls.size(); ++index) {
      task.extra_urls.push_back(urls[index]);
    }
  }
}

int effective_download_concurrency(AclCore* core) {
  if (core == nullptr) {
    return 64;
  }
  AppConfig config;
  AclResult error{};
  if (!load_config(core, config, error)) {
    return 64;
  }
  return std::clamp(config.downloadConcurrency, 1, 128);
}

int effective_download_speed_limit(AclCore* core) {
  if (core == nullptr) {
    return 0;
  }
  AppConfig config;
  AclResult error{};
  if (!load_config(core, config, error)) {
    return 0;
  }
  return std::clamp(config.downloadSpeedLimitKbps, 0, 102400);
}

using BatchProgressCallback = std::function<void(std::uint64_t, std::uint64_t, double)>;

bool batch_download_cancelled(const std::atomic<bool>* cancel_flag) {
  return cancel_flag != nullptr && cancel_flag->load();
}

bool finalize_batch_task(const BatchTask& task, std::uint64_t& actual_size) {
  std::error_code ec;
  const fs::path target(task.target);
  const fs::path part(task.target + ".part");
  if (file_matches_sha1(target, task.sha1, task.size)) {
    fs::remove(part, ec);
    actual_size = task.size > 0 ? task.size : static_cast<std::uint64_t>(fs::file_size(target, ec));
    return true;
  }
  if (file_matches_sha1(part, task.sha1, task.size)) {
    fs::remove(target, ec);
    ec.clear();
    fs::rename(part, target, ec);
    if (ec) {
      return false;
    }
    actual_size = task.size > 0 ? task.size : static_cast<std::uint64_t>(fs::file_size(target, ec));
    return true;
  }
  fs::remove(target, ec);
  ec.clear();
  fs::remove(part, ec);
  return false;
}

std::string url_host_key(const std::string& url) {
  const std::size_t scheme = url.find("://");
  if (scheme == std::string::npos) {
    return {};
  }
  const std::size_t start = scheme + 3;
  const std::size_t slash = url.find('/', start);
  return lowercase_ascii(url.substr(start, slash == std::string::npos ? std::string::npos : slash - start));
}

std::string resolve_mirror_direct_url(const std::string& url) {
  if (url.rfind("http://", 0) != 0 && url.rfind("https://", 0) != 0) {
    return {};
  }
  const std::string host_key = url_host_key(url);
  if (host_key.find("bangbang93.com") == std::string::npos) {
    return {};
  }
  static std::atomic<std::uint64_t> redirect_counter{0};
  std::error_code ec;
  const fs::path base = fs::temp_directory_path() /
                        ("acl-redirect-" + std::to_string(redirect_counter.fetch_add(1) + 1));
  const fs::path header_path = path_from_utf8(path_utf8(base) + ".hdr");
  const fs::path body_path = path_from_utf8(path_utf8(base) + ".body");
  fs::remove(header_path, ec);
  ec.clear();
  fs::remove(body_path, ec);
  ec.clear();
#ifdef _WIN32
  const std::string quoted_header = shell_quote_double(path_utf8(header_path));
  const std::string quoted_body = shell_quote_double(path_utf8(body_path));
  const std::string quoted_url = shell_quote_double(url);
  const std::string redirect = " >NUL 2>NUL";
#else
  const std::string quoted_header = shell_quote_single(path_utf8(header_path));
  const std::string quoted_body = shell_quote_single(path_utf8(body_path));
  const std::string quoted_url = shell_quote_single(url);
  const std::string redirect = " >/dev/null 2>&1";
#endif
  const std::string command = "curl -sS --connect-timeout 4 --max-time 8 -D " + quoted_header + " -o " +
                              quoted_body + " " + quoted_url + redirect;
  const int status = run_shell_command(command.c_str());
  std::string location;
  if (status == 0) {
    std::ifstream input(header_path, std::ios::binary);
    std::string line;
    while (std::getline(input, line)) {
      const std::string trimmed = trim_ascii(line);
      const std::string lower = lowercase_ascii(trimmed);
      if (lower.rfind("location:", 0) == 0) {
        location = trim_ascii(trimmed.substr(9));
      }
    }
  }
  fs::remove(header_path, ec);
  fs::remove(body_path, ec);
  if (location.rfind("https://", 0) != 0 && location.rfind("http://", 0) != 0) {
    return {};
  }
  return location;
}


bool url_accepts_ranges(const std::string& url) {
  if (url.rfind("http://", 0) != 0 && url.rfind("https://", 0) != 0) {
    return false;
  }
  const std::string host_key = url_host_key(url);
  static std::mutex range_cache_mutex;
  static std::map<std::string, bool> range_cache;
  if (!host_key.empty()) {
    std::lock_guard<std::mutex> lock(range_cache_mutex);
    const auto found = range_cache.find(host_key);
    if (found != range_cache.end()) {
      return found->second;
    }
  }
  static std::atomic<std::uint64_t> range_counter{0};
  std::error_code ec;
  const fs::path base = fs::temp_directory_path() / ("acl-range-" + std::to_string(range_counter.fetch_add(1) + 1));
  const fs::path header_path = path_from_utf8(path_utf8(base) + ".hdr");
  const fs::path body_path = path_from_utf8(path_utf8(base) + ".body");
  fs::remove(header_path, ec);
  ec.clear();
  fs::remove(body_path, ec);
  ec.clear();
#ifdef _WIN32
  const std::string quoted_header = shell_quote_double(path_utf8(header_path));
  const std::string quoted_body = shell_quote_double(path_utf8(body_path));
  const std::string quoted_url = shell_quote_double(url);
  const std::string redirect = " >NUL 2>NUL";
#else
  const std::string quoted_header = shell_quote_single(path_utf8(header_path));
  const std::string quoted_body = shell_quote_single(path_utf8(body_path));
  const std::string quoted_url = shell_quote_single(url);
  const std::string redirect = " >/dev/null 2>&1";
#endif
  const std::string command = "curl -sS -L --connect-timeout 4 --max-time 8 --range 0-0 -D " + quoted_header + " -o " +
                              quoted_body + " " + quoted_url + redirect;
  const int status = run_shell_command(command.c_str());
  bool ok = false;
  if (status == 0) {
    std::ifstream input(header_path, std::ios::binary);
    std::string line;
    while (std::getline(input, line)) {
      line = lowercase_ascii(trim_ascii(line));
      if (line.find("content-range:") == 0) {
        ok = true;
        break;
      }
    }
  }
  fs::remove(header_path, ec);
  fs::remove(body_path, ec);
  if (!host_key.empty()) {
    std::lock_guard<std::mutex> lock(range_cache_mutex);
    range_cache[host_key] = ok;
  }
  return ok;
}

constexpr std::uint64_t kChunkedDownloadMinBytes = 8ULL * 1024ULL * 1024ULL;

std::string curl_config_quoted(const std::string& value) {
  std::string out = "\"";
  for (char c : value) {
    if (c == '\\' || c == '"') {
      out.push_back('\\');
    }
    out.push_back(c);
  }
  out.push_back('"');
  return out;
}

struct CurlMultiTransfer {
  std::string url;
  fs::path output;
  bool ranged = false;
  std::uint64_t start = 0;
  std::uint64_t end = 0;
};

bool write_curl_multi_config(const fs::path& config_path, const std::vector<CurlMultiTransfer>& transfers,
                             std::string& error_message) {
  std::ofstream config(config_path, std::ios::binary | std::ios::trunc);
  if (!config) {
    error_message = "无法创建下载队列配置";
    return false;
  }
  for (std::size_t index = 0; index < transfers.size(); ++index) {
    const CurlMultiTransfer& transfer = transfers[index];
    if (index > 0) {
      config << "next\n";
    }
    config << "url = " << curl_config_quoted(transfer.url) << "\n";
    config << "output = " << curl_config_quoted(path_utf8(transfer.output)) << "\n";
    if (transfer.ranged) {
      config << "range = \"" << transfer.start << "-" << transfer.end << "\"\n";
    }
  }
  config.flush();
  if (!config) {
    error_message = "无法写入下载队列配置";
    return false;
  }
  return true;
}

bool try_chunked_download_for_url(const BatchTask& task, const std::vector<std::string>& candidate_urls,
                                  const fs::path& work_dir, int parallel_max,
                                  const std::atomic<bool>* cancel_flag, const std::function<void(std::uint64_t)>& progress,
                                  std::string& error_message) {
  const std::uint64_t size = task.size;
  if (size < kChunkedDownloadMinBytes || parallel_max < 2) {
    error_message = "file is too small for ranged download";
    return false;
  }
  struct RangedMirrorUrl {
    std::string url;
    std::string redirect_source;
  };
  std::vector<RangedMirrorUrl> range_candidates;
  auto add_range_candidate = [&](const std::string& effective, const std::string& source) {
    if (effective.find(".part") != std::string::npos) {
      return;
    }
    if (effective.rfind("http://", 0) != 0 && effective.rfind("https://", 0) != 0) {
      return;
    }
    for (const auto& existing : range_candidates) {
      if (existing.url == effective) {
        return;
      }
    }
    range_candidates.push_back({effective, source});
  };
  bool resolved_bmclapi = false;
  for (const auto& url : candidate_urls) {
    if (url.find("bangbang93.com") != std::string::npos) {
      if (resolved_bmclapi) {
        continue;
      }
      // Resolve OpenBMCLAPI/BMCLAPI redirector URLs exactly once.  The
      // returned signed node URL accepts parallel ranges, while every hit on
      // the redirector itself costs one of the ten requests allowed per
      // minute (the old code resolved the same URL twice per file).
      const std::string direct = resolve_mirror_direct_url(url);
      if (!direct.empty()) {
        resolved_bmclapi = true;
        add_range_candidate(direct, url);
        continue;
      }
    }
    add_range_candidate(url, std::string());
  }
  if (range_candidates.empty()) {
    error_message = "no ranged-capable mirrors";
    return false;
  }
  // Probe every candidate with a small parallel range sample.  A redirector
  // can hand out a volunteer node that starts with a burst and then throttles
  // to a couple of hundred kilobytes per second; picking blindly by list
  // order used to make the whole large file crawl on that node.  The sample
  // both verifies range support and ranks mirrors by actual throughput, so
  // the fastest one serves all chunks and slower ones stay as retries.
  std::vector<DownloadEndpointProbe> range_probes(range_candidates.size());
  {
    std::vector<std::thread> probes;
    probes.reserve(range_candidates.size());
    for (std::size_t index = 0; index < range_candidates.size(); ++index) {
      probes.emplace_back([&, index]() {
        range_probes[index] =
            probe_download_endpoint_parallel(range_candidates[index].url, 3, 2, 256ULL * 1024ULL);
      });
    }
    for (auto& probe : probes) {
      probe.join();
    }
  }
  std::vector<std::size_t> candidate_order;
  for (std::size_t index = 0; index < range_candidates.size(); ++index) {
    if (range_probes[index].ok) {
      candidate_order.push_back(index);
    }
  }
  std::stable_sort(candidate_order.begin(), candidate_order.end(), [&](std::size_t left, std::size_t right) {
    return range_probes[left].speedBytesPerSecond > range_probes[right].speedBytesPerSecond;
  });
  std::vector<RangedMirrorUrl> urls;
  for (std::size_t index : candidate_order) {
    urls.push_back(range_candidates[index]);
  }
  if (urls.empty()) {
    // Some mirrors reject ranged probes with a redirect but still serve a
    // single ranged stream, so keep the original candidates as a fallback.
    for (const auto& candidate : range_candidates) {
      if (url_accepts_ranges(candidate.url)) {
        urls.push_back(candidate);
      }
    }
  }
  if (urls.empty()) {
    error_message = "mirror does not support ranged downloads";
    return false;
  }

  // ProjBobcat / LauncherX style ranged transfer: split one large file into
  // contiguous segments, then run every segment in a single curl multi process
  // so the connections and TLS handshakes are shared and each chunk is fetched
  // once instead of spawning one process per chunk. Large files use up to 64
  // parallel range streams to saturate high-bandwidth CDN mirrors.
  constexpr std::uint64_t kMinPartBytes = 512ULL * 1024ULL;
  constexpr int kMaxPartsPerFile = 48;
  std::uint64_t desired_parts = size / kMinPartBytes;
  if (desired_parts < 1) {
    desired_parts = 1;
  }
  const int max_workers = std::min({kMaxPartsPerFile, parallel_max, 48});
  const int part_count = static_cast<int>(std::max<std::uint64_t>(
      1, std::min<std::uint64_t>(desired_parts, static_cast<std::uint64_t>(max_workers))));
  if (part_count < 2) {
    error_message = "not enough concurrency for ranged download";
    return false;
  }

  static std::atomic<std::uint64_t> chunk_counter{0};
  const std::uint64_t chunk_tag = chunk_counter.fetch_add(1) + 1;
  const fs::path chunk_dir = work_dir / ("acl-chunks-" + std::to_string(chunk_tag));
  std::error_code ec;
  fs::remove_all(chunk_dir, ec);
  ec.clear();
  fs::create_directories(chunk_dir, ec);
  if (ec) {
    error_message = "failed to create ranged download cache";
    return false;
  }
  const fs::path config_path = work_dir / ("acl-chunks-" + std::to_string(chunk_tag) + ".cfg");

  std::vector<std::uint64_t> part_starts(part_count, 0);
  std::vector<std::uint64_t> part_sizes(part_count, 0);
  const std::uint64_t base_size = size / static_cast<std::uint64_t>(part_count);
  const std::uint64_t extra = size % static_cast<std::uint64_t>(part_count);
  std::uint64_t cursor = 0;
  for (int index = 0; index < part_count; ++index) {
    const std::uint64_t current = base_size + (static_cast<std::uint64_t>(index) < extra ? 1 : 0);
    part_starts[index] = cursor;
    part_sizes[index] = current;
    cursor += current;
  }

  auto chunk_path_for = [&](int index) {
    return chunk_dir / ("part-" + std::to_string(index));
  };
  auto missing_chunks = [&]() {
    std::vector<int> missing;
    for (int index = 0; index < part_count; ++index) {
      std::error_code size_ec;
      const fs::path part_path = chunk_path_for(index);
      if (!fs::is_regular_file(part_path, size_ec) || fs::file_size(part_path, size_ec) != part_sizes[index]) {
        missing.push_back(index);
      }
    }
    return missing;
  };
  auto cleanup_chunks = [&]() {
    std::error_code remove_ec;
    fs::remove(config_path, remove_ec);
    remove_ec.clear();
    fs::remove_all(chunk_dir, remove_ec);
  };
  auto emit_live_progress = [&]() {
    std::uint64_t total_done = 0;
    for (int index = 0; index < part_count; ++index) {
      std::error_code size_ec;
      const fs::path part_path = chunk_path_for(index);
      if (fs::exists(part_path, size_ec)) {
        const std::uintmax_t part_size = fs::file_size(part_path, size_ec);
        if (!size_ec) {
          total_done += static_cast<std::uint64_t>(std::min<std::uintmax_t>(part_size, part_sizes[index]));
        }
      }
    }
    progress(std::min<std::uint64_t>(total_done, size));
  };

  const int max_attempts = std::max(3, static_cast<int>(urls.size()) * 2);
  for (int attempt = 0; attempt < max_attempts; ++attempt) {
    if (cancel_flag != nullptr && cancel_flag->load()) {
      cleanup_chunks();
      error_message = "download cancelled";
      return false;
    }
    const std::vector<int> missing = missing_chunks();
    if (missing.empty()) {
      break;
    }
    if (attempt > 0) {
      for (auto& candidate : urls) {
        if (!candidate.redirect_source.empty()) {
          const std::string refreshed = resolve_mirror_direct_url(candidate.redirect_source);
          if (!refreshed.empty()) {
            candidate.url = refreshed;
          }
        }
      }
    }
    // Use the fastest mirror (chosen by the benchmark) for every chunk on
    // the first attempt.  Spreading chunks across a slow secondary mirror made
    // half the file crawl at the fallback mirror's speed.  Only failed chunks
    // rotate to other mirrors on retry.
    std::vector<CurlMultiTransfer> transfers;
    transfers.reserve(missing.size());
    for (int index : missing) {
      std::size_t mirror_index = attempt == 0
                                     ? 0
                                     : (static_cast<std::size_t>(index) + static_cast<std::size_t>(attempt)) % urls.size();
      CurlMultiTransfer transfer;
      transfer.url = urls[mirror_index].url;
      transfer.output = chunk_path_for(index);
      transfer.ranged = true;
      transfer.start = part_starts[index];
      transfer.end = part_starts[index] + part_sizes[index] - 1;
      transfers.push_back(std::move(transfer));
    }
    std::string config_error;
    if (!write_curl_multi_config(config_path, transfers, config_error)) {
      cleanup_chunks();
      error_message = config_error;
      return false;
    }
    const int current_parallel = std::min<int>(static_cast<int>(transfers.size()), part_count);
    std::string command;
#ifdef _WIN32
    command = "curl -fsSL --parallel --parallel-immediate --parallel-max " + std::to_string(current_parallel) +
              " --create-dirs --connect-timeout 8 --max-time 1200 --retry 1 --retry-delay 1 --speed-limit 8192 --speed-time 10 -K " +
              shell_quote_double(path_utf8(config_path)) + " >NUL 2>NUL";
#else
    command = "curl -fsSL --parallel --parallel-immediate --parallel-max " + std::to_string(current_parallel) +
              " --create-dirs --connect-timeout 8 --max-time 1200 --retry 1 --retry-delay 1 --speed-limit 16384 --speed-time 12 -K " +
              shell_quote_single(path_utf8(config_path)) + " >/dev/null 2>&1";
#endif
    // On the first attempt with several mirrors, watch the sustained speed.
    // A volunteer BMCLAPI node can burst for the first few megabytes and then
    // throttle to a crawl; abort that attempt after four seconds below
    // 1.2 MiB/s and let the next attempt continue the missing chunks from the
    // other mirror.  Further attempts are tolerant so genuinely slow links
    // still finish instead of giving up.
    std::atomic<bool> attempt_abort{false};
    std::atomic<bool> external_cancel{false};
    std::atomic<int> exit_status{0};
    std::atomic<bool> finished{false};
    std::atomic<bool> worker_cancelled{false};
    std::thread worker([&]() {
      bool cancelled_flag = false;
      const int status = run_shell_command_cancellable(command, &attempt_abort, &cancelled_flag);
      exit_status.store(status, std::memory_order_relaxed);
      worker_cancelled.store(cancelled_flag, std::memory_order_relaxed);
      finished.store(true, std::memory_order_release);
    });
    const bool strict_speed_watch = attempt == 0 && urls.size() > 1;
    const auto attempt_started = std::chrono::steady_clock::now();
    auto last_watch = attempt_started;
    std::uint64_t last_watch_bytes = 0;
    int slow_ticks = 0;
    auto current_progress_bytes = [&]() {
      std::uint64_t total_done = 0;
      for (int index = 0; index < part_count; ++index) {
        std::error_code size_ec;
        const fs::path part_path = chunk_path_for(index);
        if (fs::exists(part_path, size_ec)) {
          const std::uintmax_t part_size = fs::file_size(part_path, size_ec);
          if (!size_ec) {
            total_done += static_cast<std::uint64_t>(std::min<std::uintmax_t>(part_size, part_sizes[index]));
          }
        }
      }
      return total_done;
    };
    while (!finished.load(std::memory_order_acquire)) {
      if (cancel_flag != nullptr && cancel_flag->load()) {
        external_cancel.store(true, std::memory_order_relaxed);
        attempt_abort.store(true, std::memory_order_relaxed);
        while (!finished.load(std::memory_order_acquire)) {
          std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
        worker.join();
        cleanup_chunks();
        error_message = "download cancelled";
        return false;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(140));
      if (finished.load(std::memory_order_acquire)) {
        break;
      }
      emit_live_progress();
      if (strict_speed_watch) {
        const auto now = std::chrono::steady_clock::now();
        if (now - last_watch >= std::chrono::seconds(1)) {
          const std::uint64_t done_now = current_progress_bytes();
          const double seconds = std::chrono::duration<double>(now - last_watch).count();
          const double speed = seconds > 0.0 ? static_cast<double>(done_now > last_watch_bytes ? done_now - last_watch_bytes : 0) / seconds : 0.0;
          last_watch = now;
          last_watch_bytes = done_now;
          if (now - attempt_started >= std::chrono::seconds(3) && speed < 1.2 * 1024.0 * 1024.0 &&
              size > done_now + 1024ULL * 1024ULL) {
            ++slow_ticks;
            if (slow_ticks >= 4) {
              attempt_abort.store(true, std::memory_order_relaxed);
            }
          } else {
            slow_ticks = 0;
          }
        }
      }
    }
    worker.join();
    std::error_code remove_ec;
    fs::remove(config_path, remove_ec);
    if (external_cancel.load(std::memory_order_relaxed) || (cancel_flag != nullptr && cancel_flag->load())) {
      cleanup_chunks();
      error_message = "download cancelled";
      return false;
    }
    emit_live_progress();
    if (missing_chunks().empty()) {
      break;
    }
    if (strict_speed_watch && slow_ticks >= 4) {
      // Mirror 0 throttled: next attempt rotates every missing chunk to the
      // next candidate (the tolerant retry), keeping already finished parts.
    }
    if (attempt + 1 < max_attempts) {
      std::this_thread::sleep_for(std::chrono::milliseconds(220 + attempt * 180));
    }
  }

  const std::vector<int> still_missing = missing_chunks();
  if (!still_missing.empty()) {
    cleanup_chunks();
    error_message = "ranged download incomplete (" + std::to_string(part_count - static_cast<int>(still_missing.size())) +
                    "/" + std::to_string(part_count) + " parts)";
    return false;
  }

  const fs::path merged_part = path_from_utf8(task.target + ".part");
  fs::remove(merged_part, ec);
  ec.clear();
  {
    std::ofstream output(merged_part, std::ios::binary | std::ios::trunc);
    if (!output) {
      cleanup_chunks();
      error_message = "failed to create download output";
      return false;
    }
    std::vector<char> buffer(4ULL * 1024ULL * 1024ULL);
    for (int index = 0; index < part_count; ++index) {
      std::ifstream input(chunk_path_for(index), std::ios::binary);
      if (!input) {
        cleanup_chunks();
        error_message = "failed to merge ranged download chunks";
        return false;
      }
      while (input) {
        input.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
        const std::streamsize got = input.gcount();
        if (got > 0) {
          output.write(buffer.data(), got);
        }
      }
      if (!input.eof()) {
        cleanup_chunks();
        error_message = "failed to read ranged download chunk";
        return false;
      }
    }
    output.flush();
    if (!output) {
      cleanup_chunks();
      error_message = "failed to finalize ranged download output";
      return false;
    }
  }
  cleanup_chunks();
  std::uint64_t actual_size = 0;
  if (!finalize_batch_task(task, actual_size)) {
    error_message = "SHA-1 mismatch";
    return false;
  }
  progress(actual_size);
  return true;
}

DownloadEndpointProbe probe_download_endpoint_parallel(const std::string& url, int max_time_seconds, int parts,
                                                       std::uint64_t part_bytes) {
  DownloadEndpointProbe result;
  const int safe_parts = std::clamp(parts, 1, 8);
  const std::uint64_t safe_part_bytes = std::max<std::uint64_t>(64ULL * 1024ULL, part_bytes);
  static std::atomic<std::uint64_t> parallel_probe_counter{0};
  const std::uint64_t tag = parallel_probe_counter.fetch_add(1) + 1;
  std::error_code ec;
  const fs::path temp_root = fs::temp_directory_path();
  const fs::path probe_dir = temp_root / ("acl-speed-probe-" + std::to_string(tag));
  const fs::path config_path = temp_root / ("acl-speed-probe-" + std::to_string(tag) + ".cfg");
  fs::remove_all(probe_dir, ec);
  ec.clear();
  fs::create_directories(probe_dir, ec);
  if (ec) {
    return result;
  }
  std::vector<CurlMultiTransfer> transfers;
  for (int index = 0; index < safe_parts; ++index) {
    CurlMultiTransfer transfer;
    transfer.url = url;
    transfer.output = probe_dir / ("part-" + std::to_string(index));
    transfer.ranged = true;
    transfer.start = static_cast<std::uint64_t>(index) * safe_part_bytes;
    transfer.end = transfer.start + safe_part_bytes - 1;
    transfers.push_back(std::move(transfer));
  }
  std::string config_error;
  if (!write_curl_multi_config(config_path, transfers, config_error)) {
    fs::remove_all(probe_dir, ec);
    return result;
  }
  std::string command;
#ifdef _WIN32
  const std::string redirect = " >NUL 2>NUL";
  const std::string quoted_config = shell_quote_double(path_utf8(config_path));
#else
  const std::string redirect = " >/dev/null 2>&1";
  const std::string quoted_config = shell_quote_single(path_utf8(config_path));
#endif
  command = "curl -fsSL --parallel --parallel-immediate --parallel-max " + std::to_string(safe_parts) +
            " --connect-timeout 3 --max-time " + std::to_string(max_time_seconds) + " -K " + quoted_config + redirect;
  const auto started = std::chrono::steady_clock::now();
  const int status = run_shell_command(command.c_str());
  const long long elapsed_ms = static_cast<long long>(
      std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - started).count());
  std::uint64_t total_bytes = 0;
  bool all_complete = status == 0;
  for (int index = 0; index < safe_parts; ++index) {
    const fs::path part_path = probe_dir / ("part-" + std::to_string(index));
    std::error_code size_ec;
    if (!fs::is_regular_file(part_path, size_ec)) {
      all_complete = false;
      continue;
    }
    const std::uintmax_t part_size = fs::file_size(part_path, size_ec);
    if (size_ec || part_size == 0) {
      all_complete = false;
      continue;
    }
    total_bytes += static_cast<std::uint64_t>(part_size);
  }
  fs::remove(config_path, ec);
  ec.clear();
  fs::remove_all(probe_dir, ec);
  if (!all_complete || total_bytes == 0) {
    result.latencyMs = elapsed_ms;
    return result;
  }
  const double elapsed_seconds = std::max(0.05, static_cast<double>(elapsed_ms) / 1000.0);
  result.ok = true;
  result.latencyMs = elapsed_ms;
  result.speedBytesPerSecond = static_cast<double>(total_bytes) / elapsed_seconds;
  return result;
}

bool run_batch_downloads(const std::vector<BatchTask>& tasks, const fs::path& work_dir, std::string& error_message,
                         int parallelism = 16, BatchProgressCallback progress_callback = {}, int speed_limit_kbps = 0,
                         const std::atomic<bool>* cancel_flag = nullptr, std::vector<std::string>* tracked_paths = nullptr) {
  if (tasks.empty()) {
    return true;
  }
  std::uint64_t total_bytes = 0;
  for (const auto& task : tasks) {
    total_bytes += task.size;
  }
  const int parallel_max = std::clamp(parallelism, 1, 256);
  const int rate_limit = std::clamp(speed_limit_kbps, 0, 102400);
  const std::string rate_flag = rate_limit > 0 ? " --limit-rate " + std::to_string(rate_limit) + "K" : "";
  std::error_code ec;
  fs::create_directories(work_dir, ec);
  if (ec) {
    error_message = "failed to create download directory";
    return false;
  }
  for (const auto& task : tasks) {
    if (tracked_paths != nullptr) {
      std::error_code track_ec;
      const bool target_existed = fs::exists(fs::path(task.target), track_ec);
      if (!target_existed) {
        tracked_paths->push_back(task.target);
      }
      tracked_paths->push_back(task.target + ".part");
    }
    std::error_code parent_ec;
    fs::create_directories(fs::path(task.target).parent_path(), parent_ec);
    if (parent_ec) {
      error_message = "failed to create download subdirectory";
      return false;
    }
    if (task.size > 0) {
      std::error_code part_ec;
      const fs::path part(task.target + ".part");
      if (fs::exists(part, part_ec) && fs::file_size(part, part_ec) > task.size) {
        fs::remove(part, part_ec);
      }
    }
  }
  if (batch_download_cancelled(cancel_flag)) {
    error_message = "download cancelled";
    return false;
  }
  std::atomic<std::uint64_t> completed_bytes{0};
  std::uint64_t last_emit_bytes = 0;
  double last_speed = 0.0;
  auto last_emit_time = std::chrono::steady_clock::now();
  auto emit_progress = [&](std::uint64_t live_bytes, bool final_emit) {
    if (total_bytes > 0 && live_bytes > total_bytes) {
      live_bytes = total_bytes;
    }
    const auto now = std::chrono::steady_clock::now();
    double elapsed = std::chrono::duration<double>(now - last_emit_time).count();
    if (final_emit) {
      if (final_emit && progress_callback) {
        const std::uint64_t final_bytes = (completed_bytes.load() >= total_bytes || total_bytes == 0) ? total_bytes : live_bytes;
        progress_callback(final_bytes, total_bytes, last_speed);
      }
      return;
    }
    if (elapsed < 0.45) {
      return;
    }
    double speed = live_bytes >= last_emit_bytes && elapsed > 0.05
                       ? static_cast<double>(live_bytes - last_emit_bytes) / elapsed
                       : 0.0;
    if (speed > 0.0) {
      last_speed = speed;
    }
    last_emit_bytes = live_bytes;
    last_emit_time = now;
    if (progress_callback) {
      progress_callback(live_bytes, total_bytes, last_speed);
    }
  };
  emit_progress(0, false);
  struct PendingTask {
    BatchTask task;
    std::vector<std::string> urls;
  };
  std::vector<PendingTask> remaining;
  remaining.reserve(tasks.size());
  for (const auto& task : tasks) {
    std::error_code final_ec;
    std::uint64_t actual_size = 0;
    if (fs::exists(fs::path(task.target), final_ec) && finalize_batch_task(task, actual_size)) {
      completed_bytes.fetch_add(task.size > 0 ? task.size : actual_size);
      continue;
    }
    PendingTask item;
    item.task = task;
    item.urls = task_download_urls(task);
    if (item.urls.empty()) {
      item.urls.push_back(task.url);
    }
    remaining.push_back(std::move(item));
  }
  auto consume_cancelled = [&]() {
    if (cancel_flag != nullptr && cancel_flag->load()) {
      error_message = "download cancelled";
      return true;
    }
    return false;
  };
  std::vector<PendingTask> small_tasks;
  std::vector<PendingTask> fallback_large;
  for (auto& item : remaining) {
    if (consume_cancelled()) {
      return false;
    }
    const BatchTask& task = item.task;
    if (task.size >= kChunkedDownloadMinBytes && rate_limit == 0) {
      bool chunked = false;
      std::string chunk_error;
      const std::uint64_t base_bytes = completed_bytes.load();
      chunked = try_chunked_download_for_url(
          task, item.urls, work_dir, parallel_max, cancel_flag,
          [&](std::uint64_t task_bytes) { emit_progress(base_bytes + task_bytes, false); }, chunk_error);
      if (consume_cancelled()) {
        return false;
      }
      if (chunked) {
        std::uint64_t actual_size = task.size;
        completed_bytes.fetch_add(actual_size);
        emit_progress(completed_bytes.load(), false);
        continue;
      }
      fallback_large.push_back(std::move(item));
      continue;
    }
    small_tasks.push_back(std::move(item));
  }
  auto run_single_file = [&](const PendingTask& item, const std::string& url, bool& cancelled, std::uint64_t& actual_size) -> bool {
    cancelled = false;
    const BatchTask& task = item.task;
    const fs::path part(task.target + ".part");
    std::error_code part_ec;
    if (url.rfind("file://", 0) == 0) {
      fs::remove(part, part_ec);
      std::string copy_error;
      if (run_curl_download(url, task.target, copy_error, rate_limit) && finalize_batch_task(task, actual_size)) {
        return true;
      }
      return false;
    }
    for (int attempt = 0; attempt < 3; ++attempt) {
      if (consume_cancelled()) {
        cancelled = true;
        return false;
      }
      const bool resume = attempt == 0;
#ifdef _WIN32
      std::string command = "curl -fsSL --retry 1 --retry-delay 1 --connect-timeout 10 --max-time 3600 --speed-limit 512 --speed-time 120" +
                            std::string(resume ? " -C -" : "") + rate_flag + " -o " + shell_quote_double(path_utf8(part)) + " " +
                            shell_quote_double(url) + " >NUL 2>NUL";
#else
      std::string command = "curl -fsSL --retry 1 --retry-delay 1 --connect-timeout 10 --max-time 3600 --speed-limit 512 --speed-time 120" +
                            std::string(resume ? " -C -" : "") + rate_flag + " -o " + shell_quote_single(path_utf8(part)) + " " +
                            shell_quote_single(url) + " >/dev/null 2>&1";
#endif
      std::atomic<bool> watch_stop{false};
      std::thread part_watcher;
      if (progress_callback) {
        part_watcher = std::thread([&, part]() {
          while (!watch_stop.load(std::memory_order_relaxed)) {
            std::this_thread::sleep_for(std::chrono::milliseconds(300));
            if (watch_stop.load(std::memory_order_relaxed)) break;
            std::uint64_t part_size = 0;
            std::error_code part_watch_ec;
            if (fs::is_regular_file(part, part_watch_ec)) {
              const std::uintmax_t size_now = fs::file_size(part, part_watch_ec);
              if (!part_watch_ec) part_size = static_cast<std::uint64_t>(size_now);
            }
            emit_progress(completed_bytes.load(std::memory_order_relaxed) + part_size, false);
          }
        });
      }
      const int status = run_shell_command_cancellable(command, cancel_flag, &cancelled);
      if (part_watcher.joinable()) {
        watch_stop.store(true, std::memory_order_relaxed);
        part_watcher.join();
      }
      if (cancelled || (cancel_flag != nullptr && cancel_flag->load())) {
        return false;
      }
      if (status == 0 && finalize_batch_task(task, actual_size)) {
        return true;
      }
      if (status == 33) {
        fs::remove(part, part_ec);
        continue;
      }
      if (status == 0) {
        fs::remove(part, part_ec);
      }
    }
    return false;
  };
  for (auto& item : fallback_large) {
    if (consume_cancelled()) {
      return false;
    }
    const BatchTask& task = item.task;
    std::uint64_t actual_size = 0;
    bool completed = false;
    std::string last_url;
    for (int round = 0; round < 3 && !completed; ++round) {
      for (const auto& url : item.urls) {
        if (consume_cancelled()) {
          return false;
        }
        last_url = url;
        bool cancelled = false;
        if (run_single_file(item, url, cancelled, actual_size)) {
          completed_bytes.fetch_add(task.size > 0 ? task.size : actual_size);
          completed = true;
          break;
        }
        if (cancelled) {
          return false;
        }
      }
      if (!completed) {
        emit_progress(completed_bytes.load(), false);
      }
    }
    if (!completed) {
      error_message = "failed to download " + path_utf8(fs::path(task.target).filename()) + " from " + last_url;
      return false;
    }
    emit_progress(completed_bytes.load(), false);
  }
  if (!small_tasks.empty()) {
    auto curl_config_quote = [](const std::string& value) {
      std::string out = "\"";
      for (char c : value) {
        if (c == '\\' || c == '"') {
          out.push_back('\\');
          out.push_back(c);
        } else {
          out.push_back(c);
        }
      }
      out.push_back('"');
      return out;
    };
    struct RetryItem {
      std::size_t small_index;
      int attempts;
    };
    std::vector<RetryItem> retries;
    for (std::size_t index = 0; index < small_tasks.size(); ++index) {
      const PendingTask& item = small_tasks[index];
      if (!item.urls.empty() && item.urls.front().rfind("file://", 0) == 0) {
        bool cancelled = false;
        std::uint64_t actual_size = 0;
        if (run_single_file(item, item.urls.front(), cancelled, actual_size)) {
          completed_bytes.fetch_add(item.task.size > 0 ? item.task.size : actual_size);
        } else if (cancelled || (cancel_flag != nullptr && cancel_flag->load())) {
          error_message = "download cancelled";
          return false;
        } else {
          error_message = "failed to prepare local file: " + path_utf8(fs::path(item.task.target).filename());
          return false;
        }
        continue;
      }
      std::error_code remove_ec;
      fs::remove(item.task.target + ".part", remove_ec);
      retries.push_back({index, 0});
    }
    const std::size_t config_batch = 1024;
    const int max_rounds = 5;
    std::string last_batch_failure;
    std::string final_failure;
    for (int round = 0; round < max_rounds && !retries.empty(); ++round) {
      std::vector<RetryItem> next_retries;
      for (std::size_t offset = 0; offset < retries.size(); offset += config_batch) {
        if (consume_cancelled()) return false;
        const std::size_t end_index = std::min(retries.size(), offset + config_batch);
        std::error_code cfg_ec;
        fs::create_directories(work_dir, cfg_ec);
        const std::string batch_tag = std::to_string(round) + "-" + std::to_string(offset);
        const fs::path config_path = work_dir / ("acl-batch-" + batch_tag + ".cfg");
        const fs::path progress_path = work_dir / ("acl-batch-" + batch_tag + ".progress");
        fs::remove(progress_path, cfg_ec);
        std::ofstream config_stream(config_path, std::ios::binary | std::ios::trunc);
        if (!config_stream) {
          error_message = "failed to prepare download queue";
          return false;
        }
        std::vector<std::size_t> batch_small_indexes;
        for (std::size_t cursor = offset; cursor < end_index; ++cursor) {
          const RetryItem& retry = retries[cursor];
          const PendingTask& item = small_tasks[retry.small_index];
          if (item.urls.empty()) continue;
          std::size_t url_index =
              retry.attempts == 0
                  ? 0
                  : (static_cast<std::size_t>(retry.attempts) + retry.small_index) % item.urls.size();
          const std::string& url = item.urls[url_index];
          config_stream << "url = " << curl_config_quote(url) << "\n";
          config_stream << "output = " << curl_config_quote(item.task.target + ".part") << "\n";
          config_stream << "write-out = \"%{size_download}\\n\"\n";
          batch_small_indexes.push_back(retry.small_index);
        }
        config_stream.close();
        if (batch_small_indexes.empty()) {
          fs::remove(config_path, cfg_ec);
          continue;
        }
        // Small files are latency-bound: run a large connection pool so the
        // asset stage can saturate the link instead of crawling near 90%.
        const int batch_parallel = std::min(std::max(parallel_max, 128), 192);
        std::string command;
#ifdef _WIN32
        command = "curl -fsSL --parallel --parallel-immediate --parallel-max " + std::to_string(batch_parallel) +
                  " --create-dirs --connect-timeout 6 --max-time 900 --retry 0 --speed-limit 8192 --speed-time 20" +
                  rate_flag + " -K " + shell_quote_double(path_utf8(config_path)) + " > " +
                  shell_quote_double(path_utf8(progress_path)) + " 2>NUL";
#else
        command = "curl -fsSL --parallel --parallel-immediate --parallel-max " + std::to_string(batch_parallel) +
                  " --create-dirs --connect-timeout 6 --max-time 900 --retry 0 --speed-limit 8192 --speed-time 20" +
                  rate_flag + " -K " + shell_quote_single(path_utf8(config_path)) + " > " +
                  shell_quote_single(path_utf8(progress_path)) + " 2>/dev/null";
#endif
        std::atomic<int> exit_status{0};
        std::atomic<bool> finished{false};
        std::atomic<bool> worker_cancelled{false};
        std::thread worker([&]() {
          bool cancelled_flag = false;
          const int status = run_shell_command_cancellable(command, cancel_flag, &cancelled_flag);
          exit_status.store(status, std::memory_order_relaxed);
          worker_cancelled.store(cancelled_flag, std::memory_order_relaxed);
          finished.store(true, std::memory_order_release);
        });
        std::ifstream progress_reader;
        std::string progress_partial;
        std::uint64_t batch_done_bytes = 0;
        auto drain_progress_log = [&]() {
          if (!progress_reader.is_open()) {
            progress_reader.open(progress_path, std::ios::binary);
            if (!progress_reader.is_open()) return;
          }
          progress_reader.clear();
          char buffer[8192];
          while (true) {
            progress_reader.read(buffer, sizeof(buffer));
            const std::streamsize got = progress_reader.gcount();
            if (got <= 0) break;
            progress_partial.append(buffer, static_cast<std::size_t>(got));
          }
          std::size_t newline = std::string::npos;
          while ((newline = progress_partial.find('\n')) != std::string::npos) {
            const std::string line = trim_ascii(progress_partial.substr(0, newline));
            progress_partial.erase(0, newline + 1);
            if (line.empty()) continue;
            try {
              batch_done_bytes += std::stoull(line);
            } catch (...) {
            }
          }
        };
        auto scan_batch_part_bytes = [&]() {
          std::uint64_t sum = 0;
          for (std::size_t small_index : batch_small_indexes) {
            std::error_code scan_ec;
            const fs::path part_path(small_tasks[small_index].task.target + ".part");
            if (fs::is_regular_file(part_path, scan_ec)) {
              const std::uintmax_t size_now = fs::file_size(part_path, scan_ec);
              if (!scan_ec) sum += static_cast<std::uint64_t>(size_now);
            }
          }
          return sum;
        };
        auto last_part_scan = std::chrono::steady_clock::now();
        while (!finished.load(std::memory_order_acquire)) {
          if (cancel_flag != nullptr && cancel_flag->load()) {
            while (!finished.load(std::memory_order_acquire)) {
              std::this_thread::sleep_for(std::chrono::milliseconds(20));
            }
            worker.join();
            for (std::size_t small_index : batch_small_indexes) {
              std::error_code remove_ec;
              fs::remove(small_tasks[small_index].task.target + ".part", remove_ec);
            }
            fs::remove(config_path, cfg_ec);
            fs::remove(progress_path, cfg_ec);
            error_message = "download cancelled";
            return false;
          }
          std::this_thread::sleep_for(std::chrono::milliseconds(120));
          if (finished.load(std::memory_order_acquire)) break;
          drain_progress_log();
          const auto scan_now = std::chrono::steady_clock::now();
          if (std::chrono::duration<double>(scan_now - last_part_scan).count() >= 0.5) {
            last_part_scan = scan_now;
            emit_progress(completed_bytes.load() + scan_batch_part_bytes(), false);
          }
        }
        worker.join();
        (void)exit_status;
        drain_progress_log();
        emit_progress(completed_bytes.load() + batch_done_bytes, false);
        fs::remove(config_path, cfg_ec);
        fs::remove(progress_path, cfg_ec);
        if (worker_cancelled.load(std::memory_order_relaxed) || (cancel_flag != nullptr && cancel_flag->load())) {
          for (std::size_t small_index : batch_small_indexes) {
            std::error_code remove_ec;
            fs::remove(small_tasks[small_index].task.target + ".part", remove_ec);
          }
          error_message = "download cancelled";
          return false;
        }
        for (std::size_t cursor = offset; cursor < end_index; ++cursor) {
          const RetryItem retry = retries[cursor];
          const PendingTask& item = small_tasks[retry.small_index];
          std::uint64_t actual_size = 0;
          if (finalize_batch_task(item.task, actual_size)) {
            completed_bytes.fetch_add(item.task.size > 0 ? item.task.size : actual_size);
            continue;
          }
          std::error_code remove_ec;
          fs::remove(item.task.target + ".part", remove_ec);
          last_batch_failure = path_utf8(fs::path(item.task.target).filename());
          if (retry.attempts + 1 < max_rounds && !item.urls.empty()) {
            next_retries.push_back({retry.small_index, retry.attempts + 1});
          } else {
            final_failure = last_batch_failure;
          }
        }
        emit_progress(completed_bytes.load(), false);
      }
      retries.swap(next_retries);
    }
    if (!retries.empty() || !final_failure.empty()) {
      error_message = "failed to download " + (final_failure.empty() ? last_batch_failure : final_failure);
      return false;
    }
  }
  emit_progress(total_bytes, true);
  return true;
}

bool run_loader_library_downloads(const std::vector<BatchTask>& tasks, const fs::path& work_dir,
                                  int speed_limit_kbps, BatchProgressCallback progress_callback,
                                  const std::atomic<bool>* cancel_flag, std::vector<std::string>* tracked_paths,
                                  std::string& error_message) {
  if (tasks.empty()) {
    return true;
  }
  std::uint64_t total_bytes = 0;
  for (const auto& task : tasks) {
    total_bytes += task.size;
  }
  std::uint64_t done_bytes = 0;
  std::error_code ec;
  fs::create_directories(work_dir, ec);
  const auto started = std::chrono::steady_clock::now();
  double last_speed = 0.0;
  auto emit = [&]() {
    if (!progress_callback) return;
    const double elapsed = std::max(
        0.05, std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count());
    last_speed = static_cast<double>(done_bytes) / elapsed;
    const std::uint64_t shown = total_bytes > 0 ? std::min(done_bytes, total_bytes) : done_bytes;
    progress_callback(shown, total_bytes, last_speed);
  };
  for (const auto& task : tasks) {
    if (cancel_flag != nullptr && cancel_flag->load()) {
      error_message = "download cancelled";
      return false;
    }
    if (tracked_paths != nullptr) {
      tracked_paths->push_back(task.target);
      tracked_paths->push_back(task.target + ".part");
    }
    const fs::path target(task.target);
    const fs::path part(task.target + ".part");
    std::vector<std::string> urls;
    auto add_url = [&](const std::string& value) {
      if (valid_url(value) && std::find(urls.begin(), urls.end(), value) == urls.end()) {
        urls.push_back(value);
      }
    };
    add_url(task.url);
    add_url(task.alt_url);
    for (const auto& extra : task.extra_urls) {
      add_url(extra);
    }
    bool ok = false;
    std::string last_url;
    for (int round = 0; round < 2 && !ok; ++round) {
      for (const auto& url : urls) {
        if (cancel_flag != nullptr && cancel_flag->load()) {
          error_message = "download cancelled";
          return false;
        }
        last_url = url;
        fs::create_directories(target.parent_path(), ec);
        ec.clear();
        fs::remove(target, ec);
        ec.clear();
        fs::remove(part, ec);
        ec.clear();
        std::string download_error;
        if (run_curl_download(url, path_utf8(target), download_error, speed_limit_kbps)) {
          std::uint64_t actual_size = 0;
          if (finalize_batch_task(task, actual_size)) {
            done_bytes += task.size > 0 ? task.size : actual_size;
            ok = true;
            break;
          }
        }
        fs::remove(task.target, ec);
        ec.clear();
        fs::remove(task.target + ".part", ec);
        ec.clear();
      }
    }
    if (!ok) {
      if (cancel_flag != nullptr && cancel_flag->load()) {
        error_message = "download cancelled";
        return false;
      }
      error_message = "failed to download " + path_utf8(target.filename()) + " from " + last_url;
      return false;
    }
    emit();
  }
  emit();
  return true;
}

bool extract_native_jar(const fs::path& jar_path, const fs::path& natives_dir, std::string& error_message) {
  std::error_code ec;
  fs::create_directories(natives_dir, ec);
  if (ec) {
    error_message = "failed to create natives directory";
    return false;
  }
#ifdef _WIN32
  const std::string command = "tar -xf " + shell_quote_double(path_utf8(jar_path)) + " -C " + shell_quote_double(path_utf8(natives_dir)) +
                              " >NUL 2>NUL";
#else
  const std::string command = "unzip -qo " + shell_quote_single(path_utf8(jar_path)) + " -d " + shell_quote_single(path_utf8(natives_dir)) +
                              " >/dev/null 2>&1";
#endif
  for (int attempt = 0; attempt < 3; ++attempt) {
    if (run_shell_command(command.c_str()) == 0) {
      return true;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(150));
  }
  error_message = "failed to extract native library: " + path_utf8(jar_path.filename());
  return false;
}

bool mirror_native_files(const fs::path& source_dir, const fs::path& target_dir) {
  std::error_code ec;
  fs::create_directories(target_dir, ec);
  if (ec) {
    return false;
  }
  std::vector<fs::path> relative_files;
  const fs::path nested_dir = source_dir / "java";
  fs::recursive_directory_iterator iterator(source_dir, fs::directory_options::skip_permission_denied, ec);
  const fs::recursive_directory_iterator end;
  for (; !ec && iterator != end; iterator.increment(ec)) {
    const fs::path current = iterator->path();
    std::error_code status_ec;
    if (iterator->is_directory(status_ec)) {
      if (current == nested_dir) {
        iterator.disable_recursion_pending();
      }
      continue;
    }
    if (!iterator->is_regular_file(status_ec)) {
      continue;
    }
    relative_files.push_back(current.lexically_relative(source_dir));
  }
  for (const auto& relative : relative_files) {
    const fs::path destination = target_dir / relative;
    std::error_code parent_ec;
    fs::create_directories(destination.parent_path(), parent_ec);
    if (parent_ec) {
      return false;
    }
    std::error_code exists_ec;
    if (fs::is_regular_file(destination, exists_ec)) {
      continue;
    }
    std::error_code link_ec;
    fs::create_hard_link(source_dir / relative, destination, link_ec);
    if (link_ec) {
      std::error_code copy_ec;
      fs::copy_file(source_dir / relative, destination, fs::copy_options::overwrite_existing, copy_ec);
      if (copy_ec) {
        return false;
      }
    }
  }
  return true;
}

bool extract_native_libraries(const std::vector<LibraryDownload>& libraries, const fs::path& libraries_root,
                              const fs::path& natives_dir, std::string& error_message) {
  std::error_code ec;
  fs::create_directories(natives_dir / "java", ec);
  if (ec) {
    error_message = "failed to create natives directory";
    return false;
  }
  std::vector<fs::path> jars;
  for (const auto& library : libraries) {
    if (!library.native) {
      continue;
    }
    const fs::path jar_path = libraries_root / library.relative_path;
    std::error_code jar_ec;
    if (fs::is_regular_file(jar_path, jar_ec)) {
      jars.push_back(jar_path);
    }
  }
  if (jars.empty()) {
    return true;
  }
  std::atomic<std::size_t> next_index{0};
  std::atomic<bool> failed{false};
  std::mutex error_mutex;
  const std::size_t worker_count = std::min<std::size_t>(4, jars.size());
  std::vector<std::thread> workers;
  workers.reserve(worker_count);
  for (std::size_t worker = 0; worker < worker_count; ++worker) {
    workers.emplace_back([&]() {
      for (;;) {
        if (failed.load(std::memory_order_acquire)) {
          return;
        }
        const std::size_t index = next_index.fetch_add(1);
        if (index >= jars.size()) {
          return;
        }
        std::string local_error;
        if (!extract_native_jar(jars[index], natives_dir, local_error)) {
          std::lock_guard<std::mutex> lock(error_mutex);
          if (!failed.exchange(true)) {
            error_message = local_error;
          }
          return;
        }
      }
    });
  }
  for (auto& worker : workers) {
    worker.join();
  }
  if (failed.load()) {
    return false;
  }
  if (!mirror_native_files(natives_dir, natives_dir / "java")) {
    error_message = "failed to prepare native library directory";
    return false;
  }
  return true;
}

struct HttpResponse {
  long status = 0;
  std::string body;
};

bool http_send(const std::string& method, const std::string& url, const std::string& body, const std::vector<std::string>& headers,
               HttpResponse& response, std::string& error_message, int connect_timeout_seconds = 10, int max_time_seconds = 45,
               std::vector<std::string>* response_headers = nullptr) {
  if (!valid_url(url)) {
    error_message = "request URL is not allowed";
    return false;
  }
  static std::atomic<std::uint64_t> request_counter{0};
  const std::uint64_t serial = request_counter.fetch_add(1, std::memory_order_relaxed);
  const fs::path work_dir = fs::temp_directory_path() / ("acl-http-" + std::to_string(serial));
  std::error_code ec;
  fs::create_directories(work_dir, ec);
  if (ec) {
    error_message = "failed to create HTTP work directory";
    return false;
  }
  const fs::path body_path = work_dir / "body.tmp";
  const fs::path response_path = work_dir / "response.tmp";
  const fs::path headers_path = work_dir / "headers.tmp";
  const fs::path status_path = work_dir / "status.tmp";
  const fs::path error_path = work_dir / "curl.err";
  {
    std::ofstream output(body_path, std::ios::binary | std::ios::trunc);
    output << body;
  }
  std::string command = "curl -sS --connect-timeout " + std::to_string(connect_timeout_seconds) + " --max-time " +
                        std::to_string(max_time_seconds) + " -X " + method + " -o ";
#ifdef _WIN32
  const std::wstring url_env_name = L"ACL_HTTP_URL_" + std::to_wstring(serial);
  set_environment_utf8(url_env_name.c_str(), url);
  const std::string url_arg = "%" + wide_to_utf8(url_env_name) + "%";
  command += shell_quote_double(path_utf8(response_path)) + " -D " + shell_quote_double(path_utf8(headers_path)) + " -w \"%{http_code}\" ";
  for (const auto& header : headers) {
    command += "-H " + shell_quote_double(header) + " ";
  }
  if (method != "GET" || !body.empty()) {
    command += "--data-binary @" + shell_quote_double(path_utf8(body_path)) + " ";
  }
  command += "\"" + url_arg + "\" >" + shell_quote_double(path_utf8(status_path)) + " 2>" +
             shell_quote_double(path_utf8(error_path));
#else
  command += shell_quote_single(path_utf8(response_path)) + " -D " + shell_quote_single(path_utf8(headers_path)) + " -w '%{http_code}' ";
  for (const auto& header : headers) {
    command += "-H " + shell_quote_single(header) + " ";
  }
  if (method != "GET" || !body.empty()) {
    command += "--data-binary @" + shell_quote_single(path_utf8(body_path)) + " ";
  }
  command += shell_quote_single(url) + " >" + shell_quote_single(path_utf8(status_path)) + " 2>" +
             shell_quote_single(path_utf8(error_path));
#endif
  const int status = run_shell_command(command.c_str());
#ifdef _WIN32
  SetEnvironmentVariableW(url_env_name.c_str(), nullptr);
#endif
  if (status != 0) {
    fs::remove_all(work_dir, ec);
    error_message = "network request failed";
    return false;
  }
  {
    std::ifstream input(status_path, std::ios::binary);
    std::string text((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
    response.status = std::atol(trim_ascii(text).c_str());
  }
  {
    std::ifstream input(response_path, std::ios::binary);
    response.body.assign((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
  }
  if (response_headers != nullptr) {
    response_headers->clear();
    std::ifstream input(headers_path, std::ios::binary);
    std::string line;
    while (std::getline(input, line)) {
      if (!line.empty() && line.back() == '\r') {
        line.pop_back();
      }
      if (!line.empty()) {
        response_headers->push_back(line);
      }
    }
  }
  fs::remove_all(work_dir, ec);
  return true;
}

bool http_post_form(const std::string& url, const std::string& body, HttpResponse& response, std::string& error_message) {
  return http_send("POST", url, body, {"Accept: application/json", "Content-Type: application/x-www-form-urlencoded"}, response,
                   error_message);
}

bool http_json_request(const std::string& method, const std::string& url, const nlohmann::json& body,
                       const std::string& authorization, HttpResponse& response, std::string& error_message) {
  std::vector<std::string> headers = {"Accept: application/json", "Content-Type: application/json"};
  if (!authorization.empty()) {
    headers.push_back("Authorization: Bearer " + authorization);
  }
  return http_send(method, url, body.is_null() ? std::string() : body.dump(), headers, response, error_message);
}

bool apply_game_language(const fs::path& game_dir, const std::string& language) {
  if (language != "zh_cn" && language != "zh_tw" && language != "en_us") {
    return true;
  }
  std::error_code ec;
  fs::create_directories(game_dir, ec);
  if (ec) {
    return false;
  }
  const fs::path options_path = game_dir / "options.txt";
  std::vector<std::string> lines;
  bool found = false;
  if (fs::exists(options_path, ec)) {
    std::ifstream input(options_path, std::ios::binary);
    std::string line;
    while (std::getline(input, line)) {
      if (!line.empty() && line.back() == '\r') {
        line.pop_back();
      }
      if (line.rfind("lang:", 0) == 0) {
        lines.push_back("lang:" + language);
        found = true;
      } else {
        lines.push_back(line);
      }
    }
  }
  if (!found) {
    lines.push_back("lang:" + language);
  }
  const fs::path temp_path = path_utf8(options_path) + ".tmp";
  {
    std::ofstream output(temp_path, std::ios::binary | std::ios::trunc);
    if (!output) {
      return false;
    }
    for (const auto& line : lines) {
      output << line << '\n';
    }
    if (!output.good()) {
      return false;
    }
  }
  fs::remove(options_path, ec);
  ec.clear();
  fs::rename(temp_path, options_path, ec);
  return !ec;
}

void emit_java_install_progress(AclCore* core, const std::string& id, const std::string& phase, double percent,
                                std::uint64_t downloaded_bytes, std::uint64_t total_bytes, double speed,
                                const std::string& label) {
  emit_event(core, "java.install.progress",
             {
                 {"id", id},
                 {"phase", phase},
                 {"percent", std::clamp(percent, 0.0, 100.0)},
                 {"downloadedBytes", downloaded_bytes},
                 {"totalBytes", total_bytes},
                 {"speedBytesPerSecond", speed > 0.0 ? speed : 0.0},
                 {"label", label},
             });
}

bool install_java_version(AclCore* core, const std::string& id, nlohmann::json& summary, int32_t& error_code,
                          std::string& error_key, std::string& error_message,
                          const std::atomic<bool>* cancel_flag = nullptr,
                          std::vector<std::string>* tracked_paths = nullptr,
                          const fs::path* versions_root_override = nullptr) {
  auto install_cancelled = [&]() { return cancel_flag != nullptr && cancel_flag->load(); };
  auto fail_cancelled = [&]() {
    error_code = kCancelledError;
    error_key = "CANCELLED";
    error_message = "download cancelled";
    return false;
  };
  if (install_cancelled()) {
    return fail_cancelled();
  }
  emit_java_install_progress(core, id, "preparing", 2.0, 0, 0, 0, "读取版本信息");
  const std::vector<fs::path> reuse_roots = collect_resource_reuse_roots(core);
  std::uint64_t reused_files = 0;
  std::uint64_t reused_bytes = 0;
  auto reuse_file = [&](const std::string& relative, const fs::path& target, const std::string& sha1,
                        std::uint64_t size) -> bool {
    std::uint64_t copied = 0;
    if (!try_reuse_relative_file(reuse_roots, relative, target, sha1, size, copied)) {
      return false;
    }
    ++reused_files;
    reused_bytes += copied;
    return true;
  };
  std::error_code ec;
  const fs::path cache_dir = acl_dir(core) / "cache";
  fs::create_directories(cache_dir, ec);
  const std::vector<std::string> download_sources = ordered_download_sources(core);
  const char* asset_base_override = std::getenv("ACL_ASSET_BASE_URL");
  const bool has_asset_base_override = asset_base_override != nullptr && asset_base_override[0] != '\0';
  auto ensure_from_sources = [&](const std::string& original, const fs::path& target, const std::string& sha1,
                                 std::uint64_t size, bool& downloaded, std::string& err) -> bool {
    const std::vector<std::string> urls = has_asset_base_override
                                              ? std::vector<std::string>{original}
                                              : candidate_download_urls(original, download_sources);
    for (const auto& url : urls) {
      if (ensure_verified_file(url, target, sha1, size, downloaded, err, effective_download_speed_limit(core))) {
        return true;
      }
    }
    return false;
  };
  const fs::path manifest_path = cache_dir / "version_manifest_v2.json";
  if (!fs::exists(manifest_path, ec)) {
    if (!fetch_manifest(core, error_message)) {
      error_code = kNetworkError;
      error_key = "NETWORK_ERROR";
      return false;
    }
  }
  nlohmann::json manifest;
  {
    std::ifstream input(manifest_path, std::ios::binary);
    manifest = nlohmann::json::parse(input, nullptr, false);
  }
  if (!valid_official_manifest_json(manifest)) {
    std::string refresh_error;
    if (fetch_manifest(core, refresh_error)) {
      std::ifstream refreshed_input(manifest_path, std::ios::binary);
      manifest = nlohmann::json::parse(refreshed_input, nullptr, false);
    }
  }
  if (!valid_official_manifest_json(manifest)) {
    error_code = kNetworkError;
    error_key = "NETWORK_ERROR";
    error_message = "official Java version manifest is invalid";
    return false;
  }
  nlohmann::json entry;
  bool found = false;
  auto lookup_version = [&]() {
    for (const auto& item : manifest["versions"]) {
      if (item.is_object() && item.value("id", "") == id) {
        entry = item;
        return true;
      }
    }
    return false;
  };
  found = lookup_version();
  if (!found) {
    std::string refresh_error;
    if (fetch_manifest(core, refresh_error)) {
      std::ifstream refreshed_input(manifest_path, std::ios::binary);
      nlohmann::json refreshed = nlohmann::json::parse(refreshed_input, nullptr, false);
      if (valid_official_manifest_json(refreshed)) {
        manifest = std::move(refreshed);
        found = lookup_version();
      }
    }
  }
  if (!found) {
    error_code = kVersionNotFound;
    error_key = "VERSION_NOT_FOUND";
    error_message = "official Java catalog does not contain this version";
    return false;
  }
  if (install_cancelled()) {
    return fail_cancelled();
  }
  const std::vector<std::string> metadata_urls =
      has_asset_base_override ? std::vector<std::string>{entry.value("url", "")}
                              : candidate_download_urls(entry.value("url", ""), download_sources);
  if (metadata_urls.empty() || !valid_url(metadata_urls.front())) {
    error_code = kVersionMetadataInvalid;
    error_key = "VERSION_METADATA_INVALID";
    error_message = "official version metadata URL is missing";
    return false;
  }
  const fs::path metadata_cache = cache_dir / ("version-" + id + ".json");
  bool metadata_downloaded = false;
  if (!ensure_from_sources(entry.value("url", ""), metadata_cache, entry.value("sha1", ""), 0, metadata_downloaded,
                           error_message)) {
    error_code = kDownloadFailed;
    error_key = "DOWNLOAD_FAILED";
    return false;
  }
  nlohmann::json metadata;
  {
    std::ifstream input(metadata_cache, std::ios::binary);
    metadata = nlohmann::json::parse(input, nullptr, false);
  }
  if (metadata.is_discarded() || !metadata.is_object() || !metadata.contains("mainClass") ||
      !metadata["mainClass"].is_string()) {
    std::error_code refresh_ec;
    fs::remove(metadata_cache, refresh_ec);
    bool retry_downloaded = false;
    std::string retry_error;
    if (ensure_from_sources(entry.value("url", ""), metadata_cache, entry.value("sha1", ""), 0, retry_downloaded,
                            retry_error)) {
      std::ifstream retry_input(metadata_cache, std::ios::binary);
      metadata = nlohmann::json::parse(retry_input, nullptr, false);
    }
  }
  if (metadata.is_discarded() || !metadata.is_object() || !metadata.contains("mainClass") ||
      !metadata["mainClass"].is_string()) {
    error_code = kVersionMetadataInvalid;
    error_key = "VERSION_METADATA_INVALID";
    error_message = "official version metadata is invalid";
    return false;
  }
  const fs::path version_dir = (versions_root_override != nullptr ? *versions_root_override : (java_dir(core) / "versions")) / id;
  fs::create_directories(version_dir / "natives" / "java", ec);
  fs::create_directories(version_dir / "natives" / "jna", ec);
  fs::create_directories(version_dir / "natives" / "lwjgl", ec);
  fs::create_directories(version_dir / "natives" / "netty", ec);
  if (ec) {
    error_code = kDirCreateFailed;
    error_key = "DIR_CREATE_FAILED";
    error_message = "failed to create version directory";
    return false;
  }
  fs::copy_file(metadata_cache, version_dir / (id + ".json"), fs::copy_options::overwrite_existing, ec);
  if (ec) {
    error_code = kConfigWriteFailed;
    error_key = "CONFIG_WRITE_FAILED";
    error_message = "failed to save version metadata";
    return false;
  }
  std::vector<LibraryDownload> libraries;
  if (!collect_library_downloads(metadata, libraries, error_message)) {
    error_code = kVersionMetadataInvalid;
    error_key = "VERSION_METADATA_INVALID";
    return false;
  }
  std::vector<BatchTask> primary_tasks;
  if (!metadata.contains("downloads") || !metadata["downloads"].is_object() ||
      !metadata["downloads"].contains("client") || !metadata["downloads"]["client"].is_object()) {
    error_code = kVersionMetadataInvalid;
    error_key = "VERSION_METADATA_INVALID";
    error_message = "client download entry is missing";
    return false;
  }
  const auto& client = metadata["downloads"]["client"];
  if (!valid_url(client.value("url", "")) || !valid_sha1(client.value("sha1", ""))) {
    error_code = kVersionMetadataInvalid;
    error_key = "VERSION_METADATA_INVALID";
    error_message = "client download URL or SHA-1 is missing";
    return false;
  }
  const fs::path client_jar = version_dir / (id + ".jar");
  BatchTask client_task;
  client_task.target = path_utf8(client_jar);
  client_task.sha1 = client.value("sha1", "");
  client_task.size = client.value("size", 0ULL);
  set_task_download_urls(client_task, client.value("url", ""), download_sources);
  if (!valid_url(client_task.url)) {
    error_code = kVersionMetadataInvalid;
    error_key = "VERSION_METADATA_INVALID";
    error_message = "client download URL or SHA-1 is missing";
    return false;
  }
  if (!file_has_expected_size(client_jar, client_task.size) && !file_matches_sha1(client_jar, client_task.sha1, client_task.size)) {
    std::vector<fs::path> client_reuse_roots = reuse_roots;
    client_reuse_roots.push_back(java_dir(core));
    if (!try_reuse_client_jar(client_reuse_roots, id, client_jar, client_task.sha1, client_task.size, reused_bytes)) {
      primary_tasks.push_back(client_task);
    } else {
      ++reused_files;
    }
  }
  std::set<std::string> seen_targets;
  for (const auto& library : libraries) {
    const fs::path target = java_dir(core) / "libraries" / library.relative_path;
    if (seen_targets.insert(path_utf8(target)).second && !file_has_expected_size(target, library.size) &&
        !file_matches_sha1(target, library.sha1, library.size)) {
      if (reuse_file("libraries/" + library.relative_path, target, library.sha1, library.size)) {
        continue;
      }
      BatchTask library_task;
      library_task.target = path_utf8(target);
      library_task.sha1 = library.sha1;
      library_task.size = library.size;
      library_task.native = library.native;
      set_task_download_urls(library_task, library.url, download_sources);
      primary_tasks.push_back(library_task);
    }
  }
  std::string asset_index_id = "legacy";
  fs::path asset_index_path;
  bool has_asset_index = metadata.contains("assetIndex") && metadata["assetIndex"].is_object();
  if (has_asset_index) {
    asset_index_id = metadata["assetIndex"].value("id", "legacy");
    if (!safe_relative_path(asset_index_id)) {
      error_code = kVersionMetadataInvalid;
      error_key = "VERSION_METADATA_INVALID";
      error_message = "asset index id is invalid";
      return false;
    }
    asset_index_path = java_dir(core) / "assets" / "indexes" / (asset_index_id + ".json");
    const std::string asset_index_sha1 = metadata["assetIndex"].value("sha1", "");
    if (valid_url(metadata["assetIndex"].value("url", "")) && !file_matches_sha1(asset_index_path, asset_index_sha1, 0)) {
      if (!reuse_file("assets/indexes/" + asset_index_id + ".json", asset_index_path, asset_index_sha1, 0)) {
        BatchTask index_task;
        index_task.target = path_utf8(asset_index_path);
        index_task.sha1 = asset_index_sha1;
        set_task_download_urls(index_task, metadata["assetIndex"].value("url", ""), download_sources);
        primary_tasks.push_back(index_task);
      }
    }
  }
  if (metadata.contains("logging") && metadata["logging"].is_object() && metadata["logging"].contains("client") &&
      metadata["logging"]["client"].is_object() && metadata["logging"]["client"].contains("file") &&
      metadata["logging"]["client"]["file"].is_object()) {
    const auto& log_file = metadata["logging"]["client"]["file"];
    const std::string log_id = log_file.value("id", "");
    const std::string log_sha1 = log_file.value("sha1", "");
    if (safe_relative_path(log_id) && valid_url(log_file.value("url", "")) && valid_sha1(log_sha1)) {
      const fs::path log_path = java_dir(core) / "assets" / "log_configs" / log_id;
      const std::uint64_t log_size = log_file.value("size", 0ULL);
      if (!file_matches_sha1(log_path, log_sha1, log_size)) {
        if (!reuse_file("assets/log_configs/" + log_id, log_path, log_sha1, log_size)) {
          BatchTask log_task;
          log_task.target = path_utf8(log_path);
          log_task.sha1 = log_sha1;
          log_task.size = log_size;
          set_task_download_urls(log_task, log_file.value("url", ""), download_sources);
          primary_tasks.push_back(log_task);
        }
      }
    }
  }
  if (install_cancelled()) {
    return fail_cancelled();
  }
  const fs::path batch_dir = cache_dir / "curl";
  if (!run_batch_downloads(
          primary_tasks, batch_dir, error_message, effective_download_concurrency(core),
          [&](std::uint64_t downloaded, std::uint64_t total, double speed) {
            const double fraction = total > 0 ? static_cast<double>(downloaded) / static_cast<double>(total) : 1.0;
            emit_java_install_progress(core, id, "downloading", 8.0 + fraction * 36.0, downloaded, total, speed,
                                       "下载游戏文件");
          }, effective_download_speed_limit(core), cancel_flag, tracked_paths)) {
    if (install_cancelled()) {
      return fail_cancelled();
    }
    const bool hash_mismatch = error_message.find("SHA-1") != std::string::npos;
    error_code = hash_mismatch ? kHashMismatch : kDownloadFailed;
    error_key = hash_mismatch ? "HASH_MISMATCH" : "DOWNLOAD_FAILED";
    return false;
  }
  std::uint64_t downloaded_bytes = 0;
  for (const auto& task : primary_tasks) {
    std::error_code size_ec;
    downloaded_bytes += fs::file_size(task.target, size_ec);
  }
  std::size_t asset_count = 0;
  if (has_asset_index && fs::exists(asset_index_path, ec)) {
    nlohmann::json asset_index;
    {
      std::ifstream input(asset_index_path, std::ios::binary);
      asset_index = nlohmann::json::parse(input, nullptr, false);
    }
    if (asset_index.is_discarded() || !asset_index.is_object() || !asset_index.contains("objects") ||
        !asset_index["objects"].is_object()) {
      error_code = kVersionMetadataInvalid;
      error_key = "VERSION_METADATA_INVALID";
      error_message = "asset index is invalid";
      return false;
    }
    std::string override_asset_base;
    if (has_asset_base_override) {
      override_asset_base = asset_base_override;
      if (!override_asset_base.empty() && override_asset_base.back() != '/') {
        override_asset_base.push_back('/');
      }
    }
    struct AssetEntry {
      std::string hash;
      std::uint64_t size = 0;
    };
    std::vector<BatchTask> asset_tasks;
    std::vector<AssetEntry> assets;
    std::set<std::string> seen_assets;
    const std::size_t asset_total = asset_index["objects"].size();
    for (auto it = asset_index["objects"].begin(); it != asset_index["objects"].end(); ++it) {
      if (!it.value().is_object()) {
        continue;
      }
      const std::string hash = to_lower_ascii(it.value().value("hash", ""));
      if (!valid_sha1(hash) || !seen_assets.insert(hash).second) {
        continue;
      }
      assets.push_back({hash, it.value().value("size", 0ULL)});
    }
    std::map<std::string, std::vector<std::string>> prefix_hashes;
    for (const auto& asset : assets) {
      prefix_hashes[asset.hash.substr(0, 2)].push_back(asset.hash);
    }
    const fs::path assets_dir = java_dir(core) / "assets";
    const fs::path objects_dir = assets_dir / "objects";
    fs::path source_objects;
    std::map<std::string, bool> source_prefix_ready;
    std::size_t source_ready_prefixes = 0;
    for (const auto& root : reuse_roots) {
      if (prefix_hashes.empty()) {
        break;
      }
      const fs::path candidate = root / "assets" / "objects";
      std::error_code candidate_ec;
      if (!fs::is_directory(candidate, candidate_ec)) {
        continue;
      }
      std::map<std::string, bool> ready;
      std::size_t ready_count = 0;
      for (const auto& item : prefix_hashes) {
        const fs::path prefix_dir = candidate / path_from_utf8(item.first);
        std::error_code prefix_ec;
        if (!fs::is_directory(prefix_dir, prefix_ec)) {
          ready[item.first] = false;
          continue;
        }
        std::set<std::string> names;
        if (!list_directory_file_names(prefix_dir, names)) {
          ready[item.first] = false;
          continue;
        }
        bool all_present = true;
        for (const auto& hash : item.second) {
          if (names.find(hash) == names.end()) {
            all_present = false;
            break;
          }
        }
        ready[item.first] = all_present;
        if (all_present) {
          ++ready_count;
        }
      }
      if (ready_count > source_ready_prefixes) {
        source_ready_prefixes = ready_count;
        source_objects = candidate;
        source_prefix_ready = std::move(ready);
      }
      if (source_ready_prefixes == prefix_hashes.size()) {
        break;
      }
    }
    std::set<std::string> decided_prefixes;
    std::set<std::string> present_hashes;
    std::set<std::string> linked_hashes;
    auto mark_prefix_shared = [&](const std::string& prefix, bool linked) {
      decided_prefixes.insert(prefix);
      for (const auto& hash : prefix_hashes[prefix]) {
        present_hashes.insert(hash);
        if (linked) {
          linked_hashes.insert(hash);
        }
      }
    };
    if (!prefix_hashes.empty()) {
      std::error_code objects_status_ec;
      const fs::file_status objects_status = fs::symlink_status(objects_dir, objects_status_ec);
      const bool objects_exists = !objects_status_ec && fs::exists(objects_status);
      if (!objects_exists) {
        bool whole_linked = false;
        if (!source_objects.empty() && source_ready_prefixes == prefix_hashes.size()) {
          fs::create_directories(assets_dir, ec);
          ec.clear();
          if (create_directory_redirect(objects_dir, source_objects)) {
            whole_linked = true;
            for (const auto& item : prefix_hashes) {
              mark_prefix_shared(item.first, true);
            }
          }
        }
        if (!whole_linked && !source_objects.empty()) {
          fs::create_directories(objects_dir, ec);
          ec.clear();
          if (!ec) {
            for (const auto& item : prefix_hashes) {
              if (!source_prefix_ready[item.first]) {
                continue;
              }
              if (create_directory_redirect(objects_dir / path_from_utf8(item.first),
                                            source_objects / path_from_utf8(item.first))) {
                mark_prefix_shared(item.first, true);
              }
            }
          }
        }
      } else {
        for (const auto& item : prefix_hashes) {
          const std::string& prefix = item.first;
          const fs::path target_prefix = objects_dir / path_from_utf8(prefix);
          std::error_code prefix_status_ec;
          const fs::file_status prefix_status = fs::symlink_status(target_prefix, prefix_status_ec);
          if (prefix_status_ec || !fs::exists(prefix_status)) {
            if (!source_objects.empty() && source_prefix_ready[prefix] &&
                create_directory_redirect(target_prefix, source_objects / path_from_utf8(prefix))) {
              mark_prefix_shared(prefix, true);
            } else {
              decided_prefixes.insert(prefix);
            }
            continue;
          }
          std::set<std::string> names;
          if (!list_directory_file_names(target_prefix, names)) {
            continue;
          }
          decided_prefixes.insert(prefix);
          const bool linked = fs::is_symlink(prefix_status);
          for (const auto& hash : item.second) {
            if (names.find(hash) != names.end()) {
              present_hashes.insert(hash);
              if (linked) {
                linked_hashes.insert(hash);
              }
            }
          }
        }
      }
      for (const auto& item : prefix_hashes) {
        if (decided_prefixes.count(item.first)) {
          continue;
        }
        std::error_code prefix_ec;
        if (!fs::is_directory(objects_dir / path_from_utf8(item.first), prefix_ec)) {
          decided_prefixes.insert(item.first);
        }
      }
    }
    std::size_t processed_assets = 0;
    for (const auto& asset : assets) {
      if (install_cancelled()) {
        return fail_cancelled();
      }
      const std::string& hash = asset.hash;
      const std::string prefix = hash.substr(0, 2);
      const fs::path target = objects_dir / path_from_utf8(prefix) / hash;
      bool satisfied = false;
      bool linked = false;
      if (decided_prefixes.count(prefix)) {
        satisfied = present_hashes.find(hash) != present_hashes.end();
        linked = linked_hashes.find(hash) != linked_hashes.end();
      } else if (file_has_expected_size(target, asset.size) || file_matches_sha1(target, hash, 0)) {
        satisfied = true;
      }
      if (satisfied) {
        ++asset_count;
        if (linked) {
          ++reused_files;
          reused_bytes += asset.size;
        }
      } else if (!reuse_file("assets/objects/" + prefix + "/" + hash, target, hash, asset.size)) {
        BatchTask asset_task;
        asset_task.target = path_utf8(target);
        asset_task.sha1 = hash;
        asset_task.size = asset.size;
        if (has_asset_base_override) {
          asset_task.url = override_asset_base + prefix + "/" + hash;
        } else {
          set_task_download_urls(asset_task, "https://resources.download.minecraft.net/" + prefix + "/" + hash,
                                 download_sources);
        }
        if (!valid_url(asset_task.url)) {
          error_code = kVersionMetadataInvalid;
          error_key = "VERSION_METADATA_INVALID";
          error_message = "asset base URL is invalid";
          return false;
        }
        asset_tasks.push_back(asset_task);
      } else {
        ++asset_count;
      }
      ++processed_assets;
      if (asset_total > 0 && (processed_assets % 256 == 0 || processed_assets == assets.size())) {
        const double fraction =
            asset_total > 0 ? std::min(1.0, static_cast<double>(processed_assets) / static_cast<double>(asset_total)) : 1.0;
        emit_java_install_progress(core, id, "checking", 44.0 + fraction * 46.0, processed_assets, asset_total, 0.0,
                                   "校验游戏文件");
      }
    }
    if (asset_total > 0) {
      emit_java_install_progress(core, id, "checking", 90.0, asset_total, asset_total, 0.0, "校验游戏文件");
    }
    if (install_cancelled()) {
      return fail_cancelled();
    }
    if (!asset_tasks.empty() && !run_batch_downloads(
          asset_tasks, batch_dir, error_message, effective_download_concurrency(core),
          [&](std::uint64_t downloaded, std::uint64_t total, double speed) {
            const double fraction = total > 0 ? static_cast<double>(downloaded) / static_cast<double>(total) : 1.0;
            emit_java_install_progress(core, id, "downloading", 46.0 + fraction * 44.0, downloaded, total, speed,
                                       "下载资源文件");
          }, effective_download_speed_limit(core), cancel_flag, tracked_paths)) {
      if (install_cancelled()) {
        return fail_cancelled();
      }
      const bool hash_mismatch = error_message.find("SHA-1") != std::string::npos;
      error_code = hash_mismatch ? kHashMismatch : kDownloadFailed;
      error_key = hash_mismatch ? "HASH_MISMATCH" : "DOWNLOAD_FAILED";
      return false;
    }
    asset_count += asset_tasks.size();
    for (const auto& task : asset_tasks) {
      std::error_code size_ec;
      downloaded_bytes += fs::file_size(task.target, size_ec);
    }
  }
  if (install_cancelled()) {
    return fail_cancelled();
  }
  emit_java_install_progress(core, id, "extracting", 92.0, 0, 0, 0, "解压运行库");
  if (!extract_native_libraries(libraries, java_dir(core) / "libraries", version_dir / "natives", error_message)) {
    error_code = kDownloadFailed;
    error_key = "DOWNLOAD_FAILED";
    return false;
  }
  if (install_cancelled()) {
    return fail_cancelled();
  }
  apply_game_language(java_dir(core), "zh_cn");
  emit_java_install_progress(core, id, "configuring", 96.0, 0, 0, 0, "写入默认中文设置");
  summary = {
      {"id", id},
      {"version", id},
      {"edition", "java"},
      {"directory", path_utf8(version_dir)},
      {"libraries", libraries.size()},
      {"assets", asset_count},
      {"downloadedBytes", downloaded_bytes},
      {"reusedFiles", reused_files},
      {"reusedBytes", reused_bytes},
      {"verified", true},
      {"clientSha1", client_task.sha1},
  };
  return true;
}

bool fetch_json_url(const std::string& url, const fs::path& cache_path, bool refresh, nlohmann::json& parsed,
                    std::string& error_message) {
  std::error_code ec;
  if (!refresh && fs::exists(cache_path, ec)) {
    std::ifstream cached_input(cache_path, std::ios::binary);
    nlohmann::json cached = nlohmann::json::parse(cached_input, nullptr, false);
    if (!cached.is_discarded()) {
      parsed = std::move(cached);
      return true;
    }
  }
  const fs::path temp_path = path_utf8(cache_path) + ".fetch";
  if (!run_curl_download(url, temp_path, error_message)) {
    return false;
  }
  std::ifstream input(temp_path, std::ios::binary);
  nlohmann::json candidate = nlohmann::json::parse(input, nullptr, false);
  if (candidate.is_discarded()) {
    fs::remove(temp_path, ec);
    error_message = "official loader metadata is invalid JSON";
    return false;
  }
  fs::create_directories(cache_path.parent_path(), ec);
  fs::copy_file(temp_path, cache_path, fs::copy_options::overwrite_existing, ec);
  fs::remove(temp_path, ec);
  parsed = std::move(candidate);
  return true;
}

bool fetch_loader_list_json(const std::string& url, const fs::path& cache_path, bool refresh, nlohmann::json& parsed,
                           std::string& error_message) {
  std::error_code ec;
  if (!refresh && fs::exists(cache_path, ec)) {
    std::ifstream cached_input(cache_path, std::ios::binary);
    nlohmann::json cached = nlohmann::json::parse(cached_input, nullptr, false);
    if (!cached.is_discarded() && cached.is_array()) {
      parsed = std::move(cached);
      return true;
    }
  }
  const fs::path temp_path = path_utf8(cache_path) + ".fetch";
  const fs::path status_path = path_utf8(cache_path) + ".status";
  fs::create_directories(cache_path.parent_path(), ec);
  int status = -1;
#ifdef _WIN32
  const std::string command = "curl -sSL --retry 2 --retry-delay 1 --connect-timeout 15 --max-time 60 -o " +
                              shell_quote_double(path_utf8(temp_path)) + " -w \"%{http_code}\" " +
                              shell_quote_double(url) + " > " + shell_quote_double(path_utf8(status_path)) + " 2>NUL";
#else
  const std::string command = "curl -sSL --retry 2 --retry-delay 1 --connect-timeout 15 --max-time 60 -o " +
                              shell_quote_single(path_utf8(temp_path)) + " -w \"%{http_code}\" " +
                              shell_quote_single(url) + " > " + shell_quote_single(path_utf8(status_path)) + " 2>/dev/null";
#endif
  const int exit_status = run_shell_command(command.c_str());
  {
    std::ifstream status_input(status_path, std::ios::binary);
    if (status_input.is_open()) {
      status = std::atoi(trim_ascii(std::string((std::istreambuf_iterator<char>(status_input)), std::istreambuf_iterator<char>())).c_str());
    }
  }
  fs::remove(status_path, ec);
  if (exit_status != 0) {
    fs::remove(temp_path, ec);
    error_message = "download failed: " + url;
    return false;
  }
  std::ifstream input(temp_path, std::ios::binary);
  const std::string body((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
  input.close();
  if (status == 400 || status == 404 || status == 422) {
    const std::string trimmed = trim_ascii(body);
    if (trimmed.empty() || trimmed == "[]" || trimmed == "{}" || trimmed == "null") {
      parsed = nlohmann::json::array();
      std::ofstream output(temp_path, std::ios::binary | std::ios::trunc);
      output << "[]";
      output.close();
      fs::copy_file(temp_path, cache_path, fs::copy_options::overwrite_existing, ec);
      fs::remove(temp_path, ec);
      return true;
    }
    fs::remove(temp_path, ec);
    error_message = "official loader metadata request was rejected";
    return false;
  }
  if (status != 200) {
    fs::remove(temp_path, ec);
    error_message = "official loader metadata request failed (" + std::to_string(status) + ")";
    return false;
  }
  nlohmann::json candidate = nlohmann::json::parse(body, nullptr, false);
  if (candidate.is_discarded() || !candidate.is_array()) {
    fs::remove(temp_path, ec);
    error_message = "official loader metadata is invalid JSON";
    return false;
  }
  fs::copy_file(temp_path, cache_path, fs::copy_options::overwrite_existing, ec);
  fs::remove(temp_path, ec);
  parsed = std::move(candidate);
  return true;
}

std::vector<std::string> neoforge_versions_for_minecraft(const std::string& minecraft) {
  std::string prefix;
  if (minecraft.rfind("1.", 0) == 0) {
    
    std::vector<std::string> parts;
    std::stringstream stream(minecraft.substr(2));
    std::string part;
    while (std::getline(stream, part, '.')) {
      if (!part.empty()) {
        parts.push_back(part);
      }
    }
    if (!parts.empty()) {
      const std::string minor = parts[0];
      const std::string patch = parts.size() > 1 ? parts[1] : "0";
      prefix = minor + "." + patch + ".";
    }
  } else if (minecraft.find('.') != std::string::npos) {
    
    prefix = minecraft + ".";
  }
  return {prefix};
}

int compare_loader_versions(const std::string& left, const std::string& right) {
  auto split_numeric = [](const std::string& value) {
    std::vector<long long> numbers;
    std::stringstream stream(value);
    std::string part;
    while (std::getline(stream, part, '.')) {
      if (part.empty() || part[0] < '0' || part[0] > '9') {
        break;
      }
      numbers.push_back(std::atoll(part.c_str()));
    }
    return numbers;
  };
  const std::size_t left_dash = left.find('-');
  const std::size_t right_dash = right.find('-');
  const std::vector<long long> left_numbers = split_numeric(left.substr(0, left_dash));
  const std::vector<long long> right_numbers = split_numeric(right.substr(0, right_dash));
  const std::size_t count = std::max(left_numbers.size(), right_numbers.size());
  for (std::size_t index = 0; index < count; ++index) {
    const long long lv = index < left_numbers.size() ? left_numbers[index] : 0;
    const long long rv = index < right_numbers.size() ? right_numbers[index] : 0;
    if (lv != rv) {
      return lv < rv ? -1 : 1;
    }
  }
  const bool left_release = left_dash == std::string::npos;
  const bool right_release = right_dash == std::string::npos;
  if (left_release != right_release) {
    return left_release ? 1 : -1;
  }
  if (left_release) {
    return 0;
  }
  const std::string left_pre = left.substr(left_dash + 1);
  const std::string right_pre = right.substr(right_dash + 1);
  if (left_pre == right_pre) {
    return 0;
  }
  return left_pre < right_pre ? -1 : 1;
}

std::string safe_cache_token(const std::string& value) {
  std::string result;
  for (const unsigned char ch : value) {
    if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '.' || ch == '-') {
      result.push_back(static_cast<char>(ch));
    } else {
      result.push_back('_');
    }
  }
  return result;
}


int quilt_profile_status(const fs::path& cache_dir, const std::string& minecraft, const std::string& loader_version,
                         bool refresh) {
  const std::string token = safe_cache_token(minecraft) + "-" + safe_cache_token(loader_version);
  const fs::path ok_path = cache_dir / ("quilt-profile-ok-" + token + ".json");
  const fs::path missing_path = cache_dir / ("quilt-profile-missing-" + token + ".txt");
  std::error_code ec;
  if (!refresh) {
    if (fs::exists(missing_path, ec)) {
      return 0;
    }
    if (fs::exists(ok_path, ec)) {
      return 1;
    }
  }
  const std::string url = "https://meta.quiltmc.org/v3/versions/loader/" + url_encode(minecraft) + "/" +
                          url_encode(loader_version) + "/profile/json";
  const fs::path temp_path = cache_dir / ("quilt-profile-fetch-" + token + ".json");
  const fs::path status_path = cache_dir / ("quilt-profile-status-" + token + ".txt");
  fs::remove(temp_path, ec);
  fs::remove(status_path, ec);
  std::string command;
#ifdef _WIN32
  command = "curl -sSL --connect-timeout 6 --max-time 15 -o " + shell_quote_double(path_utf8(temp_path)) +
            " -w \"%{http_code}\" " + shell_quote_double(url) + " > " + shell_quote_double(path_utf8(status_path)) +
            " 2>NUL";
#else
  command = "curl -sSL --connect-timeout 6 --max-time 15 -o " + shell_quote_single(path_utf8(temp_path)) +
            " -w \"%{http_code}\" " + shell_quote_single(url) + " > " + shell_quote_single(path_utf8(status_path)) +
            " 2>/dev/null";
#endif
  run_shell_command(command);
  int status = -1;
  {
    std::ifstream input(status_path, std::ios::binary);
    if (input) {
      const std::string text = trim_ascii(std::string((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>()));
      status = std::atoi(text.c_str());
    }
  }
  fs::remove(status_path, ec);
  if (status == 404 || status == 400 || status == 410) {
    fs::remove(temp_path, ec);
    std::ofstream missing(missing_path, std::ios::binary | std::ios::trunc);
    missing << "missing\n";
    return 0;
  }
  if (status == 200) {
    nlohmann::json profile;
    {
      std::ifstream input(temp_path, std::ios::binary);
      profile = nlohmann::json::parse(input, nullptr, false);
    }
    fs::remove(temp_path, ec);
    if (profile.is_object() && profile.contains("mainClass") && profile["mainClass"].is_string() &&
        !profile["mainClass"].get<std::string>().empty()) {
      std::ofstream cached(ok_path, std::ios::binary | std::ios::trunc);
      if (cached) {
        cached << profile.dump();
      }
      fs::remove(missing_path, ec);
      return 1;
    }
  }
  fs::remove(temp_path, ec);
  return -1;
}

bool loader_metadata_text_usable(const std::string& text, const std::string& required_token = {}) {
  if (text.size() < 120) {
    return false;
  }
  if (text.find("<metadata") == std::string::npos || text.find("</metadata>") == std::string::npos ||
      text.find("<version>") == std::string::npos) {
    return false;
  }
  if (!required_token.empty() && text.find(required_token) == std::string::npos) {
    return false;
  }
  return true;
}

bool fetch_loader_metadata_file(const std::string& url, const fs::path& target, const std::string& required_token = {}) {
  std::error_code ec;
  fs::create_directories(target.parent_path(), ec);
  const fs::path part = path_utf8(target) + ".part";
  fs::remove(part, ec);
  std::string command;
#ifdef _WIN32
  command = "curl -sSL --connect-timeout 4 --max-time 10 -o " +
            shell_quote_double(path_utf8(part)) + " " + shell_quote_double(url) + " 2>NUL";
#else
  command = "curl -sSL --connect-timeout 4 --max-time 10 -o " +
            shell_quote_single(path_utf8(part)) + " " + shell_quote_single(url) + " 2>/dev/null";
#endif
  const int status = run_shell_command(command.c_str());
  if (status != 0) {
    fs::remove(part, ec);
    return false;
  }
  std::string text;
  {
    std::ifstream input(part, std::ios::binary);
    if (!input) {
      fs::remove(part, ec);
      return false;
    }
    text.assign((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
  }
  if (!loader_metadata_text_usable(text, required_token)) {
    fs::remove(part, ec);
    return false;
  }
  fs::remove(target, ec);
  ec.clear();
  fs::rename(part, target, ec);
  if (ec) {
    fs::remove(part, ec);
    return false;
  }
  return true;
}

std::string read_text_file_quiet(const fs::path& path) {
  std::ifstream input(path, std::ios::binary);
  if (!input) {
    return {};
  }
  return std::string((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
}

bool official_loader_versions(AclCore* core, const std::string& loader, const std::string& minecraft, bool refresh,
                              nlohmann::json& versions, std::string& error_message) {
  versions = nlohmann::json::array();
  const fs::path cache_dir = acl_dir(core) / "cache" / "loaders";
  std::error_code ec;
  fs::create_directories(cache_dir, ec);
  if (loader == "fabric" || loader == "quilt") {
    const std::string original_base = loader == "fabric" ? "https://meta.fabricmc.net/v2/versions/loader/"
                                                         : "https://meta.quiltmc.org/v3/versions/loader/";
    std::vector<std::string> list_urls;
    if (loader == "fabric") {
      for (const auto& source : ordered_download_sources(core)) {
        const std::string url = rewrite_download_url(original_base + url_encode(minecraft), source);
        if (valid_url(url) && std::find(list_urls.begin(), list_urls.end(), url) == list_urls.end()) {
          list_urls.push_back(url);
        }
      }
    } else {
      list_urls.push_back(original_base + url_encode(minecraft));
    }
    const fs::path list_cache = cache_dir / (loader + "-" + minecraft + ".json");
    nlohmann::json list;
    bool list_loaded = false;
    for (const auto& url : list_urls) {
      if (refresh) {
        std::error_code remove_ec;
        fs::remove(list_cache, remove_ec);
      }
      if (fetch_loader_list_json(url, list_cache, false, list, error_message)) {
        list_loaded = true;
        break;
      }
    }
    if (!list_loaded) {
      return false;
    }
    if (!list.is_array()) {
      error_message = "official loader list is invalid";
      return false;
    }
    for (const auto& item : list) {
      if (!item.is_object() || !item.contains("loader") || !item["loader"].is_object() ||
          !item["loader"].contains("version") || !item["loader"]["version"].is_string()) {
        continue;
      }
      const std::string version = item["loader"]["version"].get<std::string>();
      bool stable = true;
      if (item["loader"].contains("stable") && item["loader"]["stable"].is_boolean()) {
        stable = item["loader"]["stable"].get<bool>();
      } else if (version.find("beta") != std::string::npos || version.find("alpha") != std::string::npos ||
                 version.find("pre") != std::string::npos) {
        stable = false;
      }
      versions.push_back({{"version", version}, {"stable", stable}});
    }
    if (loader == "quilt") {
      
      
      std::sort(versions.begin(), versions.end(), [](const nlohmann::json& left, const nlohmann::json& right) {
        const int compared = compare_loader_versions(left.value("version", ""), right.value("version", ""));
        if (compared != 0) {
          return compared > 0;
        }
        return left.value("stable", false) > right.value("stable", false);
      });
      nlohmann::json unique_versions = nlohmann::json::array();
      std::set<std::string> seen_versions;
      for (const auto& item : versions) {
        const std::string version = item.value("version", "");
        if (version.empty() || !safe_relative_path(version) || version.find('/') != std::string::npos ||
            version.find('\\') != std::string::npos) {
          continue;
        }
        if (seen_versions.insert(version).second) {
          unique_versions.push_back(item);
        }
      }
      versions = std::move(unique_versions);
      std::vector<std::string> probe_candidates;
      for (const auto& item : versions) {
        if (item.value("stable", false)) {
          probe_candidates.push_back(item.value("version", ""));
          if (probe_candidates.size() >= 4) {
            break;
          }
        }
      }
      for (const auto& item : versions) {
        if (probe_candidates.size() >= 6) {
          break;
        }
        if (!item.value("stable", false)) {
          probe_candidates.push_back(item.value("version", ""));
        }
      }
      std::set<std::string> missing_versions;
      for (const auto& candidate : probe_candidates) {
        if (quilt_profile_status(cache_dir, minecraft, candidate, refresh) == 0) {
          missing_versions.insert(candidate);
        }
      }
      if (!missing_versions.empty()) {
        nlohmann::json filtered = nlohmann::json::array();
        for (const auto& item : versions) {
          if (missing_versions.count(item.value("version", "")) == 0) {
            filtered.push_back(item);
          }
        }
        versions = std::move(filtered);
      }
    }
  } else if (loader == "forge") {
    const fs::path xml_path = cache_dir / "forge-maven-metadata.xml";
    const std::string prefix = minecraft + "-";
    const std::string required_token = "<version>" + prefix;
    if (refresh) {
      fs::remove(xml_path, ec);
    }
    if (!loader_metadata_text_usable(read_text_file_quiet(xml_path), required_token)) {
      const std::string stale_cache = read_text_file_quiet(xml_path);
      fs::remove(xml_path, ec);
      bool downloaded = fetch_loader_metadata_file("https://maven.minecraftforge.net/net/minecraftforge/forge/maven-metadata.xml",
                                                   xml_path, required_token);
      if (!downloaded) {
        
        
        const fs::path bundled = acl_dir(core) / "bin" / "forge-metadata.xml";
        const std::string bundled_text = read_text_file_quiet(bundled);
        if (loader_metadata_text_usable(bundled_text, required_token)) {
          std::ofstream output(xml_path, std::ios::binary | std::ios::trunc);
          output << bundled_text;
          downloaded = true;
        }
      }
      if (!downloaded) {
        downloaded = fetch_loader_metadata_file("https://bmclapi2.bangbang93.com/maven/net/minecraftforge/forge/maven-metadata.xml",
                                                xml_path, required_token);
      }
      if (!downloaded && loader_metadata_text_usable(stale_cache, required_token)) {
        std::ofstream output(xml_path, std::ios::binary | std::ios::trunc);
        output << stale_cache;
        downloaded = true;
      }
      if (!downloaded) {
        fs::remove(xml_path, ec);
        error_message = "Forge 版本列表获取失败";
        return false;
      }
    }
    const std::string xml = read_text_file_quiet(xml_path);
    std::vector<std::string> all;
    std::size_t cursor = 0;
    while ((cursor = xml.find("<version>", cursor)) != std::string::npos) {
      const auto end = xml.find("</version>", cursor);
      if (end == std::string::npos) {
        break;
      }
      const std::string value = trim_ascii(xml.substr(cursor + 9, end - cursor - 9));
      if (value.rfind(prefix, 0) == 0 && value.size() > prefix.size()) {
        const std::string suffix = value.substr(prefix.size());
        if (!suffix.empty() && suffix[0] >= '0' && suffix[0] <= '9' && suffix.find('-') == std::string::npos) {
          all.push_back(suffix);
        }
      }
      cursor = end + 10;
    }
    std::sort(all.begin(), all.end(), [](const std::string& left, const std::string& right) {
      const int compared = compare_loader_versions(left, right);
      if (compared != 0) {
        return compared < 0;
      }
      return left < right;
    });
    all.erase(std::unique(all.begin(), all.end()), all.end());
    std::reverse(all.begin(), all.end());
    for (const auto& value : all) {
      versions.push_back({{"version", value}, {"stable", true}});
    }
  } else if (loader == "neoforge") {
    const std::string metadata_url = "https://maven.neoforged.net/releases/net/neoforged/neoforge/maven-metadata.xml";
    const std::string mirror_metadata_url = "https://bmclapi2.bangbang93.com/maven/net/neoforged/neoforge/maven-metadata.xml";
    const fs::path xml_path = cache_dir / ("neoforge-" + minecraft + ".xml");
    const std::vector<std::string> prefixes = neoforge_versions_for_minecraft(minecraft);
    const std::string prefix = prefixes.empty() ? std::string() : prefixes.front();
    if (prefix.empty()) {
      error_message = "unsupported NeoForge Minecraft version";
      return false;
    }
    const std::string required_token = "<version>" + prefix;
    if (refresh) {
      fs::remove(xml_path, ec);
    }
    bool cache_has_target = loader_metadata_text_usable(read_text_file_quiet(xml_path), required_token);
    if (!cache_has_target) {
      const std::string stale_cache = read_text_file_quiet(xml_path);
      fs::remove(xml_path, ec);
      bool downloaded = fetch_loader_metadata_file(metadata_url, xml_path, required_token);
      if (!downloaded) {
        
        
        const fs::path bundled = acl_dir(core) / "bin" / "neoforge-metadata.xml";
        const std::string bundled_text = read_text_file_quiet(bundled);
        if (loader_metadata_text_usable(bundled_text, required_token)) {
          std::ofstream output(xml_path, std::ios::binary | std::ios::trunc);
          output << bundled_text;
          downloaded = true;
        }
      }
      if (!downloaded) {
        downloaded = fetch_loader_metadata_file(mirror_metadata_url, xml_path, required_token);
      }
      if (!downloaded && loader_metadata_text_usable(stale_cache, required_token)) {
        std::ofstream output(xml_path, std::ios::binary | std::ios::trunc);
        output << stale_cache;
        downloaded = true;
      }
      if (!downloaded) {
        fs::remove(xml_path, ec);
        error_message = "NeoForge 版本列表获取失败";
        return false;
      }
    }
    const std::string xml = read_text_file_quiet(xml_path);
    if (xml.empty()) {
      error_message = "official NeoForge metadata is empty";
      return false;
    }
    std::vector<std::string> all;
    std::size_t cursor = 0;
    while ((cursor = xml.find("<version>", cursor)) != std::string::npos) {
      const auto end = xml.find("</version>", cursor);
      if (end == std::string::npos) {
        break;
      }
      const std::string value = trim_ascii(xml.substr(cursor + 9, end - cursor - 9));
      if (value.rfind(prefix, 0) == 0) {
        all.push_back(value);
      }
      cursor = end + 10;
    }
    std::sort(all.begin(), all.end(), [](const std::string& left, const std::string& right) {
      const int compared = compare_loader_versions(left, right);
      if (compared != 0) {
        return compared < 0;
      }
      return left < right;
    });
    all.erase(std::unique(all.begin(), all.end()), all.end());
    std::reverse(all.begin(), all.end());
    for (const auto& value : all) {
      versions.push_back({{"version", value}, {"stable", value.find("-beta") == std::string::npos}});
    }
  } else {
    error_message = "unsupported loader";
    return false;
  }
  (void)error_message;
  return true;
}

AclResult java_loader_versions_impl(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error)) {
    return error;
  }
  if (!reject_unknown_keys(request, {"loader", "minecraft", "refresh"}, error)) {
    return error;
  }
  if (!request.contains("loader") || !request["loader"].is_string() || !request.contains("minecraft") ||
      !request["minecraft"].is_string()) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "loader and minecraft are required");
  }
  const std::string loader = lowercase_ascii(request["loader"].get<std::string>());
  const std::string minecraft = request["minecraft"].get<std::string>();
  if ((loader != "fabric" && loader != "quilt" && loader != "forge" && loader != "neoforge") ||
      !safe_relative_path(minecraft)) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "loader or minecraft is invalid");
  }
  const bool refresh = request.value("refresh", false);
  nlohmann::json versions;
  std::string message;
  if (!official_loader_versions(core, loader, minecraft, refresh, versions, message)) {
    return failure(kNetworkError, "NETWORK_ERROR", message);
  }
  return success({{"loader", loader}, {"minecraft", minecraft}, {"versions", versions}, {"source", "official"}, {"loaderUnavailable", versions.empty()}});
}

std::string loader_title_name(const std::string& loader) {
  if (loader == "fabric") {
    return "Fabric";
  }
  if (loader == "quilt") {
    return "Quilt";
  }
  if (loader == "forge") {
    return "Forge";
  }
  if (loader == "neoforge") {
    return "NeoForge";
  }
  return loader;
}

std::string pcl_loader_version_id(const std::string& base_version, const std::string& loader, const std::string& loader_version) {
  if (base_version.empty() || loader_version.empty()) {
    return {};
  }
  if (loader == "fabric" || loader == "quilt") {
    return base_version + "-" + loader_title_name(loader) + " " + loader_version;
  }
  if (loader == "forge" || loader == "neoforge") {
    return base_version + "-" + loader_title_name(loader) + "_" + loader_version;
  }
  return base_version;
}

bool extract_loader_installer_metadata(const fs::path& installer, const fs::path& target_dir,
                                       nlohmann::json& install_profile, nlohmann::json& version_json,
                                       std::string& error_message) {
  std::error_code ec;
  fs::remove_all(target_dir, ec);
  fs::create_directories(target_dir, ec);
  if (ec) {
    error_message = "failed to prepare installer metadata directory";
    return false;
  }
  std::string command;
#ifdef _WIN32
  command = "tar -xf " + shell_quote_double(path_utf8(installer)) + " -C " + shell_quote_double(path_utf8(target_dir)) +
            " install_profile.json version.json >NUL 2>NUL";
#else
  command = "unzip -qo " + shell_quote_single(path_utf8(installer)) + " install_profile.json version.json -d " +
            shell_quote_single(path_utf8(target_dir)) + " >/dev/null 2>&1";
#endif
  if (run_shell_command(command) != 0) {
    error_message = "failed to extract installer metadata";
    return false;
  }
  auto read_json = [&](const char* name, nlohmann::json& out) {
    const fs::path path = target_dir / name;
    std::ifstream input(path, std::ios::binary);
    if (!input) {
      return false;
    }
    out = nlohmann::json::parse(input, nullptr, false);
    return !out.is_discarded() && out.is_object();
  };
  if (!read_json("install_profile.json", install_profile) || !read_json("version.json", version_json)) {
    error_message = "installer metadata is invalid";
    return false;
  }
  return true;
}

std::vector<std::string> installer_library_download_urls(const std::string& original_url, const std::string& relative) {
  std::vector<std::string> urls;
  auto add = [&](const std::string& value) {
    if (valid_url(value) && std::find(urls.begin(), urls.end(), value) == urls.end()) {
      urls.push_back(value);
    }
  };
  if (!original_url.empty()) {
    add(original_url);
    add(rewrite_download_url(original_url, "bmclapi"));
  }
  if (relative.rfind("net/fabricmc/", 0) == 0) {
    add("https://maven.fabricmc.net/" + relative);
  }
  if (!original_url.empty()) {
    add("https://libraries.minecraft.net/" + relative);
    add("https://repo1.maven.org/maven2/" + relative);
  }
  return urls;
}

bool prepare_loader_installer_dependencies(const std::vector<const nlohmann::json*>& library_lists, const fs::path& libraries_dir,
                                           const std::vector<std::string>& reuse_roots_dummy,
                                           std::vector<BatchTask>& tasks, std::string& error_message) {
  (void)reuse_roots_dummy;
  std::set<std::string> seen_targets;
  for (const nlohmann::json* list : library_lists) {
    if (list == nullptr || !list->is_array()) {
      continue;
    }
    for (const auto& library : *list) {
      if (!library.is_object()) {
        continue;
      }
      if (library.contains("rules") && !rules_allow(library["rules"])) {
        continue;
      }
      std::string relative;
      std::string url;
      std::string sha1;
      std::uint64_t size = 0;
      if (library.contains("downloads") && library["downloads"].is_object() &&
          library["downloads"].contains("artifact") && library["downloads"]["artifact"].is_object()) {
        const auto& artifact = library["downloads"]["artifact"];
        relative = artifact.value("path", "");
        url = artifact.value("url", "");
        sha1 = artifact.value("sha1", "");
        if (artifact.contains("size") && artifact["size"].is_number()) {
          const long long parsed_size = artifact["size"].get<long long>();
          size = parsed_size > 0 ? static_cast<std::uint64_t>(parsed_size) : 0;
        }
      }
      if (relative.empty()) {
        const std::string name = library.value("name", "");
        relative = maven_path_from_name(name);
        if (url.empty() && library.contains("url") && library["url"].is_string()) {
          std::string base = library["url"].get<std::string>();
          if (!base.empty()) {
            if (base.back() != '/') base.push_back('/');
            url = base + relative;
          }
        }
      }
      if (relative.empty() || !safe_relative_path(relative) || relative.find("..") != std::string::npos) {
        error_message = "installer library path is invalid";
        return false;
      }
      if (!seen_targets.insert(relative).second) {
        continue;
      }
      const fs::path target = libraries_dir / relative;
      std::error_code file_ec;
      if (fs::exists(target, file_ec)) {
        if (!sha1.empty() && file_matches_sha1(target, sha1, size)) {
          continue;
        }
        if (sha1.empty() && size > 0 && file_has_expected_size(target, size)) {
          continue;
        }
      }
      if (url.empty()) {
        
        continue;
      }
      const std::vector<std::string> urls = installer_library_download_urls(url, relative);
      if (urls.empty()) {
        error_message = "installer library URL is invalid: " + relative;
        return false;
      }
      BatchTask task;
      task.target = path_utf8(target);
      task.sha1 = sha1;
      task.size = size;
      task.url = urls[0];
      for (std::size_t index = 1; index < urls.size(); ++index) {
        if (index == 1) {
          task.alt_url = urls[index];
        } else {
          task.extra_urls.push_back(urls[index]);
        }
      }
      tasks.push_back(task);
    }
  }
  return true;
}

std::string read_file_tail(const fs::path& path, std::size_t max_bytes, int max_lines);

std::string log_diagnostic_line(const fs::path& log_path, bool prefer_error) {
  std::string content = read_file_tail(log_path, 32768, 400);
  std::vector<std::string> lines;
  std::stringstream stream(content);
  std::string line;
  while (std::getline(stream, line)) {
    if (!line.empty() && line.back() == '\r') {
      line.pop_back();
    }
    line = trim_ascii(line);
    if (!line.empty()) {
      lines.push_back(line);
    }
  }
  if (lines.empty()) {
    return {};
  }
  const std::string lower_needles[] = {"exception", "error", "failed", "caused by", "missing", "unable", "cannot", "certificate"};
  if (prefer_error) {
    for (auto it = lines.rbegin(); it != lines.rend(); ++it) {
      const std::string lower = to_lower_ascii(*it);
      for (const auto& needle : lower_needles) {
        if (lower.find(needle) != std::string::npos) {
          std::string result = *it;
          if (result.size() > 220) {
            result = result.substr(0, 217) + "...";
          }
          return result;
        }
      }
    }
  }
  std::string result = lines.back();
  if (result.size() > 220) {
    result = result.substr(0, 217) + "...";
  }
  return result;
}

nlohmann::json merge_loader_metadata(const nlohmann::json& base, const nlohmann::json& loader_metadata,
                                     const std::string& final_id, const std::string& minecraft_id,
                                     const std::string& loader, const std::string& loader_version) {
  nlohmann::json merged = loader_metadata;
  merged["id"] = final_id;
  merged["aclBaseVersion"] = minecraft_id;
  merged["aclLoader"] = loader;
  merged["aclLoaderVersion"] = loader_version;
  merged.erase("inheritsFrom");
  for (const char* key : {"assetIndex", "assets", "downloads", "javaVersion", "complianceLevel", "minimumLauncherVersion",
                          "releaseTime", "time", "type"}) {
    if (!merged.contains(key) && base.contains(key)) {
      merged[key] = base[key];
    }
  }
  if (!merged.contains("logging") && base.contains("logging")) {
    merged["logging"] = base["logging"];
  }
  auto library_path = [](const nlohmann::json& library) -> std::string {
    if (library.contains("downloads") && library["downloads"].is_object() &&
        library["downloads"].contains("artifact") && library["downloads"]["artifact"].is_object() &&
        library["downloads"]["artifact"].contains("path") && library["downloads"]["artifact"]["path"].is_string()) {
      const std::string path = library["downloads"]["artifact"]["path"].get<std::string>();
      if (!path.empty()) {
        return path;
      }
    }
    return maven_path_from_name(library.value("name", ""));
  };
  auto library_key = [](const nlohmann::json& library) -> std::string {
    std::string name = library.value("name", "");
    const std::size_t at = name.find('@');
    if (at != std::string::npos) {
      name = name.substr(0, at);
    }
    std::vector<std::string> parts;
    std::stringstream stream(name);
    std::string part;
    while (std::getline(stream, part, ':')) {
      parts.push_back(part);
    }
    if (parts.size() >= 2) {
      return parts[0] + ":" + parts[1] + (parts.size() >= 4 ? ":" + parts[3] : "");
    }
    return name;
  };
  nlohmann::json libraries = nlohmann::json::array();
  std::set<std::string> seen_keys;
  std::set<std::string> seen_paths;
  auto append_libraries = [&](const nlohmann::json& source) {
    if (!source.is_array()) {
      return;
    }
    for (const auto& library : source) {
      if (!library.is_object()) {
        continue;
      }
      if (library.contains("rules") && !rules_allow(library["rules"])) {
        continue;
      }
      const std::string path = library_path(library);
      const std::string key = library_key(library);
      if (path.empty() || seen_paths.count(path) > 0 || (!key.empty() && seen_keys.count(key) > 0)) {
        continue;
      }
      seen_paths.insert(path);
      if (!key.empty()) {
        seen_keys.insert(key);
      }
      libraries.push_back(library);
    }
  };
  if (loader_metadata.contains("libraries")) {
    append_libraries(loader_metadata["libraries"]);
  }
  if (base.contains("libraries")) {
    append_libraries(base["libraries"]);
  }
  merged["libraries"] = libraries;
  nlohmann::json arguments = nlohmann::json::object();
  for (const char* key : {"game", "jvm"}) {
    nlohmann::json list = nlohmann::json::array();
    if (loader_metadata.contains("arguments") && loader_metadata["arguments"].is_object() &&
        loader_metadata["arguments"].contains(key) && loader_metadata["arguments"][key].is_array()) {
      for (const auto& entry : loader_metadata["arguments"][key]) {
        list.push_back(entry);
      }
    }
    if (base.contains("arguments") && base["arguments"].is_object() && base["arguments"].contains(key) &&
        base["arguments"][key].is_array()) {
      for (const auto& entry : base["arguments"][key]) {
        list.push_back(entry);
      }
    }
    arguments[key] = list;
  }
  merged["arguments"] = arguments;
  return merged;
}

bool install_java_loader(AclCore* core, const std::string& minecraft_id, const std::string& loader,
                         std::string loader_version, bool refresh, nlohmann::json& summary, int32_t& error_code,
                         std::string& error_key, std::string& error_message,
                         const std::atomic<bool>* cancel_flag = nullptr,
                         std::vector<std::string>* tracked_paths = nullptr,
                         const fs::path* vanilla_dir_override = nullptr) {
  auto loader_cancelled = [&]() { return cancel_flag != nullptr && cancel_flag->load(); };
  auto fail_loader_cancelled = [&]() {
    error_code = kCancelledError;
    error_key = "CANCELLED";
    error_message = "download cancelled";
    return false;
  };
  if (loader.empty() || loader == "vanilla") {
    return true;
  }
  if (loader_cancelled()) {
    return fail_loader_cancelled();
  }
  const fs::path cache_dir = acl_dir(core) / "cache" / "loaders";
  std::error_code ec;
  fs::create_directories(cache_dir, ec);
  if (loader == "fabric" || loader == "quilt") {
    const std::vector<fs::path> reuse_roots = collect_resource_reuse_roots(core);
    std::uint64_t loader_reused_files = 0;
    std::uint64_t loader_reused_bytes = 0;
    if (loader_version.empty()) {
      nlohmann::json list;
      if (!official_loader_versions(core, loader, minecraft_id, refresh, list, error_message)) {
        error_code = kNetworkError;
        error_key = "NETWORK_ERROR";
        return false;
      }
      if (!list.is_array() || list.empty()) {
        error_code = kInvalidArgument;
        error_key = "LOADER_UNAVAILABLE";
        error_message = "此版本无对应的模组加载器";
        return false;
      }
      for (const auto& item : list) {
        if (item.is_object() && item.value("stable", false) && !item.value("version", "").empty()) {
          loader_version = item.value("version", "");
          break;
        }
      }
      if (loader_version.empty()) {
        loader_version = list[0].value("version", "");
      }
    }
    if (loader_version.empty() || !safe_relative_path(loader_version)) {
      error_code = kInvalidArgument;
      error_key = "INVALID_ARGUMENT";
      error_message = "loader version is invalid";
      return false;
    }
    const std::vector<std::string> loader_sources = ordered_download_sources(core);
    const std::string original_profile_base = loader == "fabric" ? "https://meta.fabricmc.net/v2/versions/loader/"
                                                                 : "https://meta.quiltmc.org/v3/versions/loader/";
    std::vector<std::string> profile_urls;
    if (loader == "fabric") {
      const std::string profile_suffix = url_encode(minecraft_id) + "/" + url_encode(loader_version) + "/profile/json";
      for (const auto& source : loader_sources) {
        const std::string url = rewrite_download_url(original_profile_base + profile_suffix, source);
        if (valid_url(url) && std::find(profile_urls.begin(), profile_urls.end(), url) == profile_urls.end()) {
          profile_urls.push_back(url);
        }
      }
    } else {
      profile_urls.push_back(original_profile_base + url_encode(minecraft_id) + "/" + url_encode(loader_version) +
                             "/profile/json");
    }
    nlohmann::json profile;
    const fs::path profile_cache = cache_dir / (loader + "-profile-" + minecraft_id + "-" + loader_version + ".json");
    bool profile_loaded = false;
    for (const auto& url : profile_urls) {
      if (fetch_json_url(url, profile_cache, refresh, profile, error_message)) {
        profile_loaded = true;
        break;
      }
    }
    if (!profile_loaded) {
      error_code = kNetworkError;
      error_key = "NETWORK_ERROR";
      return false;
    }
    const std::string profile_id = profile.value("id", "");
    const std::string main_class = profile.value("mainClass", "");
    const std::string pcl_id = pcl_loader_version_id(minecraft_id, loader, loader_version);
    const std::string final_id = valid_version_directory_name(pcl_id) ? pcl_id : profile_id;
    if (!valid_version_directory_name(final_id) || final_id == "." || main_class.empty()) {
      error_code = kVersionMetadataInvalid;
      error_key = "VERSION_METADATA_INVALID";
      error_message = "official loader profile is invalid";
      return false;
    }
    const fs::path vanilla_dir = vanilla_dir_override != nullptr ? *vanilla_dir_override : (java_dir(core) / "versions" / minecraft_id);
    const fs::path vanilla_json = vanilla_dir / (minecraft_id + ".json");
    const fs::path vanilla_jar = vanilla_dir / (minecraft_id + ".jar");
    if (!fs::exists(vanilla_json, ec) || !fs::exists(vanilla_jar, ec)) {
      error_code = kVersionNotFound;
      error_key = "VERSION_NOT_FOUND";
      error_message = "基础版本尚未安装";
      return false;
    }
    nlohmann::json vanilla;
    {
      std::ifstream input(vanilla_json, std::ios::binary);
      vanilla = nlohmann::json::parse(input, nullptr, false);
    }
    if (vanilla.is_discarded() || !vanilla.is_object()) {
      error_code = kVersionMetadataInvalid;
      error_key = "VERSION_METADATA_INVALID";
      error_message = "base version metadata is invalid";
      return false;
    }
    nlohmann::json merged = vanilla;
    merged["id"] = final_id;
    merged["mainClass"] = main_class;
    merged["aclBaseVersion"] = minecraft_id;
    merged["aclLoader"] = loader;
    merged["aclLoaderVersion"] = loader_version;
    merged["aclBaseVersion"] = minecraft_id;
    merged.erase("inheritsFrom");
    nlohmann::json libraries = nlohmann::json::array();
    if (vanilla.contains("libraries") && vanilla["libraries"].is_array()) {
      for (const auto& item : vanilla["libraries"]) {
        libraries.push_back(item);
      }
    }
    std::vector<BatchTask> tasks;
    std::set<std::string> seen_paths;
    if (profile.contains("libraries") && profile["libraries"].is_array()) {
      for (const auto& library : profile["libraries"]) {
        if (!library.is_object()) {
          continue;
        }
        if (library.contains("rules") && !rules_allow(library["rules"])) {
          continue;
        }
        const std::string name = library.value("name", "");
        const std::string relative = maven_path_from_name(name);
        if (relative.empty() || !safe_relative_path(relative)) {
          error_code = kVersionMetadataInvalid;
          error_key = "VERSION_METADATA_INVALID";
          error_message = "loader library entry is invalid";
          return false;
        }
        std::string maven_base = library.value("url", loader == "fabric" ? "https://maven.fabricmc.net/" : "https://maven.quiltmc.org/repository/release/");
        if (maven_base.empty()) {
          maven_base = "https://maven.fabricmc.net/";
        }
        if (maven_base.back() != '/') {
          maven_base.push_back('/');
        }
        const std::string url = maven_base + relative;
        if (!valid_url(url)) {
          error_code = kVersionMetadataInvalid;
          error_key = "VERSION_METADATA_INVALID";
          error_message = "loader library URL is invalid";
          return false;
        }
        const std::string sha1 = library.value("sha1", "");
        const std::uint64_t size = library.value("size", 0ULL);
        nlohmann::json converted = library;
        converted["downloads"] = {{"artifact", {{"path", relative}, {"url", url}, {"sha1", sha1}, {"size", size}}}};
        if (!converted.contains("name")) {
          converted["name"] = name;
        }
        libraries.push_back(converted);
        if (seen_paths.insert(relative).second) {
          const fs::path target = java_dir(core) / "libraries" / relative;
          if (file_has_expected_size(target, size) || file_matches_sha1(target, sha1, size)) {
            continue;
          }
          std::uint64_t copied = 0;
          if (try_reuse_relative_file(reuse_roots, "libraries/" + relative, target, sha1, size, copied)) {
            ++loader_reused_files;
            loader_reused_bytes += copied;
            continue;
          }
          std::vector<std::string> loader_library_sources;
          loader_library_sources.push_back("official");
          for (const auto& source : loader_sources) {
            if (std::find(loader_library_sources.begin(), loader_library_sources.end(), source) == loader_library_sources.end()) {
              loader_library_sources.push_back(source);
            }
          }
          BatchTask loader_task;
          loader_task.target = path_utf8(target);
          loader_task.sha1 = sha1;
          loader_task.size = size;
          set_task_download_urls(loader_task, url, loader_library_sources);
          tasks.push_back(loader_task);
        }
      }
    }
    if (loader_reused_files > 0) {
      summary["reusedFiles"] = summary.value("reusedFiles", 0ULL) + loader_reused_files;
      summary["reusedBytes"] = summary.value("reusedBytes", 0ULL) + loader_reused_bytes;
    }
    merged["libraries"] = libraries;
    if (profile.contains("arguments") && profile["arguments"].is_object()) {
      if (!merged.contains("arguments") || !merged["arguments"].is_object()) {
        merged["arguments"] = {{"game", nlohmann::json::array()}, {"jvm", nlohmann::json::array()}};
      }
      for (const char* key : {"game", "jvm"}) {
        if (profile["arguments"].contains(key) && profile["arguments"][key].is_array()) {
          if (!merged["arguments"].contains(key) || !merged["arguments"][key].is_array()) {
            merged["arguments"][key] = nlohmann::json::array();
          }
          for (const auto& argument : profile["arguments"][key]) {
            merged["arguments"][key].push_back(argument);
          }
        }
      }
    }
    if (loader_cancelled()) {
      return fail_loader_cancelled();
    }
    if (!tasks.empty() && !run_loader_library_downloads(
                               tasks, acl_dir(core) / "cache" / "curl", effective_download_speed_limit(core),
                               [&](std::uint64_t downloaded, std::uint64_t total, double speed) {
                                 const double fraction = total > 0 ? static_cast<double>(downloaded) / static_cast<double>(total) : 1.0;
                                 emit_java_install_progress(core, minecraft_id, "loader", 96.5 + fraction * 2.5, downloaded,
                                                            total, speed, "下载 " + loader + " 文件");
                               }, cancel_flag, tracked_paths, error_message)) {
      if (loader_cancelled()) {
        return fail_loader_cancelled();
      }
      const bool mismatch = error_message.find("SHA-1") != std::string::npos;
      error_code = mismatch ? kHashMismatch : kDownloadFailed;
      error_key = mismatch ? "HASH_MISMATCH" : "DOWNLOAD_FAILED";
      return false;
    }
    if (loader_cancelled()) {
      return fail_loader_cancelled();
    }
    const fs::path version_dir = java_dir(core) / "versions" / final_id;
    fs::create_directories(version_dir, ec);
    if (ec) {
      error_code = kDirCreateFailed;
      error_key = "DIR_CREATE_FAILED";
      error_message = "failed to create loader version directory";
      return false;
    }
    const fs::path loader_jar = version_dir / (final_id + ".jar");
    std::error_code jar_ec;
    fs::remove(loader_jar, jar_ec);
    jar_ec.clear();
    fs::create_hard_link(vanilla_jar, loader_jar, jar_ec);
    if (jar_ec) {
      jar_ec.clear();
      fs::copy_file(vanilla_jar, loader_jar, fs::copy_options::overwrite_existing, jar_ec);
    }
    if (jar_ec) {
      error_code = kConfigWriteFailed;
      error_key = "CONFIG_WRITE_FAILED";
      error_message = "failed to copy base client jar";
      return false;
    }
    const fs::path target_json = version_dir / (final_id + ".json");
    const fs::path temp_json = path_utf8(target_json) + ".tmp";
    {
      std::ofstream output(temp_json, std::ios::binary | std::ios::trunc);
      if (!output) {
        error_code = kConfigWriteFailed;
        error_key = "CONFIG_WRITE_FAILED";
        error_message = "failed to write merged loader metadata";
        return false;
      }
      output << merged.dump(2) << '\n';
    }
    fs::rename(temp_json, target_json, ec);
    if (ec) {
      fs::remove(target_json, ec);
      ec.clear();
      fs::rename(temp_json, target_json, ec);
    }
    if (ec) {
      error_code = kConfigWriteFailed;
      error_key = "CONFIG_WRITE_FAILED";
      error_message = "failed to finalize merged loader metadata";
      return false;
    }
    summary["id"] = final_id;
    summary["version"] = final_id;
    summary["baseVersion"] = minecraft_id;
    summary["loader"] = loader;
    summary["loaderVersion"] = loader_version;
    summary["directory"] = path_utf8(version_dir);
    summary["verified"] = true;
    return true;
  }
  if (loader == "forge" || loader == "neoforge") {
    if (loader_version.empty()) {
      nlohmann::json list;
      if (!official_loader_versions(core, loader, minecraft_id, refresh, list, error_message)) {
        error_code = kNetworkError;
        error_key = "NETWORK_ERROR";
        return false;
      }
      if (!list.is_array() || list.empty()) {
        error_code = kInvalidArgument;
        error_key = "LOADER_UNAVAILABLE";
        error_message = "此版本无对应的 " + loader_title_name(loader) + " 版本";
        return false;
      }
      loader_version = list[0].value("version", "");
    }
    if (loader_version.empty() || !safe_relative_path(loader_version)) {
      error_code = kInvalidArgument;
      error_key = "INVALID_ARGUMENT";
      error_message = "loader version is invalid";
      return false;
    }
    std::string installer_url;
    std::string installer_name;
    if (loader == "forge") {
      const std::string combined = minecraft_id + "-" + loader_version;
      installer_name = "forge-" + combined + "-installer.jar";
      installer_url = "https://maven.minecraftforge.net/net/minecraftforge/forge/" + url_encode(combined) + "/" + installer_name;
    } else {
      installer_name = "neoforge-" + loader_version + "-installer.jar";
      installer_url = "https://maven.neoforged.net/releases/net/neoforged/neoforge/" + url_encode(loader_version) + "/" + installer_name;
    }
    if (loader_cancelled()) {
      return fail_loader_cancelled();
    }
    const fs::path installer_path = cache_dir / (loader + "-" + minecraft_id + "-" + loader_version + "-installer.jar");
    std::error_code installer_ec;
    if (!fs::exists(installer_path, installer_ec) || !fs::is_regular_file(installer_path, installer_ec) ||
        fs::file_size(installer_path, installer_ec) == 0 || installer_ec) {
      std::vector<std::string> installer_urls;
      auto add_installer_url = [&](const std::string& value) {
        if (valid_url(value) && std::find(installer_urls.begin(), installer_urls.end(), value) == installer_urls.end()) {
          installer_urls.push_back(value);
        }
      };
      add_installer_url(installer_url);
      add_installer_url(rewrite_download_url(installer_url, "bmclapi"));
      std::string last_installer_error;
      bool installer_downloaded = false;
      for (const auto& url : installer_urls) {
        fs::remove(installer_path, installer_ec);
        if (run_curl_download(url, installer_path, last_installer_error, effective_download_speed_limit(core)) &&
            fs::exists(installer_path, installer_ec) && fs::file_size(installer_path, installer_ec) > 0 && !installer_ec) {
          installer_downloaded = true;
          break;
        }
      }
      if (!installer_downloaded) {
        fs::remove(installer_path, installer_ec);
        error_code = kDownloadFailed;
        error_key = "DOWNLOAD_FAILED";
        error_message = loader_title_name(loader) + " 安装器下载失败" +
                        (last_installer_error.empty() ? "" : "：" + last_installer_error);
        return false;
      }
    }
    if (loader_cancelled()) {
      return fail_loader_cancelled();
    }
    AppConfig config;
    AclResult config_error{};
    if (!load_config(core, config, config_error)) {
      error_code = kConfigInvalid;
      error_key = "CONFIG_INVALID";
      error_message = "failed to read Java configuration";
      return false;
    }
    const fs::path game_dir = java_dir(core);
    const fs::path vanilla_dir = vanilla_dir_override != nullptr ? *vanilla_dir_override : (game_dir / "versions" / minecraft_id);
    const fs::path vanilla_json = vanilla_dir / (minecraft_id + ".json");
    const fs::path vanilla_jar = vanilla_dir / (minecraft_id + ".jar");
    std::error_code base_ec;
    if (!fs::is_regular_file(vanilla_json, base_ec) || !fs::is_regular_file(vanilla_jar, base_ec) ||
        fs::file_size(vanilla_jar, base_ec) == 0 || base_ec) {
      error_code = kVersionNotFound;
      error_key = "VERSION_NOT_FOUND";
      error_message = "基础版本文件不完整，无法安装 " + loader_title_name(loader);
      return false;
    }
    nlohmann::json vanilla;
    {
      std::ifstream input(vanilla_json, std::ios::binary);
      vanilla = nlohmann::json::parse(input, nullptr, false);
    }
    if (vanilla.is_discarded() || !vanilla.is_object()) {
      error_code = kVersionMetadataInvalid;
      error_key = "VERSION_METADATA_INVALID";
      error_message = "base version metadata is invalid";
      return false;
    }
    
    const fs::path profiles_path = game_dir / "launcher_profiles.json";
    bool profiles_valid = false;
    {
      std::ifstream profiles_input(profiles_path, std::ios::binary);
      if (profiles_input) {
        nlohmann::json profiles = nlohmann::json::parse(profiles_input, nullptr, false);
        profiles_valid = profiles.is_object() && profiles.contains("profiles") && profiles["profiles"].is_object();
      }
    }
    if (!profiles_valid) {
      std::ofstream profiles_output(profiles_path, std::ios::binary | std::ios::trunc);
      if (!profiles_output) {
        error_code = kConfigWriteFailed;
        error_key = "CONFIG_WRITE_FAILED";
        error_message = "无法写入 launcher_profiles.json";
        return false;
      }
      profiles_output << nlohmann::json({{"profiles", nlohmann::json::object()}, {"version", 3}}).dump(2) << '\n';
    }
    int32_t runtime_error_code = kOk;
    std::string runtime_error_key;
    std::string runtime_error_message;
    const ResolvedJavaRuntime runtime =
        resolve_java_runtime_for_version(core, config, vanilla, minecraft_id, true, runtime_error_code, runtime_error_key,
                                         runtime_error_message);
    if (!runtime.ok) {
      error_code = runtime_error_code != kOk ? runtime_error_code : kLaunchFailed;
      error_key = runtime_error_key.empty() ? "JAVA_NOT_FOUND" : runtime_error_key;
      error_message = runtime_error_message.empty() ? "未检测到可用的 Java 运行环境" : runtime_error_message;
      return false;
    }
    if (loader_cancelled()) {
      return fail_loader_cancelled();
    }
    nlohmann::json install_profile;
    nlohmann::json installer_version_json;
    std::string prep_error;
    const fs::path meta_dir = cache_dir / (loader + "-installer-meta-" + minecraft_id + "-" + loader_version);
    if (extract_loader_installer_metadata(installer_path, meta_dir, install_profile, installer_version_json, prep_error)) {
      std::vector<const nlohmann::json*> library_lists;
      if (install_profile.contains("libraries")) {
        library_lists.push_back(&install_profile["libraries"]);
      }
      if (installer_version_json.contains("libraries")) {
        library_lists.push_back(&installer_version_json["libraries"]);
      }
      std::vector<BatchTask> dependency_tasks;
      if (prepare_loader_installer_dependencies(library_lists, game_dir / "libraries", {}, dependency_tasks, prep_error)) {
        if (!dependency_tasks.empty()) {
          emit_java_install_progress(core, minecraft_id, "loader", 92.0, 0, 0, 0,
                                     "准备 " + loader_title_name(loader) + " 依赖");
          const bool dependencies_ok = run_loader_library_downloads(
              dependency_tasks, acl_dir(core) / "cache" / "curl", effective_download_speed_limit(core),
              [&](std::uint64_t downloaded, std::uint64_t total, double speed) {
                const double fraction = total > 0 ? static_cast<double>(downloaded) / static_cast<double>(total) : 1.0;
                emit_java_install_progress(core, minecraft_id, "loader", 92.0 + fraction * 5.0, downloaded, total, speed,
                                           "下载 " + loader_title_name(loader) + " 依赖");
              },
              cancel_flag, tracked_paths, prep_error);
          if (loader_cancelled()) {
            return fail_loader_cancelled();
          }
          (void)dependencies_ok;
        }
      }
    }
    if (loader_cancelled()) {
      return fail_loader_cancelled();
    }
    
    
    
    {
      const fs::path client_lib_dir = game_dir / "libraries" / "net" / "minecraft" / "client" / minecraft_id;
      const fs::path client_lib_jar = client_lib_dir / ("client-" + minecraft_id + ".jar");
      std::error_code client_ec;
      if (!fs::is_regular_file(client_lib_jar, client_ec)) {
        fs::create_directories(client_lib_dir, client_ec);
        client_ec.clear();
        fs::create_hard_link(vanilla_jar, client_lib_jar, client_ec);
        if (client_ec) {
          client_ec.clear();
          fs::copy_file(vanilla_jar, client_lib_jar, fs::copy_options::overwrite_existing, client_ec);
        }
      }
    }
    const fs::path log_dir = acl_dir(core) / "logs";
    fs::create_directories(log_dir, base_ec);
    const fs::path installer_log = log_dir / ("installer-" + loader + ".log");
    
    
    std::string command;
#ifdef _WIN32
    command = shell_quote_double(runtime.executable) + " -jar " + shell_quote_double(path_utf8(installer_path)) +
              " --installClient " + shell_quote_double(path_utf8(game_dir)) +
              " > " + shell_quote_double(path_utf8(installer_log)) + " 2>&1";
#else
    command = shell_quote_single(runtime.executable) + " -jar " + shell_quote_single(path_utf8(installer_path)) +
              " --installClient " + shell_quote_single(path_utf8(game_dir)) +
              " > " + shell_quote_single(path_utf8(installer_log)) + " 2>&1";
#endif
    emit_java_install_progress(core, minecraft_id, "loader", 97.5, 0, 0, 0,
                               "安装 " + loader_title_name(loader));
    std::set<std::string> before_dirs;
    if (fs::is_directory(game_dir / "versions", base_ec)) {
      for (const auto& entry : fs::directory_iterator(game_dir / "versions", base_ec)) {
        if (entry.is_directory(base_ec)) {
          before_dirs.insert(path_utf8(entry.path().filename()));
        }
      }
    }
    const fs::file_time_type install_started = fs::file_time_type::clock::now();
    bool installer_cancelled = false;
    const int status = run_shell_command_cancellable(command.c_str(), cancel_flag, &installer_cancelled);
    if (installer_cancelled || loader_cancelled()) {
      return fail_loader_cancelled();
    }
    if (status != 0) {
      error_code = kDownloadFailed;
      error_key = "LOADER_INSTALL_FAILED";
      const std::string detail = log_diagnostic_line(installer_log, true);
      error_message = "官方 " + loader + " 安装器执行失败" +
                      (detail.empty() ? "，请查看日志 " + path_utf8(installer_log) : "：" + detail);
      return false;
    }
    std::string installed_id;
    std::error_code after_ec;
    fs::file_time_type installed_time = fs::file_time_type::min();
    if (fs::is_directory(game_dir / "versions", after_ec)) {
      for (const auto& entry : fs::directory_iterator(game_dir / "versions", after_ec)) {
        if (!entry.is_directory(after_ec)) {
          continue;
        }
        const std::string folder = path_utf8(entry.path().filename());
        const std::string lower = lowercase_ascii(folder);
        const bool matches = loader == "forge" ? (lower.find("forge") != std::string::npos && lower.find("neoforge") == std::string::npos)
                                               : lower.find("neoforge") != std::string::npos;
        if (!matches) {
          continue;
        }
        const fs::path json_path = entry.path() / (folder + ".json");
        if (!fs::exists(json_path, after_ec)) {
          continue;
        }
        std::error_code time_ec;
        const fs::file_time_type written = fs::last_write_time(json_path, time_ec);
        const bool fresh = before_dirs.count(folder) == 0 || time_ec || written >= install_started - std::chrono::seconds(5);
        if (!fresh) {
          continue;
        }
        const fs::file_time_type stamp = time_ec ? fs::file_time_type::min() : written;
        if (installed_id.empty() || stamp > installed_time) {
          installed_id = folder;
          installed_time = stamp;
        }
      }
    }
    if (installed_id.empty()) {
      error_code = kDownloadFailed;
      error_key = "LOADER_INSTALL_FAILED";
      const std::string detail = log_diagnostic_line(installer_log, true);
      error_message = "官方 " + loader_title_name(loader) + " 安装器未生成可用的加载器版本" +
                      (detail.empty() ? "，请查看日志 " + path_utf8(installer_log) : "：" + detail);
      return false;
    }
    std::string final_id = installed_id;
    const std::string desired_id = pcl_loader_version_id(minecraft_id, loader, loader_version);
    if (valid_version_directory_name(desired_id) && desired_id != installed_id) {
      const fs::path installed_dir = game_dir / "versions" / installed_id;
      const fs::path target_dir = game_dir / "versions" / desired_id;
      std::error_code rename_ec;
      if (!fs::exists(target_dir, rename_ec)) {
        rename_ec.clear();
        fs::rename(installed_dir, target_dir, rename_ec);
        if (!rename_ec) {
          final_id = desired_id;
        }
      } else {
        fs::remove_all(target_dir, rename_ec);
        rename_ec.clear();
        fs::rename(installed_dir, target_dir, rename_ec);
        if (!rename_ec) {
          final_id = desired_id;
        }
      }
    }
    const fs::path final_dir = game_dir / "versions" / final_id;
    if (final_id != installed_id) {
      std::error_code rename_ec;
      const fs::path old_json = final_dir / (installed_id + ".json");
      const fs::path new_json = final_dir / (final_id + ".json");
      if (fs::exists(old_json, rename_ec) && !fs::exists(new_json, rename_ec)) {
        fs::rename(old_json, new_json, rename_ec);
      }
      rename_ec.clear();
      const fs::path old_jar = final_dir / (installed_id + ".jar");
      const fs::path new_jar = final_dir / (final_id + ".jar");
      if (fs::exists(old_jar, rename_ec) && !fs::exists(new_jar, rename_ec)) {
        fs::rename(old_jar, new_jar, rename_ec);
      }
    }
    const fs::path installed_metadata_path = final_dir / (final_id + ".json");
    nlohmann::json installed_metadata;
    {
      std::ifstream metadata_input(installed_metadata_path, std::ios::binary);
      installed_metadata = nlohmann::json::parse(metadata_input, nullptr, false);
    }
    if (installed_metadata.is_discarded() || !installed_metadata.is_object()) {
      error_code = kVersionMetadataInvalid;
      error_key = "VERSION_METADATA_INVALID";
      error_message = loader_title_name(loader) + " 安装器生成的版本元数据无效";
      return false;
    }
    
    const fs::path final_jar = final_dir / (final_id + ".jar");
    std::error_code jar_ec;
    fs::remove(final_jar, jar_ec);
    jar_ec.clear();
    fs::create_hard_link(vanilla_jar, final_jar, jar_ec);
    if (jar_ec) {
      jar_ec.clear();
      fs::copy_file(vanilla_jar, final_jar, fs::copy_options::overwrite_existing, jar_ec);
    }
    if (jar_ec || !fs::is_regular_file(final_jar, jar_ec)) {
      error_code = kConfigWriteFailed;
      error_key = "CONFIG_WRITE_FAILED";
      error_message = "无法写入加载器客户端文件";
      return false;
    }
    const nlohmann::json merged = merge_loader_metadata(vanilla, installed_metadata, final_id, minecraft_id, loader, loader_version);
    const fs::path temp_metadata = path_utf8(installed_metadata_path) + ".tmp";
    {
      std::ofstream metadata_output(temp_metadata, std::ios::binary | std::ios::trunc);
      if (!metadata_output) {
        error_code = kConfigWriteFailed;
        error_key = "CONFIG_WRITE_FAILED";
        error_message = "无法写入合并后的加载器元数据";
        return false;
      }
      metadata_output << merged.dump(2) << '\n';
    }
    fs::rename(temp_metadata, installed_metadata_path, base_ec);
    if (base_ec) {
      fs::remove(installed_metadata_path, base_ec);
      base_ec.clear();
      fs::rename(temp_metadata, installed_metadata_path, base_ec);
    }
    if (base_ec) {
      error_code = kConfigWriteFailed;
      error_key = "CONFIG_WRITE_FAILED";
      error_message = "无法保存合并后的加载器元数据";
      return false;
    }
    emit_java_install_progress(core, minecraft_id, "loader", 99.0, 0, 0, 0,
                               loader_title_name(loader) + " 安装完成");
    summary["id"] = final_id;
    summary["version"] = final_id;
    summary["baseVersion"] = minecraft_id;
    summary["loader"] = loader;
    summary["loaderVersion"] = loader_version;
    summary["directory"] = path_utf8(final_dir);
    summary["verified"] = true;
    return true;
  }
  error_code = kInvalidArgument;
  error_key = "INVALID_ARGUMENT";
  error_message = "unsupported loader";
  return false;
}

std::string java_run_capture(const std::string& executable, std::string& error_message) {
  static std::atomic<std::uint64_t> capture_counter{0};
  const std::uint64_t serial = capture_counter.fetch_add(1, std::memory_order_relaxed);
  const fs::path output_path = fs::temp_directory_path() / ("acl-java-detect-" + std::to_string(serial) + ".txt");
  std::error_code ec;
  fs::remove(output_path, ec);
#ifdef _WIN32
  const std::string command = shell_quote_double(executable) + " -version > " + shell_quote_double(path_utf8(output_path)) + " 2>&1";
#else
  const std::string command = shell_quote_single(executable) + " -version > " + shell_quote_single(path_utf8(output_path)) + " 2>&1";
#endif
  const int status = run_shell_command(command.c_str());
  std::ifstream input(output_path, std::ios::binary);
  std::string output((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
  fs::remove(output_path, ec);
  if (status != 0 || output.empty()) {
    error_message = "Java runtime is not available";
    return {};
  }
  return output;
}

struct JavaDetection {
  std::string path;
  bool available = false;
  std::string version;
  int major = 0;
  std::string raw;
};

JavaDetection detect_java_runtime(const AppConfig& config) {
  JavaDetection detection;
  detection.path = config.javaPath.empty() ? default_java_executable() : config.javaPath;
  std::string error;
  const std::string output = java_run_capture(detection.path, error);
  if (output.empty()) {
    return detection;
  }
  detection.raw = trim_ascii(output);
  const auto first_quote = output.find('"');
  const auto second_quote = first_quote == std::string::npos ? std::string::npos : output.find('"', first_quote + 1);
  if (first_quote != std::string::npos && second_quote != std::string::npos && second_quote > first_quote + 1) {
    detection.version = output.substr(first_quote + 1, second_quote - first_quote - 1);
  }
  std::string digits;
  for (const char ch : detection.version) {
    if (ch >= '0' && ch <= '9') {
      digits += ch;
    } else {
      break;
    }
  }
  if (!digits.empty()) {
    int major = std::atoi(digits.c_str());
    if (major == 1) {
      const auto dot = detection.version.find('.');
      if (dot != std::string::npos) {
        int minor = 0;
        const auto second_dot = detection.version.find('.', dot + 1);
        minor = std::atoi(detection.version.substr(dot + 1, second_dot - dot - 1).c_str());
        major = minor;
      }
    }
    detection.major = major;
  }
  detection.available = !detection.version.empty();
  return detection;
}

JavaDetection detect_java_at_path(const std::string& path) {
  AppConfig probe;
  probe.javaPath = path;
  return detect_java_runtime(probe);
}

bool java_major_compatible(int available_major, int required_major) {
  if (required_major <= 0) {
    return available_major > 0;
  }
  if (available_major == required_major) {
    return true;
  }
  return required_major >= 16 && available_major >= required_major;
}

fs::path discovered_java_executable(const fs::path& root) {
#ifdef _WIN32
  return root / L"bin" / L"java.exe";
#else
  return root / "bin" / "java";
#endif
}

void add_discovered_java_path(std::vector<fs::path>& paths, std::set<std::string>& seen, const fs::path& executable) {
  std::error_code ec;
  if (executable.empty() || !fs::is_regular_file(executable, ec)) {
    return;
  }
  fs::path normalized = fs::weakly_canonical(executable, ec);
  if (ec) {
    normalized = executable;
  }
  const std::string key = lowercase_ascii(path_utf8(normalized));
  if (seen.insert(key).second) {
    paths.push_back(normalized);
  }
}

void scan_java_directory(const fs::path& root, int depth, int max_depth, std::vector<fs::path>& paths,
                         std::set<std::string>& seen) {
  if (depth > max_depth || paths.size() >= 64) {
    return;
  }
  std::error_code ec;
  if (!fs::is_directory(root, ec)) {
    return;
  }
  add_discovered_java_path(paths, seen, discovered_java_executable(root));
  if (depth == max_depth || paths.size() >= 64) {
    return;
  }
  std::vector<fs::path> children;
  fs::directory_iterator iterator(root, fs::directory_options::skip_permission_denied, ec);
  for (const auto& entry : iterator) {
    if (ec) {
      break;
    }
    if (!entry.is_directory(ec)) {
      continue;
    }
    if (entry.is_symlink(ec)) {
      continue;
    }
    const std::string name = lowercase_ascii(path_utf8(entry.path().filename()));
    if (name == "bin" || name == "lib" || name == "lib64" || name == "jmods" || name == "include" || name == "legal" ||
        name == "conf" || name == "man" || name == "share" || name == "natives" || name == "modules" ||
        name == "logs" || name == "cache") {
      continue;
    }
    children.push_back(entry.path());
  }
  std::sort(children.begin(), children.end());
  for (const auto& child : children) {
    scan_java_directory(child, depth + 1, max_depth, paths, seen);
    if (paths.size() >= 64) {
      return;
    }
  }
}

#ifdef _WIN32
std::optional<fs::path> windows_environment_path(const wchar_t* name) {
  const DWORD needed = GetEnvironmentVariableW(name, nullptr, 0);
  if (needed == 0) {
    return std::nullopt;
  }
  std::wstring value(needed, L'\0');
  const DWORD written = GetEnvironmentVariableW(name, value.data(), needed);
  if (written == 0 || written >= needed) {
    return std::nullopt;
  }
  value.resize(written);
  if (value.empty()) {
    return std::nullopt;
  }
  return fs::path(value);
}

void scan_windows_java_registry(const wchar_t* subkey, std::vector<fs::path>& paths, std::set<std::string>& seen) {
  HKEY key = nullptr;
  if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, subkey, 0, KEY_READ | KEY_WOW64_64KEY, &key) != ERROR_SUCCESS) {
    return;
  }
  DWORD index = 0;
  for (;;) {
    wchar_t name[256];
    DWORD name_length = static_cast<DWORD>(std::size(name));
    const LONG enumerated = RegEnumKeyExW(key, index++, name, &name_length, nullptr, nullptr, nullptr, nullptr);
    if (enumerated != ERROR_SUCCESS) {
      break;
    }
    HKEY version_key = nullptr;
    if (RegOpenKeyExW(key, name, 0, KEY_READ | KEY_WOW64_64KEY, &version_key) != ERROR_SUCCESS) {
      continue;
    }
    wchar_t home[1024];
    DWORD type = 0;
    DWORD bytes = sizeof(home);
    if (RegQueryValueExW(version_key, L"JavaHome", nullptr, &type, reinterpret_cast<BYTE*>(home), &bytes) == ERROR_SUCCESS &&
        type == REG_SZ) {
      add_discovered_java_path(paths, seen, fs::path(home) / L"bin" / L"java.exe");
    }
    RegCloseKey(version_key);
  }
  RegCloseKey(key);
}
#endif

std::vector<fs::path> collect_discovered_java_paths(const AclCore* core, const AppConfig& config) {
  (void)core;
  std::vector<fs::path> paths;
  std::set<std::string> seen;
  const std::string configured = trim_ascii(config.javaPath);
  if (!configured.empty()) {
    fs::path configured_path = path_from_utf8(configured);
    std::error_code ec;
    if (fs::is_directory(configured_path, ec)) {
      add_discovered_java_path(paths, seen, discovered_java_executable(configured_path));
    } else {
      add_discovered_java_path(paths, seen, configured_path);
    }
  }
#ifdef _WIN32
  scan_windows_java_registry(L"SOFTWARE\\JavaSoft\\Java Runtime Environment", paths, seen);
  scan_windows_java_registry(L"SOFTWARE\\JavaSoft\\Java Development Kit", paths, seen);
  scan_windows_java_registry(L"SOFTWARE\\WOW6432Node\\JavaSoft\\Java Runtime Environment", paths, seen);
  scan_windows_java_registry(L"SOFTWARE\\WOW6432Node\\JavaSoft\\Java Development Kit", paths, seen);
  auto scan_if_exists = [&](const std::optional<fs::path>& root, int max_depth) {
    if (root.has_value()) {
      scan_java_directory(*root, 0, max_depth, paths, seen);
    }
  };
  if (auto appdata = windows_environment_path(L"APPDATA")) {
    scan_if_exists(*appdata / L".minecraft" / L"runtime", 4);
    scan_if_exists(*appdata / L".minecraft-Java" / L"runtime", 4);
    scan_if_exists(*appdata / L"ACL" / L".minecraft-Java" / L"runtime", 4);
  }
  if (auto local = windows_environment_path(L"LOCALAPPDATA")) {
    scan_if_exists(*local / L"Packages" / L"Microsoft.4297127D64EC6_8wekyb3d8bbwe" / L"LocalCache" / L"Local" / L"runtime", 4);
    scan_if_exists(*local / L"Programs" / L"Eclipse Adoptium", 3);
    scan_if_exists(*local / L"Programs" / L"Java", 3);
  }
  scan_if_exists(java_dir(core) / "runtime", 4);
  if (auto program_files = windows_environment_path(L"ProgramFiles")) {
    scan_if_exists(*program_files / L"Java", 3);
    scan_if_exists(*program_files / L"Eclipse Adoptium", 3);
    scan_if_exists(*program_files / L"AdoptOpenJDK", 3);
    scan_if_exists(*program_files / L"Microsoft", 3);
    scan_if_exists(*program_files / L"Zulu", 3);
    scan_if_exists(*program_files / L"BellSoft", 3);
    scan_if_exists(*program_files / L"Amazon Corretto", 3);
    scan_if_exists(*program_files / L"Azul", 3);
    scan_if_exists(*program_files / L"Common Files" / L"Oracle" / L"Java", 3);
  }
  if (auto program_files_x86 = windows_environment_path(L"ProgramFiles(x86)")) {
    scan_if_exists(*program_files_x86 / L"Java", 3);
    scan_if_exists(*program_files_x86 / L"Eclipse Adoptium", 3);
  }
  if (auto profile = windows_environment_path(L"USERPROFILE")) {
    scan_if_exists(*profile / L".jdks", 3);
    scan_if_exists(*profile / L".gradle" / L"jdks", 3);
  }
#elif defined(__APPLE__)
  scan_java_directory("/Library/Java/JavaVirtualMachines", 0, 4, paths, seen);
  if (const char* home = std::getenv("HOME")) {
    if (home[0] != '\0') {
      scan_java_directory(fs::path(home) / "Library" / "Java" / "JavaVirtualMachines", 0, 4, paths, seen);
      scan_java_directory(fs::path(home) / ".jdks", 0, 3, paths, seen);
    }
  }
#else
  scan_java_directory("/usr/lib/jvm", 0, 3, paths, seen);
  scan_java_directory("/usr/lib64/jvm", 0, 3, paths, seen);
  scan_java_directory("/usr/java", 0, 3, paths, seen);
  scan_java_directory("/opt/java", 0, 3, paths, seen);
  scan_java_directory("/opt/jdk", 0, 3, paths, seen);
  if (const char* home = std::getenv("HOME")) {
    if (home[0] != '\0') {
      scan_java_directory(fs::path(home) / ".jdks", 0, 3, paths, seen);
      scan_java_directory(fs::path(home) / ".sdkman" / "candidates" / "java", 0, 3, paths, seen);
      scan_java_directory(fs::path(home) / ".gradle" / "jdks", 0, 3, paths, seen);
    }
  }
#endif
  const std::string fallback = default_java_executable();
  std::error_code fallback_ec;
  if (fs::is_regular_file(path_from_utf8(fallback), fallback_ec)) {
    add_discovered_java_path(paths, seen, path_from_utf8(fallback));
  }
  return paths;
}

std::vector<JavaDetection> discover_java_candidates(const AclCore* core, const AppConfig& config) {
  std::vector<JavaDetection> candidates;
  std::set<std::string> versions;
  for (const fs::path& executable : collect_discovered_java_paths(core, config)) {
    const std::string executable_text = path_utf8(executable);
    JavaDetection detection = detect_java_at_path(executable_text);
    if (!detection.available || detection.major <= 0) {
      continue;
    }
    detection.path = executable_text;
    const std::string key = std::to_string(detection.major) + "|" + lowercase_ascii(detection.version) + "|" +
                            lowercase_ascii(executable_text);
    if (!versions.insert(key).second) {
      continue;
    }
    candidates.push_back(detection);
  }
  std::sort(candidates.begin(), candidates.end(), [](const JavaDetection& left, const JavaDetection& right) {
    if (left.major != right.major) {
      return left.major > right.major;
    }
    if (left.version != right.version) {
      return left.version > right.version;
    }
    return lowercase_ascii(left.path) < lowercase_ascii(right.path);
  });
  return candidates;
}

std::optional<JavaDetection> find_discovered_java(const AclCore* core, const AppConfig& config, int required_major) {
  if (std::getenv("ACL_JAVA_DISABLE_SYSTEM") != nullptr) {
    return std::nullopt;
  }
  const std::vector<JavaDetection> candidates = discover_java_candidates(core, config);
  if (required_major <= 0) {
    if (candidates.empty()) {
      return std::nullopt;
    }
    return candidates.front();
  }
  std::optional<JavaDetection> best;
  for (const JavaDetection& candidate : candidates) {
    if (!java_major_compatible(candidate.major, required_major)) {
      continue;
    }
    if (candidate.major == required_major) {
      return candidate;
    }
    if (!best.has_value() || candidate.major < best->major) {
      best = candidate;
    }
  }
  return best;
}

int required_java_major_from_metadata(const nlohmann::json& metadata, const std::string& version_id) {
  if (metadata.contains("javaVersion") && metadata["javaVersion"].is_object()) {
    const auto& java_version = metadata["javaVersion"];
    if (java_version.contains("majorVersion") && java_version["majorVersion"].is_number_integer()) {
      const int major = java_version["majorVersion"].get<int>();
      if (major > 0) {
        return major;
      }
    }
    if (java_version.contains("majorVersion") && java_version["majorVersion"].is_string()) {
      const int major = std::atoi(java_version["majorVersion"].get<std::string>().c_str());
      if (major > 0) {
        return major;
      }
    }
  }
  if (version_id.rfind("1.", 0) == 0) {
    const int minor = std::atoi(version_id.c_str() + 2);
    if (minor > 0 && minor <= 16) {
      return 8;
    }
    if (minor >= 17 && minor <= 20) {
      if (version_id.rfind("1.20.5", 0) == 0 || version_id.rfind("1.20.6", 0) == 0) {
        return 21;
      }
      return 17;
    }
    return 21;
  }
  if (!version_id.empty() && version_id[0] >= '0' && version_id[0] <= '9') {
    return 21;
  }
  if (metadata.contains("releaseTime") && metadata["releaseTime"].is_string()) {
    const std::string release_time = metadata["releaseTime"].get<std::string>();
    if (release_time >= "2024-04-23") {
      return 21;
    }
    if (release_time >= "2021-06-08") {
      return 17;
    }
    return 8;
  }
  return 21;
}

std::string java_component_for_major(const nlohmann::json& metadata, int major) {
  if (metadata.contains("javaVersion") && metadata["javaVersion"].is_object() &&
      metadata["javaVersion"].contains("component") && metadata["javaVersion"]["component"].is_string()) {
    const std::string component = metadata["javaVersion"]["component"].get<std::string>();
    const std::map<int, std::vector<std::string>> known = {
        {8, {"jre-legacy"}},
        {16, {"java-runtime-alpha"}},
        {17, {"java-runtime-beta", "java-runtime-gamma"}},
        {21, {"java-runtime-delta"}},
        {25, {"java-runtime-epsilon"}},
    };
    auto found = known.find(major);
    if (found != known.end() && std::find(found->second.begin(), found->second.end(), component) != found->second.end()) {
      return component;
    }
  }
  if (major <= 8) {
    return "jre-legacy";
  }
  if (major <= 16) {
    return "java-runtime-alpha";
  }
  if (major <= 20) {
    return "java-runtime-gamma";
  }
  if (major <= 21) {
    return "java-runtime-delta";
  }
  return "java-runtime-epsilon";
}

nlohmann::json java_component_candidates_for_major(int major) {
  if (major <= 8) {
    return nlohmann::json::array({"jre-legacy", "java-runtime-alpha", "java-runtime-beta", "java-runtime-gamma"});
  }
  if (major <= 16) {
    return nlohmann::json::array({"java-runtime-alpha", "java-runtime-beta", "java-runtime-gamma", "jre-legacy"});
  }
  if (major <= 20) {
    return nlohmann::json::array({"java-runtime-gamma", "java-runtime-beta", "java-runtime-delta", "java-runtime-epsilon"});
  }
  if (major <= 21) {
    return nlohmann::json::array({"java-runtime-delta", "java-runtime-epsilon", "java-runtime-gamma"});
  }
  return nlohmann::json::array({"java-runtime-epsilon", "java-runtime-delta", "java-runtime-gamma"});
}

std::string java_runtime_platform_key() {
  std::string arch = "x64";
#if defined(__aarch64__) || defined(_M_ARM64)
  arch = "arm64";
#elif defined(__i386__) || defined(_M_IX86)
  arch = "x86";
#endif
#ifdef _WIN32
  return "windows-" + arch;
#elif defined(__APPLE__)
  return arch == "arm64" ? "mac-os-arm64" : "mac-os";
#else
  if (arch == "x86") {
    return "linux-i386";
  }
  if (arch == "arm64") {
    return "linux-arm64";
  }
  return "linux";
#endif
}

fs::path java_runtime_root_dir(const AclCore* core) {
  return acl_dir(core) / "runtimes" / "java";
}

fs::path managed_java_dir(const AclCore* core, int major) {
  return java_runtime_root_dir(core) / ("java-" + std::to_string(major));
}

fs::path managed_java_executable_path(const fs::path& directory) {
#ifdef _WIN32
  return directory / "bin" / "java.exe";
#else
  return directory / "bin" / "java";
#endif
}

void emit_java_runtime_progress(AclCore* core, int major, const std::string& phase, int percent, const std::string& label,
                                std::uint64_t downloaded_bytes = 0, std::uint64_t total_bytes = 0,
                                const std::string& component = "", const std::string& runtime_version = "") {
  emit_event(core, "java.runtime.progress",
             {{"major", major},
              {"phase", phase},
              {"percent", percent},
              {"label", label},
              {"downloadedBytes", downloaded_bytes},
              {"totalBytes", total_bytes},
              {"component", component},
              {"version", runtime_version}});
}

std::optional<JavaDetection> find_managed_java_runtime(const AclCore* core, int required_major) {
  const fs::path exact = managed_java_dir(core, required_major);
  std::error_code ec;
  if (fs::exists(managed_java_executable_path(exact), ec)) {
    JavaDetection detection = detect_java_at_path(path_utf8(managed_java_executable_path(exact)));
    if (detection.available && java_major_compatible(detection.major, required_major)) {
      return detection;
    }
  }
  if (required_major < 16) {
    return std::nullopt;
  }
  std::optional<JavaDetection> best;
  const fs::path root = java_runtime_root_dir(core);
  if (!fs::exists(root, ec) || !fs::is_directory(root, ec)) {
    return std::nullopt;
  }
  for (const auto& entry : fs::directory_iterator(root, ec)) {
    if (ec || !entry.is_directory()) {
      continue;
    }
    const std::string name = path_utf8(entry.path().filename());
    if (name.rfind("java-", 0) != 0) {
      continue;
    }
    const int major = std::atoi(name.c_str() + 5);
    if (major < required_major) {
      continue;
    }
    const fs::path executable = managed_java_executable_path(entry.path());
    if (!fs::exists(executable, ec)) {
      continue;
    }
    JavaDetection detection = detect_java_at_path(path_utf8(executable));
    if (!detection.available || !java_major_compatible(detection.major, required_major)) {
      continue;
    }
    if (!best.has_value() || detection.major < best->major) {
      best = detection;
    }
  }
  return best;
}

bool fetch_java_runtime_index(AclCore* core, bool refresh, nlohmann::json& index, std::string& error_message) {
  const fs::path cache_path = acl_dir(core) / "cache" / "java_runtime_index.json";
  std::error_code ec;
  if (!refresh && fs::exists(cache_path, ec)) {
    std::ifstream cached(cache_path, std::ios::binary);
    nlohmann::json parsed = nlohmann::json::parse(cached, nullptr, false);
    if (!parsed.is_discarded() && parsed.is_object()) {
      index = std::move(parsed);
      return true;
    }
    fs::remove(cache_path, ec);
  }
  const char* override_url = std::getenv("ACL_JAVA_RUNTIME_INDEX_URL");
  const std::string url = override_url != nullptr && override_url[0] != '\0'
                              ? std::string(override_url)
                              : std::string("https://piston-meta.mojang.com/v1/products/java-runtime/"
                                            "2ec0cc96c44e5a76b9c8b7c39df7210883d12871/all.json");
  if (!run_curl_download(url, cache_path, error_message, effective_download_speed_limit(core))) {
    return false;
  }
  std::ifstream input(cache_path, std::ios::binary);
  nlohmann::json parsed = nlohmann::json::parse(input, nullptr, false);
  if (parsed.is_discarded() || !parsed.is_object()) {
    fs::remove(cache_path, ec);
    error_message = "Java runtime index is invalid";
    return false;
  }
  index = std::move(parsed);
  return true;
}

bool validate_java_archive_target(const std::string& relative_path, const std::string& target) {
  if (target.empty() || target[0] == '/' || target[0] == '\\' || target.find(':') != std::string::npos) {
    return false;
  }
  const fs::path combined = (fs::path(relative_path).parent_path() / fs::path(target)).lexically_normal();
  const std::string normalized = path_generic_utf8(combined);
  if (normalized.empty() || normalized == "." || normalized.rfind("../", 0) == 0 || normalized == "..") {
    return false;
  }
  return true;
}

bool install_managed_java_runtime(AclCore* core, int required_major, const std::string& preferred_component,
                                  int32_t& error_code, std::string& error_key, std::string& error_message,
                                  std::string& installed_version, std::string& installed_component) {
  emit_java_runtime_progress(core, required_major, "resolving", 4, "正在读取 Java " + std::to_string(required_major) + " 运行时清单");
  const fs::path runtime_dir = managed_java_dir(core, required_major);
  const std::string platform = java_runtime_platform_key();
  nlohmann::json index;
  std::string last_error;
  std::string component;
  std::string manifest_url;
  std::string manifest_sha1;
  std::string version_name;
  bool index_fetched = false;
  for (int attempt = 0; attempt < 2 && manifest_url.empty(); ++attempt) {
    if (index_fetched) {
      std::error_code remove_ec;
      fs::remove(acl_dir(core) / "cache" / "java_runtime_index.json", remove_ec);
    }
    index_fetched = true;
    if (!fetch_java_runtime_index(core, attempt > 0, index, last_error)) {
      continue;
    }
    if (!index.contains(platform) || !index[platform].is_object()) {
      last_error = "当前平台没有可用的官方 Java 运行时";
      continue;
    }
    const auto& platform_entry = index[platform];
    std::vector<std::string> components;
    if (!preferred_component.empty()) {
      components.push_back(preferred_component);
    }
    for (const auto& candidate : java_component_candidates_for_major(required_major)) {
      const std::string name = candidate.get<std::string>();
      if (std::find(components.begin(), components.end(), name) == components.end()) {
        components.push_back(name);
      }
    }
    for (const auto& name : components) {
      if (!platform_entry.contains(name) || !platform_entry[name].is_array() || platform_entry[name].empty()) {
        continue;
      }
      const auto& entry = platform_entry[name][0];
      if (!entry.is_object() || !entry.contains("manifest") || !entry["manifest"].is_object()) {
        continue;
      }
      const std::string url = entry["manifest"].value("url", "");
      const std::string sha1 = entry["manifest"].value("sha1", "");
      if (!valid_url(url) || !valid_sha1(sha1)) {
        continue;
      }
      component = name;
      manifest_url = url;
      manifest_sha1 = sha1;
      if (entry.contains("version") && entry["version"].is_object()) {
        version_name = entry["version"].value("name", "");
      }
      break;
    }
    if (manifest_url.empty()) {
      last_error = "官方清单中没有匹配 Java " + std::to_string(required_major) + " 的运行时";
    }
  }
  if (manifest_url.empty()) {
    error_code = kDownloadFailed;
    error_key = "JAVA_RUNTIME_UNAVAILABLE";
    error_message = last_error.empty() ? "无法获取官方 Java 运行时清单" : last_error;
    return false;
  }
  const fs::path cache_dir = acl_dir(core) / "cache" / "java-runtime";
  std::error_code ec;
  fs::create_directories(cache_dir, ec);
  const fs::path manifest_path = cache_dir / ("manifest-java-" + std::to_string(required_major) + "-" + component + ".json");
  bool manifest_downloaded = false;
  if (!ensure_verified_file(manifest_url, manifest_path, manifest_sha1, 0, manifest_downloaded, last_error,
                            effective_download_speed_limit(core))) {
    fs::remove(manifest_path, ec);
    if (!ensure_verified_file(manifest_url, manifest_path, manifest_sha1, 0, manifest_downloaded, last_error,
                                effective_download_speed_limit(core))) {
      error_code = kDownloadFailed;
      error_key = "JAVA_RUNTIME_DOWNLOAD_FAILED";
      error_message = "下载 Java " + std::to_string(required_major) + " 运行时清单失败：" + last_error;
      return false;
    }
  }
  std::ifstream manifest_input(manifest_path, std::ios::binary);
  nlohmann::json manifest = nlohmann::json::parse(manifest_input, nullptr, false);
  if (manifest.is_discarded() || !manifest.is_object() || !manifest.contains("files") || !manifest["files"].is_object()) {
    error_code = kVersionMetadataInvalid;
    error_key = "JAVA_RUNTIME_METADATA_INVALID";
    error_message = "Java 运行时清单格式无效";
    return false;
  }
  if (fs::exists(runtime_dir, ec) && !fs::is_directory(runtime_dir, ec)) {
    fs::remove(runtime_dir, ec);
  }
  fs::create_directories(runtime_dir, ec);
  if (ec) {
    error_code = kDirCreateFailed;
    error_key = "DIR_CREATE_FAILED";
    error_message = "无法创建 Java 运行时目录";
    return false;
  }
  std::vector<BatchTask> tasks;
  std::vector<std::pair<std::string, std::string>> links;
  std::vector<std::string> executable_files;
  std::uint64_t total_bytes = 0;
  std::uint64_t missing_bytes = 0;
  for (auto it = manifest["files"].begin(); it != manifest["files"].end(); ++it) {
    const std::string relative_path = it.key();
    if (!safe_relative_path(relative_path) || !it.value().is_object()) {
      continue;
    }
    const auto& entry = it.value();
    const std::string type = entry.value("type", "");
    if (type == "directory") {
      fs::create_directories(runtime_dir / relative_path, ec);
      continue;
    }
    if (type == "link") {
      const std::string target = entry.value("target", "");
      if (validate_java_archive_target(relative_path, target)) {
        links.emplace_back(relative_path, target);
      }
      continue;
    }
    if (type != "file" || !entry.contains("downloads") || !entry["downloads"].is_object() ||
        !entry["downloads"].contains("raw") || !entry["downloads"]["raw"].is_object()) {
      continue;
    }
    const auto& raw = entry["downloads"]["raw"];
    const std::string url = raw.value("url", "");
    const std::string sha1 = raw.value("sha1", "");
    std::uint64_t size = 0;
    if (raw.contains("size") && raw["size"].is_number_unsigned()) {
      size = raw["size"].get<std::uint64_t>();
    }
    if (!valid_url(url) || !valid_sha1(sha1)) {
      continue;
    }
    total_bytes += size;
    const fs::path target_path = runtime_dir / relative_path;
    if (!file_matches_sha1(target_path, sha1, size)) {
      missing_bytes += size;
      tasks.push_back({url, path_utf8(target_path), sha1, size, false});
    }
    if (entry.value("executable", false)) {
      executable_files.push_back(relative_path);
    }
  }
  const std::uint64_t already_bytes = total_bytes >= missing_bytes ? total_bytes - missing_bytes : 0;
  emit_java_runtime_progress(core, required_major, "downloading", 12,
                             "正在高速下载 Java " + std::to_string(required_major) + " 运行时", already_bytes, total_bytes,
                             component, version_name);
  if (!tasks.empty()) {
    if (!run_batch_downloads(tasks, acl_dir(core) / "cache" / "curl", last_error, effective_download_concurrency(core), {},
                               effective_download_speed_limit(core))) {
      fs::remove(manifest_path, ec);
      error_code = last_error.find("SHA-1") != std::string::npos ? kHashMismatch : kDownloadFailed;
      error_key = error_code == kHashMismatch ? "HASH_MISMATCH" : "JAVA_RUNTIME_DOWNLOAD_FAILED";
      error_message = "下载 Java " + std::to_string(required_major) + " 运行时失败：" + last_error;
      return false;
    }
  }
  emit_java_runtime_progress(core, required_major, "verifying", 86, "正在校验 Java 运行时文件", total_bytes, total_bytes,
                             component, version_name);
  for (const auto& relative_path : executable_files) {
    const fs::path target_path = runtime_dir / relative_path;
    std::error_code perm_ec;
    fs::permissions(target_path, fs::perms::owner_exec | fs::perms::group_exec | fs::perms::others_exec,
                    fs::perm_options::add, perm_ec);
  }
  for (const auto& link : links) {
    const fs::path link_path = runtime_dir / link.first;
    fs::create_directories(link_path.parent_path(), ec);
    if (fs::exists(link_path, ec) || fs::is_symlink(link_path, ec)) {
      fs::remove(link_path, ec);
    }
    std::error_code link_ec;
    fs::create_symlink(link.second, link_path, link_ec);
    if (link_ec) {
      const fs::path resolved = runtime_dir / (fs::path(link.first).parent_path() / link.second).lexically_normal();
      std::error_code copy_ec;
      fs::copy_file(resolved, link_path, fs::copy_options::overwrite_existing, copy_ec);
      if (copy_ec) {
        continue;
      }
    }
  }
  emit_java_runtime_progress(core, required_major, "finalizing", 94, "正在完成 Java 运行时配置", total_bytes, total_bytes,
                             component, version_name);
  const fs::path executable = managed_java_executable_path(runtime_dir);
  JavaDetection detection = detect_java_at_path(path_utf8(executable));
  if (!detection.available || !java_major_compatible(detection.major, required_major)) {
    error_code = kLaunchFailed;
    error_key = "JAVA_RUNTIME_VERIFY_FAILED";
    error_message = "Java 无法运行，请检查磁盘空间或架构";
    return false;
  }
  nlohmann::json runtime_meta = {
      {"major", required_major},
      {"component", component},
      {"version", version_name.empty() ? detection.version : version_name},
      {"javaVersion", detection.version},
      {"executable", path_utf8(executable)},
      {"installedAt", std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count()},
  };
  std::ofstream runtime_out(runtime_dir / "runtime.json", std::ios::binary | std::ios::trunc);
  runtime_out << runtime_meta.dump(2);
  installed_version = version_name;
  installed_component = component;
  emit_java_runtime_progress(core, required_major, "done", 100, "Java " + std::to_string(required_major) + " 运行时已就绪",
                             total_bytes, total_bytes, component, version_name);
  return true;
}

ResolvedJavaRuntime resolve_java_runtime_for_version(AclCore* core, const AppConfig& config, const nlohmann::json& metadata,
                                                     const std::string& version_id, bool allow_download, int32_t& error_code,
                                                     std::string& error_key, std::string& error_message) {
  ResolvedJavaRuntime resolved;
  const int required_major = required_java_major_from_metadata(metadata, version_id);
  resolved.requiredMajor = required_major;
  if (!config.javaPath.empty()) {
    const JavaDetection configured = detect_java_at_path(config.javaPath);
    if (configured.available && java_major_compatible(configured.major, required_major)) {
      resolved.ok = true;
      resolved.executable = configured.path;
      resolved.major = configured.major;
      resolved.version = configured.version;
      resolved.source = "configured";
      return resolved;
    }
  }
  const std::optional<JavaDetection> managed = find_managed_java_runtime(core, required_major);
  if (managed.has_value()) {
    resolved.ok = true;
    resolved.executable = managed->path;
    resolved.major = managed->major;
    resolved.version = managed->version;
    resolved.source = "managed";
    return resolved;
  }
  if (const std::optional<JavaDetection> discovered = find_discovered_java(core, config, required_major);
      discovered.has_value()) {
    resolved.ok = true;
    resolved.executable = discovered->path;
    resolved.major = discovered->major;
    resolved.version = discovered->version;
    resolved.source = "system";
    return resolved;
  }
  if (std::getenv("ACL_JAVA_DISABLE_SYSTEM") == nullptr) {
    const JavaDetection system = detect_java_at_path(default_java_executable());
    if (system.available && java_major_compatible(system.major, required_major)) {
      resolved.ok = true;
      resolved.executable = system.path;
      resolved.major = system.major;
      resolved.version = system.version;
      resolved.source = "system";
      return resolved;
    }
  }
  if (!allow_download) {
    error_code = kJavaNotFound;
    error_key = "JAVA_NOT_FOUND";
    error_message = "未检测到可用的 Java " + std::to_string(required_major) + " 运行环境";
    return resolved;
  }
  std::string installed_version;
  std::string installed_component;
  const std::string preferred_component = java_component_for_major(metadata, required_major);
  if (!install_managed_java_runtime(core, required_major, preferred_component, error_code, error_key, error_message,
                                    installed_version, installed_component)) {
    return resolved;
  }
  const fs::path executable = managed_java_executable_path(managed_java_dir(core, required_major));
  const JavaDetection detection = detect_java_at_path(path_utf8(executable));
  resolved.ok = true;
  resolved.executable = path_utf8(executable);
  resolved.major = detection.major;
  resolved.version = detection.version;
  resolved.source = "downloaded";
  resolved.component = installed_component;
  resolved.downloaded = true;
  return resolved;
}

bool build_xbox_chain(const std::string& msa_access_token, const std::string& refresh_token,
                      AccountData& account, std::string& error_message) {
  HttpResponse xbl;
  const nlohmann::json xbl_body = {
      {"Properties",
       {
           {"AuthMethod", "RPS"},
           {"SiteName", "user.auth.xboxlive.com"},
           {"RpsTicket", "d=" + msa_access_token},
       }},
      {"RelyingParty", "http://auth.xboxlive.com"},
      {"TokenType", "JWT"},
  };
  if (!http_json_request("POST", "https://user.auth.xboxlive.com/user/authenticate", xbl_body, "", xbl, error_message)) {
    return false;
  }
  if (xbl.status != 200) {
    error_message = "Xbox Live 身份验证失败";
    return false;
  }
  const nlohmann::json xbl_json = nlohmann::json::parse(xbl.body, nullptr, false);
  if (xbl_json.is_discarded() || !xbl_json.contains("Token") || !xbl_json["Token"].is_string()) {
    error_message = "Xbox Live 响应无效";
    return false;
  }
  std::string uhs;
  std::string xuid;
  if (xbl_json.contains("DisplayClaims") && xbl_json["DisplayClaims"].contains("xui") &&
      xbl_json["DisplayClaims"]["xui"].is_array() && !xbl_json["DisplayClaims"]["xui"].empty()) {
    uhs = xbl_json["DisplayClaims"]["xui"][0].value("uhs", "");
    xuid = xbl_json["DisplayClaims"]["xui"][0].value("xid", "");
  }
  if (uhs.empty()) {
    error_message = "Xbox Live 响应缺少用户标识";
    return false;
  }
  HttpResponse xsts;
  nlohmann::json xsts_body = {
      {"Properties", {{"SandboxId", "RETAIL"}, {"UserTokens", nlohmann::json::array({xbl_json["Token"]})}}},
      {"RelyingParty", "rp://api.minecraftservices.com/"},
      {"TokenType", "JWT"},
  };
  if (!http_json_request("POST", "https://xsts.auth.xboxlive.com/xsts/authorize", xsts_body, "", xsts, error_message)) {
    return false;
  }
  const nlohmann::json xsts_json = nlohmann::json::parse(xsts.body, nullptr, false);
  if (xsts.status != 200 || xsts_json.is_discarded() || !xsts_json.contains("Token")) {
    long long xerr = 0;
    if (!xsts_json.is_discarded() && xsts_json.is_object() && xsts_json.contains("XErr") && xsts_json["XErr"].is_number_integer()) {
      xerr = xsts_json["XErr"].get<long long>();
    }
    if (xerr == 2148916233LL) {
      error_message = "微软账号没有 Xbox 档案";
    } else if (xerr == 2148916238LL) {
      error_message = "该未成年微软账号需要先加入微软家庭组";
    } else if (xerr == 2148916235LL) {
      error_message = "当前地区不支持 Xbox Live";
    } else {
      error_message = "XSTS 授权失败";
    }
    return false;
  }
  std::string xsts_uhs = uhs;
  if (xsts_json.contains("DisplayClaims") && xsts_json["DisplayClaims"].contains("xui") &&
      xsts_json["DisplayClaims"]["xui"].is_array() && !xsts_json["DisplayClaims"]["xui"].empty()) {
    xsts_uhs = xsts_json["DisplayClaims"]["xui"][0].value("uhs", uhs);
    if (xuid.empty()) {
      xuid = xsts_json["DisplayClaims"]["xui"][0].value("xid", "");
    }
  }
  HttpResponse mc_login;
  nlohmann::json mc_body = {{"identityToken", "XBL3.0 x=" + xsts_uhs + ";" + xsts_json["Token"].get<std::string>()}};
  if (!http_json_request("POST", "https://api.minecraftservices.com/authentication/login_with_xbox", mc_body, "", mc_login,
                         error_message)) {
    return false;
  }
  if (mc_login.status != 200) {
    if (mc_login.status == 403 && mc_login.body.find("Invalid app registration") != std::string::npos) {
      error_message = "Azure 应用尚未通过 Minecraft API 审核";
      return false;
    }
    std::string detail = mc_login.body.substr(0, 300);
    for (char& ch : detail) {
      if (ch == '\n' || ch == '\r' || ch == '\t') {
        ch = ' ';
      }
    }
    error_message = "Minecraft Services 登录失败（HTTP " + std::to_string(mc_login.status) + "）：" + detail;
    return false;
  }
  const nlohmann::json mc_json = nlohmann::json::parse(mc_login.body, nullptr, false);
  if (mc_json.is_discarded() || !mc_json.contains("access_token") || !mc_json["access_token"].is_string()) {
    error_message = "Minecraft Services 响应无效";
    return false;
  }
  const std::string mc_token = mc_json["access_token"].get<std::string>();
  HttpResponse entitlements;
  HttpResponse profile;
  std::string entitlements_error;
  std::string profile_error;
  std::thread entitlements_thread([&]() {
    if (!http_json_request("GET", "https://api.minecraftservices.com/entitlements/mcstore", nlohmann::json(), mc_token,
                           entitlements, entitlements_error)) {
      entitlements.status = 0;
    }
  });
  const bool profile_request_ok = http_json_request("GET", "https://api.minecraftservices.com/minecraft/profile",
                                                    nlohmann::json(), mc_token, profile, profile_error);
  entitlements_thread.join();
  if (entitlements.status == 0 && !entitlements_error.empty()) {
    error_message = entitlements_error;
    return false;
  }
  if (entitlements.status != 200) {
    error_message = "无法读取游戏权益";
    return false;
  }
  const nlohmann::json ent_json = nlohmann::json::parse(entitlements.body, nullptr, false);
  if (ent_json.is_discarded() || !ent_json.contains("items") || !ent_json["items"].is_array() || ent_json["items"].empty()) {
    error_message = "该微软账号未拥有 Minecraft 正版权益";
    return false;
  }
  bool bedrock_owned = false;
  for (const auto& item : ent_json["items"]) {
    if (!item.is_object() || !item.contains("name") || !item["name"].is_string()) {
      continue;
    }
    const std::string entitlement_name = lowercase_ascii(item["name"].get<std::string>());
    if (entitlement_name.find("bedrock") != std::string::npos) {
      bedrock_owned = true;
      break;
    }
  }
  if (!profile_request_ok) {
    error_message = profile_error;
    return false;
  }
  nlohmann::json profile_json = nlohmann::json::parse(profile.body, nullptr, false);
  const bool has_java_profile =
      profile.status == 200 && !profile_json.is_discarded() && profile_json.is_object() &&
      profile_json.contains("id") && profile_json.contains("name") && profile_json["id"].is_string() &&
      profile_json["name"].is_string();
  if (!has_java_profile && !(bedrock_owned && !xuid.empty())) {
    error_message = profile.status == 200 ? "Minecraft 档案响应无效" : "微软账号没有 Minecraft 档案";
    return false;
  }
  account.linked = true;
  account.id = has_java_profile ? profile_json["id"].get<std::string>() : xuid;
  account.name = has_java_profile ? profile_json["name"].get<std::string>() : "Xbox 玩家";
  account.accessToken = mc_token;
  account.refreshToken = refresh_token;
  const long long now = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
  const long long lifetime = mc_json.value("expires_in", 86400LL);
  account.expiresAt = now + lifetime;
  account.xuid = xuid;
  account.bedrockOwned = bedrock_owned;
  account.skinUrl.clear();
  account.skinVariant = "CLASSIC";
  account.capes.clear();
  if (has_java_profile && profile_json.contains("skins") && profile_json["skins"].is_array()) {
    for (const auto& skin : profile_json["skins"]) {
      if (!skin.is_object() || skin.value("state", "") != "ACTIVE" || !skin.contains("url") || !skin["url"].is_string()) {
        continue;
      }
      account.skinUrl = normalize_mojang_texture_url(skin["url"].get<std::string>());
      account.skinVariant = to_lower_ascii(skin.value("variant", "CLASSIC")) == "slim" ? "SLIM" : "CLASSIC";
      break;
    }
  }
  if (has_java_profile && profile_json.contains("capes") && profile_json["capes"].is_array()) {
    for (const auto& cape_json : profile_json["capes"]) {
      if (!cape_json.is_object() || !cape_json.contains("id") || !cape_json["id"].is_string()) {
        continue;
      }
      CapeInfo cape;
      cape.id = cape_json["id"].get<std::string>();
      cape.alias = cape_json.value("alias", "");
      cape.url = normalize_mojang_texture_url(cape_json.value("url", ""));
      cape.active = cape_json.value("state", "") == "ACTIVE";
      if (!cape.id.empty()) {
        account.capes.push_back(cape);
      }
    }
  }
  return true;
}

bool refresh_account_if_needed(AclCore* core, const AppConfig& config, AccountData& account, AclResult& error) {
  if (!account.linked || account.refreshToken.empty() || account.expiresAt == 0) {
    return true;
  }
  const long long now = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
  if (account.expiresAt > now + 60) {
    return true;
  }
  if (config.oauthClientId.empty()) {
    error = failure(kOAuthNotConfigured, "OAUTH_NOT_CONFIGURED",
                    "登录已过期，请重新登录");
    return false;
  }
  const std::string token_url = "https://login.microsoftonline.com/consumers/oauth2/v2.0/token";
  const std::string body = "grant_type=refresh_token&client_id=" + url_encode(config.oauthClientId) +
                           "&refresh_token=" + url_encode(account.refreshToken) +
                           "&scope=" + url_encode("XboxLive.signin offline_access");
  HttpResponse response;
  std::string message;
  if (!http_post_form(token_url, body, response, message)) {
    error = failure(kNetworkError, "NETWORK_ERROR", message);
    return false;
  }
  const nlohmann::json parsed = nlohmann::json::parse(response.body, nullptr, false);
  if (response.status != 200 || parsed.is_discarded() || !parsed.is_object()) {
    const std::string detail = parsed.is_object() ? parsed.value("error_description", "微软登录令牌刷新失败") : "微软登录令牌刷新失败";
    error = failure(kMicrosoftAuthFailed, "MICROSOFT_AUTH_FAILED", detail);
    return false;
  }
  const std::string msa_token = parsed.value("access_token", "");
  if (msa_token.empty()) {
    error = failure(kMicrosoftAuthFailed, "MICROSOFT_AUTH_FAILED", "微软令牌响应缺少 access_token");
    return false;
  }
  const std::string next_refresh = parsed.value("refresh_token", account.refreshToken);
  AccountData refreshed;
  std::string chain_error;
  if (!build_xbox_chain(msa_token, next_refresh, refreshed, chain_error)) {
    const bool missing_profile = chain_error.find("正版") != std::string::npos || chain_error.find("档案") != std::string::npos ||
                                 chain_error.find("权益") != std::string::npos;
    error = failure(missing_profile ? kMicrosoftProfileMissing : kMicrosoftAuthFailed, "MICROSOFT_AUTH_FAILED", chain_error);
    return false;
  }
  std::string save_error;
  if (!save_account(core, refreshed, save_error)) {
    error = failure(kConfigWriteFailed, "CONFIG_WRITE_FAILED", save_error);
    return false;
  }
  cache_microsoft_skin(core, refreshed);
  account = refreshed;
  return true;
}

#ifdef _WIN32
using SocketHandle = SOCKET;
constexpr SocketHandle kInvalidSocket = INVALID_SOCKET;
#else
using SocketHandle = int;
constexpr SocketHandle kInvalidSocket = -1;
#endif

long long epoch_seconds_now() {
  return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
}

bool is_april_fools_version(const std::string& id) {
  const std::string lower = lowercase_ascii(id);
  static const std::set<std::string> kJokes = {
      "2.0", "15w14a", "1.rv-pre1", "3d shareware v1.34", "20w14infinite",
      "22w13oneblockatatime", "23w13a_or_b", "24w14potato", "25w14craftmine",
  };
  return kJokes.count(lower) > 0;
}

std::string version_icon_kind(const std::string& id, const std::string& type) {
  if (is_april_fools_version(id)) {
    return "april_fools";
  }
  if (type == "old_beta" || type == "old_alpha") {
    return type;
  }
  return type == "snapshot" ? "snapshot" : "release";
}

std::map<std::string, std::string> patch_note_images(const nlohmann::json& feed) {
  std::map<std::string, std::string> images;
  if (!feed.contains("entries") || !feed["entries"].is_array()) {
    return images;
  }
  for (const auto& entry : feed["entries"]) {
    if (!entry.is_object() || !entry.contains("version") || !entry["version"].is_string() ||
        !entry.contains("image") || !entry["image"].is_object()) {
      continue;
    }
    std::string path = entry["image"].value("url", "");
    if (path.rfind("/v2/images/", 0) != 0 || path.find("..") != std::string::npos) {
      continue;
    }
    const std::string url = "https://launchercontent.mojang.com" + path;
    if (!valid_url(url)) {
      continue;
    }
    images[lowercase_ascii(trim_ascii(entry["version"].get<std::string>()))] = url;
  }
  return images;
}

std::string lowercase_ascii(std::string value) {
  for (char& ch : value) {
    if (ch >= 'A' && ch <= 'Z') {
      ch = static_cast<char>(ch - 'A' + 'a');
    }
  }
  return value;
}

bool read_launcher_feed_cache_file(const fs::path& cache_file, nlohmann::json& output) {
  std::ifstream input(cache_file, std::ios::binary);
  if (!input) {
    return false;
  }
  nlohmann::json parsed = nlohmann::json::parse(input, nullptr, false);
  if (parsed.is_discarded() || !parsed.is_object()) {
    return false;
  }
  output = std::move(parsed);
  return true;
}

bool fetch_launcher_feed_from_dir(const fs::path& cache_dir, const std::string& name, bool refresh,
                                  nlohmann::json& output, std::string& error_message) {
  if (name.empty() || name.find('/') != std::string::npos || name.find('\\') != std::string::npos ||
      name.find("..") != std::string::npos) {
    error_message = "invalid launcher feed name";
    return false;
  }
  const fs::path cache_file = cache_dir / name;
  std::error_code ec;
  const bool had_cache = fs::is_regular_file(cache_file, ec);
  bool fetched = false;
  if (refresh || !had_cache) {
    fs::create_directories(cache_dir, ec);
    if (ec) {
      error_message = "无法创建官方目录缓存目录";
      return false;
    }
    const std::string url = "https://launchercontent.mojang.com/v2/" + name;
    HttpResponse response;
    std::string request_error;
    if (http_json_request("GET", url, nlohmann::json(), "", response, request_error) && response.status == 200) {
      nlohmann::json parsed = nlohmann::json::parse(response.body, nullptr, false);
      if (!parsed.is_discarded() && parsed.is_object()) {
        const fs::path temp_file = path_utf8(cache_file) + ".tmp";
        {
          std::ofstream output_file(temp_file, std::ios::binary | std::ios::trunc);
          if (output_file) {
            output_file << parsed.dump();
            if (output_file.good()) {
              output_file.close();
              fs::remove(cache_file, ec);
              ec.clear();
              fs::rename(temp_file, cache_file, ec);
              fetched = !ec;
            }
          }
        }
        if (!fetched) {
          fs::remove(temp_file, ec);
        }
      }
    }
    if (!fetched) {
      if (!refresh && had_cache) {
        ec.clear();
      } else {
        error_message = request_error.empty() ? "无法连接 Mojang 官方版本目录" : request_error;
        return false;
      }
    }
  }
  if (!read_launcher_feed_cache_file(cache_file, output)) {
    error_message = had_cache ? "Mojang 官方版本目录格式无效" : "无法读取 Mojang 官方版本目录";
    return false;
  }
  return true;
}

bool fetch_launcher_feed(const AclCore* core, const std::string& name, bool refresh, nlohmann::json& output,
                         std::string& error_message) {
  return fetch_launcher_feed_from_dir(acl_dir(core) / "cache", name, refresh, output, error_message);
}

std::mutex g_game_watch_mutex;
std::set<long long> g_game_watch_pids;

bool process_alive(long long pid) {
  if (pid <= 0) {
    return false;
  }
#ifdef _WIN32
  HANDLE handle = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, static_cast<DWORD>(pid));
  if (handle == nullptr) {
    return false;
  }
  const DWORD wait = WaitForSingleObject(handle, 0);
  CloseHandle(handle);
  return wait == WAIT_TIMEOUT;
#else
  {
    std::lock_guard<std::mutex> lock(g_game_watch_mutex);
    if (g_game_watch_pids.count(pid) > 0) {
      return kill(static_cast<pid_t>(pid), 0) == 0 || errno == EPERM;
    }
  }
  int status = 0;
  const pid_t waited = waitpid(static_cast<pid_t>(pid), &status, WNOHANG);
  if (waited == static_cast<pid_t>(pid)) {
    return false;
  }
  if (waited < 0 && errno == ECHILD) {
    return kill(static_cast<pid_t>(pid), 0) == 0 || errno == EPERM;
  }
  return kill(static_cast<pid_t>(pid), 0) == 0 || errno == EPERM;
#endif
}

void start_game_exit_watch(long long pid, const std::string& version, AclEventSink sink, void* user_data,
                           std::shared_ptr<JavaLaunchState> state) {
  if (pid <= 0) {
    return;
  }
  {
    std::lock_guard<std::mutex> lock(g_game_watch_mutex);
    g_game_watch_pids.insert(pid);
  }
  std::thread([pid, version, sink, user_data, state]() {
    int exit_code = 0;
#ifdef _WIN32
    HANDLE handle = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, static_cast<DWORD>(pid));
    if (handle != nullptr) {
      WaitForSingleObject(handle, INFINITE);
      DWORD code = 0;
      if (GetExitCodeProcess(handle, &code)) {
        exit_code = static_cast<int>(code);
      }
      CloseHandle(handle);
    }
#else
    int status = 0;
    for (;;) {
      const pid_t waited = waitpid(static_cast<pid_t>(pid), &status, WNOHANG);
      if (waited == static_cast<pid_t>(pid)) {
        break;
      }
      if (waited < 0) {
        break;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    if (WIFEXITED(status)) {
      exit_code = WEXITSTATUS(status);
    } else if (WIFSIGNALED(status)) {
      exit_code = 128 + WTERMSIG(status);
    }
#endif
    {
      std::lock_guard<std::mutex> lock(g_game_watch_mutex);
      g_game_watch_pids.erase(pid);
    }
    if (state) {
      std::lock_guard<std::mutex> lock(state->mutex);
      state->exited = true;
      state->exitCode = exit_code;
    }
    if (sink != nullptr) {
      const bool crashed = exit_code != 0;
      nlohmann::json event = {
          {"seq", 0},
          {"type", "game.exited"},
          {"payload", {{"edition", "java"}, {"version", version}, {"pid", pid}, {"exitCode", exit_code}, {"crashed", crashed}}},
      };
      const std::string serialized = event.dump();
      sink(user_data, serialized.c_str());
    }
  }).detach();
}

bool stop_process_tree(long long pid) {
  if (pid <= 0) {
    return true;
  }
#ifdef _WIN32
  std::wstring kill_args = L"taskkill.exe /PID " + std::to_wstring(pid) + L" /T /F";
  std::vector<wchar_t> kill_buffer(kill_args.begin(), kill_args.end());
  kill_buffer.push_back(L'\0');
  STARTUPINFOW kill_startup{};
  kill_startup.cb = sizeof(kill_startup);
  PROCESS_INFORMATION kill_process{};
  if (CreateProcessW(nullptr, kill_buffer.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &kill_startup,
                     &kill_process)) {
    WaitForSingleObject(kill_process.hProcess, 3000);
    CloseHandle(kill_process.hThread);
    CloseHandle(kill_process.hProcess);
  }
  for (int attempt = 0; attempt < 20 && process_alive(pid); ++attempt) {
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
  }
  if (!process_alive(pid)) {
    return true;
  }
  HANDLE handle = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, static_cast<DWORD>(pid));
  if (handle == nullptr) {
    return !process_alive(pid);
  }
  TerminateProcess(handle, 0);
  WaitForSingleObject(handle, 3000);
  CloseHandle(handle);
  return !process_alive(pid);
#else
  const pid_t target = static_cast<pid_t>(pid);
  const bool group_leader = getpgid(target) == target;
  if (group_leader) {
    kill(-target, SIGTERM);
  } else {
    kill(target, SIGTERM);
  }
  for (int attempt = 0; attempt < 40; ++attempt) {
    if (!process_alive(pid)) {
      return true;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
  }
  if (group_leader) {
    kill(-target, SIGKILL);
  } else {
    kill(target, SIGKILL);
  }
  for (int attempt = 0; attempt < 20; ++attempt) {
    if (!process_alive(pid)) {
      return true;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(25));
  }
  return !process_alive(pid);
#endif
}

std::string read_file_tail(const fs::path& path, std::size_t max_bytes, int max_lines) {
  std::ifstream input(path, std::ios::binary);
  if (!input) {
    return {};
  }
  input.seekg(0, std::ios::end);
  const std::streamoff size = input.tellg();
  if (size <= 0) {
    return {};
  }
  const std::size_t limit = static_cast<std::size_t>(std::min<std::streamoff>(size, static_cast<std::streamoff>(max_bytes)));
  input.seekg(static_cast<std::streamoff>(size - static_cast<std::streamoff>(limit)), std::ios::beg);
  std::string content(limit, '\0');
  input.read(content.data(), static_cast<std::streamsize>(limit));
  if (max_lines <= 0) {
    return content;
  }
  int lines = 0;
  std::size_t position = content.size();
  while (position > 0) {
    --position;
    if (content[position] == '\n') {
      ++lines;
      if (lines > max_lines) {
        content = content.substr(position + 1);
        break;
      }
    }
  }
  return content;
}

long long spawn_server_process(const std::string& executable, const std::vector<std::string>& arguments,
                               const std::string& working_directory, const fs::path& log_path, std::string& error_message) {
#ifdef _WIN32
  std::error_code ec;
  fs::create_directories(log_path.parent_path(), ec);
  std::wstring command_line = quote_windows_argument(utf8_to_wide(executable));
  for (const auto& arg : arguments) {
    command_line += L" ";
    command_line += quote_windows_argument(utf8_to_wide(arg));
  }
  std::vector<wchar_t> command_buffer(command_line.begin(), command_line.end());
  command_buffer.push_back(L'\0');
  SECURITY_ATTRIBUTES attributes{};
  attributes.nLength = sizeof(attributes);
  attributes.bInheritHandle = TRUE;
  const std::wstring log_wide = utf8_to_wide(path_utf8(log_path));
  HANDLE log_handle = CreateFileW(log_wide.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &attributes, CREATE_ALWAYS,
                                  FILE_ATTRIBUTE_NORMAL, nullptr);
  if (log_handle == INVALID_HANDLE_VALUE) {
    return spawn_detached(executable, arguments, working_directory, error_message);
  }
  HANDLE null_handle = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &attributes, OPEN_EXISTING,
                                   FILE_ATTRIBUTE_NORMAL, nullptr);
  STARTUPINFOW startup{};
  startup.cb = sizeof(startup);
  startup.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
  startup.wShowWindow = SW_HIDE;
  startup.hStdInput = null_handle == INVALID_HANDLE_VALUE ? nullptr : null_handle;
  startup.hStdOutput = log_handle;
  startup.hStdError = log_handle;
  const std::wstring executable_wide = utf8_to_wide(executable);
  const std::wstring working_wide = utf8_to_wide(working_directory);
  const bool has_directory = executable_wide.find(L'\\') != std::wstring::npos || executable_wide.find(L'/') != std::wstring::npos ||
                             (executable_wide.size() > 1 && executable_wide[1] == L':');
  PROCESS_INFORMATION process{};
  const BOOL created = CreateProcessW(has_directory ? executable_wide.c_str() : nullptr, command_buffer.data(), nullptr, nullptr, TRUE,
                                      CREATE_NO_WINDOW | CREATE_NEW_PROCESS_GROUP, nullptr,
                                      working_directory.empty() ? nullptr : working_wide.c_str(), &startup, &process);
  CloseHandle(log_handle);
  if (null_handle != INVALID_HANDLE_VALUE) {
    CloseHandle(null_handle);
  }
  if (!created) {
    error_message = "无法创建进程";
    return -1;
  }
  CloseHandle(process.hThread);
  CloseHandle(process.hProcess);
  return static_cast<long long>(process.dwProcessId);
#else
  std::error_code ec;
  fs::create_directories(log_path.parent_path(), ec);
  std::vector<std::string> storage = arguments;
  std::vector<char*> argv;
  argv.push_back(const_cast<char*>(executable.c_str()));
  for (auto& item : storage) {
    argv.push_back(item.data());
  }
  argv.push_back(nullptr);
  const pid_t pid = fork();
  if (pid < 0) {
    error_message = "无法创建进程";
    return -1;
  }
  if (pid == 0) {
    setsid();
    if (!working_directory.empty() && chdir(working_directory.c_str()) != 0) {
      _exit(126);
    }
    const int log_fd = ::open(log_path.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (log_fd >= 0) {
      dup2(log_fd, STDOUT_FILENO);
      dup2(log_fd, STDERR_FILENO);
      if (log_fd > STDERR_FILENO) {
        ::close(log_fd);
      }
    }
    execvp(executable.c_str(), argv.data());
    _exit(127);
  }
  return static_cast<long long>(pid);
#endif
}

void append_tar_octal(std::array<char, 512>& header, std::size_t offset, std::size_t width, std::uint64_t value) {
  std::string digits(width > 0 ? width - 1 : 0, '0');
  for (std::size_t index = digits.size(); index > 0; --index) {
    digits[index - 1] = static_cast<char>('0' + (value & 7));
    value >>= 3;
  }
  std::memcpy(header.data() + offset, digits.data(), digits.size());
  header[offset + width - 1] = '\0';
}

bool write_tar_file(std::ofstream& archive, const fs::path& source, const std::string& archive_name,
                    std::uint64_t& total_bytes, std::string& error_message) {
  std::error_code ec;
  const std::uint64_t size = static_cast<std::uint64_t>(fs::file_size(source, ec));
  if (ec) {
    error_message = "无法读取世界存档文件";
    return false;
  }
  std::array<char, 512> header{};
  const std::string name = archive_name.size() > 100 ? archive_name.substr(0, 100) : archive_name;
  std::memcpy(header.data(), name.data(), name.size());
  append_tar_octal(header, 100, 8, 0644);
  append_tar_octal(header, 108, 8, 0);
  append_tar_octal(header, 116, 8, 0);
  append_tar_octal(header, 124, 12, size);
  append_tar_octal(header, 136, 12, static_cast<std::uint64_t>(epoch_seconds_now()));
  std::memset(header.data() + 148, ' ', 8);
  header[156] = '0';
  std::memcpy(header.data() + 257, "ustar", 5);
  header[262] = '\0';
  std::memcpy(header.data() + 263, "00", 2);
  unsigned int checksum = 0;
  for (const unsigned char ch : header) {
    checksum += ch;
  }
  std::ostringstream octal;
  octal << std::oct << std::setw(6) << std::setfill('0') << checksum;
  std::memcpy(header.data() + 148, octal.str().data(), 6);
  header[154] = '\0';
  header[155] = ' ';
  archive.write(header.data(), static_cast<std::streamsize>(header.size()));
  std::ifstream input(source, std::ios::binary);
  if (!input) {
    error_message = "无法读取世界存档文件";
    return false;
  }
  std::array<char, 4096> buffer{};
  std::uint64_t remaining = size;
  while (remaining > 0) {
    const std::size_t chunk = static_cast<std::size_t>(std::min<std::uint64_t>(remaining, buffer.size()));
    input.read(buffer.data(), static_cast<std::streamsize>(chunk));
    if (!input) {
      error_message = "读取世界存档文件失败";
      return false;
    }
    archive.write(buffer.data(), static_cast<std::streamsize>(chunk));
    remaining -= chunk;
  }
  const std::size_t padding = static_cast<std::size_t>((512 - (size % 512)) % 512);
  if (padding > 0) {
    std::array<char, 512> zeros{};
    archive.write(zeros.data(), static_cast<std::streamsize>(padding));
  }
  total_bytes += size;
  if (!archive.good()) {
    error_message = "写入备份文件失败";
    return false;
  }
  return true;
}

nlohmann::json verify_java_installation(AclCore* core, const std::string& id, bool& healthy, std::string& error_message,
                                       bool fast) {
  healthy = false;
  std::error_code ec;
  nlohmann::json metadata_inline;
  fs::path metadata_path;
  const fs::path version_dir = java_version_dir_by_id(core, id, &metadata_inline, &metadata_path);
  if (metadata_path.empty()) {
    metadata_path = version_dir / (id + ".json");
  }
  if (!fs::exists(metadata_path, ec)) {
    error_message = "版本元数据不存在";
    return nlohmann::json::array();
  }
  std::ifstream input(metadata_path, std::ios::binary);
  nlohmann::json metadata = nlohmann::json::parse(input, nullptr, false);
  if (metadata.is_discarded() || !metadata.is_object()) {
    error_message = "版本元数据不是有效的 JSON";
    return nlohmann::json::array();
  }
  nlohmann::json issues = nlohmann::json::array();
  const auto check_file = [&](const fs::path& target, const std::string& sha1, std::uint64_t expected_size, const std::string& label) {
    if (!fs::exists(target, ec) || !fs::is_regular_file(target, ec)) {
      issues.push_back({{"path", label}, {"kind", "missing"}});
      return;
    }
    const std::uint64_t actual_size = fs::file_size(target, ec);
    if (ec) {
      issues.push_back({{"path", label}, {"kind", "corrupt"}});
      return;
    }
    if (actual_size == 0) {
      issues.push_back({{"path", label}, {"kind", "corrupt"}});
      return;
    }
    if (fast) {
      if (expected_size > 0 && actual_size != expected_size) {
        issues.push_back({{"path", label}, {"kind", "corrupt"}});
      }
      return;
    }
    if (!file_matches_sha1(target, sha1, expected_size)) {
      issues.push_back({{"path", label}, {"kind", "corrupt"}});
    }
  };
  if (metadata.contains("downloads") && metadata["downloads"].is_object() && metadata["downloads"].contains("client") &&
      metadata["downloads"]["client"].is_object()) {
    const auto& client = metadata["downloads"]["client"];
    check_file(version_dir / (id + ".jar"), client.value("sha1", ""), client.value("size", 0ULL), "versions/" + id + "/" + id + ".jar");
  } else {
    const fs::path loader_jar = version_dir / (id + ".jar");
    if (!fs::exists(loader_jar, ec) || !fs::is_regular_file(loader_jar, ec)) {
      issues.push_back({{"path", "versions/" + id + "/" + id + ".jar"}, {"kind", "missing"}});
    }
  }
  std::vector<LibraryDownload> libraries;
  std::string lib_error;
  if (collect_library_downloads(metadata, libraries, lib_error)) {
    std::set<std::string> seen;
    for (const auto& library : libraries) {
      const fs::path target = java_dir(core) / "libraries" / library.relative_path;
      if (seen.insert(path_utf8(target)).second) {
        check_file(target, library.sha1, library.size, "libraries/" + library.relative_path);
      }
    }
  } else if (metadata.contains("libraries") && metadata["libraries"].is_array()) {
    issues.push_back({{"path", "libraries"}, {"kind", "invalid"}});
  }
  bool index_ok = false;
  fs::path asset_index_path;
  if (metadata.contains("assetIndex") && metadata["assetIndex"].is_object()) {
    const auto& index = metadata["assetIndex"];
    const std::string index_id = index.value("id", "legacy");
    if (safe_relative_path(index_id)) {
      asset_index_path = java_dir(core) / "assets" / "indexes" / (index_id + ".json");
      const auto before = issues.size();
      check_file(asset_index_path, index.value("sha1", ""), 0, "assets/indexes/" + index_id + ".json");
      index_ok = issues.size() == before;
    }
  }
  if (index_ok && !fast) {
    std::ifstream index_input(asset_index_path, std::ios::binary);
    nlohmann::json asset_index = nlohmann::json::parse(index_input, nullptr, false);
    if (asset_index.is_object() && asset_index.contains("objects") && asset_index["objects"].is_object()) {
      std::set<std::string> seen_assets;
      for (auto it = asset_index["objects"].begin(); it != asset_index["objects"].end(); ++it) {
        if (!it.value().is_object()) {
          continue;
        }
        const std::string hash = to_lower_ascii(it.value().value("hash", ""));
        if (!valid_sha1(hash) || !seen_assets.insert(hash).second) {
          continue;
        }
        check_file(java_dir(core) / "assets" / "objects" / hash.substr(0, 2) / hash, hash, 0,
                   "assets/objects/" + hash.substr(0, 2) + "/" + hash);
      }
    } else {
      const std::string label = "assets/indexes/" + metadata["assetIndex"].value("id", "legacy") + ".json";
      bool recorded = false;
      for (const auto& issue : issues) {
        if (issue.value("path", "") == label) {
          recorded = true;
          break;
        }
      }
      if (!recorded) {
        issues.push_back({{"path", label}, {"kind", "corrupt"}});
      }
    }
  }
  if (metadata.contains("logging") && metadata["logging"].is_object() && metadata["logging"].contains("client") &&
      metadata["logging"]["client"].is_object() && metadata["logging"]["client"].contains("file") &&
      metadata["logging"]["client"]["file"].is_object()) {
    const auto& log_file = metadata["logging"]["client"]["file"];
    const std::string log_id = log_file.value("id", "");
    if (safe_relative_path(log_id)) {
      check_file(java_dir(core) / "assets" / "log_configs" / log_id, log_file.value("sha1", ""),
                 log_file.value("size", 0ULL), "assets/log_configs/" + log_id);
    }
  }
  healthy = issues.empty();
  return issues;
}

bool repair_java_files_from_metadata(AclCore* core, const std::string& id, const nlohmann::json& metadata,
                                     int& repaired_files, std::string& error_message) {
  repaired_files = 0;
  if (!metadata.is_object() || !metadata.contains("mainClass") || !metadata["mainClass"].is_string() ||
      metadata["mainClass"].get<std::string>().empty()) {
    error_message = "版本元数据缺少主类信息";
    return false;
  }
  std::error_code ec;
  const std::vector<std::string> repair_sources = ordered_download_sources(core);
  const fs::path version_dir = java_dir(core) / "versions" / id;
  fs::create_directories(version_dir / "natives" / "java", ec);
  fs::create_directories(version_dir / "natives" / "jna", ec);
  fs::create_directories(version_dir / "natives" / "lwjgl", ec);
  fs::create_directories(version_dir / "natives" / "netty", ec);
  if (ec) {
    error_message = "无法创建版本目录";
    return false;
  }
  std::vector<LibraryDownload> libraries;
  if (!collect_library_downloads(metadata, libraries, error_message)) {
    return false;
  }
  std::vector<BatchTask> primary_tasks;
  std::set<std::string> seen_targets;
  if (metadata.contains("downloads") && metadata["downloads"].is_object() && metadata["downloads"].contains("client") &&
      metadata["downloads"]["client"].is_object()) {
    const auto& client = metadata["downloads"]["client"];
    const std::string original_url = client.value("url", "");
    const std::string sha1 = client.value("sha1", "");
    const std::uint64_t size = client.value("size", 0ULL);
    const fs::path target = version_dir / (id + ".jar");
    if (!file_matches_sha1(target, sha1, size) && valid_url(original_url) && valid_sha1(sha1)) {
      BatchTask repair_task;
      repair_task.target = path_utf8(target);
      repair_task.sha1 = sha1;
      repair_task.size = size;
      set_task_download_urls(repair_task, original_url, repair_sources);
      primary_tasks.push_back(repair_task);
    }
  }
  for (const auto& library : libraries) {
    const fs::path target = java_dir(core) / "libraries" / library.relative_path;
    if (!seen_targets.insert(path_utf8(target)).second || file_matches_sha1(target, library.sha1, library.size)) {
      continue;
    }
    if (valid_url(library.url) && (valid_sha1(library.sha1) || library.size > 0)) {
      BatchTask repair_task;
      repair_task.target = path_utf8(target);
      repair_task.sha1 = library.sha1;
      repair_task.size = library.size;
      repair_task.native = library.native;
      set_task_download_urls(repair_task, library.url, repair_sources);
      primary_tasks.push_back(repair_task);
    }
  }
  fs::path asset_index_path;
  bool has_asset_index = false;
  if (metadata.contains("assetIndex") && metadata["assetIndex"].is_object()) {
    const auto& index = metadata["assetIndex"];
    const std::string index_id = index.value("id", "legacy");
    if (safe_relative_path(index_id)) {
      has_asset_index = true;
      asset_index_path = java_dir(core) / "assets" / "indexes" / (index_id + ".json");
      const std::string sha1 = index.value("sha1", "");
      if (!file_matches_sha1(asset_index_path, sha1, 0) && valid_url(index.value("url", ""))) {
        BatchTask repair_task;
        repair_task.target = path_utf8(asset_index_path);
        repair_task.sha1 = sha1;
        set_task_download_urls(repair_task, index.value("url", ""), repair_sources);
        primary_tasks.push_back(repair_task);
      }
    }
  }
  if (metadata.contains("logging") && metadata["logging"].is_object() && metadata["logging"].contains("client") &&
      metadata["logging"]["client"].is_object() && metadata["logging"]["client"].contains("file") &&
      metadata["logging"]["client"]["file"].is_object()) {
    const auto& log_file = metadata["logging"]["client"]["file"];
    const std::string log_id = log_file.value("id", "");
    const std::string log_sha1 = log_file.value("sha1", "");
    if (safe_relative_path(log_id) && valid_url(log_file.value("url", "")) && valid_sha1(log_sha1)) {
      const fs::path log_path = java_dir(core) / "assets" / "log_configs" / log_id;
      if (!file_matches_sha1(log_path, log_sha1, log_file.value("size", 0ULL))) {
        BatchTask repair_task;
        repair_task.target = path_utf8(log_path);
        repair_task.sha1 = log_sha1;
        repair_task.size = log_file.value("size", 0ULL);
        set_task_download_urls(repair_task, log_file.value("url", ""), repair_sources);
        primary_tasks.push_back(repair_task);
      }
    }
  }
  const fs::path batch_dir = acl_dir(core) / "cache" / "curl";
  if (!primary_tasks.empty()) {
    if (!run_batch_downloads(primary_tasks, batch_dir, error_message, effective_download_concurrency(core), {},
                           effective_download_speed_limit(core))) {
      return false;
    }
    repaired_files += static_cast<int>(primary_tasks.size());
  }
  if (has_asset_index && fs::exists(asset_index_path, ec)) {
    std::ifstream index_input(asset_index_path, std::ios::binary);
    nlohmann::json asset_index = nlohmann::json::parse(index_input, nullptr, false);
    if (asset_index.is_discarded() || !asset_index.is_object() || !asset_index.contains("objects") ||
        !asset_index["objects"].is_object()) {
      error_message = "资源索引文件损坏";
      return false;
    }
    std::string override_asset_base;
    const char* override_base = std::getenv("ACL_ASSET_BASE_URL");
    if (override_base != nullptr && override_base[0] != '\0') {
      override_asset_base = override_base;
      if (!override_asset_base.empty() && override_asset_base.back() != '/') {
        override_asset_base.push_back('/');
      }
    }
    std::vector<BatchTask> asset_tasks;
    std::set<std::string> seen_assets;
    for (auto it = asset_index["objects"].begin(); it != asset_index["objects"].end(); ++it) {
      if (!it.value().is_object()) {
        continue;
      }
      const std::string hash = to_lower_ascii(it.value().value("hash", ""));
      if (!valid_sha1(hash) || !seen_assets.insert(hash).second) {
        continue;
      }
      const fs::path target = java_dir(core) / "assets" / "objects" / hash.substr(0, 2) / hash;
      if (file_matches_sha1(target, hash, 0)) {
        continue;
      }
      BatchTask asset_task;
      asset_task.target = path_utf8(target);
      asset_task.sha1 = hash;
      asset_task.size = it.value().value("size", 0ULL);
      const std::string original_asset_url = "https://resources.download.minecraft.net/" + hash.substr(0, 2) + "/" + hash;
      if (override_base != nullptr && override_base[0] != '\0') {
        asset_task.url = override_asset_base + hash.substr(0, 2) + "/" + hash;
      } else {
        set_task_download_urls(asset_task, original_asset_url, repair_sources);
      }
      if (!valid_url(asset_task.url)) {
        error_message = "资源下载地址无效";
        return false;
      }
      asset_tasks.push_back(asset_task);
    }
    if (!asset_tasks.empty()) {
      if (!run_batch_downloads(asset_tasks, batch_dir, error_message, effective_download_concurrency(core), {},
                             effective_download_speed_limit(core))) {
        return false;
      }
      repaired_files += static_cast<int>(asset_tasks.size());
    }
  }
  if (!extract_native_libraries(libraries, java_dir(core) / "libraries", version_dir / "natives", error_message)) {
    return false;
  }
  return true;
}

std::string compact_log_line(const std::string& line) {
  std::string compact;
  bool previous_space = false;
  for (const char ch : line) {
    const unsigned char uch = static_cast<unsigned char>(ch);
    if (uch < 32 || ch == '\t' || ch == '\r') {
      if (!previous_space) {
        compact.push_back(' ');
        previous_space = true;
      }
      continue;
    }
    if (ch == ' ') {
      if (!previous_space && !compact.empty()) {
        compact.push_back(' ');
      }
      previous_space = true;
      continue;
    }
    compact.push_back(ch);
    previous_space = false;
  }
  while (!compact.empty() && compact.back() == ' ') {
    compact.pop_back();
  }
  if (compact.size() > 220) {
    compact = compact.substr(0, 217) + "...";
  }
  return compact;
}

std::string matching_log_line(const std::string& content, const std::vector<std::string>& needles) {
  std::istringstream stream(content);
  std::string line;
  while (std::getline(stream, line)) {
    const std::string lower = to_lower_ascii(line);
    for (const auto& needle : needles) {
      if (lower.find(needle) != std::string::npos) {
        return compact_log_line(line);
      }
    }
  }
  return {};
}

bool jvm_args_override_memory(const std::string& jvm_args) {
  for (const auto& token : split_jvm_args(jvm_args)) {
    if (token.rfind("-Xmx", 0) == 0 || token.rfind("-Xms", 0) == 0 || token == "-Xmx" || token == "-Xms") {
      return true;
    }
  }
  return false;
}

std::string strip_memory_jvm_args(const std::string& jvm_args) {
  const auto tokens = split_jvm_args(jvm_args);
  std::vector<std::string> kept;
  for (std::size_t index = 0; index < tokens.size(); ++index) {
    const std::string& token = tokens[index];
    if (token == "-Xmx" || token == "-Xms") {
      if (index + 1 < tokens.size()) {
        ++index;
      }
      continue;
    }
    if (token.rfind("-Xmx", 0) == 0 || token.rfind("-Xms", 0) == 0) {
      continue;
    }
    kept.push_back(token);
  }
  std::string result;
  for (const auto& token : kept) {
    if (!result.empty()) {
      result.push_back(' ');
    }
    const bool needs_quote = token.find(' ') != std::string::npos || token.find('\t') != std::string::npos;
    if (needs_quote) {
      result.push_back('"');
      result += token;
      result.push_back('"');
    } else {
      result += token;
    }
  }
  return result;
}

nlohmann::json build_java_diagnosis(AclCore* core, const AppConfig& config, const std::string& version_id,
                                    int crash_exit_code = 0) {
  nlohmann::json issues = nlohmann::json::array();
  nlohmann::json checks = nlohmann::json::array();
  nlohmann::json reasoning = nlohmann::json::array();
  std::set<std::string> log_codes;
  auto add_issue = [&](const std::string& code, const std::string& severity, const std::string& category,
                       const std::string& title, const std::string& detail, const std::string& suggestion,
                       bool fixable, const std::string& action, const nlohmann::json& evidence = nlohmann::json::array()) {
    issues.push_back({
        {"code", code},
        {"severity", severity},
        {"category", category},
        {"title", title},
        {"detail", detail},
        {"suggestion", suggestion},
        {"fixable", fixable},
        {"action", action},
        {"evidence", evidence},
    });
  };
  auto add_check = [&](const std::string& id, const std::string& label, const std::string& status,
                       const std::string& detail) {
    checks.push_back({{"id", id}, {"label", label}, {"status", status}, {"detail", detail}});
  };
  std::error_code ec;
  const fs::path version_dir = java_version_dir_by_id(core, version_id);
  nlohmann::json metadata;
  bool metadata_ok = read_java_version_metadata_file(version_dir, metadata);
  fs::path metadata_path;
  if (metadata_ok) {
    read_java_version_metadata_file(version_dir, metadata, &metadata_path);
  } else {
    metadata_path = version_dir / (version_id + ".json");
  }
  if (!fs::exists(metadata_path, ec)) {
    add_issue("METADATA_MISSING", "error", "files", "版本元数据缺失",
              "未找到 " + version_id + " 的版本文件",
              "重新下载版本文件", true, "repair_files",
              nlohmann::json::array({path_utf8(metadata_path.filename())}));
    add_check("version", "版本文件", "error", "版本元数据缺失");
  } else {
    std::ifstream metadata_input(metadata_path, std::ios::binary);
    metadata = nlohmann::json::parse(metadata_input, nullptr, false);
    if (metadata.is_discarded() || !metadata.is_object() || !metadata.contains("mainClass") ||
        !metadata["mainClass"].is_string() || metadata["mainClass"].get<std::string>().empty()) {
      add_issue("METADATA_CORRUPT", "error", "files", "版本元数据损坏",
                "版本文件无效或缺少主类",
                "重新下载版本文件", true, "repair_files",
                nlohmann::json::array({path_utf8(metadata_path.filename())}));
      add_check("version", "版本文件", "error", "版本元数据损坏");
    } else {
      metadata_ok = true;
      bool healthy = false;
      std::string verify_error;
      const nlohmann::json file_issues = verify_java_installation(core, version_id, healthy, verify_error, true);
      int missing = 0;
      int corrupt = 0;
      nlohmann::json evidence = nlohmann::json::array();
      for (const auto& item : file_issues) {
        const std::string kind = item.value("kind", "");
        if (kind == "missing") {
          ++missing;
        } else if (kind == "corrupt") {
          ++corrupt;
        }
        if (evidence.size() < 6) {
          evidence.push_back(item.value("path", ""));
        }
      }
      if (missing > 0) {
        add_issue("FILES_MISSING", "error", "files", "游戏文件缺失",
                  std::to_string(missing) + " 个文件缺失",
                  "重新下载缺失文件", true, "repair_files", evidence);
      }
      if (corrupt > 0) {
        add_issue("FILES_CORRUPT", "error", "files", "游戏文件损坏",
                  std::to_string(corrupt) + " 个文件损坏",
                  "重新下载文件", true, "repair_files", evidence);
      }
      if (missing == 0 && corrupt == 0) {
        add_check("version", "版本文件", "ok", "完整");
      } else {
        add_check("version", "版本文件", "error",
                  "缺失 " + std::to_string(missing) + " 个文件 损坏 " + std::to_string(corrupt) + " 个文件");
      }
    }
  }
  int required_major = 0;
  if (metadata_ok) {
    required_major = required_java_major_from_metadata(metadata, version_id);
    int32_t java_error_code = kOk;
    std::string java_error_key;
    std::string java_error_message;
    const ResolvedJavaRuntime runtime = resolve_java_runtime_for_version(core, config, metadata, version_id, false,
                                                                         java_error_code, java_error_key, java_error_message);
    if (runtime.ok) {
      const std::string source_label = runtime.source == "configured" ? "自定义路径"
                                       : runtime.source == "system"   ? "系统 Java"
                                                                       : "启动器 Java";
      add_check("java", "Java 运行时", "ok",
                source_label + " " + runtime.version + " 需要 Java " + std::to_string(required_major));
      if (!config.javaPath.empty() && runtime.source != "configured") {
        add_issue("JAVA_PATH_MISMATCH", "warning", "java", "自定义 Java 路径与版本不匹配",
                  "自定义 Java 不满足 Java " + std::to_string(required_major) + " 要求",
                  "清除自定义 Java 路径", true, "clear_java_path",
                  nlohmann::json::array({config.javaPath}));
      }
    } else {
      add_issue("JAVA_RUNTIME_MISSING", "error", "java", "缺少 Java " + std::to_string(required_major) + " 运行环境",
                "未检测到 Java " + std::to_string(required_major),
                "安装 Java " + std::to_string(required_major),
                true, "install_java",
                config.javaPath.empty() ? nlohmann::json::array() : nlohmann::json::array({config.javaPath}));
      add_check("java", "Java 运行时", "error",
                "需要 Java " + std::to_string(required_major) + " 未检测到");
    }
  } else {
    add_check("java", "Java 运行时", "warning", "版本元数据不可用");
  }
  const SystemMemoryInfo memory = read_system_memory();
  const long long total_mb = memory.totalMb;
  const bool memory_auto = config.memoryAuto;
  const int effective_mb = effective_memory_mb(config);
  const int recommended_mb = recommended_memory_mb_for(memory);
  std::string memory_check_detail;
  std::string memory_check_status = "ok";
  if (memory_auto) {
    memory_check_detail = "自动分配 " + std::to_string(effective_mb) + " MB";
    if (total_mb > 0) {
      memory_check_detail += " 本机内存 " + std::to_string(total_mb) + " MB";
    }
  } else {
    const bool memory_high = total_mb > 0 && (effective_mb > (total_mb * 60) / 100 || total_mb - effective_mb < 1024);
    const bool memory_low = total_mb >= 4096 && effective_mb < 1024;
    if (memory_high) {
      memory_check_status = "error";
      memory_check_detail = "手动分配 " + std::to_string(effective_mb) + " MB 本机内存 " + std::to_string(total_mb) + " MB";
      add_issue("MEMORY_TOO_HIGH", "error", "memory", "游戏内存分配过高",
                "已分配 " + std::to_string(effective_mb) + " MB 本机 " + std::to_string(total_mb) + " MB",
                "改为自动分配 推荐 " + std::to_string(recommended_mb) + " MB", true, "auto_memory");
    } else if (memory_low) {
      memory_check_status = "warning";
      memory_check_detail = "手动分配 " + std::to_string(effective_mb) + " MB 本机内存 " + std::to_string(total_mb) + " MB";
      add_issue("MEMORY_TOO_LOW", "warning", "memory", "游戏内存分配偏低",
                "已分配 " + std::to_string(effective_mb) + " MB 本机 " + std::to_string(total_mb) + " MB",
                "改为自动分配 推荐 " + std::to_string(recommended_mb) + " MB", true, "auto_memory");
    } else {
      memory_check_detail = "手动分配 " + std::to_string(effective_mb) + " MB";
      if (total_mb > 0) {
        memory_check_detail += " 本机内存 " + std::to_string(total_mb) + " MB";
      }
    }
  }
  add_check("memory", "游戏内存", memory_check_status, memory_check_detail);
  if (jvm_args_override_memory(config.jvmArgs)) {
    add_issue("JVM_MEMORY_OVERRIDE", "warning", "config", "JVM 参数覆盖内存设置",
              "高级参数包含 -Xmx -Xms",
              "移除内存参数", true, "strip_memory_args",
              nlohmann::json::array({compact_log_line(config.jvmArgs)}));
    add_check("config", "JVM 参数", "warning", "包含 -Xmx -Xms");
  } else {
    const auto tokens = split_jvm_args(config.jvmArgs);
    add_check("config", "JVM 参数", "ok",
              tokens.empty() ? "未设置" : std::to_string(tokens.size()) + " 项自定义参数");
  }
  const fs::path game_dir = version_game_dir(core, config, version_id);
  std::error_code space_ec;
  const fs::space_info space = fs::space(game_dir, space_ec);
  const long long free_mb = space_ec ? -1 : static_cast<long long>(space.available / (1024ULL * 1024ULL));
  std::string disk_status = "ok";
  std::string disk_detail;
  if (space_ec) {
    disk_status = "warning";
    disk_detail = "无法读取磁盘空间";
  } else if (free_mb < 1024) {
    disk_status = "error";
    disk_detail = "剩余空间仅 " + std::to_string(free_mb) + " MB";
    add_issue("DISK_SPACE_LOW", "error", "environment", "磁盘空间不足",
              "剩余空间仅 " + std::to_string(free_mb) + " MB",
              "清理磁盘后重试", false, "");
  } else if (free_mb < 3072) {
    disk_status = "warning";
    disk_detail = "剩余空间 " + std::to_string(free_mb) + " MB";
    add_issue("DISK_SPACE_TIGHT", "warning", "environment", "磁盘剩余空间偏少",
              "剩余空间 " + std::to_string(free_mb) + " MB",
              "保留至少 3 GB 可用空间", false, "");
  } else {
    disk_detail = "剩余 " + std::to_string(free_mb) + " MB";
  }
  const fs::path probe_dir = acl_dir(core) / "cache";
  fs::create_directories(probe_dir, ec);
  const fs::path probe_path = probe_dir / (".acl-write-probe-" +
                                            std::to_string(std::chrono::duration_cast<std::chrono::milliseconds>(
                                                               std::chrono::steady_clock::now().time_since_epoch())
                                                               .count()));
  bool writable = false;
  {
    std::ofstream probe(probe_path, std::ios::binary | std::ios::trunc);
    writable = probe.is_open();
  }
  fs::remove(probe_path, ec);
  if (!writable) {
    disk_status = "error";
    disk_detail = "游戏目录不可写入";
    add_issue("WRITE_PERMISSION_DENIED", "error", "environment", "游戏目录不可写",
              "无法写入 ACL 数据目录",
              "检查目录权限并关闭占用文件的程序", false, "");
  }
  add_check("disk", "磁盘与权限", disk_status, disk_detail);
  std::vector<std::string> enabled_mod_files;
  std::size_t installed_mod_count = 0;
  AclResult mods_result = acl_mods_scan(core, "{}");
  if (mods_result.code == kOk && mods_result.json != nullptr) {
    const nlohmann::json mods_envelope = nlohmann::json::parse(mods_result.json, nullptr, false);
    std::free(mods_result.json);
    if (!mods_envelope.is_discarded() && mods_envelope.value("ok", false) && mods_envelope.contains("data") &&
        mods_envelope["data"].is_object()) {
      const auto& mods_data = mods_envelope["data"];
      const std::size_t mod_count = mods_data.contains("mods") && mods_data["mods"].is_array() ? mods_data["mods"].size() : 0;
      installed_mod_count = mod_count;
      if (mods_data.contains("mods") && mods_data["mods"].is_array()) {
        for (const auto& mod : mods_data["mods"]) {
          if (mod.is_object() && mod.value("enabled", true)) {
            const std::string file_name = mod.value("file", "");
            if (!file_name.empty()) {
              enabled_mod_files.push_back(file_name);
            }
          }
        }
      }
      const std::size_t conflict_count = mods_data.contains("conflicts") && mods_data["conflicts"].is_array()
                                             ? mods_data["conflicts"].size()
                                             : 0;
      if (conflict_count > 0) {
        nlohmann::json evidence = nlohmann::json::array();
        std::string conflict_detail;
        for (const auto& conflict : mods_data["conflicts"]) {
          const std::string message = conflict.value("message", "");
          if (message.empty()) {
            continue;
          }
          if (!conflict_detail.empty()) {
            conflict_detail += " ";
          }
          conflict_detail += message;
          if (evidence.size() < 6) {
            evidence.push_back(message);
          }
        }
        if (conflict_detail.empty()) {
          conflict_detail = "检测到模组冲突";
        }
        add_issue("MOD_CONFLICT", "warning", "mods", "模组冲突",
                  conflict_detail,
                  "自动停用冲突或重复的模组", true, "repair_mods", evidence);
        add_check("mods", "模组", "warning", std::to_string(mod_count) + " 个模组 其中 " + std::to_string(conflict_count) + " 项冲突");
      } else if (mods_data.value("exists", false)) {
        add_check("mods", "模组", "ok", std::to_string(mod_count) + " 个模组 未发现冲突");
      } else {
        add_check("mods", "模组", "ok", "未安装模组");
      }
    }
  } else {
    if (mods_result.json != nullptr) {
      std::free(mods_result.json);
    }
    add_check("mods", "模组", "ok", "未安装模组");
  }
  std::string log_content;
  std::string log_source;
  const fs::path latest_log = game_dir / "logs" / "latest.log";
  if (fs::exists(latest_log, ec)) {
    log_content = read_file_tail(latest_log, 131072, 900);
    log_source = "latest.log";
  }
  const fs::path launch_log = game_dir / "logs" / "acl-launch.log";
  if (crash_exit_code != 0 && fs::exists(launch_log, ec)) {
    const std::string launch_content = read_file_tail(launch_log, 65536, 600);
    if (!launch_content.empty()) {
      log_content += "\n" + launch_content;
      log_source = log_source.empty() ? "acl-launch.log" : log_source + " / acl-launch.log";
    }
  }
  const fs::path crash_dir = game_dir / "crash-reports";
  if (fs::is_directory(crash_dir, ec)) {
    std::vector<fs::path> crash_files;
    for (const auto& entry : fs::directory_iterator(crash_dir, ec)) {
      if (entry.is_regular_file(ec) && entry.path().extension() == ".txt") {
        crash_files.push_back(entry.path());
      }
    }
    std::sort(crash_files.begin(), crash_files.end(), [](const fs::path& left, const fs::path& right) {
      return path_utf8(left.filename()) > path_utf8(right.filename());
    });
    if (!crash_files.empty()) {
      const std::string crash_content = read_file_tail(crash_files.front(), 131072, 900);
      if (!crash_content.empty()) {
        log_content += "\n" + crash_content;
        log_source = log_source.empty() ? path_utf8(crash_files.front().filename())
                                        : log_source + " / " + path_utf8(crash_files.front().filename());
      }
    }
  }
  if (!log_content.empty() && crash_exit_code != 0) {
    const std::string lower_log = to_lower_ascii(log_content);
    auto add_log_issue = [&](const std::string& code, const std::string& severity, const std::string& category,
                             const std::string& title, const std::string& detail, const std::string& suggestion,
                             bool fixable, const std::string& action, const std::vector<std::string>& needles) {
      if (log_codes.count(code) > 0) {
        return;
      }
      bool matched = false;
      for (const auto& needle : needles) {
        if (lower_log.find(needle) != std::string::npos) {
          matched = true;
          break;
        }
      }
      if (!matched) {
        return;
      }
      log_codes.insert(code);
      const std::string line = matching_log_line(log_content, needles);
      nlohmann::json evidence = nlohmann::json::array();
      if (!line.empty()) {
        evidence.push_back(log_source + ": " + line);
      }
      add_issue(code, severity, category, title, detail, suggestion, fixable, action, evidence);
    };
    add_log_issue("LOG_JAVA_TOO_OLD", "error", "java", "Java 版本与游戏不匹配",
                  "UnsupportedClassVersionError：Java 版本过低。",
                  "安装匹配的 Java", true, "install_java",
                  {"unsupportedclassversionerror", "class file version", "compiled by a more recent version"});
    add_log_issue("LOG_OUT_OF_MEMORY", "error", "memory", "游戏运行时内存不足",
                  "内存溢出或堆参数无效。",
                  "改用自动分配", true, "auto_memory",
                  {"outofmemoryerror", "could not reserve enough space", "invalid maximum heap size", "gc overhead limit exceeded"});
    add_log_issue("LOG_GRAPHICS_DRIVER", "error", "graphics", "显卡驱动或 OpenGL 初始化失败",
                  "图形上下文初始化失败。",
                  "更新显卡驱动或改用独立显卡", false, "",
                  {"glfw error", "pixel format not accelerated", "wgl: failed", "opengl context", "glx: failed",
                   "failed to create window", "unsupported opengl"});
    add_log_issue("LOG_LIBRARY_MISSING", "error", "files", "游戏依赖缺失或不兼容",
                  "依赖类或方法缺失。",
                  "重新校验游戏文件", true, "repair_files",
                  {"nomodclassdeffounderror", "classnotfoundexception", "nosuchmethoderror", "incompatibleclasschangeerror",
                   "unsatisfiedlinkerror"});
    add_log_issue("LOG_MOD_CONFLICT", "error", "mods", "模组加载失败或冲突",
                  "模组加载失败。",
                  "自动停用冲突或日志指向的模组，或手动打开模组目录处理", true, "repair_mods",
                  {"modloadingexception", "duplicate mods", "missing or unsupported mandatory dependencies",
                   "mixinapplyerror", "mixin transformation", "mod resolution"});
    add_log_issue("LOG_NETWORK", "warning", "network", "网络连接异常",
                  "连接超时或域名解析失败。",
                  "检查网络连接", true, "repair_files",
                  {"unknownhostexception", "sockettimeoutexception", "connectexception", "connection timed out",
                   "failed to download"});
    add_log_issue("LOG_PERMISSION", "error", "environment", "文件访问权限不足",
                  "文件访问被拒绝。",
                  "检查游戏目录和 Java 文件权限", false, "",
                  {"accessdeniedexception", "permission denied"});
    add_log_issue("LOG_CORRUPT_JAR", "error", "files", "游戏核心文件或模组文件损坏",
                  "压缩包无法读取，通常来自未完成的下载或损坏的模组文件。",
                  "校验并补全游戏文件，损坏的模组请重新下载", true, "repair_files",
                  {"invalid or corrupt jarfile", "zip end header not found", "error in opening zip file",
                   "zipfileexception", "zip exception"});
    add_log_issue("LOG_ACCESS_VIOLATION", "error", "graphics", "游戏进程发生内存访问冲突",
                  "图形驱动、原生库或模组触发了非法内存访问。",
                  "更新显卡驱动，移除近期安装的模组或关闭光影后重试", false, "",
                  {"exception_access_violation", "hs_err_pid", "sigsegv", "fatal error in native code"});
    add_log_issue("LOG_MOD_DEPENDENCY", "error", "mods", "模组缺少前置或版本不兼容",
                  "模组加载器报告依赖未满足或版本冲突。",
                  "自动停用日志指向的模组，或打开模组目录安装缺失前置", true, "repair_mods",
                  {"missing or unsupported mandatory dependencies", "mod resolution encountered",
                   "requires version", "requires minecraft", "incompatible mod set"});
    add_log_issue("LOG_MIXIN_ERROR", "error", "mods", "模组 Mixin 注入失败",
                  "模组修改游戏代码时失败，常见于模组与当前游戏版本不匹配。",
                  "自动停用日志指向的模组，或打开模组目录更新对应模组", true, "repair_mods",
                  {"mixinapplyerror", "mixin transformation failed", "invalidmixin", "mixin apply failed"});
    add_log_issue("LOG_CONFIG_ERROR", "warning", "config", "模组配置文件解析失败",
                  "配置文件格式错误，模组无法正常读取设置。",
                  "备份后删除对应的配置文件，让模组重新生成", false, "",
                  {"malformedjsonexception", "parsing error loading", "failed to load config",
                   "invalid config", "config parsing"});
    add_log_issue("LOG_SHADER_ERROR", "warning", "graphics", "光影或着色器编译失败",
                  "着色器程序无法编译，可能与显卡驱动或光影包版本有关。",
                  "更换适配当前版本的 Iris 与光影包，或更新显卡驱动", false, "",
                  {"shader compilation failed", "glsl", "shader error", "iris error", "oculus error",
                   "failed to compile shader"});
    const int error_log_count = [&]() {
      int count = 0;
      for (const auto& code : log_codes) {
        if (code == "LOG_NETWORK") {
          continue;
        }
        ++count;
      }
      return count;
    }();
    std::string log_status = "ok";
    std::string log_detail = "未发现异常";
    if (error_log_count > 0) {
      log_status = "error";
      log_detail = std::to_string(error_log_count) + " 类异常";
    } else if (!log_codes.empty()) {
      log_status = "warning";
      log_detail = "网络异常";
    }
    add_check("logs", "最近日志", log_status, log_detail);
  } else if (!log_content.empty()) {
    add_check("logs", "最近日志", "ok", "日志无本次崩溃关联");
  } else {
    add_check("logs", "最近日志", "ok", "暂无运行日志");
  }
  if (crash_exit_code != 0) {
    add_check("process", "进程状态", "error", "退出代码 " + std::to_string(crash_exit_code));
    if (issues.empty()) {
      nlohmann::json evidence = nlohmann::json::array({"退出代码 " + std::to_string(crash_exit_code)});
      const long long exit_code_value = static_cast<long long>(crash_exit_code);
      const bool access_violation = exit_code_value == 3221225477LL || exit_code_value == -1073741819LL;
      const bool missing_dll = exit_code_value == 3221225781LL || exit_code_value == -1073741515LL;
      if (crash_exit_code == 127) {
        add_issue("EXIT_COMMAND_NOT_FOUND", "error", "runtime", "游戏进程未能启动",
                  "Java 无法运行",
                  "检查 Java 路径或重新安装", false, "", evidence);
      } else if (crash_exit_code == 126) {
        add_issue("EXIT_PERMISSION_DENIED", "error", "runtime", "游戏进程未能启动",
                  "Java 或游戏目录没有执行权限",
                  "检查执行权限", false, "", evidence);
      } else if (missing_dll) {
        add_issue("EXIT_SYSTEM_DLL_MISSING", "error", "runtime", "缺少系统运行库",
                  "Windows 缺少系统运行文件",
                  "安装 Microsoft Visual C++ 运行库并检查显卡驱动", false, "", evidence);
      } else if (access_violation) {
        add_issue("EXIT_ACCESS_VIOLATION", "error", "runtime", "游戏进程访问冲突",
                  "游戏进程访问无效内存",
                  "更新显卡驱动或移除不兼容模组", false, "", evidence);
      } else if (crash_exit_code > 128 && crash_exit_code <= 160) {
        add_issue("EXIT_SIGNAL_CRASH", "error", "runtime", "游戏进程异常终止",
                  "进程收到系统终止信号",
                  "检查显卡驱动和模组兼容性", false, "", evidence);
      } else {
        std::string detail_line = log_diagnostic_line(launch_log, true);
        std::string detail_source = "acl-launch.log";
        if (detail_line.empty()) {
          detail_line = log_diagnostic_line(game_dir / "logs" / "latest.log", true);
          detail_source = "latest.log";
        }
        if (detail_line.empty()) {
          add_issue("EXIT_NONZERO", "error", "runtime", "游戏进程异常退出",
                    "日志没有明确原因",
                    "检查 Java 和模组版本", false, "", evidence);
        } else {
          evidence.push_back(detail_source + ": " + detail_line);
          add_issue("EXIT_NONZERO", "error", "runtime", "游戏进程异常退出",
                    "日志显示：" + detail_line,
                    "根据日志指向的组件更新或停用不兼容的模组或加载器，或重新校验游戏文件", false, "", evidence);
        }
      }
    }
  }
  if (installed_mod_count > 0 && !log_content.empty() && crash_exit_code != 0) {
    const std::string lower_log_for_mods = to_lower_ascii(log_content);
    const bool log_has_failure = lower_log_for_mods.find("exception") != std::string::npos ||
                                 lower_log_for_mods.find("error") != std::string::npos ||
                                 lower_log_for_mods.find("caused by") != std::string::npos ||
                                 lower_log_for_mods.find("failed") != std::string::npos;
    if (log_has_failure) {
      std::vector<std::string> suspects;
      for (const auto& file_name : enabled_mod_files) {
        std::string stem = to_lower_ascii(file_name);
        const std::size_t dot = stem.rfind(".jar");
        if (dot != std::string::npos) {
          stem = stem.substr(0, dot);
        }
        std::string token;
        for (const char ch : stem) {
          if (ch == '-' || ch == '_' || ch == '.' || ch == '+' || ch == ' ') {
            break;
          }
          token.push_back(ch);
        }
        if (token.size() < 3) {
          continue;
        }
        if (lower_log_for_mods.find(token) != std::string::npos) {
          suspects.push_back(file_name);
          if (suspects.size() >= 5) {
            break;
          }
        }
      }
      if (!suspects.empty()) {
        std::string joined;
        for (const auto& name : suspects) {
          if (!joined.empty()) joined += "、";
          joined += name;
        }
        std::vector<std::string> needles;
        for (const auto& name : suspects) {
          std::string stem = to_lower_ascii(name);
          const std::size_t dot = stem.rfind(".jar");
          if (dot != std::string::npos) stem = stem.substr(0, dot);
          std::string token;
          for (const char ch : stem) {
            if (ch == '-' || ch == '_' || ch == '.' || ch == '+' || ch == ' ') break;
            token.push_back(ch);
          }
          if (token.size() >= 3) needles.push_back(token);
        }
        const std::string line = matching_log_line(log_content, needles);
        nlohmann::json evidence = nlohmann::json::array();
        if (!line.empty()) evidence.push_back(log_source + ": " + compact_log_line(line));
        add_issue("MOD_LOG_SUSPECTED", "warning", "mods", "日志指向已安装模组",
                  "报错日志中出现了 " + joined + " 相关内容，疑似由该模组触发。",
                  "自动停用 " + joined + " 后重新启动；也可以在手动修复中打开模组目录检查", true, "repair_mods", evidence);
        if (!issues.empty() && issues.back().is_object()) {
          issues.back()["mods"] = suspects;
        }
      }
    }
  }
  if (crash_exit_code != 0 && metadata_ok) {
    const long long exit_code_value = static_cast<long long>(crash_exit_code);
    const bool access_violation = exit_code_value == 3221225477LL || exit_code_value == -1073741819LL;
    if (access_violation && log_codes.count("LOG_ACCESS_VIOLATION") == 0 && log_codes.count("LOG_GRAPHICS_DRIVER") == 0) {
      nlohmann::json evidence = nlohmann::json::array({"退出代码 " + std::to_string(crash_exit_code)});
      add_issue("EXIT_ACCESS_VIOLATION_CORRELATED", "error", "runtime", "游戏进程访问内存失败",
                "退出代码 0xC0000005 与图形驱动或原生库崩溃特征一致。",
                "更新显卡驱动，关闭光影或移除近期安装的模组后重试", false, "", evidence);
    }
  }
  for (const auto& check : checks) {
    reasoning.push_back(check.value("label", "") + "：" + check.value("detail", ""));
  }
  if (issues.empty()) {
    reasoning.push_back("结论：文件、Java、内存、磁盘与日志检查均正常，若仍崩溃需排查显卡驱动或系统环境");
  } else {
    std::string conclusion;
    int listed = 0;
    for (const auto& issue : issues) {
      if (issue.value("severity", "") == "error" || conclusion.empty()) {
        if (!conclusion.empty()) conclusion += "；";
        conclusion += issue.value("title", "");
        if (++listed >= 3) break;
      }
    }
    reasoning.push_back("结论：" + conclusion + "，按建议逐项处理后重新启动");
  }
  int error_count = 0;
  int warning_count = 0;
  int fixable_count = 0;
  for (const auto& issue : issues) {
    const std::string severity = issue.value("severity", "");
    if (severity == "error") {
      ++error_count;
    } else if (severity == "warning") {
      ++warning_count;
    }
    if (issue.value("fixable", false)) {
      ++fixable_count;
    }
  }
  const int issue_count = static_cast<int>(issues.size());
  const bool healthy = issue_count == 0;
  const int score = std::clamp(100 - error_count * 25 - warning_count * 8, 0, 100);
  std::string summary;
  if (healthy) {
    summary = "未发现问题";
  } else {
    summary = std::to_string(issue_count) + " 个问题";
    if (fixable_count > 0) {
      summary += " " + std::to_string(fixable_count) + " 个可修复";
    } else {
      summary += " 需手动处理";
    }
  }
  return {
      {"id", version_id},
      {"versionId", version_id},
      {"healthy", healthy},
      {"status", healthy ? "ok" : (error_count > 0 ? "error" : "warning")},
      {"score", score},
      {"summary", summary},
      {"issueCount", issue_count},
      {"errorCount", error_count},
      {"warningCount", warning_count},
      {"fixableCount", fixable_count},
      {"requiredJavaMajor", required_major},
      {"effectiveMemoryMb", effective_mb},
      {"memoryAuto", memory_auto},
      {"memoryTotalMb", total_mb},
      {"memoryRecommendedMb", recommended_mb},
      {"checks", checks},
      {"issues", issues},
      {"reasoning", reasoning},
      {"versionDir", path_utf8(version_dir)},
      {"modsDir", path_utf8(game_dir / "mods")},
      {"logDir", path_utf8(game_dir / "logs")},
  };
}

nlohmann::json world_backups_json_for(const fs::path& backups_dir) {
  nlohmann::json backups = nlohmann::json::array();
  std::error_code ec;
  if (!fs::is_directory(backups_dir, ec)) {
    return backups;
  }
  std::vector<fs::path> files;
  for (const auto& entry : fs::directory_iterator(backups_dir, ec)) {
    if (entry.is_regular_file(ec) && entry.path().extension() == ".tar" &&
        path_utf8(entry.path().filename()).rfind("backup-", 0) == 0) {
      files.push_back(entry.path());
    }
  }
  std::sort(files.begin(), files.end(), [](const fs::path& left, const fs::path& right) {
    return path_utf8(left.filename()) > path_utf8(right.filename());
  });
  for (const auto& file : files) {
    const auto timestamp = fs::last_write_time(file, ec);
    const long long created = ec ? 0
                                 : std::chrono::duration_cast<std::chrono::seconds>(timestamp.time_since_epoch()).count();
    ec.clear();
    backups.push_back({
        {"name", path_utf8(file.filename())},
        {"bytes", static_cast<std::uint64_t>(fs::file_size(file, ec))},
        {"createdAt", created},
    });
  }
  return backups;
}

bool valid_world_name(const std::string& world) {
  if (world.empty() || world.size() > 80 || world == "." || world == ".." || world[0] == '.') {
    return false;
  }
  for (const unsigned char ch : world) {
    if (ch == '/' || ch == '\\' || ch < 32 || ch == ':' || ch == '*' || ch == '?' || ch == '"' || ch == '<' ||
        ch == '>' || ch == '|') {
      return false;
    }
  }
  return true;
}

bool create_world_backup_archive(const fs::path& saves_dir, const std::string& world, const fs::path& backups_dir,
                                 nlohmann::json& backup, std::string& error_message, int retention = 5) {
  backup = nullptr;
  std::error_code ec;
  const fs::path world_dir = saves_dir / path_from_utf8(world);
  if (!fs::is_directory(world_dir, ec)) {
    error_message = "存档不存在";
    return false;
  }
  if (retention <= 0) {
    auto existing = world_backups_json_for(backups_dir);
    for (const auto& item : existing) {
      const std::string backup_name = item.value("name", "");
      if (!backup_name.empty()) {
        fs::remove(backups_dir / path_from_utf8(backup_name), ec);
      }
    }
    backup = nullptr;
    return true;
  }
  std::vector<std::pair<std::string, fs::path>> entries;
  for (const auto& entry : fs::recursive_directory_iterator(world_dir, ec)) {
    if (ec) {
      break;
    }
    if (entry.is_regular_file(ec)) {
      entries.emplace_back(world + "/" + path_generic_utf8(fs::relative(entry.path(), world_dir, ec)), entry.path());
    }
  }
  std::sort(entries.begin(), entries.end(), [](const auto& left, const auto& right) { return left.first < right.first; });
  fs::create_directories(backups_dir, ec);
  if (ec) {
    error_message = "无法创建存档备份目录";
    return false;
  }
  std::string name;
  for (int attempt = 0; attempt < 100; ++attempt) {
    std::ostringstream stream;
    stream << "backup-" << epoch_seconds_now() << "-" << std::setw(3) << std::setfill('0') << attempt << ".tar";
    name = stream.str();
    if (!fs::exists(backups_dir / name, ec)) {
      break;
    }
  }
  const fs::path archive_path = backups_dir / name;
  std::ofstream archive(archive_path, std::ios::binary | std::ios::trunc);
  if (!archive) {
    error_message = "无法写入存档备份";
    return false;
  }
  std::uint64_t total_bytes = 0;
  for (const auto& item : entries) {
    if (!write_tar_file(archive, item.second, item.first, total_bytes, error_message)) {
      archive.close();
      fs::remove(archive_path, ec);
      return false;
    }
  }
  std::array<char, 1024> trailer{};
  archive.write(trailer.data(), static_cast<std::streamsize>(trailer.size()));
  archive.close();
  if (!archive) {
    fs::remove(archive_path, ec);
    error_message = "保存存档备份失败";
    return false;
  }
  auto backups = world_backups_json_for(backups_dir);
  const std::size_t keep = static_cast<std::size_t>(std::clamp(retention, 1, 20));
  for (std::size_t index = keep; index < backups.size(); ++index) {
    fs::remove(backups_dir / path_from_utf8(backups[index].value("name", "")), ec);
  }
  backup = {{"name", name}, {"files", static_cast<int>(entries.size())}, {"bytes", total_bytes}};
  return true;
}

bool restore_world_backup_archive(const fs::path& saves_dir, const std::string& world, const fs::path& archive_path,
                                  std::string& error_message) {
  std::error_code ec;
  if (!fs::is_regular_file(archive_path, ec)) {
    error_message = "备份文件不存在";
    return false;
  }
  const fs::path temp_root =
      saves_dir / (".acl-restore-" + std::to_string(epoch_seconds_now()) + "-" + std::to_string(std::rand() % 100000));
  fs::create_directories(temp_root, ec);
  if (ec) {
    error_message = "无法创建恢复临时目录";
    return false;
  }
  std::ifstream archive(archive_path, std::ios::binary);
  if (!archive) {
    fs::remove_all(temp_root, ec);
    error_message = "无法读取备份文件";
    return false;
  }
  bool saw_file = false;
  while (true) {
    std::array<char, 512> header{};
    archive.read(header.data(), static_cast<std::streamsize>(header.size()));
    if (archive.gcount() == 0) {
      break;
    }
    if (archive.gcount() != static_cast<std::streamsize>(header.size())) {
      fs::remove_all(temp_root, ec);
      error_message = "备份文件头不完整";
      return false;
    }
    bool empty = true;
    for (const char ch : header) {
      if (ch != 0) {
        empty = false;
        break;
      }
    }
    if (empty) {
      break;
    }
    std::string entry_name(header.data(), strnlen(header.data(), 100));
    std::uint64_t size = 0;
    for (std::size_t index = 124; index < 136; ++index) {
      const char ch = header[index];
      if (ch < '0' || ch > '7') {
        break;
      }
      size = size * 8 + static_cast<std::uint64_t>(ch - '0');
    }
    if (!safe_relative_path(entry_name) || entry_name.rfind(world + "/", 0) != 0 || size > (1ULL << 32)) {
      fs::remove_all(temp_root, ec);
      error_message = "备份文件名不安全";
      return false;
    }
    const fs::path target = temp_root / path_from_utf8(entry_name);
    fs::create_directories(target.parent_path(), ec);
    std::ofstream output(target, std::ios::binary | std::ios::trunc);
    if (!output) {
      fs::remove_all(temp_root, ec);
      error_message = "无法写入恢复文件";
      return false;
    }
    std::array<char, 4096> buffer{};
    std::uint64_t remaining = size;
    while (remaining > 0) {
      const std::size_t chunk = static_cast<std::size_t>(std::min<std::uint64_t>(remaining, buffer.size()));
      archive.read(buffer.data(), static_cast<std::streamsize>(chunk));
      if (archive.gcount() != static_cast<std::streamsize>(chunk)) {
        fs::remove_all(temp_root, ec);
        error_message = "备份文件内容不完整";
        return false;
      }
      output.write(buffer.data(), static_cast<std::streamsize>(chunk));
      remaining -= chunk;
    }
    output.close();
    if (!output) {
      fs::remove_all(temp_root, ec);
      error_message = "写入恢复文件失败";
      return false;
    }
    const std::size_t padding = static_cast<std::size_t>((512 - (size % 512)) % 512);
    if (padding > 0) {
      archive.ignore(static_cast<std::streamsize>(padding));
    }
    saw_file = true;
  }
  const fs::path extracted_world = temp_root / path_from_utf8(world);
  if (!saw_file || !fs::is_directory(extracted_world, ec)) {
    fs::remove_all(temp_root, ec);
    error_message = "备份中没有可恢复的存档";
    return false;
  }
  fs::path previous = saves_dir / (".acl-previous-" + std::to_string(epoch_seconds_now()));
  const fs::path current_world = saves_dir / path_from_utf8(world);
  bool moved_previous = false;
  if (fs::exists(current_world, ec)) {
    fs::remove_all(previous, ec);
    ec.clear();
    fs::rename(current_world, previous, ec);
    if (ec) {
      fs::remove_all(temp_root, ec);
      error_message = "无法替换当前存档";
      return false;
    }
    moved_previous = true;
  }
  ec.clear();
  fs::rename(extracted_world, current_world, ec);
  if (ec) {
    if (moved_previous) {
      std::error_code restore_ec;
      fs::rename(previous, current_world, restore_ec);
    }
    fs::remove_all(temp_root, ec);
    error_message = "无法恢复存档文件";
    return false;
  }
  if (moved_previous) {
    fs::remove_all(previous, ec);
  }
  fs::remove_all(temp_root, ec);
  return true;
}

std::string normalize_mod_stem(const std::string& filename) {
  std::string stem = to_lower_ascii(filename);
  for (const char* suffix : {".disabled", ".jar"}) {
    const std::size_t len = std::strlen(suffix);
    if (stem.size() >= len && stem.compare(stem.size() - len, len, suffix) == 0) {
      stem.erase(stem.size() - len);
    }
  }
  std::string current;
  std::vector<std::string> tokens;
  for (const char ch : stem) {
    if (ch == '-' || ch == '_' || ch == '+' || ch == ' ' || ch == '.') {
      if (!current.empty()) {
        tokens.push_back(current);
        current.clear();
      }
    } else {
      current.push_back(ch);
    }
  }
  if (!current.empty()) {
    tokens.push_back(current);
  }
  std::vector<std::string> kept;
  for (const auto& token : tokens) {
    if (token == "fabric" || token == "forge" || token == "neoforge" || token == "quilt" || token == "universal" ||
        token == "mc" || token == "v") {
      continue;
    }
    if (token.rfind("mc", 0) == 0 && token.size() > 2 && token[2] >= '0' && token[2] <= '9') {
      continue;
    }
    bool numeric = !token.empty() && ((token[0] >= '0' && token[0] <= '9') ||
                                      (token[0] == 'v' && token.size() > 1 && token[1] >= '0' && token[1] <= '9'));
    if (numeric) {
      continue;
    }
    kept.push_back(token);
  }
  std::string key;
  for (const auto& token : kept) {
    if (!key.empty()) {
      key += "-";
    }
    key += token;
  }
  return key.empty() ? stem : key;
}


bool valid_minecraft_username(const std::string& value) {
  std::size_t characters = 0;
  for (std::size_t index = 0; index < value.size();) {
    const unsigned char lead = static_cast<unsigned char>(value[index]);
    if (lead < 0x80) {
      if (!((lead >= 'a' && lead <= 'z') || (lead >= 'A' && lead <= 'Z') || (lead >= '0' && lead <= '9') || lead == '_')) {
        return false;
      }
      ++index;
    } else {
      unsigned int codepoint = 0;
      std::size_t extra = 0;
      if ((lead & 0xE0) == 0xC0) {
        codepoint = lead & 0x1F;
        extra = 1;
      } else if ((lead & 0xF0) == 0xE0) {
        codepoint = lead & 0x0F;
        extra = 2;
      } else if ((lead & 0xF8) == 0xF0) {
        codepoint = lead & 0x07;
        extra = 3;
      } else {
        return false;
      }
      if (index + extra >= value.size()) {
        return false;
      }
      for (std::size_t offset = 1; offset <= extra; ++offset) {
        const unsigned char continuation = static_cast<unsigned char>(value[index + offset]);
        if ((continuation & 0xC0) != 0x80) {
          return false;
        }
        codepoint = (codepoint << 6) | (continuation & 0x3F);
      }
      const bool chinese = (codepoint >= 0x4E00 && codepoint <= 0x9FFF) || (codepoint >= 0x3400 && codepoint <= 0x4DBF);
      if (!chinese) {
        return false;
      }
      index += extra + 1;
    }
    ++characters;
  }
  return characters >= 3 && characters <= 16;
}

}

std::string modrinth_api_base() {
  const char* override_base = std::getenv("ACL_MODRINTH_API_BASE");
  if (override_base != nullptr && override_base[0] != '\0') {
    std::string base = override_base;
    while (!base.empty() && base.back() == '/') {
      base.pop_back();
    }
    return base;
  }
  return "https://api.modrinth.com/v2";
}

bool valid_resource_kind(const std::string& kind) {
  return kind == "mod" || kind == "shader" || kind == "resourcepack" || kind == "modpack";
}

std::string resource_directory_name(const std::string& kind) {
  if (kind == "mod") return "mods";
  if (kind == "shader") return "shaderpacks";
  if (kind == "resourcepack") return "resourcepacks";
  return "modpacks";
}

bool valid_modrinth_identifier(const std::string& value) {
  if (value.empty() || value.size() > 80) return false;
  for (const char ch : value) {
    const bool ok = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') ||
                    ch == '_' || ch == '-';
    if (!ok) return false;
  }
  return true;
}

bool valid_resource_token(const std::string& value, std::size_t max_length) {
  if (value.empty() || value.size() > max_length) return false;
  for (const char ch : value) {
    const bool ok = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') ||
                    ch == '_' || ch == '-' || ch == '.' || ch == '+';
    if (!ok) return false;
  }
  return true;
}

bool valid_resource_file_name(const std::string& name) {
  if (name.empty() || name.size() > 200 || name == "." || name == "..") return false;
  for (const char ch : name) {
    if (ch == '/' || ch == '\\' || ch == ':' || static_cast<unsigned char>(ch) < 0x20) return false;
  }
  return true;
}

std::string json_string_or_empty(const nlohmann::json& object, const char* key) {
  if (!object.is_object() || !object.contains(key) || !object[key].is_string()) return "";
  return object[key].get<std::string>();
}

std::uint64_t json_u64_or_zero(const nlohmann::json& object, const char* key) {
  if (!object.is_object() || !object.contains(key)) return 0;
  const auto& value = object[key];
  if (value.is_number_unsigned()) return value.get<std::uint64_t>();
  if (value.is_number_integer() && value.get<long long>() > 0) return static_cast<std::uint64_t>(value.get<long long>());
  return 0;
}

nlohmann::json json_string_array_or_empty(const nlohmann::json& object, const char* key) {
  nlohmann::json output = nlohmann::json::array();
  if (!object.is_object() || !object.contains(key) || !object[key].is_array()) return output;
  for (const auto& item : object[key]) {
    if (item.is_string()) output.push_back(item.get<std::string>());
  }
  return output;
}

bool modrinth_get(const std::string& path, nlohmann::json& parsed, std::string& error_message,
                  int connect_timeout_seconds = 10, int max_time_seconds = 45) {
  HttpResponse response;
  if (!http_send("GET", modrinth_api_base() + path, "", {"Accept: application/json",
                                                         "User-Agent: CRS-Studio/AllCraftLauncher/" ACL_CORE_VERSION},
                 response, error_message, connect_timeout_seconds, max_time_seconds)) {
    return false;
  }
  if (response.status != 200) {
    error_message = "资源站返回错误状态 " + std::to_string(response.status);
    return false;
  }
  parsed = nlohmann::json::parse(response.body, nullptr, false);
  if (parsed.is_discarded()) {
    error_message = "资源站返回了无效数据";
    return false;
  }
  return true;
}

nlohmann::json pick_primary_file(const nlohmann::json& files) {
  if (!files.is_array() || files.empty()) return nullptr;
  for (const auto& file : files) {
    if (file.is_object() && file.value("primary", false)) return file;
  }
  return files.front();
}

fs::path resource_metadata_path(const AclCore* core) {
  return acl_dir(core) / "resources.json";
}

nlohmann::json load_resource_metadata(const AclCore* core) {
  nlohmann::json metadata = {{"items", nlohmann::json::array()}};
  std::error_code ec;
  const fs::path path = resource_metadata_path(core);
  if (!fs::exists(path, ec)) return metadata;
  std::ifstream input(path, std::ios::binary);
  nlohmann::json parsed = nlohmann::json::parse(input, nullptr, false);
  if (parsed.is_object() && parsed.contains("items") && parsed["items"].is_array()) {
    metadata = parsed;
  }
  return metadata;
}

bool save_resource_metadata(const AclCore* core, const nlohmann::json& metadata, std::string& error_message) {
  std::error_code ec;
  fs::create_directories(acl_dir(core), ec);
  if (ec) {
    error_message = "无法写入资源记录";
    return false;
  }
  const fs::path target = resource_metadata_path(core);
  const fs::path temp = path_utf8(target) + ".tmp";
  {
    std::ofstream output(temp, std::ios::binary | std::ios::trunc);
    if (!output) {
      error_message = "无法写入资源记录";
      return false;
    }
    output << metadata.dump(2);
    if (!output.good()) {
      error_message = "无法写入资源记录";
      return false;
    }
  }
  fs::remove(target, ec);
  ec.clear();
  fs::rename(temp, target, ec);
  if (ec) {
    error_message = "无法保存资源记录";
    return false;
  }
  return true;
}

extern "C" {

uint32_t acl_abi_version(void) {
  return 1;
}

AclCore* acl_core_create(const char* options_json) {
  if (options_json == nullptr || options_json[0] == '\0') {
    return nullptr;
  }
  nlohmann::json options = nlohmann::json::parse(options_json, nullptr, false);
  if (options.is_discarded() || !options.is_object()) {
    return nullptr;
  }
  std::string root = default_root();
  for (auto it = options.begin(); it != options.end(); ++it) {
    if (it.key() != "root") {
      return nullptr;
    }
    if (!it.value().is_string()) {
      return nullptr;
    }
    const std::string candidate = trim_ascii(it.value().get<std::string>());
    if (candidate.empty()) {
      return nullptr;
    }
    root = candidate;
  }
  try {
    auto* core = new AclCore();
    core->root = root;
    std::ifstream config_input(acl_dir(core) / "config.json", std::ios::binary);
    if (config_input.is_open()) {
      nlohmann::json parsed = nlohmann::json::parse(config_input, nullptr, false);
      if (!parsed.is_discarded() && parsed.is_object()) {
        apply_path_overrides(core, config_from_json(parsed));
      }
    }
    return core;
  } catch (...) {
    return nullptr;
  }
}

void acl_core_destroy(AclCore* core) {
  delete core;
}

void acl_core_set_event_sink(AclCore* core, AclEventSink sink, void* user_data) {
  if (core == nullptr) {
    return;
  }
  std::lock_guard<std::mutex> lock(core->mutex);
  core->sink = sink;
  core->sink_user_data = user_data;
}

AclResult acl_system_ping(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error)) {
    return error;
  }
  if (!reject_unknown_keys(request, {"message"}, error)) {
    return error;
  }
  std::string message;
  if (request.contains("message")) {
    if (!request["message"].is_string()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "message must be a string");
    }
    message = request["message"].get<std::string>();
    if (message.size() > 256) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "message must be at most 256 characters");
    }
  }
  emit_event(core, "system.pong", {{"echo", message}});
  return success({
      {"reply", "pong"},
      {"echo", message},
      {"abiVersion", 1},
  });
}

nlohmann::json system_info_json(const AclCore* core, const acl::PlatformInfo& platform) {
  const SystemMemoryInfo memory = read_system_memory();
  return {
      {"name", "All craft launcher"},
      {"core", "acl_core"},
      {"version", ACL_CORE_VERSION},
      {"abiVersion", 1},
      {"platform", platform.platform},
      {"arch", platform.arch},
      {"root", core->root},
      {"memoryTotalMb", memory.totalMb},
      {"memoryAvailableMb", memory.availableMb},
      {"memoryRecommendedMb", recommended_memory_mb_for(memory)},
  };
}

AclResult acl_system_info(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error)) {
    return error;
  }
  if (!reject_unknown_keys(request, {}, error)) {
    return error;
  }
  return success(system_info_json(core, acl::current_platform()));
}

void merge_move_directory_contents(const fs::path& source, const fs::path& destination) {
  std::error_code ec;
  fs::create_directories(destination, ec);
  if (ec) {
    return;
  }
  std::vector<fs::path> entries;
  for (const auto& entry : fs::directory_iterator(source, ec)) {
    if (ec) {
      break;
    }
    entries.push_back(entry.path());
  }
  for (const auto& entry : entries) {
    const fs::path target = destination / entry.filename();
    std::error_code exists_ec;
    if (!fs::exists(target, exists_ec)) {
      std::error_code move_ec;
      fs::rename(entry, target, move_ec);
      if (move_ec) {
        move_ec.clear();
        fs::copy(entry, target, fs::copy_options::recursive | fs::copy_options::overwrite_existing, move_ec);
        if (!move_ec) {
          std::error_code remove_ec;
          fs::remove_all(entry, remove_ec);
        }
      }
    } else if (fs::is_directory(entry, exists_ec) && fs::is_directory(target, exists_ec)) {
      merge_move_directory_contents(entry, target);
    }
  }
  std::error_code remove_ec;
  fs::remove(source, remove_ec);
}

void migrate_legacy_java_versions(const AclCore* core, AppConfig& config) {
  const fs::path versions_dir = java_dir(core) / "versions";
  std::error_code ec;
  if (!fs::is_directory(versions_dir, ec)) {
    return;
  }
  std::vector<std::string> folders;
  for (const auto& entry : fs::directory_iterator(versions_dir, ec)) {
    if (ec) {
      break;
    }
    if (entry.is_directory(ec)) {
      folders.push_back(path_utf8(entry.path().filename()));
    }
  }
  bool config_changed = false;
  for (const auto& id : folders) {
    const fs::path folder = versions_dir / path_from_utf8(id);
    const fs::path metadata_path = folder / (id + ".json");
    if (!fs::is_regular_file(metadata_path, ec)) {
      continue;
    }
    nlohmann::json metadata;
    {
      std::ifstream input(metadata_path, std::ios::binary);
      metadata = nlohmann::json::parse(input, nullptr, false);
    }
    if (metadata.is_discarded() || !metadata.is_object()) {
      continue;
    }
    std::string loader;
    if (metadata.contains("aclLoader") && metadata["aclLoader"].is_string()) {
      loader = lowercase_ascii(metadata["aclLoader"].get<std::string>());
    } else {
      loader = infer_loader_from_metadata(id, metadata);
    }
    if (loader != "fabric" && loader != "quilt" && loader != "forge" && loader != "neoforge") {
      continue;
    }
    std::string loader_version;
    if (metadata.contains("aclLoaderVersion") && metadata["aclLoaderVersion"].is_string()) {
      loader_version = metadata["aclLoaderVersion"].get<std::string>();
    }
    if (loader_version.empty()) {
      continue;
    }
    const std::string base = infer_base_version(core, id, metadata);
    const std::string target = pcl_loader_version_id(base, loader, loader_version);
    if (target.empty() || target == id || !valid_version_directory_name(target)) {
      continue;
    }
    const fs::path target_dir = versions_dir / path_from_utf8(target);
    const bool target_exists = fs::exists(target_dir, ec);
    if (config.selectedJavaVersion == id) {
      if (!target_exists) {
        std::error_code rename_ec;
        fs::rename(folder, target_dir, rename_ec);
        if (rename_ec) {
          continue;
        }
        std::error_code file_ec;
        const fs::path old_json = target_dir / (id + ".json");
        const fs::path new_json = target_dir / (target + ".json");
        if (fs::exists(old_json, file_ec) && !fs::exists(new_json, file_ec)) {
          fs::rename(old_json, new_json, file_ec);
        }
        file_ec.clear();
        const fs::path old_jar = target_dir / (id + ".jar");
        const fs::path new_jar = target_dir / (target + ".jar");
        if (fs::exists(old_jar, file_ec) && !fs::exists(new_jar, file_ec)) {
          fs::rename(old_jar, new_jar, file_ec);
        }
        metadata["id"] = target;
        if (metadata.contains("inheritsFrom") && metadata["inheritsFrom"].is_string() &&
            metadata["inheritsFrom"].get<std::string>() == id) {
          metadata["inheritsFrom"] = base;
        }
        std::ofstream output(new_json, std::ios::binary | std::ios::trunc);
        if (output) {
          output << metadata.dump(2) << '\n';
        }
      }
      config.selectedJavaVersion = target;
      config_changed = true;
      continue;
    }
    if (target_exists) {
      continue;
    }
    std::error_code rename_ec;
    fs::rename(folder, target_dir, rename_ec);
    if (rename_ec) {
      continue;
    }
    std::error_code file_ec;
    const fs::path old_json = target_dir / (id + ".json");
    const fs::path new_json = target_dir / (target + ".json");
    if (fs::exists(old_json, file_ec) && !fs::exists(new_json, file_ec)) {
      fs::rename(old_json, new_json, file_ec);
    }
    file_ec.clear();
    const fs::path old_jar = target_dir / (id + ".jar");
    const fs::path new_jar = target_dir / (target + ".jar");
    if (fs::exists(old_jar, file_ec) && !fs::exists(new_jar, file_ec)) {
      fs::rename(old_jar, new_jar, file_ec);
    }
    metadata["id"] = target;
    if (metadata.contains("inheritsFrom") && metadata["inheritsFrom"].is_string() &&
        metadata["inheritsFrom"].get<std::string>() == id) {
      metadata["inheritsFrom"] = base;
    }
    std::ofstream output(new_json, std::ios::binary | std::ios::trunc);
    if (output) {
      output << metadata.dump(2) << '\n';
    }
  }
  if (config_changed) {
    std::string save_error;
    save_config(core, config, save_error);
  }
}

void migrate_legacy_root_game_data(const AclCore* core, const AppConfig& config) {
  const std::string selected = config.selectedJavaVersion;
  if (!valid_version_directory_name(selected)) {
    return;
  }
  if (!version_should_isolate(core, config, selected)) {
    return;
  }
  const fs::path target = java_dir(core) / "versions" / path_from_utf8(selected);
  std::error_code ec;
  if (!fs::is_directory(target, ec)) {
    return;
  }
  for (const char* name : {"mods", "saves", "resourcepacks", "shaderpacks", "config", "logs"}) {
    const fs::path root_dir = java_dir(core) / name;
    if (!fs::is_directory(root_dir, ec)) {
      continue;
    }
    const fs::path target_dir = target / name;
    bool root_empty = fs::is_empty(root_dir, ec);
    if (ec) {
      continue;
    }
    if (root_empty) {
      std::error_code remove_ec;
      fs::remove(root_dir, remove_ec);
      continue;
    }
    if (!fs::exists(target_dir, ec)) {
      std::error_code rename_ec;
      fs::rename(root_dir, target_dir, rename_ec);
      if (!rename_ec) {
        continue;
      }
      merge_move_directory_contents(root_dir, target_dir);
      continue;
    }
    bool target_empty = fs::is_empty(target_dir, ec);
    if (!ec && target_empty) {
      std::error_code remove_ec;
      fs::remove(target_dir, remove_ec);
      remove_ec.clear();
      std::error_code rename_ec;
      fs::rename(root_dir, target_dir, rename_ec);
      if (!rename_ec) {
        continue;
      }
    }
    merge_move_directory_contents(root_dir, target_dir);
  }
  const fs::path root_options = java_dir(core) / "options.txt";
  const fs::path target_options = target / "options.txt";
  if (fs::is_regular_file(root_options, ec) && !fs::exists(target_options, ec)) {
    std::error_code rename_ec;
    fs::rename(root_options, target_options, rename_ec);
  }
}

AclResult acl_bootstrap(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error)) {
    return error;
  }
  if (!reject_unknown_keys(request, {}, error)) {
    return error;
  }
  AppConfig config;
  if (!load_config(core, config, error)) {
    return error;
  }
  migrate_legacy_java_versions(core, config);
  migrate_legacy_root_game_data(core, config);
  nlohmann::json dirs;
  std::string error_message;
  if (!ensure_directories(core, dirs, error_message)) {
    return failure(kDirCreateFailed, "DIR_CREATE_FAILED", error_message);
  }
  const acl::PlatformInfo platform = acl::current_platform();
  const SystemMemoryInfo memory = read_system_memory();
  return success({
      {"config", config_to_json(config)},
      {"dirs", dirs},
      {"root", core->root},
      {"platform", platform.platform},
      {"arch", platform.arch},
      {"core", "acl_core"},
      {"version", ACL_CORE_VERSION},
      {"abiVersion", 1},
      {"memoryTotalMb", memory.totalMb},
      {"memoryAvailableMb", memory.availableMb},
      {"memoryRecommendedMb", recommended_memory_mb_for(memory)},
  });
}

AclResult acl_dirs_ensure(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error)) {
    return error;
  }
  if (!reject_unknown_keys(request, {}, error)) {
    return error;
  }
  nlohmann::json dirs;
  std::string error_message;
  if (!ensure_directories(core, dirs, error_message)) {
    return failure(kDirCreateFailed, "DIR_CREATE_FAILED", error_message);
  }
  return success({
      {"root", core->root},
      {"dirs", dirs},
  });
}

AclResult acl_config_get(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error)) {
    return error;
  }
  if (!reject_unknown_keys(request, {}, error)) {
    return error;
  }
  AppConfig config;
  if (!load_config(core, config, error)) {
    return error;
  }
  return success({{"config", config_to_json(config)}});
}

bool valid_oauth_client_id(const std::string& value) {
  if (value.size() > 128) {
    return false;
  }
  for (const unsigned char ch : value) {
    const bool allowed = (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '.' ||
                         ch == '_' || ch == '-';
    if (!allowed) {
      return false;
    }
  }
  return true;
}

bool ensure_compat_channel(AclCore* core, std::string& error_message);

AclResult acl_config_update(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error)) {
    return error;
  }
  if (!reject_unknown_keys(request,
                           {"edition", "startupEdition", "lastEdition", "offlineUsername", "memoryMb", "memoryAuto", "javaPath", "jvmArgs", "showSnapshots", "minimizeOnLaunch", "minimizeOnClose",
                            "windowMode", "windowWidth", "windowHeight", "verifyBeforeLaunch", "showAprilFools",
                            "showLegacyVersions", "autoSelectAfterInstall", "downloadConcurrency", "downloadSource", "animationsEnabled",
                            "transparencyEnabled", "updateChannel", "autoCheckUpdates", "backupRetention",
                            "offlineLaunchCount", "offlineLaunchPromptMuted", "oauthClientId",
                            "theme", "backgroundImage", "iconTheme", "gameArgs", "autoDownloadJava", "gameLanguage", "versionIsolation", "versionIsolationMode", "processPriority", "downloadSpeedLimitKbps", "javaDir", "bedrockDir", "runtimeDir",
                            "disableJavaLaunchWrapper", "disableLwjglUnsafeAgent", "useHighPerformanceGpu"},
                           error)) {
    return error;
  }
  AppConfig config;
  if (!load_config(core, config, error)) {
    return error;
  }
  const AppConfig original_config = config;
  if (request.contains("edition")) {
    if (!request["edition"].is_string() || !valid_edition(request["edition"].get<std::string>())) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "edition must be java or bedrock");
    }
    config.edition = request["edition"].get<std::string>();
  }
  if (request.contains("startupEdition")) {
    if (!request["startupEdition"].is_string()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "startupEdition must be a string");
    }
    const std::string startup_edition = request["startupEdition"].get<std::string>();
    if (startup_edition != "last" && !valid_edition(startup_edition)) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "startupEdition must be last, java or bedrock");
    }
    config.startupEdition = startup_edition;
  }
  if (request.contains("lastEdition")) {
    if (!request["lastEdition"].is_string() || !valid_edition(request["lastEdition"].get<std::string>())) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "lastEdition must be java or bedrock");
    }
    config.lastEdition = request["lastEdition"].get<std::string>();
  }
  if (request.contains("offlineUsername")) {
    if (!request["offlineUsername"].is_string()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "offlineUsername must be a string");
    }
    const std::string offline_name = request["offlineUsername"].get<std::string>();
    if (!valid_minecraft_username(offline_name)) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "离线用户名需为 3 至 16 位中文、字母、数字或下划线");
    }
    config.offlineUsername = offline_name;
  }
  if (request.contains("memoryMb")) {
    if (!request["memoryMb"].is_number_integer()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "memoryMb must be an integer");
    }
    const long long memory = request["memoryMb"].get<long long>();
    if (memory < 512 || memory > 65536) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "memoryMb must be between 512 and 65536");
    }
    config.memoryMb = static_cast<int>(memory);
  }
  if (request.contains("memoryAuto")) {
    if (!request["memoryAuto"].is_boolean()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "memoryAuto must be a boolean");
    }
    config.memoryAuto = request["memoryAuto"].get<bool>();
  }
  if (request.contains("javaPath")) {
    if (!request["javaPath"].is_string()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "javaPath must be a string");
    }
    const std::string path = request["javaPath"].get<std::string>();
    if (path.size() > 1024 || path.find('\0') != std::string::npos) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "javaPath is too long");
    }
    config.javaPath = path;
  }
  if (request.contains("jvmArgs")) {
    if (!request["jvmArgs"].is_string()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "jvmArgs must be a string");
    }
    const std::string jvm_args = request["jvmArgs"].get<std::string>();
    if (!valid_jvm_args(jvm_args)) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT",
                     "jvmArgs must be at most 512 printable characters with balanced quotes");
    }
    config.jvmArgs = jvm_args;
  }
  if (request.contains("gameArgs")) {
    if (!request["gameArgs"].is_string()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "gameArgs must be a string");
    }
    const std::string game_args = request["gameArgs"].get<std::string>();
    if (!valid_jvm_args(game_args)) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT",
                     "gameArgs must be at most 512 printable characters with balanced quotes");
    }
    config.gameArgs = game_args;
  }
  if (request.contains("autoDownloadJava")) {
    if (!request["autoDownloadJava"].is_boolean()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "autoDownloadJava must be a boolean");
    }
    config.autoDownloadJava = request["autoDownloadJava"].get<bool>();
  }
  if (request.contains("gameLanguage")) {
    if (!request["gameLanguage"].is_string() ||
        !valid_config_token(request["gameLanguage"].get<std::string>(), {"zh_cn", "zh_tw", "en_us"})) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "gameLanguage must be zh_cn, zh_tw or en_us");
    }
    config.gameLanguage = request["gameLanguage"].get<std::string>();
  }
  if (request.contains("disableJavaLaunchWrapper")) {
    if (!request["disableJavaLaunchWrapper"].is_boolean()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "disableJavaLaunchWrapper must be a boolean");
    }
    config.disableJavaLaunchWrapper = request["disableJavaLaunchWrapper"].get<bool>();
  }
  if (request.contains("disableLwjglUnsafeAgent")) {
    if (!request["disableLwjglUnsafeAgent"].is_boolean()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "disableLwjglUnsafeAgent must be a boolean");
    }
    config.disableLwjglUnsafeAgent = request["disableLwjglUnsafeAgent"].get<bool>();
  }
  if (request.contains("useHighPerformanceGpu")) {
    if (!request["useHighPerformanceGpu"].is_boolean()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "useHighPerformanceGpu must be a boolean");
    }
    config.useHighPerformanceGpu = request["useHighPerformanceGpu"].get<bool>();
  }
  if (request.contains("versionIsolation")) {
    if (!request["versionIsolation"].is_boolean()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "versionIsolation must be a boolean");
    }
    config.versionIsolation = request["versionIsolation"].get<bool>();
    config.versionIsolationMode = config.versionIsolation ? "all" : "off";
  }
  if (request.contains("versionIsolationMode")) {
    if (!request["versionIsolationMode"].is_string() ||
        !valid_version_isolation_mode(request["versionIsolationMode"].get<std::string>())) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "versionIsolationMode is invalid");
    }
    config.versionIsolationMode = request["versionIsolationMode"].get<std::string>();
    config.versionIsolation = config.versionIsolationMode != "off";
  }
  if (request.contains("processPriority")) {
    if (!request["processPriority"].is_string() ||
        !valid_config_token(request["processPriority"].get<std::string>(),
                            {"low", "below_normal", "normal", "above_normal", "high"})) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "processPriority is not supported");
    }
    config.processPriority = request["processPriority"].get<std::string>();
  }
  if (request.contains("downloadSpeedLimitKbps")) {
    if (!request["downloadSpeedLimitKbps"].is_number_integer()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "downloadSpeedLimitKbps must be an integer");
    }
    const long long limit = request["downloadSpeedLimitKbps"].get<long long>();
    if (limit < 0 || limit > 102400) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "downloadSpeedLimitKbps must be between 0 and 102400");
    }
    config.downloadSpeedLimitKbps = static_cast<int>(limit);
  }
  if (request.contains("showSnapshots")) {
    if (!request["showSnapshots"].is_boolean()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "showSnapshots must be a boolean");
    }
    config.showSnapshots = request["showSnapshots"].get<bool>();
  }
  if (request.contains("minimizeOnLaunch")) {
    if (!request["minimizeOnLaunch"].is_boolean()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "minimizeOnLaunch must be a boolean");
    }
    config.minimizeOnLaunch = request["minimizeOnLaunch"].get<bool>();
  }
  if (request.contains("minimizeOnClose")) {
    if (!request["minimizeOnClose"].is_boolean()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "minimizeOnClose must be a boolean");
    }
    config.minimizeOnClose = request["minimizeOnClose"].get<bool>();
  }
  if (request.contains("windowMode")) {
    if (!request["windowMode"].is_string()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "windowMode must be a string");
    }
    const std::string mode = request["windowMode"].get<std::string>();
    if (mode != "default" && mode != "custom" && mode != "fullscreen") {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "windowMode must be default, custom or fullscreen");
    }
    config.windowMode = mode;
  }
  if (request.contains("windowWidth")) {
    if (!request["windowWidth"].is_number_integer()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "windowWidth must be an integer");
    }
    const long long width = request["windowWidth"].get<long long>();
    if (width < 320 || width > 7680) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "windowWidth must be between 320 and 7680");
    }
    config.windowWidth = static_cast<int>(width);
  }
  if (request.contains("windowHeight")) {
    if (!request["windowHeight"].is_number_integer()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "windowHeight must be an integer");
    }
    const long long height = request["windowHeight"].get<long long>();
    if (height < 240 || height > 4320) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "windowHeight must be between 240 and 4320");
    }
    config.windowHeight = static_cast<int>(height);
  }
  if (request.contains("verifyBeforeLaunch")) {
    if (!request["verifyBeforeLaunch"].is_boolean()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "verifyBeforeLaunch must be a boolean");
    }
    config.verifyBeforeLaunch = request["verifyBeforeLaunch"].get<bool>();
  }
  if (request.contains("showAprilFools")) {
    if (!request["showAprilFools"].is_boolean()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "showAprilFools must be a boolean");
    }
    config.showAprilFools = request["showAprilFools"].get<bool>();
  }
  if (request.contains("showLegacyVersions")) {
    if (!request["showLegacyVersions"].is_boolean()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "showLegacyVersions must be a boolean");
    }
    config.showLegacyVersions = request["showLegacyVersions"].get<bool>();
  }
  if (request.contains("autoSelectAfterInstall")) {
    if (!request["autoSelectAfterInstall"].is_boolean()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "autoSelectAfterInstall must be a boolean");
    }
    config.autoSelectAfterInstall = request["autoSelectAfterInstall"].get<bool>();
  }
  if (request.contains("downloadConcurrency")) {
    if (!request["downloadConcurrency"].is_number_integer()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "downloadConcurrency must be an integer");
    }
    const long long concurrency = request["downloadConcurrency"].get<long long>();
    if (concurrency < 1 || concurrency > 128) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "downloadConcurrency must be between 1 and 128");
    }
    config.downloadConcurrency = static_cast<int>(concurrency);
  }
  if (request.contains("downloadSource")) {
    if (!request["downloadSource"].is_string()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "downloadSource must be a valid source id");
    }
    const std::string source_id = request["downloadSource"].get<std::string>();
    if (source_id != "auto" && find_download_mirror(source_id) == nullptr) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "downloadSource must be auto or a known mirror id");
    }
    config.downloadSource = source_id;
  }
  if (request.contains("animationsEnabled")) {
    if (!request["animationsEnabled"].is_boolean()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "animationsEnabled must be a boolean");
    }
    config.animationsEnabled = request["animationsEnabled"].get<bool>();
  }
  if (request.contains("transparencyEnabled")) {
    if (!request["transparencyEnabled"].is_boolean()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "transparencyEnabled must be a boolean");
    }
    config.transparencyEnabled = request["transparencyEnabled"].get<bool>();
  }
  if (request.contains("updateChannel")) {
    if (!request["updateChannel"].is_string()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "updateChannel must be a string");
    }
    const std::string channel = request["updateChannel"].get<std::string>();
    if (channel != "stable" && channel != "beta") {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "updateChannel must be stable or beta");
    }
    config.updateChannel = channel;
  }
  if (request.contains("autoCheckUpdates")) {
    if (!request["autoCheckUpdates"].is_boolean()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "autoCheckUpdates must be a boolean");
    }
    config.autoCheckUpdates = request["autoCheckUpdates"].get<bool>();
  }
  if (request.contains("backupRetention")) {
    if (!request["backupRetention"].is_number_integer()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "backupRetention must be an integer");
    }
    const long long retention = request["backupRetention"].get<long long>();
    if (retention < 0 || retention > 20) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "backupRetention must be between 0 and 20");
    }
    config.backupRetention = static_cast<int>(retention);
  }
  if (request.contains("offlineLaunchCount")) {
    if (!request["offlineLaunchCount"].is_number_integer()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "offlineLaunchCount must be an integer");
    }
    const long long count = request["offlineLaunchCount"].get<long long>();
    if (count < 0 || count > 1000000) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "offlineLaunchCount must be between 0 and 1000000");
    }
    config.offlineLaunchCount = static_cast<int>(count);
  }
  if (request.contains("offlineLaunchPromptMuted")) {
    if (!request["offlineLaunchPromptMuted"].is_boolean()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "offlineLaunchPromptMuted must be a boolean");
    }
    config.offlineLaunchPromptMuted = request["offlineLaunchPromptMuted"].get<bool>();
  }
  if (request.contains("oauthClientId")) {
    if (!request["oauthClientId"].is_string()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "oauthClientId must be a string");
    }
    const std::string client_id = request["oauthClientId"].get<std::string>();
    if (!valid_oauth_client_id(client_id)) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "oauthClientId contains invalid characters");
    }
    config.oauthClientId = client_id.empty() ? std::string(kDefaultOAuthClientId) : client_id;
  }
  if (request.contains("theme")) {
    if (!request["theme"].is_string() || !valid_theme(request["theme"].get<std::string>())) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "theme is not supported");
    }
    config.theme = request["theme"].get<std::string>();
  }
  if (request.contains("iconTheme")) {
    if (!request["iconTheme"].is_string() || !valid_icon_theme(request["iconTheme"].get<std::string>())) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "iconTheme is not supported");
    }
    config.iconTheme = request["iconTheme"].get<std::string>();
  }
  if (request.contains("backgroundImage")) {
    if (!request["backgroundImage"].is_string() ||
        !valid_background_image(request["backgroundImage"].get<std::string>())) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT",
                     "backgroundImage must be an empty or PNG, JPEG or WebP data URL up to 2 MB");
    }
    config.backgroundImage = request["backgroundImage"].get<std::string>();
  }
  const auto update_storage_path = [&](const char* key, std::string& target) {
    if (!request.contains(key)) {
      return true;
    }
    const std::string label = std::string(key) == "javaDir" ? "Java 版目录" : std::string(key) == "bedrockDir" ? "基岩版目录" : "兼容层目录";
    if (!request[key].is_string()) {
      error = failure(kInvalidArgument, "INVALID_ARGUMENT", label + "路径无效");
      return false;
    }
    const std::string raw = trim_ascii(request[key].get<std::string>());
    if (raw.empty()) {
      target.clear();
      return true;
    }
    if (raw.size() > 1024 || raw.find('\0') != std::string::npos) {
      error = failure(kInvalidArgument, "INVALID_ARGUMENT", label + "路径无效");
      return false;
    }
    const fs::path path = path_from_utf8(raw);
    if (!path.is_absolute()) {
      error = failure(kInvalidArgument, "INVALID_ARGUMENT", label + "必须填写绝对路径");
      return false;
    }
    target = path_utf8(path.lexically_normal());
    return true;
  };
  if (!update_storage_path("javaDir", config.javaDir) || !update_storage_path("bedrockDir", config.bedrockDir) ||
      !update_storage_path("runtimeDir", config.runtimeDir)) {
    return error;
  }
  std::string error_message;
  const bool storage_changed = request.contains("javaDir") || request.contains("bedrockDir") || request.contains("runtimeDir");
  if (storage_changed) {
    const std::pair<const std::string*, const char*> storage_dirs[] = {
        {&config.javaDir, "Java 版目录"},
        {&config.bedrockDir, "基岩版目录"},
        {&config.runtimeDir, "兼容层目录"},
    };
    for (const auto& [value, label] : storage_dirs) {
      if (!value->empty() && !prepare_storage_directory(path_from_utf8(*value), label, error_message)) {
        return failure(kDirCreateFailed, "DIR_CREATE_FAILED", error_message);
      }
    }
    apply_path_overrides(core, config);
    if (config.bedrockDir != original_config.bedrockDir && config.selectedBedrockVersion == "release") {
      std::string channel_error;
      if (!ensure_compat_channel(core, channel_error)) {
        apply_path_overrides(core, original_config);
        return failure(kDirCreateFailed, "DIR_CREATE_FAILED", channel_error);
      }
    }
    auto reconcile_selection = [&](const char* edition, std::string& selected) {
      if (selected.empty()) {
        return;
      }
      const nlohmann::json versions = scan_versions(core, edition);
      if (version_exists(versions, selected)) {
        return;
      }
      selected = versions.empty() ? std::string() : versions[0].value("id", "");
    };
    reconcile_selection("java", config.selectedJavaVersion);
    reconcile_selection("bedrock", config.selectedBedrockVersion);
    if (!save_config(core, config, error_message)) {
      apply_path_overrides(core, original_config);
      return failure(kConfigWriteFailed, "CONFIG_WRITE_FAILED", error_message);
    }
    return success({{"config", config_to_json(config)}});
  }
  if (!save_config(core, config, error_message)) {
    return failure(kConfigWriteFailed, "CONFIG_WRITE_FAILED", error_message);
  }
  apply_path_overrides(core, config);
  return success({{"config", config_to_json(config)}});
}

AclResult acl_skins_list(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error)) {
    return error;
  }
  if (!reject_unknown_keys(request, {}, error)) {
    return error;
  }
  AppConfig config;
  if (!load_config(core, config, error)) {
    return error;
  }
  nlohmann::json skins = nlohmann::json::array();
  for (const auto& skin : kSkins) {
    skins.push_back(skin_to_json(core, SkinInfo{skin.id, skin.name, skin.model, true}));
  }
  for (const auto& skin : load_custom_skins(core)) {
    skins.push_back(skin_to_json(core, custom_skin_info(skin)));
  }
  return success({
      {"skins", skins},
      {"selected", config.skinId},
  });
}

AclResult acl_skin_select(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error)) {
    return error;
  }
  if (!reject_unknown_keys(request, {"id"}, error)) {
    return error;
  }
  if (!request.contains("id") || !request["id"].is_string()) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "id must be a string");
  }
  const std::string id = trim_ascii(request["id"].get<std::string>());
  if (id.empty() || id.size() > 64) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "id is invalid");
  }
  const std::optional<SkinInfo> skin = find_skin(core, id);
  if (!skin.has_value()) {
    return failure(kSkinNotFound, "SKIN_NOT_FOUND", "皮肤不存在");
  }
  AppConfig config;
  if (!load_config(core, config, error)) {
    return error;
  }
  config.skinId = skin->id;
  std::string error_message;
  if (!save_config(core, config, error_message)) {
    return failure(kConfigWriteFailed, "CONFIG_WRITE_FAILED", error_message);
  }
  return success({
      {"config", config_to_json(config)},
      {"skin", skin_to_json(core, *skin)},
  });
}

fs::path custom_capes_dir(const AclCore* core);
bool custom_cape_exists(const AclCore* core, const std::string& id);

bool write_text_file_utf8(const fs::path& path, const std::string& content) {
  std::error_code ec;
  fs::create_directories(path.parent_path(), ec);
  std::ofstream output(path, std::ios::binary | std::ios::trunc);
  if (!output) return false;
  output.write(content.data(), static_cast<std::streamsize>(content.size()));
  return output.good();
}

bool sync_bedrock_local_skin_pack(AclCore* core, const AppConfig& config) {
  std::error_code ec;
  const fs::path storage = java_skin_storage_dir(core);
  const fs::path skin_path = storage / "current.png";
  if (!fs::is_regular_file(skin_path, ec)) {
    return false;
  }
  std::string model = "wide";
  {
    std::ifstream input(storage / "model.txt", std::ios::binary);
    std::string value;
    if (input && std::getline(input, value)) {
      model = trim_ascii(value) == "slim" ? "slim" : "wide";
    }
  }
  const fs::path pack = bedrock_dir(core) / "com.mojang" / "skin_packs" / "ACL-Local";
  fs::create_directories(pack / "texts", ec);
  if (ec) return false;
  fs::copy_file(skin_path, pack / "acl_skin.png", fs::copy_options::overwrite_existing, ec);
  if (ec) return false;
  AppConfig shared_cape_config = config;
  if (shared_cape_config.capeId.empty() && !shared_cape_config.bedrockCapeId.empty()) {
    shared_cape_config.capeId = shared_cape_config.bedrockCapeId;
  }
  std::vector<std::uint8_t> cape_bytes;
  const bool has_cape = selected_cape_png_bytes(core, shared_cape_config, cape_bytes);
  if (has_cape) {
    if (!write_binary_file(pack / "acl_cape.png", cape_bytes)) return false;
  } else {
    fs::remove(pack / "acl_cape.png", ec);
  }
  const std::string manifest = R"JSON({
  "format_version": 2,
  "header": {
    "name": "ACL Local Skin",
    "description": "ACL local skin shared from Java",
    "uuid": "9c1e7b5a-4d2f-4a99-b1c3-5a7e6f8d1001",
    "version": [1, 0, 0],
    "min_engine_version": [1, 16, 100]
  },
  "modules": [
    {
      "type": "skin_pack",
      "uuid": "9c1e7b5a-4d2f-4a99-b1c3-5a7e6f8d1002",
      "version": [1, 0, 0]
    }
  ]
}
)JSON";
  const std::string geometry = model == "slim" ? "geometry.humanoid.customSlim" : "geometry.humanoid.custom";
  std::string skins = "{\n  \"skins\": [\n    {\n      \"localization_name\": \"acl_skin\",\n      \"geometry\": \"" + geometry +
                      "\",\n      \"texture\": \"acl_skin.png\",\n";
  if (has_cape) {
    skins += "      \"cape\": \"acl_cape.png\",\n";
  }
  skins += "      \"type\": \"free\"\n    }\n  ],\n  \"serialize_name\": \"ACL Local Skin\",\n  \"localization_name\": \"ACL Local Skin\"\n}\n";
  bool ok = write_text_file_utf8(pack / "manifest.json", manifest) &&
            write_text_file_utf8(pack / "skins.json", skins) &&
            write_text_file_utf8(pack / "texts" / "en_US.lang", "skin.acl_skin.name=ACL Local Skin\nskinpack.acl_local_skin.name=ACL Local Skin\n");
  return ok;
}

AclResult acl_java_skin_pack_save(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error) || !reject_unknown_keys(request, {"dataUrl", "model"}, error)) {
    return error;
  }
  if (!request.contains("dataUrl") || !request["dataUrl"].is_string()) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "dataUrl must be a string");
  }
  std::string model = "wide";
  if (request.contains("model")) {
    if (!request["model"].is_string()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "model must be wide or slim");
    }
    model = request["model"].get<std::string>();
  }
  if (model != "wide" && model != "slim") {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "model must be wide or slim");
  }
  const std::string data_url = request["dataUrl"].get<std::string>();
  const std::string prefix = "data:image/png;base64,";
  if (data_url.rfind(prefix, 0) != 0 || data_url.size() > 1024 * 1024) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "仅支持不超过 512 KB 的 64x64 或 64x32 PNG 皮肤");
  }
  std::vector<std::uint8_t> bytes;
  if (!base64_decode_std(data_url.substr(prefix.size()), bytes) || !skin_png_bytes_valid(bytes)) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "仅支持不超过 512 KB 的 64x64 或 64x32 PNG 皮肤");
  }
  std::error_code ec;
  const fs::path storage = java_skin_storage_dir(core);
  fs::create_directories(storage, ec);
  if (ec || !write_binary_file(storage / "current.png", bytes)) {
    return failure(kInternalError, "INTERNAL_ERROR", "无法保存皮肤文件");
  }
  {
    std::ofstream output(storage / "model.txt", std::ios::binary | std::ios::trunc);
    output << model;
  }
  AppConfig sync_config;
  if (load_config(core, sync_config, error)) {
    sync_bedrock_local_skin_pack(core, sync_config);
  }
  return success({{"saved", true}, {"model", model}});
}

std::uint32_t read_png_dimension(const std::vector<std::uint8_t>& bytes, std::size_t offset) {
  return (static_cast<std::uint32_t>(bytes[offset]) << 24) | (static_cast<std::uint32_t>(bytes[offset + 1]) << 16) |
         (static_cast<std::uint32_t>(bytes[offset + 2]) << 8) | static_cast<std::uint32_t>(bytes[offset + 3]);
}

bool valid_skin_png(const std::vector<std::uint8_t>& bytes) {
  static const std::uint8_t kSignature[8] = {0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A};
  if (bytes.size() < 33 || bytes.size() > 512 * 1024) {
    return false;
  }
  if (!std::equal(std::begin(kSignature), std::end(kSignature), bytes.begin())) {
    return false;
  }
  if (bytes[12] != 'I' || bytes[13] != 'H' || bytes[14] != 'D' || bytes[15] != 'R') {
    return false;
  }
  const std::uint32_t width = read_png_dimension(bytes, 16);
  const std::uint32_t height = read_png_dimension(bytes, 20);
  return width == 64 && (height == 64 || height == 32);
}

bool cache_microsoft_skin_in_dir(const fs::path& acl_dir_path, const AccountData& account) {
  std::string skin_url = account.skinUrl;
  if (skin_url.rfind("http://textures.minecraft.net/", 0) == 0) {
    skin_url = "https://" + skin_url.substr(7);
  }
  if (skin_url.empty() || !valid_url(skin_url)) {
    return false;
  }
  HttpResponse response;
  std::string error;
  if (!http_send("GET", skin_url, "", {}, response, error) || response.status != 200) {
    return false;
  }
  std::vector<std::uint8_t> bytes(response.body.begin(), response.body.end());
  if (!valid_skin_png(bytes)) {
    return false;
  }
  const auto write_png = [&bytes](const fs::path& target) {
    std::error_code write_ec;
    fs::create_directories(target.parent_path(), write_ec);
    if (write_ec) {
      return false;
    }
    fs::path temp = target;
    temp += ".tmp";
    {
      std::ofstream output(temp, std::ios::binary | std::ios::trunc);
      if (!output) {
        return false;
      }
      output.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
      if (!output.good()) {
        return false;
      }
    }
    fs::remove(target, write_ec);
    write_ec.clear();
    fs::rename(temp, target, write_ec);
    return !write_ec;
  };
  const fs::path dir = acl_dir_path / "skins";
  if (!write_png(dir / "microsoft.png")) {
    return false;
  }
  std::string safe_id;
  safe_id.reserve(account.id.size());
  for (const char ch : account.id) {
    if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '-') {
      safe_id.push_back(ch);
    }
  }
  if (!safe_id.empty()) {
    write_png(dir / "accounts" / (safe_id + ".png"));
  }
  return true;
}

bool cache_microsoft_skin(AclCore* core, const AccountData& account) {
  if (core == nullptr) {
    return false;
  }
  return cache_microsoft_skin_in_dir(acl_dir(core), account);
}

void schedule_microsoft_skin_cache(const fs::path& acl_dir_path, const AccountData& account) {
  if (account.skinUrl.empty()) {
    return;
  }
  std::thread([acl_dir_path, account]() { cache_microsoft_skin_in_dir(acl_dir_path, account); }).detach();
}

std::string microsoft_api_base() {
  const char* override_base = std::getenv("ACL_MICROSOFT_API_BASE");
  if (override_base != nullptr && override_base[0] != '\0' && valid_url(override_base)) {
    std::string base(override_base);
    while (!base.empty() && base.back() == '/') {
      base.pop_back();
    }
    return base;
  }
  return "https://api.minecraftservices.com";
}

bool refresh_microsoft_profile(AclCore* core, AccountData& account, AclResult& error) {
  if (!account.linked) {
    error = failure(kMicrosoftAccountRequired, "MICROSOFT_ACCOUNT_REQUIRED", "请先登录微软账号");
    return false;
  }
  HttpResponse response;
  std::string message;
  if (!http_json_request("GET", microsoft_api_base() + "/minecraft/profile", nlohmann::json(), account.accessToken, response,
                         message)) {
    error = failure(kNetworkError, "NETWORK_ERROR", message);
    return false;
  }
  const nlohmann::json profile_json = nlohmann::json::parse(response.body, nullptr, false);
  if (response.status == 401) {
    error = failure(kMicrosoftAuthFailed, "MICROSOFT_AUTH_FAILED", "登录已失效，请重新登录");
    return false;
  }
  if (response.status != 200 || profile_json.is_discarded() || !profile_json.is_object()) {
    error = failure(kMicrosoftAuthFailed, "MICROSOFT_AUTH_FAILED",
                    "读取微软档案失败（HTTP " + std::to_string(response.status) + "）");
    return false;
  }
  if (profile_json.contains("name") && profile_json["name"].is_string()) {
    account.name = profile_json["name"].get<std::string>();
  }
  account.skinUrl.clear();
  account.skinVariant = "CLASSIC";
  account.capes.clear();
  if (profile_json.contains("skins") && profile_json["skins"].is_array()) {
    for (const auto& skin : profile_json["skins"]) {
      if (!skin.is_object() || skin.value("state", "") != "ACTIVE" || !skin.contains("url") || !skin["url"].is_string()) {
        continue;
      }
      account.skinUrl = normalize_mojang_texture_url(skin["url"].get<std::string>());
      account.skinVariant = to_lower_ascii(skin.value("variant", "CLASSIC")) == "slim" ? "SLIM" : "CLASSIC";
      break;
    }
  }
  if (profile_json.contains("capes") && profile_json["capes"].is_array()) {
    for (const auto& cape_json : profile_json["capes"]) {
      if (!cape_json.is_object() || !cape_json.contains("id") || !cape_json["id"].is_string()) {
        continue;
      }
      CapeInfo cape;
      cape.id = cape_json["id"].get<std::string>();
      cape.alias = cape_json.value("alias", "");
      cape.url = normalize_mojang_texture_url(cape_json.value("url", ""));
      cape.active = cape_json.value("state", "") == "ACTIVE";
      if (!cape.id.empty()) {
        account.capes.push_back(cape);
      }
    }
  }
  cache_microsoft_skin(core, account);
  std::string save_error;
  if (!save_account(core, account, save_error)) {
    error = failure(kConfigWriteFailed, "CONFIG_WRITE_FAILED", save_error);
    return false;
  }
  return true;
}

AclResult acl_microsoft_skin_lookup(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error)) {
    return error;
  }
  if (!reject_unknown_keys(request, {"username"}, error)) {
    return error;
  }
  if (!request.contains("username") || !request["username"].is_string()) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "username is required");
  }
  const std::string username = trim_ascii(request["username"].get<std::string>());
  if (username.size() < 1 || username.size() > 16) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "正版用户名长度应为 1 到 16 个字符");
  }
  for (const unsigned char ch : username) {
    if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '_')) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "正版用户名只能包含字母、数字和下划线");
    }
  }
  const fs::path work = acl_dir(core) / "cache" / "skin-lookup";
  std::error_code ec;
  fs::create_directories(work, ec);
  const fs::path account_path = work / "account.json";
  const fs::path profile_path = work / "profile.json";
  const fs::path texture_path = work / "skin.png";
  fs::remove(account_path, ec);
  fs::remove(profile_path, ec);
  fs::remove(texture_path, ec);
  std::string message;
  if (!run_curl_download("https://api.mojang.com/users/profiles/minecraft/" + url_encode(username), account_path, message)) {
    return failure(kNetworkError, "NETWORK_ERROR", "无法查询正版账号，请检查网络");
  }
  nlohmann::json account_json;
  {
    std::ifstream input(account_path, std::ios::binary);
    account_json = nlohmann::json::parse(input, nullptr, false);
  }
  if (account_json.is_discarded() || !account_json.is_object() || !account_json.contains("id") ||
      !account_json["id"].is_string()) {
    return failure(kVersionNotFound, "NOT_FOUND", "未找到该正版用户名");
  }
  const std::string uuid = account_json["id"].get<std::string>();
  std::string resolved_name = username;
  if (account_json.contains("name") && account_json["name"].is_string()) {
    resolved_name = account_json["name"].get<std::string>();
  }
  if (!run_curl_download("https://sessionserver.mojang.com/session/minecraft/profile/" + url_encode(uuid), profile_path, message)) {
    return failure(kNetworkError, "NETWORK_ERROR", "无法读取正版皮肤档案");
  }
  nlohmann::json profile_json;
  {
    std::ifstream input(profile_path, std::ios::binary);
    profile_json = nlohmann::json::parse(input, nullptr, false);
  }
  if (profile_json.is_discarded() || !profile_json.is_object()) {
    return failure(kVersionNotFound, "NOT_FOUND", "该账号没有可用的正版皮肤");
  }
  std::string skin_url;
  std::string model = "CLASSIC";
  auto apply_texture_value = [&](const std::string& encoded) {
    std::vector<std::uint8_t> decoded;
    if (!base64_decode_std(encoded, decoded)) {
      return false;
    }
    const nlohmann::json textures_json =
        nlohmann::json::parse(std::string(decoded.begin(), decoded.end()), nullptr, false);
    if (textures_json.is_discarded() || !textures_json.is_object() || !textures_json.contains("textures")) {
      return false;
    }
    const auto& textures = textures_json["textures"];
    if (!textures.is_object() || !textures.contains("SKIN") || !textures["SKIN"].is_object()) {
      return false;
    }
    const auto& skin_obj = textures["SKIN"];
    if (!skin_obj.contains("url") || !skin_obj["url"].is_string()) {
      return false;
    }
    skin_url = skin_obj["url"].get<std::string>();
    if (skin_obj.contains("metadata") && skin_obj["metadata"].is_object() &&
        skin_obj["metadata"].value("model", "") == "slim") {
      model = "SLIM";
    }
    return true;
  };
  if (profile_json.contains("properties") && profile_json["properties"].is_array()) {
    for (const auto& property : profile_json["properties"]) {
      if (!property.is_object() || property.value("name", "") != "textures" || !property.contains("value") ||
          !property["value"].is_string()) {
        continue;
      }
      if (apply_texture_value(property["value"].get<std::string>())) {
        break;
      }
    }
  }
  if (skin_url.empty() && profile_json.contains("textures") && profile_json["textures"].is_array()) {
    for (const auto& item : profile_json["textures"]) {
      if (!item.is_object() || item.value("name", "") != "SKIN" || !item.contains("value") || !item["value"].is_string()) {
        continue;
      }
      if (apply_texture_value(item["value"].get<std::string>())) {
        break;
      }
    }
  }
  if (skin_url.rfind("http://textures.minecraft.net/", 0) == 0) {
    skin_url = "https://" + skin_url.substr(7);
  }
  if (skin_url.empty() || !valid_url(skin_url)) {
    return failure(kVersionNotFound, "NOT_FOUND", "该账号没有可用的正版皮肤");
  }
  if (!run_curl_download(skin_url, texture_path, message)) {
    return failure(kNetworkError, "NETWORK_ERROR", "无法下载该账号的皮肤贴图");
  }
  std::vector<std::uint8_t> bytes;
  {
    std::ifstream input(texture_path, std::ios::binary);
    bytes.assign(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
  }
  if (!skin_png_bytes_valid(bytes)) {
    return failure(kInvalidArgument, "FILE_ERROR", "正版皮肤贴图格式无效");
  }
  return success({
      {"id", uuid},
      {"name", resolved_name},
      {"model", model},
      {"dataUrl", "data:image/png;base64," + base64_encode_std(bytes.data(), bytes.size())},
      {"sourceUrl", skin_url},
  });
}

AclResult acl_skin_import(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error)) {
    return error;
  }
  if (!reject_unknown_keys(request, {"name", "model", "dataUrl", "source", "sourceLabel", "sourceUrl", "author", "remoteId"}, error)) {
    return error;
  }
  if (!request.contains("dataUrl") || !request["dataUrl"].is_string()) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "dataUrl must be a string");
  }
  std::string name = "离线皮肤";
  if (request.contains("name")) {
    if (!request["name"].is_string()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "name must be a string");
    }
    name = trim_ascii(request["name"].get<std::string>());
  }
  if (name.empty() || name.size() > 48) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "皮肤名称需为 1 到 16 个字符");
  }
  std::string model = "wide";
  if (request.contains("model")) {
    if (!request["model"].is_string()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "model must be wide or slim");
    }
    model = request["model"].get<std::string>();
  }
  if (model != "wide" && model != "slim") {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "model must be wide or slim");
  }
  const std::string data_url = request["dataUrl"].get<std::string>();
  const std::string prefix = "data:image/png;base64,";
  if (data_url.rfind(prefix, 0) != 0 || data_url.size() > 1024 * 1024) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "仅支持不超过 512 KB 的 64x64 或 64x32 PNG 皮肤");
  }
  std::vector<std::uint8_t> bytes;
  if (!base64_decode_std(data_url.substr(prefix.size()), bytes) || !valid_skin_png(bytes)) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "仅支持不超过 512 KB 的 64x64 或 64x32 PNG 皮肤");
  }
  std::error_code ec;
  const fs::path dir = custom_skins_dir(core);
  fs::create_directories(dir, ec);
  if (ec) {
    return failure(kInternalError, "INTERNAL_ERROR", "无法创建离线皮肤目录");
  }
  const auto now = static_cast<unsigned long long>(
      std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count());
  std::random_device device;
  std::string id;
  for (int attempt = 0; attempt < 32; ++attempt) {
    std::ostringstream stream;
    stream << "offline-" << std::hex << now << "-" << (device() & 0xFFFFu) << std::dec;
    id = stream.str();
    if (!fs::exists(dir / (id + ".png"), ec)) {
      break;
    }
  }
  if (!valid_custom_skin_id(id)) {
    return failure(kInternalError, "INTERNAL_ERROR", "无法生成离线皮肤标识");
  }
  const fs::path target = dir / (id + ".png");
  {
    std::ofstream output(target, std::ios::binary | std::ios::trunc);
    if (!output) {
      return failure(kInternalError, "INTERNAL_ERROR", "无法保存离线皮肤文件");
    }
    output.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (!output.good()) {
      output.close();
      fs::remove(target, ec);
      return failure(kInternalError, "INTERNAL_ERROR", "无法保存离线皮肤文件");
    }
  }
  std::vector<CustomSkin> skins = load_custom_skins(core);
  CustomSkin created{id, name, model};
  const auto read_optional_text = [&](const char* key, std::size_t limit, std::string& target) -> bool {
    if (!request.contains(key)) {
      return true;
    }
    if (!request[key].is_string()) {
      return false;
    }
    const std::string value = trim_ascii(request[key].get<std::string>());
    if (value.size() > limit || value.find_first_of("\r\n\0") != std::string::npos) {
      return false;
    }
    target = value;
    return true;
  };
  if (request.contains("source")) {
    if (!request["source"].is_string()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "source must be a string");
    }
    const std::string source = request["source"].get<std::string>();
    if (source != "offline" && source != "library") {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "source must be offline or library");
    }
    created.source = source;
  }
  if (!read_optional_text("sourceLabel", 48, created.sourceLabel) ||
      !read_optional_text("sourceUrl", 512, created.sourceUrl) ||
      !read_optional_text("author", 48, created.author) ||
      !read_optional_text("remoteId", 64, created.remoteId)) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "皮肤来源信息无效");
  }
  if (!created.sourceUrl.empty() && created.sourceUrl.rfind("https://", 0) != 0) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "sourceUrl must use https");
  }
  skins.push_back(created);
  std::string error_message;
  if (!save_custom_skins(core, skins, error_message)) {
    fs::remove(target, ec);
    return failure(kInternalError, "INTERNAL_ERROR", error_message);
  }
  AppConfig config;
  if (!load_config(core, config, error)) {
    return error;
  }
  config.skinId = id;
  if (!save_config(core, config, error_message)) {
    return failure(kConfigWriteFailed, "CONFIG_WRITE_FAILED", error_message);
  }
  return success({
      {"config", config_to_json(config)},
      {"skin", skin_to_json(core, custom_skin_info(created))},
  });
}

AclResult acl_skin_remove(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error)) {
    return error;
  }
  if (!reject_unknown_keys(request, {"id"}, error)) {
    return error;
  }
  if (!request.contains("id") || !request["id"].is_string()) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "id must be a string");
  }
  const std::string id = request["id"].get<std::string>();
  if (!valid_custom_skin_id(id)) {
    return failure(kSkinNotFound, "SKIN_NOT_FOUND", "只能删除本地离线皮肤");
  }
  std::vector<CustomSkin> skins = load_custom_skins(core);
  std::vector<CustomSkin> remaining;
  bool found = false;
  for (const auto& skin : skins) {
    if (skin.id == id) {
      found = true;
    } else {
      remaining.push_back(skin);
    }
  }
  if (!found) {
    return failure(kSkinNotFound, "SKIN_NOT_FOUND", "离线皮肤不存在");
  }
  std::string error_message;
  if (!save_custom_skins(core, remaining, error_message)) {
    return failure(kInternalError, "INTERNAL_ERROR", error_message);
  }
  std::error_code ec;
  fs::remove(custom_skins_dir(core) / (id + ".png"), ec);
  AppConfig config;
  if (!load_config(core, config, error)) {
    return error;
  }
  if (config.skinId == id) {
    config.skinId = "steve";
    if (!save_config(core, config, error_message)) {
      return failure(kConfigWriteFailed, "CONFIG_WRITE_FAILED", error_message);
    }
  }
  nlohmann::json listed = nlohmann::json::array();
  for (const auto& skin : kSkins) {
    listed.push_back(skin_to_json(core, SkinInfo{skin.id, skin.name, skin.model, true}));
  }
  for (const auto& skin : remaining) {
    listed.push_back(skin_to_json(core, custom_skin_info(skin)));
  }
  return success({
      {"config", config_to_json(config)},
      {"skins", listed},
      {"selected", config.skinId},
  });
}

AclResult acl_skin_update(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error) || !reject_unknown_keys(request, {"id", "name", "model"}, error)) {
    return error;
  }
  if (!request.contains("id") || !request["id"].is_string() || !request.contains("model") || !request["model"].is_string()) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "id and model are required");
  }
  const std::string id = request["id"].get<std::string>();
  if (!valid_custom_skin_id(id)) {
    return failure(kSkinNotFound, "SKIN_NOT_FOUND", "只能编辑本地离线皮肤");
  }
  const std::string model = request["model"].get<std::string>();
  if (model != "wide" && model != "slim") {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "model must be wide or slim");
  }
  std::string name;
  if (request.contains("name")) {
    if (!request["name"].is_string()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "name must be a string");
    }
    name = trim_ascii(request["name"].get<std::string>());
    if (name.empty() || name.size() > 48) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "皮肤名称需为 1 到 16 个字符");
    }
  }
  std::vector<CustomSkin> skins = load_custom_skins(core);
  std::optional<CustomSkin> updated;
  for (auto& skin : skins) {
    if (skin.id == id) {
      if (!name.empty()) {
        skin.name = name;
      }
      skin.model = model;
      updated = skin;
      break;
    }
  }
  if (!updated.has_value()) {
    return failure(kSkinNotFound, "SKIN_NOT_FOUND", "离线皮肤不存在");
  }
  std::string error_message;
  if (!save_custom_skins(core, skins, error_message)) {
    return failure(kInternalError, "INTERNAL_ERROR", error_message);
  }
  AppConfig config;
  if (!load_config(core, config, error)) {
    return error;
  }
  return success({
      {"config", config_to_json(config)},
      {"skin", skin_to_json(core, custom_skin_info(*updated))},
  });
}

AclResult acl_versions_list(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error)) {
    return error;
  }
  if (!reject_unknown_keys(request, {"edition"}, error)) {
    return error;
  }
  if (!request.contains("edition") || !request["edition"].is_string() ||
      !valid_edition(request["edition"].get<std::string>())) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "edition must be java or bedrock");
  }
  const std::string edition = request["edition"].get<std::string>();
  AppConfig config;
  if (!load_config(core, config, error)) {
    return error;
  }
  nlohmann::json versions = scan_versions(core, edition);
  std::string selected = edition == "java" ? config.selectedJavaVersion : config.selectedBedrockVersion;
  bool fix_selection = !selected.empty() && !version_exists(versions, selected);
#ifdef _WIN32
  if (!fix_selection && edition == "bedrock" && !selected.empty()) {
    for (const auto& version : versions) {
      if (version.is_object() && version.value("id", "") == selected) {
        const bool launchable = version.value("hasExecutable", false) || version.value("runtimeManaged", false) ||
                                version.value("type", "") == "compat";
        if (!launchable) {
          fix_selection = true;
        }
        break;
      }
    }
  }
#endif
  if (fix_selection) {
    selected.clear();
#ifdef _WIN32
    if (edition == "bedrock") {
      for (const auto& version : versions) {
        if (version.is_object() &&
            (version.value("hasExecutable", false) || version.value("runtimeManaged", false) ||
             version.value("type", "") == "compat")) {
          selected = version.value("id", "");
          break;
        }
      }
    }
#endif
    if (selected.empty() && !versions.empty()) {
      selected = versions[0].value("id", "");
    }
    if (edition == "java") {
      config.selectedJavaVersion = selected;
    } else {
      config.selectedBedrockVersion = selected;
    }
    std::string save_error;
    (void)save_config(core, config, save_error);
  }
  return success({
      {"edition", edition},
      {"versions", std::move(versions)},
      {"selected", selected},
  });
}

AclResult acl_version_select(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error)) {
    return error;
  }
  if (!reject_unknown_keys(request, {"edition", "id"}, error)) {
    return error;
  }
  if (!request.contains("edition") || !request["edition"].is_string() ||
      !valid_edition(request["edition"].get<std::string>())) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "edition must be java or bedrock");
  }
  if (!request.contains("id") || !request["id"].is_string()) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "id must be a string");
  }
  const std::string edition = request["edition"].get<std::string>();
  const std::string id = trim_ascii(request["id"].get<std::string>());
  if (id.empty() || id.size() > 128 || id.find('/') != std::string::npos || id.find('\\') != std::string::npos ||
      id == "." || id == "..") {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "id is invalid");
  }
  const nlohmann::json versions = scan_versions(core, edition);
  if (!version_exists(versions, id)) {
    return failure(kVersionNotFound, "VERSION_NOT_FOUND", "该版本不属于当前游戏版本类型");
  }
  AppConfig config;
  if (!load_config(core, config, error)) {
    return error;
  }
  if (edition == "java") {
    config.selectedJavaVersion = id;
  } else {
    config.selectedBedrockVersion = id;
  }
  std::string error_message;
  if (!save_config(core, config, error_message)) {
    return failure(kConfigWriteFailed, "CONFIG_WRITE_FAILED", error_message);
  }
  return success({
      {"edition", edition},
      {"id", id},
      {"config", config_to_json(config)},
  });
}

AclResult acl_java_loader_versions(AclCore* core, const char* request_json) {
  return java_loader_versions_impl(core, request_json);
}

AclResult acl_catalog_java(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error)) {
    return error;
  }
  if (!reject_unknown_keys(request, {"refresh", "limit"}, error)) {
    return error;
  }
  bool refresh = false;
  int limit = 0;
  if (request.contains("refresh")) {
    if (!request["refresh"].is_boolean()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "refresh must be a boolean");
    }
    refresh = request["refresh"].get<bool>();
  }
  if (request.contains("limit")) {
    if (!request["limit"].is_number_integer()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "limit must be an integer");
    }
    limit = request["limit"].get<int>();
    if (limit < 0 || limit > 5000) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "limit must be between 0 and 5000");
    }
  }
  const fs::path cache = acl_dir(core) / "cache" / "version_manifest_v2.json";
  std::error_code ec;
  const bool had_cache = fs::exists(cache, ec);
  std::string message;
  if (refresh || !had_cache) {
    if (!fetch_manifest(core, message)) {
      return failure(kNetworkError, "NETWORK_ERROR", message);
    }
  }
  std::ifstream input(cache, std::ios::binary);
  nlohmann::json manifest = nlohmann::json::parse(input, nullptr, false);
  if (!valid_official_manifest_json(manifest)) {
    if (fetch_manifest(core, message)) {
      std::ifstream refreshed_input(cache, std::ios::binary);
      manifest = nlohmann::json::parse(refreshed_input, nullptr, false);
    }
  }
  if (!valid_official_manifest_json(manifest)) {
    return failure(kNetworkError, "NETWORK_ERROR", "official Java version manifest is invalid");
  }
  nlohmann::json latest = {{"release", ""}, {"snapshot", ""}};
  if (manifest.contains("latest") && manifest["latest"].is_object()) {
    if (manifest["latest"].contains("release") && manifest["latest"]["release"].is_string()) {
      latest["release"] = manifest["latest"]["release"];
    }
    if (manifest["latest"].contains("snapshot") && manifest["latest"]["snapshot"].is_string()) {
      latest["snapshot"] = manifest["latest"]["snapshot"];
    }
  }
  
  
  const fs::path feed_cache_dir = acl_dir(core) / "cache";
  nlohmann::json notes = nlohmann::json::object();
  if (!read_launcher_feed_cache_file(feed_cache_dir / "javaPatchNotes.json", notes)) {
    notes = nlohmann::json::object();
    static std::atomic<bool> patch_notes_warming{false};
    if (!patch_notes_warming.exchange(true)) {
      const fs::path warm_cache_dir = feed_cache_dir;
      std::thread([warm_cache_dir]() {
        nlohmann::json warm_notes;
        std::string warm_error;
        fetch_launcher_feed_from_dir(warm_cache_dir, "javaPatchNotes.json", true, warm_notes, warm_error);
        patch_notes_warming.store(false);
      }).detach();
    }
  }
  const auto images = patch_note_images(notes);
  nlohmann::json versions = nlohmann::json::array();
  for (const auto& version : manifest["versions"]) {
    if (limit > 0 && static_cast<int>(versions.size()) >= limit) {
      break;
    }
    if (!version.is_object() || !version.contains("id") || !version["id"].is_string()) {
      continue;
    }
    const std::string id = version["id"].get<std::string>();
    const std::string type = version.value("type", "release");
    const std::string key = lowercase_ascii(id);
    std::string image;
    const auto found = images.find(key);
    if (found != images.end()) {
      image = found->second;
    } else if (key == "23w13a_or_b") {
      const auto alias = images.find("23w13a");
      if (alias != images.end()) {
        image = alias->second;
      }
    }
    versions.push_back({
        {"id", id},
        {"type", type},
        {"releaseTime", version.value("releaseTime", "")},
        {"iconKind", version_icon_kind(id, type)},
        {"image", image},
    });
  }
  return success({
      {"latest", latest},
      {"versions", versions},
      {"source", refresh ? "network" : (had_cache ? "cache" : "network")},
  });
}


constexpr const char* kGdkLinksFeedUrl =
    "https://raw.githubusercontent.com/MinecraftBedrockArchiver/GdkLinks/master/urls.json";
constexpr const char* kGdkLinksCacheFile = "bedrock_gdk_links.json";

bool parse_unsigned_decimal(const std::string& text, std::uint64_t& value);
bool read_header_size(const fs::path& headers_path, const std::string& header_name, std::uint64_t& value);
bool write_text_atomic(const fs::path& path, const std::string& content, std::string& error_message);

bool valid_bedrock_cdn_url(const std::string& url) {
  const std::string lower = to_lower_ascii(url);
  if (url.empty() || url.size() > 2048 || url.find_first_of("\r\n\"'`$\\") != std::string::npos) {
    return false;
  }
  if (lower.rfind("http://", 0) != 0 && lower.rfind("https://", 0) != 0) {
    return false;
  }
  const std::size_t scheme = lower.find("://");
  const std::size_t slash = lower.find('/', scheme + 3);
  if (slash == std::string::npos) {
    return false;
  }
  const std::string host = lower.substr(scheme + 3, slash - scheme - 3);
  const auto ends_with = [](const std::string& text, const char* suffix) {
    const std::size_t length = std::strlen(suffix);
    return text.size() >= length && text.compare(text.size() - length, length, suffix) == 0;
  };
  const bool xbox = ends_with(host, ".xboxlive.com") || ends_with(host, ".xboxlive.cn") || host == "xboxlive.com" ||
                     host == "xboxlive.cn";
  const bool delivery = host == "delivery.mp.microsoft.com" || ends_with(host, ".delivery.mp.microsoft.com");
  const bool local = host == "127.0.0.1" || host == "localhost" || host.rfind("127.0.0.1:", 0) == 0 ||
                     host.rfind("localhost:", 0) == 0;
  return xbox || delivery || local;
}

bool gdk_load_links(const AclCore* core, bool refresh, nlohmann::json& links) {
  std::error_code ec;
  const fs::path cache_path = acl_dir(core) / "cache" / kGdkLinksCacheFile;
  const auto read_cache = [&]() -> bool {
    if (!fs::is_regular_file(cache_path, ec)) {
      return false;
    }
    std::ifstream input(cache_path, std::ios::binary);
    nlohmann::json parsed = nlohmann::json::parse(input, nullptr, false);
    if (parsed.is_discarded() || !parsed.is_object()) {
      return false;
    }
    const bool release_ok = parsed.contains("release") && parsed["release"].is_object();
    const bool preview_ok = parsed.contains("preview") && parsed["preview"].is_object();
    if (!release_ok && !preview_ok) {
      return false;
    }
    links = std::move(parsed);
    return true;
  };
  if (!refresh && read_cache()) {
    return true;
  }
  const std::array<const char*, 3> feed_urls = {{
      "https://cdn.jsdelivr.net/gh/MinecraftBedrockArchiver/GdkLinks@master/urls.json",
      "https://fastly.jsdelivr.net/gh/MinecraftBedrockArchiver/GdkLinks@master/urls.json",
      kGdkLinksFeedUrl,
  }};
  for (const char* feed_url : feed_urls) {
    HttpResponse response;
    std::string error;
    if (!http_send("GET", feed_url, "", {"Accept: application/json"}, response, error) ||
        response.status < 200 || response.status >= 300) {
      continue;
    }
    nlohmann::json parsed = nlohmann::json::parse(response.body, nullptr, false);
    if (parsed.is_discarded() || !parsed.is_object()) {
      continue;
    }
    fs::create_directories(cache_path.parent_path(), ec);
    const fs::path temp_path = path_utf8(cache_path) + ".tmp";
    {
      std::ofstream output(temp_path, std::ios::binary | std::ios::trunc);
      if (output) {
        output << response.body;
      }
    }
    fs::remove(cache_path, ec);
    ec.clear();
    fs::rename(temp_path, cache_path, ec);
    if (ec) {
      fs::remove(temp_path, ec);
    }
    links = std::move(parsed);
    return true;
  }
  return read_cache();
}

int gdk_version_compare(const std::string& left, const std::string& right) {
  std::size_t li = 0;
  std::size_t ri = 0;
  while (li < left.size() || ri < right.size()) {
    int lv = 0;
    int rv = 0;
    while (li < left.size() && left[li] != '.') {
      if (left[li] >= '0' && left[li] <= '9') {
        lv = lv * 10 + (left[li] - '0');
      }
      ++li;
    }
    while (ri < right.size() && right[ri] != '.') {
      if (right[ri] >= '0' && right[ri] <= '9') {
        rv = rv * 10 + (right[ri] - '0');
      }
      ++ri;
    }
    if (lv != rv) {
      return lv < rv ? -1 : 1;
    }
    if (li < left.size()) {
      ++li;
    }
    if (ri < right.size()) {
      ++ri;
    }
  }
  return 0;
}

std::string gdk_basename(const std::string& url) {
  const std::size_t slash = url.rfind('/');
  return slash == std::string::npos ? url : url.substr(slash + 1);
}

std::string gdk_family_name(const std::string& package_file) {
  std::string package_name = package_file;
  const std::string lower = to_lower_ascii(package_name);
  if (lower.size() > 7 && lower.rfind(".msixvc") == lower.size() - 7) {
    package_name.resize(package_name.size() - 7);
  } else if (lower.size() > 11 && lower.rfind(".msixbundle") == lower.size() - 11) {
    package_name.resize(package_name.size() - 11);
  } else if (lower.size() > 11 && lower.rfind(".appxbundle") == lower.size() - 11) {
    package_name.resize(package_name.size() - 11);
  } else if (lower.size() > 5 && lower.rfind(".appx") == lower.size() - 5) {
    package_name.resize(package_name.size() - 5);
  } else if (lower.size() > 5 && lower.rfind(".msix") == lower.size() - 5) {
    package_name.resize(package_name.size() - 5);
  } else if (lower.size() > 6 && lower.rfind(".eappx") == lower.size() - 6) {
    package_name.resize(package_name.size() - 6);
  } else if (lower.size() > 6 && lower.rfind(".emsix") == lower.size() - 6) {
    package_name.resize(package_name.size() - 6);
  }
  std::vector<std::string> parts;
  std::size_t start = 0;
  while (start <= package_name.size()) {
    const std::size_t pos = package_name.find('_', start);
    if (pos == std::string::npos) {
      parts.push_back(package_name.substr(start));
      break;
    }
    parts.push_back(package_name.substr(start, pos - start));
    start = pos + 1;
  }
  if (parts.size() >= 5 && !parts[0].empty() && !parts[4].empty()) {
    return parts[0] + "_" + parts[4];
  }
  return {};
}

constexpr const char* kMcAppxCacheFile = "bedrock_mcappx.json";
constexpr const char* kBedrockArchiverCacheFile = "bedrock_archiver_meta.json";

std::string bedrock_archiver_display_id(const std::string& raw, bool preview, const nlohmann::json& existing) {
  std::vector<std::string> parts;
  std::size_t start = 0;
  while (start <= raw.size()) {
    const std::size_t dot = raw.find('.', start);
    if (dot == std::string::npos) {
      parts.push_back(raw.substr(start));
      break;
    }
    parts.push_back(raw.substr(start, dot - start));
    start = dot + 1;
  }
  auto join_range = [&](std::size_t begin, std::size_t count) {
    std::string out;
    for (std::size_t i = begin; i < begin + count && i < parts.size(); ++i) {
      if (!out.empty()) out += ".";
      out += parts[i];
    }
    return out;
  };
  std::vector<std::string> candidates;
  candidates.push_back(raw);
  if (parts.size() >= 4) candidates.push_back(join_range(0, 3));
  if (parts.size() >= 4 && parts[0] == "1" && !parts[1].empty()) {
    candidates.push_back(join_range(1, 2));
    candidates.push_back(join_range(1, 3));
  }
  if (parts.size() >= 3) candidates.push_back(join_range(0, 2));
  for (const auto& candidate : candidates) {
    if (existing.is_object() && existing.contains(candidate)) {
      return candidate;
    }
  }
  if (parts.size() == 4 && parts[0] == "1") {
    int minor = 0;
    for (char ch : parts[1]) {
      if (ch >= '0' && ch <= '9') minor = minor * 10 + (ch - '0');
    }
    if (minor >= 26) {
      return preview ? join_range(1, 3) : join_range(1, 2);
    }
    return join_range(0, 3);
  }
  if (parts.size() == 3) return raw;
  return raw;
}

void bedrock_archiver_merge(const AclCore* core, bool refresh, nlohmann::json& data) {
  if (!data.is_object()) data = nlohmann::json::object();
  if (!data.contains("From_mcappx.com") || !data["From_mcappx.com"].is_object()) {
    data["From_mcappx.com"] = nlohmann::json::object();
  }
  auto& versions = data["From_mcappx.com"];
  std::error_code ec;
  const fs::path cache_path = acl_dir(core) / "cache" / kBedrockArchiverCacheFile;
  auto read_cache = [&]() -> bool {
    if (!fs::is_regular_file(cache_path, ec)) return false;
    std::ifstream input(cache_path, std::ios::binary);
    nlohmann::json parsed = nlohmann::json::parse(input, nullptr, false);
    if (parsed.is_discarded() || !parsed.is_object()) return false;
    const bool ok = (parsed.contains("release") && parsed["release"].is_object()) ||
                    (parsed.contains("preview") && parsed["preview"].is_object());
    if (ok) data["__archiver_meta"] = parsed;
    return ok;
  };
  nlohmann::json archiver = nlohmann::json::object();
  if (!refresh && read_cache()) {
    archiver = data["__archiver_meta"];
  }
  data.erase("__archiver_meta");
  if (!archiver.is_object() || (!archiver.contains("release") && !archiver.contains("preview"))) {
    archiver = nlohmann::json::object();
    const std::array<std::pair<const char*, std::array<const char*, 2>>, 2> feeds = {{
        {"release", {{"https://cdn.jsdelivr.net/gh/MinecraftBedrockArchiver/Metadata@master/w10_meta.json",
                      "https://raw.githubusercontent.com/MinecraftBedrockArchiver/Metadata/master/w10_meta.json"}}},
        {"preview", {{"https://cdn.jsdelivr.net/gh/MinecraftBedrockArchiver/Metadata@master/w10_preview_meta.json",
                      "https://raw.githubusercontent.com/MinecraftBedrockArchiver/Metadata/master/w10_preview_meta.json"}}},
    }};
    bool any = false;
    for (const auto& feed : feeds) {
      for (const char* url : feed.second) {
        HttpResponse response;
        std::string error;
        if (!http_send("GET", url, "", {"Accept: application/json", "User-Agent: acl-launcher"}, response, error) ||
            response.status < 200 || response.status >= 300) {
          continue;
        }
        nlohmann::json parsed = nlohmann::json::parse(response.body, nullptr, false);
        if (parsed.is_discarded() || !parsed.is_object()) continue;
        archiver[feed.first] = std::move(parsed);
        any = true;
        break;
      }
    }
    if (any) {
      fs::create_directories(cache_path.parent_path(), ec);
      const fs::path temp_path = path_utf8(cache_path) + ".tmp";
      {
        std::ofstream output(temp_path, std::ios::binary | std::ios::trunc);
        if (output) output << archiver.dump();
      }
      fs::remove(cache_path, ec);
      ec.clear();
      fs::rename(temp_path, cache_path, ec);
      if (ec) fs::remove(temp_path, ec);
    } else if (!read_cache()) {
      return;
    } else {
      archiver = data["__archiver_meta"];
      data.erase("__archiver_meta");
    }
  }
  int added = 0;
  for (const char* channel : {"release", "preview"}) {
    if (!archiver.contains(channel) || !archiver[channel].is_object()) continue;
    const bool preview = std::string(channel) == "preview";
    for (auto it = archiver[channel].begin(); it != archiver[channel].end(); ++it) {
      const std::string raw_id = trim_ascii(it.key());
      if (raw_id.empty() || raw_id.size() > 48 || !it.value().is_object()) continue;
      const std::string id = bedrock_archiver_display_id(raw_id, preview, versions);
      if (id.empty() || id.size() > 32 || versions.contains(id)) continue;
      const auto& entry = it.value();
      if (!entry.contains("Archs") || !entry["Archs"].is_object()) continue;
      const auto& archs = entry["Archs"];
      const nlohmann::json* x64 = nullptr;
      if (archs.contains("x64") && archs["x64"].is_object()) x64 = &archs["x64"];
      else if (archs.contains("x86") && archs["x86"].is_object()) x64 = &archs["x86"];
      if (x64 == nullptr) continue;
      const auto json_text = [](const nlohmann::json& object, const char* key) -> std::string {
        if (!object.is_object() || !object.contains(key) || !object[key].is_string()) return "";
        return object[key].get<std::string>();
      };
      std::string file_name = json_text(*x64, "FileName");
      std::string md5;
      if (x64->contains("Hashes") && (*x64)["Hashes"].is_object()) {
        md5 = json_text((*x64)["Hashes"], "MD5");
      }
      nlohmann::json update_ids = nlohmann::json::array();
      if (x64->contains("UpdateIds") && (*x64)["UpdateIds"].is_array()) {
        for (const auto& update_id : (*x64)["UpdateIds"]) {
          if (update_id.is_string() && !trim_ascii(update_id.get<std::string>()).empty()) {
            update_ids.push_back(trim_ascii(update_id.get<std::string>()));
          }
        }
      }
      if (!update_ids.empty()) {
        std::vector<std::string> metadata_ids;
        for (const auto& update_id : update_ids) metadata_ids.push_back(update_id.get<std::string>());
        const bool msixvc = text_ends_with_case_insensitive(file_name, ".msixvc");
        nlohmann::json synthetic = {
            {"ID", id},
            {"Type", preview ? "Preview" : "Release"},
            {"BuildType", msixvc ? "GDK" : "UWP"},
            {"Date", ""},
            {"Variations", nlohmann::json::array({{{"Arch", "x64"}, {"MetaData", metadata_ids}, {"MD5", md5}, {"FileName", file_name}}})},
        };
        versions[id] = std::move(synthetic);
        ++added;
      }
    }
  }
  (void)added;
}

bool mcappx_load_data(const AclCore* core, bool refresh, nlohmann::json& data) {
  std::error_code ec;
  const fs::path cache_path = acl_dir(core) / "cache" / kMcAppxCacheFile;
  auto read_cache = [&]() -> bool {
    if (!fs::is_regular_file(cache_path, ec)) {
      return false;
    }
    std::ifstream input(cache_path, std::ios::binary);
    nlohmann::json parsed = nlohmann::json::parse(input, nullptr, false);
    if (parsed.is_discarded() || !parsed.is_object() || !parsed.contains("From_mcappx.com") ||
        !parsed["From_mcappx.com"].is_object()) {
      return false;
    }
    data = std::move(parsed);
    return true;
  };
  if (!refresh && read_cache()) {
    bedrock_archiver_merge(core, refresh, data);
    return true;
  }
  const std::array<const char*, 2> feed_urls = {{
      "https://data.mcappx.com/v2/bedrock.json",
      "https://api.chlna6666.com/api/v1/bedrock/mcappx",
  }};
  for (const char* feed_url : feed_urls) {
    HttpResponse response;
    std::string error;
    if (!http_send("GET", feed_url, "", {"Accept: application/json", "User-Agent: mcappx_developer"}, response, error) ||
        response.status < 200 || response.status >= 300) {
      continue;
    }
    nlohmann::json parsed = nlohmann::json::parse(response.body, nullptr, false);
    if (parsed.is_discarded() || !parsed.is_object() || !parsed.contains("From_mcappx.com") ||
        !parsed["From_mcappx.com"].is_object()) {
      continue;
    }
    fs::create_directories(cache_path.parent_path(), ec);
    const fs::path temp_path = path_utf8(cache_path) + ".tmp";
    {
      std::ofstream output(temp_path, std::ios::binary | std::ios::trunc);
      if (output) {
        output << response.body;
      }
    }
    fs::remove(cache_path, ec);
    ec.clear();
    fs::rename(temp_path, cache_path, ec);
    if (ec) {
      fs::remove(temp_path, ec);
    }
    data = std::move(parsed);
    bedrock_archiver_merge(core, refresh, data);
    return true;
  }
  if (read_cache()) {
    bedrock_archiver_merge(core, refresh, data);
    return true;
  }
  return false;
}

std::vector<std::string> bedrock_mirrors_for_url(const std::string& url) {
  std::vector<std::string> mirrors;
  if (!valid_bedrock_cdn_url(url)) {
    return mirrors;
  }
  const std::string lower = to_lower_ascii(url);
  std::string path;
  const std::size_t scheme = url.find("://");
  const std::size_t slash = scheme == std::string::npos ? std::string::npos : url.find('/', scheme + 3);
  if (slash != std::string::npos) {
    path = url.substr(slash);
  }
  if (lower.find(".xboxlive.") != std::string::npos && !path.empty() &&
      path.find_first_of("\r\n\"'`$\\ ") == std::string::npos) {
    for (const char* root : {"http://d1.xboxlive.cn", "http://d2.xboxlive.cn", "http://assets2.xboxlive.cn",
                             "http://assets1.xboxlive.com", "http://assets2.xboxlive.com", "http://d1.xboxlive.com",
                             "http://d2.xboxlive.com"}) {
      const std::string candidate = std::string(root) + path;
      if (valid_bedrock_cdn_url(candidate) && std::find(mirrors.begin(), mirrors.end(), candidate) == mirrors.end()) {
        mirrors.push_back(candidate);
      }
    }
  }
  if (std::find(mirrors.begin(), mirrors.end(), url) == mirrors.end()) {
    mirrors.push_back(url);
  }
  return mirrors;
}

std::string bedrock_sanitize_id(const std::string& id) {
  std::string result;
  result.reserve(id.size());
  for (const unsigned char ch : id) {
    if ((ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || ch == '.' || ch == '-') {
      result.push_back(static_cast<char>(ch));
    } else {
      result.push_back('_');
    }
  }
  return result.empty() ? std::string("package") : result;
}

std::string bedrock_url_basename(const std::string& url) {
  std::string path = url;
  const std::size_t query = path.find('?');
  if (query != std::string::npos) {
    path.resize(query);
  }
  return gdk_basename(path);
}

nlohmann::json bedrock_resolved_from_url(const std::string& url, const std::string& catalog_id,
                                         const std::string& version, const std::string& channel,
                                         const std::string& family_hint, const std::string& md5,
                                         const std::string& source, const std::string& package_name_override = "",
                                         std::uint64_t package_size = 0) {
  const std::vector<std::string> mirrors = bedrock_mirrors_for_url(url);
  if (mirrors.empty()) {
    return {{"found", false}};
  }
  std::string package_name = package_name_override;
  if (package_name.empty() || package_name.find('/') != std::string::npos || package_name.find('\\') != std::string::npos) {
    package_name = bedrock_url_basename(mirrors.front());
  }
  if (package_name.empty() || package_name.find('/') != std::string::npos || package_name.find('\\') != std::string::npos) {
    const std::string lower = to_lower_ascii(url);
    const bool has_ext = lower.size() > 5 && (lower.rfind(".appx") != std::string::npos || lower.rfind(".msix") != std::string::npos);
    package_name = "Microsoft.Minecraft_" + bedrock_sanitize_id(catalog_id) + (has_ext ? ".appx" : ".msixvc");
  }
  std::string family = gdk_family_name(package_name);
  if (family.empty()) {
    family = family_hint.empty() ? "Microsoft.MinecraftUWP_8wekyb3d8bbwe" : family_hint;
  }
  nlohmann::json resolved = {
      {"found", true},
      {"gdkVersion", version.empty() ? catalog_id : version},
      {"channel", channel.empty() ? "release" : channel},
      {"packageName", package_name},
      {"familyName", family},
      {"applicationId", "App"},
      {"mirrors", mirrors},
      {"md5", md5},
      {"source", source.empty() ? "mcappx" : source},
  };
  if (package_size > 0) {
    resolved["size"] = package_size;
  }
  return resolved;
}

std::string bedrock_xml_unescape(std::string value) {
  const std::pair<const char*, const char*> replacements[] = {
      {"&amp;", "&"}, {"&lt;", "<"}, {"&gt;", ">"}, {"&quot;", "\""}, {"&apos;", "'"}};
  for (const auto& pair : replacements) {
    std::size_t pos = 0;
    while ((pos = value.find(pair.first, pos)) != std::string::npos) {
      value.replace(pos, std::strlen(pair.first), pair.second);
      pos += std::strlen(pair.second);
    }
  }
  return value;
}

std::string bedrock_percent_decode(const std::string& value) {
  std::string output;
  output.reserve(value.size());
  for (std::size_t index = 0; index < value.size(); ++index) {
    if (value[index] == '%' && index + 2 < value.size()) {
      const auto hex = [](char ch) -> int {
        if (ch >= '0' && ch <= '9') return ch - '0';
        if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
        if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
        return -1;
      };
      const int high = hex(value[index + 1]);
      const int low = hex(value[index + 2]);
      if (high >= 0 && low >= 0) {
        output.push_back(static_cast<char>((high << 4) | low));
        index += 2;
        continue;
      }
    }
    output.push_back(value[index]);
  }
  return output;
}

std::string bedrock_content_disposition_filename(const std::string& disposition) {
  std::string value = trim_ascii(disposition);
  if (value.empty()) {
    return {};
  }
  const std::string lower = to_lower_ascii(value);
  std::string filename;
  const std::size_t star = lower.find("filename*=");
  if (star != std::string::npos) {
    std::string part = value.substr(star + 10);
    const std::size_t semi = part.find(';');
    if (semi != std::string::npos) {
      part.resize(semi);
    }
    part = trim_ascii(part);
    if (part.size() >= 2 && (part.front() == '"' || part.front() == '\'')) {
      const char quote = part.front();
      if (part.back() == quote) {
        part = part.substr(1, part.size() - 2);
      }
    }
    const std::size_t encoded = part.find("''");
    if (encoded != std::string::npos) {
      part = part.substr(encoded + 2);
    }
    filename = bedrock_percent_decode(part);
  }
  if (filename.empty()) {
    const std::size_t plain = lower.find("filename=");
    if (plain != std::string::npos) {
      std::string part = value.substr(plain + 9);
      const std::size_t semi = part.find(';');
      if (semi != std::string::npos) {
        part.resize(semi);
      }
      part = trim_ascii(part);
      if (part.size() >= 2 && part.front() == '"' && part.back() == '"') {
        part = part.substr(1, part.size() - 2);
      }
      filename = part;
    }
  }
  const std::size_t slash = filename.find_last_of("/\\");
  if (slash != std::string::npos) {
    filename = filename.substr(slash + 1);
  }
  std::string sanitized;
  sanitized.reserve(filename.size());
  for (const unsigned char ch : filename) {
    if ((ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || ch == '.' || ch == '-' ||
        ch == '_') {
      sanitized.push_back(static_cast<char>(ch));
    } else {
      sanitized.push_back('_');
    }
  }
  if (sanitized.size() > 180) {
    sanitized.resize(180);
  }
  return sanitized;
}

bool bedrock_package_file_name(const std::string& filename) {
  const std::string lower = to_lower_ascii(filename);
  for (const char* suffix : {".appx", ".appxbundle", ".msix", ".msixbundle", ".eappx", ".emsix", ".msixvc"}) {
    const std::size_t length = std::strlen(suffix);
    if (lower.size() > length && lower.compare(lower.size() - length, length, suffix) == 0) {
      return true;
    }
  }
  return false;
}

bool bedrock_probe_remote_package(const std::string& url, std::string& filename, std::uint64_t& total_size) {
  filename.clear();
  total_size = 0;
  if (url.empty() || url.find_first_of("\r\n") != std::string::npos) {
    return false;
  }
  static std::atomic<unsigned long long> probe_counter{0};
  std::error_code ec;
  const fs::path headers_path = fs::temp_directory_path() / ("acl-bedrock-probe-" + std::to_string(probe_counter.fetch_add(1) + 1) + ".txt");
  fs::remove(headers_path, ec);
#ifdef _WIN32
  const std::string devnull = "NUL";
  const std::string redirect = " >NUL 2>NUL";
  const std::string quoted_url = shell_quote_double(url);
  const std::string quoted_headers = shell_quote_double(path_utf8(headers_path));
#else
  const std::string devnull = "/dev/null";
  const std::string redirect = " >/dev/null 2>&1";
  const std::string quoted_url = shell_quote_single(url);
  const std::string quoted_headers = shell_quote_single(path_utf8(headers_path));
#endif
  const std::string command = "curl -sS -L --connect-timeout 10 --max-time 25 --range 0-0 -D " + quoted_headers + " -o " +
                              devnull + " " + quoted_url + redirect;
  const int status = run_shell_command(command.c_str());
  if (status != 0 || !fs::is_regular_file(headers_path, ec)) {
    fs::remove(headers_path, ec);
    return false;
  }
  int http_status = 0;
  std::string disposition;
  std::uint64_t size = 0;
  {
    std::ifstream input(headers_path, std::ios::binary);
    std::string line;
    while (std::getline(input, line)) {
      if (!line.empty() && line.back() == '\r') {
        line.pop_back();
      }
      if (line.empty()) {
        continue;
      }
      if (line.rfind("HTTP/", 0) == 0) {
        const std::size_t space = line.find(' ');
        if (space != std::string::npos) {
          http_status = std::atoi(trim_ascii(line.substr(space + 1, 4)).c_str());
        }
        continue;
      }
      const std::size_t colon = line.find(':');
      if (colon == std::string::npos) {
        continue;
      }
      const std::string key = to_lower_ascii(trim_ascii(line.substr(0, colon)));
      const std::string value = trim_ascii(line.substr(colon + 1));
      if (key == "content-disposition") {
        disposition = value;
      } else if (key == "content-range") {
        const std::size_t slash = value.rfind('/');
        if (slash != std::string::npos) {
          std::uint64_t parsed = 0;
          if (parse_unsigned_decimal(trim_ascii(value.substr(slash + 1)), parsed) && parsed > 0) {
            size = parsed;
          }
        }
      } else if (key == "content-length") {
        std::uint64_t parsed = 0;
        if (parse_unsigned_decimal(value, parsed) && parsed > 0 && (size == 0 || http_status == 200)) {
          size = parsed;
        }
      }
    }
  }
  fs::remove(headers_path, ec);
  if (http_status != 200 && http_status != 206) {
    return false;
  }
  filename = bedrock_content_disposition_filename(disposition);
  total_size = size;
  return !filename.empty();
}
bool store_resolve_update_url(const std::string& update_id, std::string& url, std::string& package_name,
                              std::uint64_t& package_size, std::string& error_message) {
  if (update_id.size() < 8 || update_id.find_first_not_of("0123456789abcdefABCDEF-") != std::string::npos) {
    error_message = "更新标识无效";
    return false;
  }
  const std::string body =
      "<s:Envelope xmlns:a=\"http://www.w3.org/2005/08/addressing\" xmlns:s=\"http://www.w3.org/2003/05/soap-envelope\">"
      "<s:Header><a:Action s:mustUnderstand=\"1\">http://www.microsoft.com/SoftwareDistribution/Server/ClientWebService/GetExtendedUpdateInfo2</a:Action>"
      "<a:MessageID>urn:uuid:a68d4c75-ab85-4ca8-87db-136d281a2e28</a:MessageID>"
      "<a:To s:mustUnderstand=\"1\">https://fe3.delivery.mp.microsoft.com/ClientWebService/client.asmx/secured</a:To>"
      "<o:Security s:mustUnderstand=\"1\" xmlns:o=\"http://docs.oasis-open.org/wss/2004/01/oasis-200401-wss-wssecurity-secext-1.0.xsd\">"
      "<Timestamp xmlns=\"http://docs.oasis-open.org/wss/2004/01/oasis-200401-wss-wssecurity-utility-1.0.xsd\">"
      "<Created>2019-01-01T00:00:00.000Z</Created><Expires>2100-01-01T00:00:00.000Z</Expires></Timestamp>"
      "<wuws:WindowsUpdateTicketsToken wsu:id=\"ClientMSA\" "
      "xmlns:wsu=\"http://docs.oasis-open.org/wss/2004/01/oasis-200401-wss-wssecurity-utility-1.0.xsd\" "
      "xmlns:wuws=\"http://schemas.microsoft.com/msus/2014/10/WindowsUpdateAuthorization\">"
      "<TicketType Name=\"AAD\" Version=\"1.0\" Policy=\"MBI_SSL\"/></wuws:WindowsUpdateTicketsToken></o:Security></s:Header>"
      "<s:Body><GetExtendedUpdateInfo2 xmlns=\"http://www.microsoft.com/SoftwareDistribution/Server/ClientWebService\"><updateIDs>"
      "<UpdateIdentity><UpdateID>" + update_id + "</UpdateID><RevisionNumber>1</RevisionNumber></UpdateIdentity></updateIDs>"
      "<infoTypes><XmlUpdateFragmentType>FileUrl</XmlUpdateFragmentType></infoTypes>"
      "<deviceAttributes>E:BranchReadinessLevel=CBB&amp;OSArchitecture=AMD64&amp;App=WU&amp;InstallationType=Client&amp;AppVer=10.0.17134.471&amp;OSVersion=10.0.17134.472&amp;DeviceFamily=Windows.Desktop</deviceAttributes>"
      "</GetExtendedUpdateInfo2></s:Body></s:Envelope>";
  const std::vector<std::string> headers = {"Accept: application/soap+xml",
                                            "Content-Type: application/soap+xml; charset=utf-8",
                                            "User-Agent: Windows-Update-Agent/10.0.10011.16384 Client-Protocol/1.81"};
  for (int attempt = 0; attempt < 2; ++attempt) {
    HttpResponse response;
    std::string transport_error;
    if (!http_send("POST", "https://fe3.delivery.mp.microsoft.com/ClientWebService/Client.asmx/secured", body, headers,
                   response, transport_error, 10, 30)) {
      error_message = transport_error.empty() ? "无法连接微软商店服务" : transport_error;
      continue;
    }
    if (response.status != 200) {
      error_message = "微软商店服务返回 HTTP " + std::to_string(response.status);
      continue;
    }
    std::vector<std::string> candidates;
    std::size_t search_from = 0;
    while (true) {
      const std::size_t open = response.body.find("<Url>", search_from);
      if (open == std::string::npos) {
        break;
      }
      const std::size_t close = response.body.find("</Url>", open + 5);
      if (close == std::string::npos) {
        break;
      }
      std::string candidate = trim_ascii(bedrock_xml_unescape(response.body.substr(open + 5, close - open - 5)));
      if (valid_bedrock_cdn_url(candidate)) {
        candidates.push_back(std::move(candidate));
      }
      search_from = close + 6;
    }
    if (candidates.empty()) {
      error_message = "微软商店未返回可用的下载地址";
      continue;
    }
    std::string fallback_url;
    std::string fallback_name;
    std::uint64_t fallback_size = 0;
    const std::size_t probe_count = std::min<std::size_t>(candidates.size(), 8);
    for (std::size_t index = 0; index < probe_count; ++index) {
      std::string candidate_name;
      std::uint64_t candidate_size = 0;
      if (!bedrock_probe_remote_package(candidates[index], candidate_name, candidate_size)) {
        continue;
      }
      if (!bedrock_package_file_name(candidate_name)) {
        continue;
      }
      if (text_ends_with_case_insensitive(candidate_name, ".msixvc")) {
        if (fallback_url.empty()) {
          fallback_url = candidates[index];
          fallback_name = candidate_name;
          fallback_size = candidate_size;
        }
        continue;
      }
      url = candidates[index];
      package_name = candidate_name;
      package_size = candidate_size;
      return true;
    }
    if (!fallback_url.empty()) {
      url = fallback_url;
      package_name = fallback_name;
      package_size = fallback_size;
      return true;
    }
    error_message = "微软商店未返回可用的安装包地址";
  }
  return false;
}

nlohmann::json mcappx_resolve_package(const nlohmann::json& data, const std::string& catalog_id) {
  if (!data.is_object() || !data.contains("From_mcappx.com") || !data["From_mcappx.com"].is_object()) {
    return {{"found", false}};
  }
  const auto& versions = data["From_mcappx.com"];
  if (!versions.contains(catalog_id) || !versions[catalog_id].is_object()) {
    return {{"found", false}};
  }
  const auto& item = versions[catalog_id];
  if (!item.contains("Variations") || !item["Variations"].is_array()) {
    return {{"found", false}};
  }
  const nlohmann::json* chosen = nullptr;
  for (const char* arch : {"x64", "x86"}) {
    for (const auto& variation : item["Variations"]) {
      if (!variation.is_object() || variation.value("Arch", "") != arch) {
        continue;
      }
      if (variation.contains("MetaData") && variation["MetaData"].is_array() && !variation["MetaData"].empty() &&
          variation["MetaData"][0].is_string() && !variation["MetaData"][0].get<std::string>().empty()) {
        chosen = &variation;
        break;
      }
    }
    if (chosen != nullptr) {
      break;
    }
  }
  if (chosen == nullptr) {
    return {{"found", false}};
  }
  nlohmann::json metadata_ids = nlohmann::json::array();
  if (chosen->contains("MetaData") && (*chosen)["MetaData"].is_array()) {
    for (const auto& metadata_item : (*chosen)["MetaData"]) {
      if (metadata_item.is_string()) {
        const std::string value = trim_ascii(metadata_item.get<std::string>());
        if (!value.empty() && std::find(metadata_ids.begin(), metadata_ids.end(), value) == metadata_ids.end()) {
          metadata_ids.push_back(value);
        }
      }
    }
  }
  if (metadata_ids.empty()) {
    return {{"found", false}};
  }
  const std::string metadata_url = metadata_ids[0].get<std::string>();
  const std::string version = item.value("ID", catalog_id);
  const std::string type = item.value("Type", "Release");
  const std::string build_type = item.value("BuildType", "UWP");
  const std::string channel = type == "Release" ? "release" : (type == "Preview" ? "preview" : "beta");
  const std::string family_hint = (type == "Preview" || type == "Beta") ? "Microsoft.MinecraftWindowsBeta_8wekyb3d8bbwe"
                                                                            : "Microsoft.MinecraftUWP_8wekyb3d8bbwe";
  const std::string md5 = chosen->value("MD5", "");
  const std::string lower = to_lower_ascii(metadata_url);
  const bool gdk = build_type == "GDK";
  if (lower.rfind("http://", 0) == 0 || lower.rfind("https://", 0) == 0) {
    nlohmann::json resolved = bedrock_resolved_from_url(metadata_url, catalog_id, version, channel, family_hint, md5, "mcappx");
    resolved["buildType"] = build_type;
    return resolved;
  }
  nlohmann::json resolved = {
      {"found", true},
      {"needsResolve", true},
      {"updateId", metadata_url},
      {"updateIds", metadata_ids},
      {"buildType", build_type},
      {"gdkVersion", version},
      {"channel", channel},
      {"packageName", "Microsoft.Minecraft_" + bedrock_sanitize_id(catalog_id) + (gdk ? ".msixvc" : ".appx")},
      {"familyName", family_hint},
      {"applicationId", "App"},
      {"md5", md5},
      {"source", "mcappx-store"},
  };
  return resolved;
}

nlohmann::json gdk_resolve_package(const nlohmann::json& links, const std::string& catalog_id) {
  const std::string release_prefix = catalog_id + ".";
  const std::string modern_prefix = "1." + catalog_id + ".";
  std::string best_key;
  std::string best_channel;
  for (const char* channel : {"release", "preview"}) {
    if (!links.contains(channel) || !links[channel].is_object()) {
      continue;
    }
    for (auto it = links[channel].begin(); it != links[channel].end(); ++it) {
      const std::string key = it.key();
      const bool matches = key.rfind(release_prefix, 0) == 0 || key.rfind(modern_prefix, 0) == 0;
      if (!matches || !it.value().is_array() || it.value().empty()) {
        continue;
      }
      if (best_key.empty() || gdk_version_compare(key, best_key) > 0) {
        best_key = key;
        best_channel = channel;
      }
    }
    if (!best_key.empty()) {
      break;
    }
  }
  if (best_key.empty()) {
    return {{"found", false}};
  }
  std::vector<std::string> listed;
  for (const auto& entry : links[best_channel][best_key]) {
    if (entry.is_string()) {
      const std::string url = entry.get<std::string>();
      if (valid_bedrock_cdn_url(url)) {
        listed.push_back(url);
      }
    }
  }
  if (listed.empty()) {
    return {{"found", false}};
  }
  std::string path;
  const std::string first = listed.front();
  const std::size_t scheme = first.find("://");
  const std::size_t slash = scheme == std::string::npos ? std::string::npos : first.find('/', scheme + 3);
  if (slash != std::string::npos) {
    path = first.substr(slash);
  }
  if (path.empty() || path[0] != '/' || path.find_first_of("\r\n\"'`$\\ ") != std::string::npos) {
    return {{"found", false}};
  }
  std::vector<std::string> mirrors;
  const std::string first_lower = to_lower_ascii(listed.front());
  if (first_lower.find(".xboxlive.") != std::string::npos) {
    for (const char* root : {"http://d1.xboxlive.cn", "http://d2.xboxlive.cn", "http://assets2.xboxlive.cn",
                             "http://assets1.xboxlive.com", "http://assets2.xboxlive.com", "http://d1.xboxlive.com",
                             "http://d2.xboxlive.com"}) {
      const std::string url = std::string(root) + path;
      if (valid_bedrock_cdn_url(url) && std::find(mirrors.begin(), mirrors.end(), url) == mirrors.end()) {
        mirrors.push_back(url);
      }
    }
  }
  for (const auto& url : listed) {
    if (std::find(mirrors.begin(), mirrors.end(), url) == mirrors.end()) {
      mirrors.push_back(url);
    }
  }
  const std::string package_name = gdk_basename(listed.front());
  return {
      {"found", true},
      {"gdkVersion", best_key},
      {"channel", best_channel},
      {"packageName", package_name},
      {"familyName", gdk_family_name(package_name)},
      {"applicationId", "App"},
      {"mirrors", mirrors},
  };
}

void attach_gdk_install_info(const AclCore* core, bool refresh, const nlohmann::json* mcappx, nlohmann::json& versions,
                             bool& available) {
  available = false;
  nlohmann::json links;
  const bool has_links = gdk_load_links(core, refresh, links);
  int count = 0;
  for (auto& item : versions) {
    if (!item.is_object() || !item.contains("id") || !item["id"].is_string()) {
      continue;
    }
    const std::string id = item["id"].get<std::string>();
    nlohmann::json resolved = {{"found", false}};
    if (mcappx != nullptr) {
      resolved = mcappx_resolve_package(*mcappx, id);
    }
    if (!resolved.value("found", false) && has_links) {
      resolved = gdk_resolve_package(links, id);
    }
    const bool found = resolved.value("found", false);
    std::string build_type = resolved.value("buildType", "");
    const std::string package_name = resolved.value("packageName", "");
    const bool msixvc = text_ends_with_case_insensitive(package_name, ".msixvc");
    if (build_type.empty()) {
      build_type = msixvc ? "GDK" : "UWP";
    }
    const bool installable = found;
    item["directInstall"] = installable;
    item["buildType"] = build_type;
    if (found) {
      item["gdkVersion"] = resolved.value("gdkVersion", "");
      item["packageName"] = package_name;
      item["packageFamilyName"] = resolved.value("familyName", "");
      item["directChannel"] = resolved.value("channel", "release");
      item["directSource"] = resolved.value("source", "microsoft-cdn");
      item["directNeedsResolve"] = resolved.value("needsResolve", false);
      item["requiresStore"] = false;
      item["installMethod"] = (msixvc || build_type == "GDK") ? "gdk" : "uwp";
      ++count;
    }
  }
  available = count > 0;
}

std::string gdk_curl_quote(const std::string& value) {
#ifdef _WIN32
  return shell_quote_double(value);
#else
  return shell_quote_single(value);
#endif
}

bool gdk_probe_mirror(const std::string& url, std::uint64_t& total_size, long long& latency_ms) {
  total_size = 0;
  latency_ms = 0;
  if (!valid_bedrock_cdn_url(url)) {
    return false;
  }
  static std::atomic<std::uint64_t> probe_counter{0};
  std::error_code ec;
  const fs::path headers = fs::temp_directory_path() /
                           ("acl-gdk-probe-" + std::to_string(probe_counter.fetch_add(1) + 1) + ".txt");
  fs::remove(headers, ec);
#ifdef _WIN32
  const std::string devnull = "NUL";
  const std::string redirect = " >NUL 2>NUL";
#else
  const std::string devnull = "/dev/null";
  const std::string redirect = " >/dev/null 2>&1";
#endif
  const std::string command = "curl -sS -L --connect-timeout 5 --max-time 10 --range 0-0 -D " +
                              gdk_curl_quote(path_utf8(headers)) + " -o " + devnull + " " + gdk_curl_quote(url) + redirect;
  const auto started = std::chrono::steady_clock::now();
  const int status = run_shell_command(command.c_str());
  latency_ms = static_cast<long long>(
      std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - started).count());
  bool ok = status == 0 && fs::is_regular_file(headers, ec);
  if (ok) {
    std::ifstream input(headers, std::ios::binary);
    std::string line;
    while (std::getline(input, line)) {
      if (!line.empty() && line.back() == '\r') {
        line.pop_back();
      }
      const std::string lower = to_lower_ascii(line);
      if (lower.rfind("content-range:", 0) == 0) {
        const std::size_t slash = line.rfind('/');
        std::uint64_t parsed = 0;
        if (slash != std::string::npos && parse_unsigned_decimal(line.substr(slash + 1), parsed) && parsed > 0) {
          total_size = parsed;
          break;
        }
      }
    }
    if (total_size == 0) {
      std::uint64_t length = 0;
      if (read_header_size(headers, "content-length:", length) && length > 1) {
        total_size = length;
      }
    }
  }
  fs::remove(headers, ec);
  return ok;
}

bool gdk_download_package(AclCore* core, const std::string& catalog_id, const std::string& gdk_version,
                          const nlohmann::json& resolved, const fs::path& target, std::uint64_t& total_size,
                          std::string& used_mirror, std::uint64_t& downloaded_bytes, AclResult& error,
                          const std::string& source) {
  std::vector<std::string> mirrors;
  if (resolved.contains("mirrors") && resolved["mirrors"].is_array()) {
    for (const auto& item : resolved["mirrors"]) {
      if (item.is_string() && valid_bedrock_cdn_url(item.get<std::string>())) {
        mirrors.push_back(item.get<std::string>());
      }
    }
  }
  if (mirrors.empty()) {
    error = failure(kDownloadFailed, "DOWNLOAD_FAILED", "没有可用的基岩版官方下载地址");
    return false;
  }
  std::error_code ec;
  fs::create_directories(target.parent_path(), ec);
  if (ec) {
    error = failure(kDirCreateFailed, "DIR_CREATE_FAILED", "无法创建基岩版版本目录");
    return false;
  }
  total_size = 0;
  emit_event(core, "bedrock.game.progress", {{"id", catalog_id}, {"gdkVersion", gdk_version}, {"phase", "downloading"},
                                             {"percent", 0}, {"downloadedBytes", 0}, {"totalBytes", 0},
                                             {"label", "正在连接下载源"}, {"source", source}});
  auto is_cn = [](const std::string& url) {
    const std::string lower = to_lower_ascii(url);
    return lower.find(".xboxlive.cn") != std::string::npos || lower.find("//xboxlive.cn") != std::string::npos;
  };
  auto is_delivery = [](const std::string& url) {
    const std::string lower = to_lower_ascii(url);
    return lower.find("delivery.mp.microsoft.com") != std::string::npos ||
           lower.find("xboxlive.com") != std::string::npos;
  };
  auto source_rank = [&](const std::string& url) {
    const bool cn = is_cn(url);
    const bool delivery = is_delivery(url);
    if (source == "xbox-cn") {
      if (cn) return 0;
      if (delivery) return 1;
      return 2;
    }
    if (source == "official") {
      if (delivery && !cn) return 0;
      if (!cn) return 1;
      return 2;
    }
    
    
    if (cn) return 0;
    if (delivery) return 1;
    return 2;
  };
  std::vector<std::string> ordered = mirrors;
  std::stable_sort(ordered.begin(), ordered.end(), [&](const std::string& left, const std::string& right) {
    return source_rank(left) < source_rank(right);
  });
  ordered.erase(std::unique(ordered.begin(), ordered.end()), ordered.end());
  if (ordered.empty()) {
    ordered = mirrors;
  }
  for (const auto& mirror : ordered) {
    std::uint64_t size = 0;
    long long latency = 0;
    if (gdk_probe_mirror(mirror, size, latency) && size > 0) {
      total_size = size;
      break;
    }
  }
  if (g_bedrock_install_cancel.load()) {
    error = failure(kCancelledError, "CANCELLED", "download cancelled");
    return false;
  }
  const fs::path part_legacy = path_utf8(target) + ".download";
  fs::remove(part_legacy, ec);
  if (fs::is_regular_file(target, ec)) {
    const std::uint64_t existing = fs::file_size(target, ec);
    if (!ec && existing > 0 && (total_size == 0 || existing == total_size)) {
      downloaded_bytes = existing;
      used_mirror = ordered.front();
      emit_event(core, "bedrock.game.progress", {{"id", catalog_id}, {"gdkVersion", gdk_version}, {"phase", "downloading"},
                                                 {"percent", 100.0}, {"downloadedBytes", existing},
                                                 {"totalBytes", total_size > 0 ? total_size : existing},
                                                 {"speedBytesPerSecond", 0}, {"mirror", used_mirror}});
      return true;
    }
  }
  BatchTask task;
  task.target = path_utf8(target);
  task.sha1 = "";
  task.size = total_size;
  task.url = ordered.front();
  if (ordered.size() > 1) {
    task.alt_url = ordered[1];
    for (std::size_t index = 2; index < ordered.size(); ++index) {
      task.extra_urls.push_back(ordered[index]);
    }
  }
  std::string download_error;
  std::uint64_t last_emit_at = 0;
  const bool ok = run_batch_downloads(
      {task}, acl_dir(core) / "cache" / "curl", download_error, effective_download_concurrency(core),
      [&](std::uint64_t downloaded, std::uint64_t total, double speed) {
        if (total_size == 0 && total > 0) {
          total_size = total;
        }
        double percent = 0.0;
        if (total_size > 0) {
          percent = std::min(100.0, static_cast<double>(downloaded) * 100.0 / static_cast<double>(total_size));
        }
        emit_event(core, "bedrock.game.progress", {{"id", catalog_id}, {"gdkVersion", gdk_version}, {"phase", "downloading"},
                                                   {"percent", percent}, {"downloadedBytes", downloaded},
                                                   {"totalBytes", total_size},
                                                   {"speedBytesPerSecond", static_cast<std::uint64_t>(std::max(0.0, speed))},
                                                   {"mirror", used_mirror.empty() ? ordered.front() : used_mirror},
                                                   {"source", source}});
        last_emit_at = downloaded;
      },
      effective_download_speed_limit(core), &g_bedrock_install_cancel, nullptr);
  (void)last_emit_at;
  if (!ok) {
    const bool cancelled = download_error.find("cancelled") != std::string::npos;
    error = failure(cancelled ? kCancelledError : kDownloadFailed, cancelled ? "CANCELLED" : "DOWNLOAD_FAILED",
                    cancelled ? "download cancelled" : ("基岩版下载失败" + (download_error.empty() ? std::string() : "：" + download_error)));
    return false;
  }
  std::uint64_t final_bytes = 0;
  if (fs::is_regular_file(target, ec)) {
    final_bytes = fs::file_size(target, ec);
    if (ec) final_bytes = 0;
  }
  if (final_bytes == 0) {
    error = failure(kDownloadFailed, "DOWNLOAD_FAILED", "基岩版安装包写入失败");
    return false;
  }
  if (total_size == 0) {
    total_size = final_bytes;
  }
  downloaded_bytes = final_bytes;
  used_mirror = ordered.front();
  emit_event(core, "bedrock.game.progress", {{"id", catalog_id}, {"gdkVersion", gdk_version}, {"phase", "downloading"},
                                             {"percent", 100.0}, {"downloadedBytes", final_bytes},
                                             {"totalBytes", total_size}, {"speedBytesPerSecond", 0},
                                             {"mirror", used_mirror}, {"source", source}});
  return true;
}

#ifdef _WIN32
void emit_bedrock_stage(AclCore* core, const std::string& id, const std::string& gdk_version, const char* phase,
                        double percent, const std::string& label, const std::string& message = "") {
  nlohmann::json payload = {{"id", id},    {"gdkVersion", gdk_version}, {"phase", phase},
                            {"percent", percent}, {"downloadedBytes", 0},   {"totalBytes", 0},
                            {"speedBytesPerSecond", 0}, {"mirror", ""},     {"label", label}};
  if (!message.empty()) payload["message"] = message;
  emit_event(core, "bedrock.game.progress", payload);
}


bool msixvc_error_is_auth(const std::string& code) {
  return code.rfind("ERR_AUTH_", 0) == 0 && code != "ERR_AUTH_UI_UNAVAILABLE";
}

std::string bedrock_msixvc_error_message(const std::string& raw) {
  const std::string code = trim_ascii(raw);
  static const std::pair<const char*, const char*> messages[] = {
      {"ERR_AUTH_INTERACTION_REQUIRED", "需要选择微软商店账号，请在弹出的微软账号面板中登录已购买 Minecraft 的微软账号"},
      {"ERR_AUTH_ACCOUNT_SELECTION", "读取微软商店账号失败，请重新选择微软账号"},
      {"ERR_AUTH_ACCOUNT_CHANGED", "微软商店账号已变化，请重新选择微软账号"},
      {"ERR_AUTH_TIMEOUT", "等待微软账号登录超时，请重新尝试"},
      {"ERR_AUTH_UI_UNAVAILABLE", "无法打开微软账号登录窗口，请重启启动器后重试"},
      {"ERR_AUTH_DEVICE_CACHE", "微软设备授权缓存损坏，请重新选择微软账号后重试"},
      {"ERR_AUTH_DEVICE_PROVISION", "微软设备授权失败，请检查网络后重试"},
      {"ERR_AUTH_DEVICE_TOKEN", "无法连接微软账号服务，请检查网络或代理后重试"},
      {"ERR_AUTH_DEVICE_BUSY", "另一个安装任务正在验证微软账号，请稍后重试"},
      {"ERR_AUTH_BROWSER_STORE_UNAVAILABLE", "Windows 商店账号服务不可用，请确认系统已登录微软账号"},
      {"ERR_AUTH_FAILED", "微软账号验证失败，请重新选择微软账号"},
      {"ERR_AUTH_WAM_NOT_SIGNED_IN", "Windows 没有已登录的微软账号，请在弹出的面板中选择微软账号"},
      {"ERR_LICENSE_NOT_ENTITLED", "当前微软账号没有 Minecraft 基岩版（Windows 版）的购买授权，请使用已购买游戏的微软账号"},
      {"ERR_LICENSE_FULL_REQUIRED", "当前微软账号只返回了试用授权，请确认已购买 Minecraft 基岩版（Windows 版）"},
      {"ERR_LICENSE_MISSING_KEY", "微软商店没有返回此版本的内容密钥，请确认账号拥有该版本授权或删除安装包后重新下载"},
      {"ERR_LICENSE_UNSUPPORTED", "微软商店返回了不受支持的内容授权，请更新启动器后重试"},
      {"ERR_LICENSE_HTTP", "连接微软商店授权服务失败，请检查网络或代理后重试"},
      {"ERR_LICENSE_CATALOG", "读取微软商店商品信息失败，请检查网络后重试"},
      {"ERR_LICENSE_DEVICE_MISMATCH", "该版本授权绑定了其他设备，请重新选择微软账号后重试"},
      {"ERR_MSIXVC_UNSUPPORTED_FORMAT", "这个安装包不是完整的 MSIXVC 文件或格式不受支持，请删除后重新下载该版本"},
      {"ERR_NATIVE_MSIXVC", "基岩版安装包解包失败，请重新下载该版本后重试"},
      {"ERR_TARGET_EXISTS", "目标目录已存在，请关闭占用游戏文件的程序后重试"},
      {"ERR_CANCELED", "已取消安装"},
  };
  for (const auto& item : messages) {
    if (code == item.first) return item.second;
  }
  if (code.empty()) return "基岩版安装失败，请重试";
  if (code.rfind("ERR_", 0) == 0) return "基岩版安装失败（错误码：" + code + "）";
  return code;
}

bool run_msixvc_authorize_stream(AclCore* core, const std::string& id, const std::string& gdk_version,
                                 const fs::path& cache_dir, const fs::path& work_dir, std::string& error_out) {
  std::error_code ec;
  const fs::path helper = acl_dir(core) / "bin" / "msixvc-native.exe";
  if (!fs::is_regular_file(helper, ec)) {
    error_out = "缺少基岩版 GDK 安装组件，请重新下载启动器完整包";
    return false;
  }
  fs::create_directories(cache_dir, ec);
  emit_bedrock_stage(core, id, gdk_version, "authorizing", 92.0, "正在验证微软商店账号");
  const fs::path log_path = work_dir / "msixvc-signin.log";
  fs::remove(log_path, ec);
  std::string spawn_error;
  const long long pid = spawn_server_process(path_utf8(helper), {"-signin", "-cache", path_utf8(cache_dir)},
                                             path_utf8(work_dir), log_path, spawn_error);
  if (pid <= 0) {
    error_out = spawn_error.empty() ? "无法启动微软账号登录窗口" : spawn_error;
    return false;
  }
  while (process_alive(pid)) {
    if (g_bedrock_install_cancel.load()) {
      stop_process_tree(pid);
      error_out = "download cancelled";
      return false;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(150));
  }
  if (g_bedrock_install_cancel.load()) {
    error_out = "download cancelled";
    return false;
  }
  bool ok = false;
  std::string last_error;
  std::ifstream input(log_path, std::ios::binary);
  std::string line;
  while (std::getline(input, line)) {
    line = trim_ascii(line);
    if (line.empty() || line[0] != '{') continue;
    nlohmann::json parsed = nlohmann::json::parse(line, nullptr, false);
    if (parsed.is_discarded() || !parsed.is_object()) continue;
    if (parsed.value("ok", false) == true) ok = true;
    if (parsed.contains("error") && parsed["error"].is_string()) last_error = parsed["error"].get<std::string>();
  }
  if (ok) return true;
  error_out = last_error.empty() ? "ERR_AUTH_FAILED" : last_error;
  return false;
}

bool replace_bedrock_game_dir(const fs::path& staging_dir, const fs::path& game_dir, std::string& error_out) {
  std::error_code ec;
  for (int attempt = 0; attempt < 6; ++attempt) {
    ec.clear();
    fs::remove_all(game_dir, ec);
    ec.clear();
    fs::rename(staging_dir, game_dir, ec);
    if (!ec) return true;
    std::this_thread::sleep_for(std::chrono::milliseconds(180));
  }
  error_out = "无法写入游戏版本目录，请关闭占用游戏文件的程序后重试";
  return false;
}

bool run_msixvc_extract_stream(AclCore* core, const std::string& id, const std::string& gdk_version,
                               const fs::path& package_path, const fs::path& target_dir, std::string& error_out) {
  std::error_code ec;
  const fs::path helper = acl_dir(core) / "bin" / "msixvc-native.exe";
  if (!fs::is_regular_file(helper, ec)) {
    error_out = "缺少基岩版 GDK 安装组件，请重新下载启动器完整包";
    return false;
  }
  fs::remove_all(target_dir, ec);
  fs::create_directories(target_dir.parent_path(), ec);
  const fs::path cache_dir = acl_dir(core) / "cache" / "msixvc-native";
  fs::create_directories(cache_dir, ec);
  const fs::path log_path = target_dir.parent_path() / "msixvc-extract.log";
  fs::remove(log_path, ec);
  const fs::path work_dir = target_dir.parent_path();
  std::string spawn_error;
  const long long pid = spawn_server_process(
      path_utf8(helper),
      {"-cache", path_utf8(cache_dir), "-market", "US", "-require-full=false", path_utf8(package_path),
       path_utf8(target_dir)},
      path_utf8(work_dir), log_path, spawn_error);
  if (pid <= 0) {
    error_out = spawn_error.empty() ? "无法启动基岩版解包组件" : spawn_error;
    return false;
  }
  emit_bedrock_stage(core, id, gdk_version, "extracting", 93.0, "正在解包游戏文件");
  std::ifstream reader;
  std::string buffer;
  std::size_t read_pos = 0;
  std::string last_error;
  auto parse_new = [&]() {
    if (!reader.is_open()) {
      reader.open(log_path, std::ios::binary);
      if (!reader.is_open()) return;
    }
    reader.clear();
    reader.seekg(0, std::ios::end);
    const std::streamoff end_pos = reader.tellg();
    if (end_pos < 0 || static_cast<std::size_t>(end_pos) <= read_pos) return;
    reader.seekg(static_cast<std::streamoff>(read_pos), std::ios::beg);
    std::string chunk(static_cast<std::size_t>(end_pos) - read_pos, '\0');
    reader.read(chunk.data(), static_cast<std::streamsize>(chunk.size()));
    const std::streamsize got = reader.gcount();
    if (got <= 0) return;
    read_pos += static_cast<std::size_t>(got);
    chunk.resize(static_cast<std::size_t>(got));
    buffer += chunk;
    std::size_t newline = 0;
    while ((newline = buffer.find('\n')) != std::string::npos) {
      std::string line = trim_ascii(buffer.substr(0, newline));
      buffer.erase(0, newline + 1);
      if (line.empty() || line[0] != '{') continue;
      nlohmann::json parsed = nlohmann::json::parse(line, nullptr, false);
      if (parsed.is_discarded() || !parsed.is_object()) continue;
      if (parsed.value("stage", "") == "extract") {
        const double total = parsed.value("total", 0.0);
        const double current = parsed.value("bytes", 0.0);
        if (total > 0.0) {
          const double ratio = std::max(0.0, std::min(1.0, current / total));
          const std::uint64_t cur_u = static_cast<std::uint64_t>(std::max(0.0, current));
          const std::uint64_t tot_u = static_cast<std::uint64_t>(std::max(0.0, total));
          emit_event(core, "bedrock.game.progress",
                     {{"id", id}, {"gdkVersion", gdk_version}, {"phase", "extracting"},
                      {"percent", 93.0 + ratio * 5.0}, {"downloadedBytes", cur_u}, {"totalBytes", tot_u},
                      {"speedBytesPerSecond", 0}, {"mirror", ""}, {"label", "正在解包游戏文件"}});
        }
      } else if (parsed.contains("error") && parsed["error"].is_string()) {
        last_error = parsed["error"].get<std::string>();
      }
    }
  };
  while (process_alive(pid)) {
    if (g_bedrock_install_cancel.load()) {
      stop_process_tree(pid);
      error_out = "download cancelled";
      return false;
    }
    parse_new();
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
  }
  parse_new();
  if (g_bedrock_install_cancel.load()) {
    error_out = "download cancelled";
    return false;
  }
  if (!fs::is_regular_file(target_dir / "Minecraft.Windows.exe", ec)) {
    if (!last_error.empty()) {
      error_out = last_error;
    } else {
      std::string tail;
      std::ifstream dump(log_path, std::ios::binary);
      if (dump) {
        std::ostringstream ss;
        ss << dump.rdbuf();
        tail = ss.str();
        if (tail.size() > 600) tail = tail.substr(tail.size() - 600);
        tail = compact_log_line(tail);
      }
      error_out = tail.empty() ? "基岩版解包失败，未生成游戏文件" : ("基岩版解包失败：" + tail);
    }
    return false;
  }
  return true;
}

bool register_bedrock_gdk_folder(const fs::path& version_dir, std::string& error_message, std::string& registered_version,
                                 std::string& family_out, bool& cancelled, std::string* application_id_out = nullptr) {
  std::error_code ec;
  const fs::path game_dir = version_dir / "game";
  const fs::path manifest_path = game_dir / "AppxManifest.xml";
  const fs::path script_path = version_dir / "register-gdk.ps1";
  const fs::path log_path = version_dir / "register-gdk.log";
  fs::remove(log_path, ec);
  const std::string script_text = R"PS(param([string]$GameDir, [string]$VersionDir, [string]$BedrockRoot, [string]$ResultPath)
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
try {
  [Console]::OutputEncoding = New-Object System.Text.UTF8Encoding($false)
  $OutputEncoding = [Console]::OutputEncoding
} catch {}
$script:ResultLines = New-Object System.Collections.Generic.List[string]
function Write-Result([string]$line) { $script:ResultLines.Add($line) | Out-Null }
function Flush-Result {
  try {
    $dir = Split-Path -Parent $ResultPath
    if ($dir -and -not (Test-Path -LiteralPath $dir)) { New-Item -ItemType Directory -Path $dir -Force | Out-Null }
    [System.IO.File]::WriteAllText($ResultPath, (($script:ResultLines -join "`r`n") + "`r`n"), (New-Object System.Text.UTF8Encoding($false)))
  } catch {}
}
function Log([string]$line) { Write-Output $line }
function Esc([string]$v) { if ($null -eq $v) { return '' }; return [System.Security.SecurityElement]::Escape($v) }
function Attr($node, [string]$name) { if ($null -eq $node) { return '' }; return [string]$node.GetAttribute($name) }
function Format-HResult($code) {
  try { return ('0x{0:X8}' -f ([int64]$code -band 0xFFFFFFFF)) } catch { return '' }
}
function Get-ErrorDetail($err) {
  if ($null -eq $err) { return 'unknown error' }
  $ex = $err.Exception
  $text = ''
  if ($null -ne $ex) {
    $text = $ex.GetType().FullName + ': ' + $ex.Message
    $hr = Format-HResult $ex.HResult
    if ($hr) { $text += ' (HRESULT ' + $hr + ')' }
    if ($null -ne $ex.InnerException) {
      $inner = $ex.InnerException
      $text += ' <- ' + $inner.GetType().FullName + ': ' + $inner.Message
      $ihr = Format-HResult $inner.HResult
      if ($ihr) { $text += ' (HRESULT ' + $ihr + ')' }
    }
  } else {
    $text = [string]$err
  }
  return ($text -replace "`r", ' ' -replace "`n", ' | ')
}
function Ensure-DeveloperMode {
  $unlock = 'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\AppModelUnlock'
  $current = $null
  try { $current = (Get-ItemProperty -Path $unlock -Name AllowDevelopmentWithoutDevLicense -ErrorAction SilentlyContinue).AllowDevelopmentWithoutDevLicense } catch {}
  if ($current -eq 1) { return $true }
  try {
    if (-not (Test-Path -Path $unlock)) { New-Item -Path $unlock -Force -ErrorAction Stop | Out-Null }
    New-ItemProperty -Path $unlock -Name AllowDevelopmentWithoutDevLicense -PropertyType DWord -Value 1 -Force -ErrorAction Stop | Out-Null
    New-ItemProperty -Path $unlock -Name AllowAllTrustedApps -PropertyType DWord -Value 1 -Force -ErrorAction Stop | Out-Null
    Log 'Enabled Windows developer mode registry values'
    return $true
  } catch {
    Log ('WARN: direct developer mode enable failed: ' + (Get-ErrorDetail $_))
  }
  try {
    $cmd = "New-Item -Path 'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\AppModelUnlock' -Force | Out-Null; New-ItemProperty -Path 'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\AppModelUnlock' -Name AllowDevelopmentWithoutDevLicense -PropertyType DWord -Value 1 -Force | Out-Null; New-ItemProperty -Path 'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\AppModelUnlock' -Name AllowAllTrustedApps -PropertyType DWord -Value 1 -Force | Out-Null"
    $encoded = [Convert]::ToBase64String([Text.Encoding]::Unicode.GetBytes($cmd))
    $proc = Start-Process -FilePath 'powershell.exe' -Verb RunAs -Wait -WindowStyle Hidden -PassThru -ArgumentList @('-NoProfile','-NonInteractive','-ExecutionPolicy','Bypass','-EncodedCommand',$encoded) -ErrorAction Stop
    if ($proc.ExitCode -ne 0) { return $false }
  } catch {
    Log ('WARN: elevated developer mode enable failed: ' + (Get-ErrorDetail $_))
    return $false
  }
  $after = $null
  try { $after = (Get-ItemProperty -Path $unlock -Name AllowDevelopmentWithoutDevLicense -ErrorAction SilentlyContinue).AllowDevelopmentWithoutDevLicense } catch {}
  return ($after -eq 1)
}
function Normalize-Path([string]$value) {
  if (-not $value) { return '' }
  $v = $value.Trim()
  if ($v.StartsWith('\\?\')) { $v = $v.Substring(4) }
  try { $v = [System.IO.Path]::GetFullPath($v) } catch {}
  return $v.TrimEnd('\')
}
function Get-TreeStats([string]$path) {
  if (-not (Test-Path -LiteralPath $path)) { return @{ Files = [int64]0; Bytes = [int64]0; Exists = $false } }
  $files = @(Get-ChildItem -LiteralPath $path -Recurse -File -Force -ErrorAction Stop)
  $sum = [int64]0
  foreach ($f in $files) { $sum += [int64]$f.Length }
  return @{ Files = [int64]$files.Count; Bytes = $sum; Exists = $true }
}
function Copy-Tree([string]$src, [string]$dst) {
  if (-not (Test-Path -LiteralPath $src)) { return }
  if (-not (Test-Path -LiteralPath $dst)) { New-Item -ItemType Directory -Path $dst -Force | Out-Null }
  $srcFull = (Normalize-Path $src)
  $dstFull = (Normalize-Path $dst)
  Get-ChildItem -LiteralPath $srcFull -Force -ErrorAction Stop | ForEach-Object {
    Copy-Item -LiteralPath $_.FullName -Destination (Join-Path $dstFull $_.Name) -Recurse -Force -ErrorAction Stop
  }
}
try {
  $configPath = Join-Path $GameDir 'MicrosoftGame.Config'
  if (-not (Test-Path -LiteralPath $configPath)) { throw 'MicrosoftGame.Config not found' }
  [xml]$cfg = [System.IO.File]::ReadAllText($configPath, [System.Text.Encoding]::UTF8)
  $identity = $cfg.SelectSingleNode('//Identity')
  if ($null -eq $identity) { throw 'Identity missing in MicrosoftGame.Config' }
  $identityName = Attr $identity 'Name'
  $publisher = Attr $identity 'Publisher'
  $version = Attr $identity 'Version'
  if (-not $identityName -or -not $publisher -or -not $version) { throw 'Identity fields incomplete' }
  $exe = $null
  foreach ($candidate in $cfg.SelectNodes('//ExecutableList/Executable')) {
    if ((Attr $candidate 'TargetDeviceFamily') -eq 'PC' -and (Attr $candidate 'Name') -and (Attr $candidate 'Id')) { $exe = $candidate; break }
  }
  if ($null -eq $exe) { throw 'No PC executable found in MicrosoftGame.Config' }
  $exeName = Attr $exe 'Name'
  $appId = Attr $exe 'Id'
  $vis = $cfg.SelectSingleNode('//ShellVisuals')
  if ($null -eq $vis) { throw 'ShellVisuals missing' }
  $displayName = Attr $vis 'DefaultDisplayName'
  $publisherDisplay = Attr $vis 'PublisherDisplayName'
  $storeLogo = Attr $vis 'StoreLogo'
  $logo150 = Attr $vis 'Square150x150Logo'
  $logo44 = Attr $vis 'Square44x44Logo'
  $description = Attr $vis 'Description'
  $foreground = Attr $vis 'ForegroundText'
  $background = Attr $vis 'BackgroundColor'
  $splash = Attr $vis 'SplashScreenImage'
  if (-not $displayName -or -not $publisherDisplay) { throw 'ShellVisuals incomplete' }
  if (-not $description) { $description = $displayName }
  if (-not $foreground) { $foreground = 'light' }
  if (-not $background) { $background = '#000000' }
  foreach ($required in @($exeName, $storeLogo, $logo150, $logo44, $splash, 'resources.pri')) {
    if (-not $required -or -not (Test-Path -LiteralPath (Join-Path $GameDir $required))) { throw ('Required file missing: ' + $required) }
  }
  if (-not (Ensure-DeveloperMode)) { throw 'NEED_DEVELOPER_MODE' }
  $langs = @()
  foreach ($r in $cfg.SelectNodes('//Resources/Resource')) {
    $lang = Attr $r 'Language'
    if ($lang -and ($langs -notcontains $lang)) { $langs += $lang }
  }
  if ($langs.Count -eq 0) { $langs = @('en-US') }
  $deps = @()
  foreach ($kd in $cfg.SelectNodes('//DesktopRegistration/DependencyList/KnownDependency')) {
    $known = Attr $kd 'Name'
    if ($known -eq 'VC14') { $deps += @{ Name = 'Microsoft.VCLibs.140.00.UWPDesktop'; MinVersion = '14.0.33728.0' } }
  }
  foreach ($d in $cfg.SelectNodes('//DesktopRegistration/DependencyList/Dependency')) {
    $dn = Attr $d 'Name'
    if ($dn) { $deps += @{ Name = $dn; MinVersion = (Attr $d 'MinVersion') } }
  }
  $protocols = @()
  $titleNode = $cfg.SelectSingleNode('//TitleId')
  $titleId = ''
  if ($titleNode) { $titleId = $titleNode.InnerText.Trim().ToLower() }
  $mp = $cfg.SelectSingleNode('//DesktopRegistration/MultiplayerProtocol')
  if ($mp -and $mp.InnerText.Trim().ToLower() -eq 'true') {
    if ($titleId) { $protocols += ('ms-xbl-' + $titleId) }
    $protocols += 'ms-xbl-multiplayer'
  }
  foreach ($pr in $cfg.SelectNodes('//ProtocolList/Protocol')) {
    $pn = Attr $pr 'Name'
    if ($pn -and ($protocols -notcontains $pn)) { $protocols += $pn }
  }
  $depLines = ($deps | ForEach-Object { '    <PackageDependency Name="' + (Esc $_.Name) + '" MinVersion="' + (Esc $_.MinVersion) + '" Publisher="CN=Microsoft Corporation, O=Microsoft Corporation, L=Redmond, S=Washington, C=US" />' }) -join "`r`n"
  $protoLines = ($protocols | ForEach-Object { '        <uap:Extension Category="windows.protocol"><uap:Protocol Name="' + (Esc $_) + '" /></uap:Extension>' }) -join "`r`n"
  $langLines = ($langs | ForEach-Object { '    <Resource Language="' + (Esc $_) + '" />' }) -join "`r`n"
  $manifest = @"
<?xml version="1.0" encoding="UTF-8"?>
<Package xmlns:uap="http://schemas.microsoft.com/appx/manifest/uap/windows10" xmlns:desktop6="http://schemas.microsoft.com/appx/manifest/desktop/windows10/6" xmlns:desktop="http://schemas.microsoft.com/appx/manifest/desktop/windows10" xmlns:uap3="http://schemas.microsoft.com/appx/manifest/uap/windows10/3" xmlns:wincap="http://schemas.microsoft.com/appx/manifest/foundation/windows10/windowscapabilities" xmlns:rescap="http://schemas.microsoft.com/appx/manifest/foundation/windows10/restrictedcapabilities" IgnorableNamespaces="uap uap3 desktop desktop6 wincap rescap" xmlns="http://schemas.microsoft.com/appx/manifest/foundation/windows10">
  <Identity Name="$(Esc $identityName)" Publisher="$(Esc $publisher)" Version="$(Esc $version)" ProcessorArchitecture="x64" />
  <Properties>
    <DisplayName>$(Esc $displayName)</DisplayName>
    <PublisherDisplayName>$(Esc $publisherDisplay)</PublisherDisplayName>
    <Logo>$(Esc $storeLogo)</Logo>
    <Description>$(Esc $description)</Description>
    <desktop6:RegistryWriteVirtualization>disabled</desktop6:RegistryWriteVirtualization>
    <desktop6:FileSystemWriteVirtualization>disabled</desktop6:FileSystemWriteVirtualization>
  </Properties>
  <Dependencies>
    <TargetDeviceFamily Name="Windows.Desktop" MinVersion="10.0.18362.0" MaxVersionTested="10.0.18362.0" />
$depLines
  </Dependencies>
  <Resources>
$langLines
  </Resources>
  <Applications>
    <Application Id="$(Esc $appId)" Executable="$(Esc $exeName)" EntryPoint="Windows.FullTrustApplication">
      <uap:VisualElements DisplayName="$(Esc $displayName)" Square150x150Logo="$(Esc $logo150)" Square44x44Logo="$(Esc $logo44)" Description="$(Esc $description)" ForegroundText="$(Esc $foreground)" BackgroundColor="$(Esc $background)">
        <uap:SplashScreen Image="$(Esc $splash)" />
      </uap:VisualElements>
      <Extensions>
$protoLines
      </Extensions>
    </Application>
  </Applications>
  <Capabilities>
    <Capability Name="internetClient" />
    <rescap:Capability Name="runFullTrust" />
    <rescap:Capability Name="appLicensing" />
    <rescap:Capability Name="unvirtualizedResources" />
  </Capabilities>
</Package>
"@
  $manifestPath = Join-Path $GameDir 'AppxManifest.xml'
  [System.IO.File]::WriteAllText($manifestPath, $manifest, (New-Object System.Text.UTF8Encoding($false)))
  $targetDir = Normalize-Path $GameDir
  $bedrockRootFull = ''
  if ($BedrockRoot) {
    $br = Normalize-Path $BedrockRoot
    if ($br) { $bedrockRootFull = $br + '\' }
  }
  $pendingPath = Join-Path $VersionDir 'gdk-backup-pending.json'
  $backupRootBase = Join-Path $VersionDir 'gdk-backup'
  $records = New-Object System.Collections.ArrayList
  if (Test-Path -LiteralPath $pendingPath) {
    try {
      $oldPending = [System.IO.File]::ReadAllText($pendingPath, [System.Text.Encoding]::UTF8) | ConvertFrom-Json
      if ($null -ne $oldPending -and $null -ne $oldPending.records) {
        foreach ($r in @($oldPending.records)) {
          [void]$records.Add(@{ Family = [string]$r.family; Source = [string]$r.source; Backup = [string]$r.backup; Files = [int64]$r.files; Bytes = [int64]$r.bytes })
        }
      }
    } catch {
      Log ('WARN: failed to read previous backup manifest: ' + (Get-ErrorDetail $_))
    }
  }
  foreach ($procName in @('Minecraft.Windows', 'Minecraft.WindowsBeta')) {
    Get-Process -Name $procName -ErrorAction SilentlyContinue | ForEach-Object {
      try { Stop-Process -Id $_.Id -Force -ErrorAction Stop } catch { Log ('WARN: stop process failed: ' + (Get-ErrorDetail $_)) }
    }
  }
  Start-Sleep -Milliseconds 800
  $running = @(Get-Process -Name 'Minecraft.Windows', 'Minecraft.WindowsBeta' -ErrorAction SilentlyContinue)
  if ($running.Count -gt 0) {
    throw ('Minecraft 进程仍在运行，无法替换应用包：' + (($running | ForEach-Object { $_.ProcessName + '#' + $_.Id }) -join ', '))
  }
  $existing = @(Get-AppxPackage -Name $identityName -ErrorAction SilentlyContinue | Where-Object { -not $_.ResourceId })
  if ($existing.Count -eq 0) { Log 'No existing package registration found' }
  foreach ($p in $existing) {
    $loc = Normalize-Path ([string]$p.InstallLocation)
    if ($loc -eq $targetDir) { continue }
    $fam = [string]$p.PackageFamilyName
    if (-not $fam) { continue }
    $localState = Join-Path $env:LOCALAPPDATA ('Packages\' + $fam + '\LocalState')
    $dataDir = Join-Path $localState 'games\com.mojang'
    if (Test-Path -LiteralPath $dataDir) {
      $before = Get-TreeStats $dataDir
      if ($before.Files -gt 0 -or $before.Bytes -gt 0) {
        $stamp = [DateTime]::Now.ToString('yyyyMMdd-HHmmss-fff')
        $backupDir = Join-Path $backupRootBase ($stamp + '\' + $fam + '\LocalState\games\com.mojang')
        Copy-Tree $dataDir $backupDir
        $srcAfter = Get-TreeStats $dataDir
        $bakAfter = Get-TreeStats $backupDir
        if ($srcAfter.Files -ne $before.Files -or $srcAfter.Bytes -ne $before.Bytes) {
          throw ('UWP 数据在备份过程中发生变化：开始 ' + $before.Files + ' 个文件/' + $before.Bytes + ' 字节，结束 ' + $srcAfter.Files + ' 个文件/' + $srcAfter.Bytes + ' 字节；已阻止卸载旧包')
        }
        if ($bakAfter.Files -ne $before.Files -or $bakAfter.Bytes -ne $before.Bytes) {
          throw ('UWP 数据备份校验失败：源 ' + $before.Files + ' 个文件/' + $before.Bytes + ' 字节，备份 ' + $bakAfter.Files + ' 个文件/' + $bakAfter.Bytes + ' 字节；已阻止卸载旧包')
        }
        $rec = @{ Family = $fam; Source = $dataDir; Backup = $backupDir; Files = [int64]$before.Files; Bytes = [int64]$before.Bytes }
        $replaced = $false
        for ($i = 0; $i -lt $records.Count; $i++) {
          if ($records[$i].Family -eq $fam) { $records[$i] = $rec; $replaced = $true; break }
        }
        if (-not $replaced) { [void]$records.Add($rec) }
        Log ('UWP data backed up: ' + $fam + ' ' + $before.Files + ' files/' + $before.Bytes + ' bytes')
      }
    }
  }
  $pendingPayload = ConvertTo-Json -Depth 6 -InputObject @{ schema = 1; versionDir = $VersionDir; records = @($records) }
  if ($records.Count -gt 0 -or (Test-Path -LiteralPath $pendingPath)) {
    $pendingDir = Split-Path -Parent $pendingPath
    if ($pendingDir -and -not (Test-Path -LiteralPath $pendingDir)) { New-Item -ItemType Directory -Path $pendingDir -Force | Out-Null }
    [System.IO.File]::WriteAllText($pendingPath, $pendingPayload, (New-Object System.Text.UTF8Encoding($false)))
  }
  foreach ($p in $existing) {
    $loc = Normalize-Path ([string]$p.InstallLocation)
    $sameLocation = ($loc -eq $targetDir)
    $isDev = $false
    try { $isDev = [bool]$p.IsDevelopmentMode } catch { $isDev = $false }
    $managedByAcl = $sameLocation
    if (-not $managedByAcl -and $isDev -and $bedrockRootFull -and $loc) {
      $locCmp = $loc.TrimEnd('\') + '\'
      if ($locCmp.StartsWith($bedrockRootFull, [System.StringComparison]::OrdinalIgnoreCase)) { $managedByAcl = $true }
    }
    try {
      if ($managedByAcl) {
        Remove-AppxPackage -Package $p.PackageFullName -PreserveApplicationData -ErrorAction Stop
        Log ('Removed ACL development package: ' + $p.PackageFullName)
      } else {
        Remove-AppxPackage -Package $p.PackageFullName -ErrorAction Stop
        Log ('Removed existing package (data backed up): ' + $p.PackageFullName)
      }
    } catch {
      throw ('移除旧版 Minecraft 应用包失败（' + $p.PackageFullName + '）：' + (Get-ErrorDetail $_))
    }
  }
  $leftover = @(Get-AppxPackage -Name $identityName -ErrorAction SilentlyContinue | Where-Object { (-not $_.ResourceId) -and ((Normalize-Path ([string]$_.InstallLocation)) -ne $targetDir) })
  if ($leftover.Count -gt 0) {
    throw ('旧版应用包仍未移除：' + (($leftover | ForEach-Object { $_.PackageFullName + ' @ ' + $_.InstallLocation }) -join '; '))
  }
  $registerScriptBlock = {
    Add-AppxPackage -Register $manifestPath -ForceApplicationShutdown -ForceUpdateFromAnyVersion -ErrorAction Stop
  }
  try {
    & $registerScriptBlock
  } catch {
    $firstDetail = Get-ErrorDetail $_
    if ($firstDetail -match '0x80073CFB') {
      Log 'Register returned 0x80073CFB, clearing conflicting registrations and retrying'
      $conflicts = @(Get-AppxPackage -Name $identityName -ErrorAction SilentlyContinue | Where-Object { -not $_.ResourceId })
      foreach ($cp in $conflicts) {
        try {
          Remove-AppxPackage -Package $cp.PackageFullName -PreserveApplicationData -ErrorAction Stop
          Log ('Removed conflicting package: ' + $cp.PackageFullName)
        } catch {
          Log ('WARN: failed to remove conflicting package: ' + (Get-ErrorDetail $_))
        }
      }
      Start-Sleep -Milliseconds 1200
      try {
        & $registerScriptBlock
      } catch {
        throw ('注册基岩版应用包失败（0x80073CFB 清理重试后仍失败）：' + (Get-ErrorDetail $_))
      }
    } else {
      throw ('注册基岩版应用包失败：' + $firstDetail)
    }
  }
  $after = @(Get-AppxPackage -Name $identityName -ErrorAction SilentlyContinue | Where-Object { (-not $_.ResourceId) -and ((Normalize-Path ([string]$_.InstallLocation)) -eq $targetDir) } | Sort-Object Version -Descending | Select-Object -First 1)
  if (-not $after) {
    $others = @(Get-AppxPackage -Name $identityName -ErrorAction SilentlyContinue | Where-Object { -not $_.ResourceId } | ForEach-Object { $_.PackageFullName + ' @ ' + $_.InstallLocation })
    throw ('应用注册未生效：未找到指向目标目录的包（' + $targetDir + '），当前注册：' + ($others -join '; '))
  }
  $isDevAfter = $false
  try { $isDevAfter = [bool]$after.IsDevelopmentMode } catch { $isDevAfter = $false }
  if (-not $isDevAfter) {
    throw ('应用注册后未处于开发模式：' + $after.PackageFullName)
  }
  foreach ($rec in $records) {
    $bak = [string]$rec.Backup
    if (-not $bak -or -not (Test-Path -LiteralPath $bak)) { continue }
    $bakStats = Get-TreeStats $bak
    if ($bakStats.Files -ne [int64]$rec.Files -or $bakStats.Bytes -ne [int64]$rec.Bytes) {
      throw ('UWP 备份在恢复前校验失败：期望 ' + $rec.Files + ' 个文件/' + $rec.Bytes + ' 字节，实际 ' + $bakStats.Files + ' 个文件/' + $bakStats.Bytes + ' 字节；备份保留在 ' + $bak)
    }
    $targetData = Join-Path $env:LOCALAPPDATA ('Packages\' + $rec.Family + '\LocalState\games\com.mojang')
    if (Test-Path -LiteralPath $targetData) {
      $existingStats = Get-TreeStats $targetData
      if ($existingStats.Files -gt 0 -or $existingStats.Bytes -gt 0) {
        throw ('新注册应用的数据目录已有 ' + $existingStats.Files + ' 个文件/' + $existingStats.Bytes + ' 字节，为避免覆盖已停止恢复；旧数据备份保留在 ' + $bak)
      }
    }
    Copy-Tree $bak $targetData
    $targetStats = Get-TreeStats $targetData
    if ($targetStats.Files -ne [int64]$rec.Files -or $targetStats.Bytes -ne [int64]$rec.Bytes) {
      throw ('UWP 数据恢复校验失败：期望 ' + $rec.Files + ' 个文件/' + $rec.Bytes + ' 字节，实际 ' + $targetStats.Files + ' 个文件/' + $targetStats.Bytes + ' 字节；备份保留在 ' + $bak)
    }
    Log ('UWP data restored: ' + $rec.Family)
  }
  if (Test-Path -LiteralPath $pendingPath) { Remove-Item -LiteralPath $pendingPath -Force -ErrorAction SilentlyContinue }
  if ($records.Count -gt 0 -and (Test-Path -LiteralPath $backupRootBase)) {
    try { Remove-Item -LiteralPath $backupRootBase -Recurse -Force -ErrorAction Stop } catch { Log ('WARN: backup cleanup failed: ' + (Get-ErrorDetail $_)) }
  }
  Write-Result ('ACL_REGISTERED_VERSION=' + $after.Version.ToString())
  Write-Result ('ACL_PACKAGE_FAMILY=' + $after.PackageFamilyName)
  Write-Result ('ACL_APPLICATION_ID=' + $appId)
  Write-Result 'ACL_REGISTER_OK'
  Flush-Result
  Log 'ACL_REGISTER_OK'
} catch {
  $detail = Get-ErrorDetail $_
  try { if ($_.InvocationInfo) { $detail += ' @ ' + (($_.InvocationInfo.PositionMessage -replace "`r", ' ' -replace "`n", ' ')) } } catch {}
  $detail = ($detail -replace "`r", ' ' -replace "`n", ' | ')
  Write-Result ('ACL_REGISTER_ERROR=' + $detail)
  Flush-Result
  Log ('ACL_REGISTER_ERROR=' + $detail)
  exit 1
}
)PS";
  const fs::path result_path = version_dir / "register-gdk.result";
  fs::remove(result_path, ec);
  {
    std::ofstream writer(script_path, std::ios::binary | std::ios::trunc);
    if (!writer) {
      error_message = "无法写入基岩版注册脚本";
      return false;
    }
    static const char kUtf8Bom[] = "\xEF\xBB\xBF";
    writer.write(kUtf8Bom, 3);
    writer.write(script_text.data(), static_cast<std::streamsize>(script_text.size()));
    if (!writer.good()) {
      error_message = "无法写入基岩版注册脚本";
      return false;
    }
  }
  std::string spawn_error;
  const long long pid = spawn_server_process(
      "powershell.exe",
      {"-NoProfile", "-NonInteractive", "-ExecutionPolicy", "Bypass", "-File", path_utf8(script_path),
       "-GameDir", path_utf8(game_dir), "-VersionDir", path_utf8(version_dir),
       "-BedrockRoot", path_utf8(version_dir.parent_path().parent_path()),
       "-ResultPath", path_utf8(result_path)},
      path_utf8(version_dir), log_path, spawn_error);
  if (pid <= 0) {
    error_message = spawn_error.empty() ? "无法启动基岩版注册进程" : spawn_error;
    return false;
  }
  while (process_alive(pid)) {
    if (g_bedrock_install_cancel.load()) {
      stop_process_tree(pid);
      cancelled = true;
      error_message = "download cancelled";
      return false;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
  }
  std::string log_text;
  {
    std::ifstream input(result_path, std::ios::binary);
    if (input) {
      std::ostringstream ss;
      ss << input.rdbuf();
      log_text = ss.str();
    }
  }
  if (log_text.empty()) {
    std::ifstream input(log_path, std::ios::binary);
    if (input) {
      std::ostringstream ss;
      ss << input.rdbuf();
      log_text = ss.str();
    }
  }
  if (log_text.size() >= 3 && static_cast<unsigned char>(log_text[0]) == 0xEF &&
      static_cast<unsigned char>(log_text[1]) == 0xBB && static_cast<unsigned char>(log_text[2]) == 0xBF) {
    log_text.erase(0, 3);
  }
  auto extract_value = [&](const std::string& key) {
    const std::size_t pos = log_text.find(key);
    if (pos == std::string::npos) return std::string();
    const std::size_t begin = pos + key.size();
    const std::size_t end = log_text.find_first_of("\r\n", begin);
    return trim_ascii(log_text.substr(begin, end == std::string::npos ? std::string::npos : end - begin));
  };
  registered_version = extract_value("ACL_REGISTERED_VERSION=");
  family_out = extract_value("ACL_PACKAGE_FAMILY=");
  if (application_id_out != nullptr) {
    *application_id_out = extract_value("ACL_APPLICATION_ID=");
  }
  if (log_text.find("ACL_REGISTER_OK") == std::string::npos) {
    std::string err = extract_value("ACL_REGISTER_ERROR=");
    if (err.find("NEED_DEVELOPER_MODE") != std::string::npos || err.find("0x80073CFF") != std::string::npos) {
      err = "需要开启 Windows 开发者模式：请打开“设置 → 隐私和安全性 → 开发者选项”开启“开发人员模式”后重试；也可以右键以管理员身份运行启动器，让它自动开启";
    } else if (err.find("0x80073CFB") != std::string::npos) {
      err = "已有同名基岩版应用包冲突（HRESULT 0x80073CFB），已自动清理旧注册并重试仍失败；请关闭 Minecraft 后在工具检测中修复基岩版";
    } else if (err.find("0x80073CFA") != std::string::npos || err.find("0x80070005") != std::string::npos) {
      err = "没有权限注册基岩版应用包，请以管理员身份运行启动器后重试";
    } else if (err.find("0x80070005") != std::string::npos) {
      err = "没有权限注册基岩版应用包，请以管理员身份运行启动器后重试";
    }
    const std::size_t location_pos = err.find(" @ ");
    if (location_pos != std::string::npos) {
      err = err.substr(0, location_pos);
    }
    if (err.size() > 160) {
      err = err.substr(0, 160) + "…";
    }
    error_message = err.empty() ? "基岩版游戏注册失败" : ("基岩版游戏注册失败：" + err);
    return false;
  }
  return true;
}
#endif

AclResult acl_bedrock_game_install(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error) || !reject_unknown_keys(request, {"id", "refresh", "source"}, error)) {
    return error;
  }
  if (!request.contains("id") || !request["id"].is_string()) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "id must be a string");
  }
  std::string bedrock_source = "auto";
  if (request.contains("source")) {
    if (!request["source"].is_string()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "source must be a string");
    }
    bedrock_source = request["source"].get<std::string>();
    if (bedrock_source != "auto" && bedrock_source != "official" && bedrock_source != "xbox-cn") {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "source must be auto, official or xbox-cn");
    }
  }
  bool refresh = false;
  if (request.contains("refresh")) {
    if (!request["refresh"].is_boolean()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "refresh must be a boolean");
    }
    refresh = request["refresh"].get<bool>();
  }
  const std::string id = trim_ascii(request["id"].get<std::string>());
  if (id.empty() || id.size() > 32 || id.find('/') != std::string::npos || id.find('\\') != std::string::npos ||
      id.find("..") != std::string::npos) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "id is invalid");
  }
  const AccountData account = load_account(core);
  if (!account.linked) {
    return failure(kMicrosoftAccountRequired, "MICROSOFT_ACCOUNT_REQUIRED", "请先登录微软账号");
  }
  if (!begin_global_download_task()) {
    return failure(kInstallBusy, "INSTALL_BUSY", "当前已有下载任务进行中，请等待完成或取消后再试");
  }
  GlobalDownloadTaskGuard global_download_guard;
  if (g_bedrock_install_busy.exchange(true)) {
    return failure(kInstallBusy, "INSTALL_BUSY", "当前已有下载任务进行中，请等待完成或取消后再试");
  }
  g_bedrock_install_cancel.store(false);
  struct BedrockInstallBusyReset {
    std::atomic<bool>& busy;
    std::atomic<bool>& cancel;
    ~BedrockInstallBusyReset() {
      busy.store(false);
      cancel.store(false);
    }
  } bedrock_busy_reset{g_bedrock_install_busy, g_bedrock_install_cancel};
  nlohmann::json mcappx;
  nlohmann::json resolved = {{"found", false}};
  if (mcappx_load_data(core, refresh, mcappx)) {
    resolved = mcappx_resolve_package(mcappx, id);
  }
  const std::string catalog_build_type = resolved.value("buildType", "");
  if (resolved.value("found", false) && resolved.value("needsResolve", false)) {
    std::vector<std::string> update_ids;
    if (resolved.contains("updateIds") && resolved["updateIds"].is_array()) {
      for (const auto& entry : resolved["updateIds"]) {
        if (entry.is_string() && !trim_ascii(entry.get<std::string>()).empty()) {
          update_ids.push_back(trim_ascii(entry.get<std::string>()));
        }
      }
    }
    if (update_ids.empty()) {
      const std::string single = trim_ascii(resolved.value("updateId", ""));
      if (!single.empty()) {
        update_ids.push_back(single);
      }
    }
    std::string direct_url;
    std::string resolved_package_name;
    std::uint64_t resolved_package_size = 0;
    std::string resolve_error;
    bool resolved_direct = false;
    for (const auto& update_id : update_ids) {
      if (store_resolve_update_url(update_id, direct_url, resolved_package_name, resolved_package_size, resolve_error)) {
        resolved_direct = true;
        break;
      }
    }
    if (resolved_direct) {
      resolved = bedrock_resolved_from_url(direct_url, id, resolved.value("gdkVersion", ""), resolved.value("channel", ""),
                                           resolved.value("familyName", ""), resolved.value("md5", ""),
                                           "microsoft-store", resolved_package_name, resolved_package_size);
      resolved["buildType"] = catalog_build_type.empty() ? (text_ends_with_case_insensitive(resolved_package_name, ".msixvc") ? "GDK" : "UWP") : catalog_build_type;
      if (!catalog_build_type.empty()) {
        resolved["buildType"] = catalog_build_type;
      }
    } else {
      resolved = {{"found", false}, {"resolveError", resolve_error}, {"buildType", catalog_build_type}};
    }
  }
  std::string resolve_error = resolved.value("resolveError", "");
  if (!resolved.value("found", false) && catalog_build_type != "UWP") {
    nlohmann::json links;
    if (gdk_load_links(core, refresh, links)) {
      nlohmann::json fallback = gdk_resolve_package(links, id);
      if (fallback.value("found", false)) {
        resolved = std::move(fallback);
      }
    }
  }
  if (!resolved.value("found", false)) {
    return failure(kBedrockNotInstalled, "BEDROCK_PACKAGE_NOT_FOUND",
                   resolve_error.empty() ? "当前版本暂无可用的安装包下载地址"
                                         : "无法获取该版本的下载地址：" + resolve_error);
  }
  const std::string gdk_version = resolved.value("gdkVersion", "");
  const std::string package_name = resolved.value("packageName", "");
  const std::string family_name = resolved.value("familyName", "");
  std::string application_id = resolved.value("applicationId", "App");
  const fs::path version_dir = bedrock_dir(core) / "versions" / id;
  std::error_code ec;
  fs::create_directories(version_dir, ec);
  if (ec) {
    return failure(kDirCreateFailed, "DIR_CREATE_FAILED", "无法创建基岩版版本目录");
  }
  const fs::path package_path = version_dir / package_name;
  std::uint64_t total_size = 0;
  std::string mirror;
  std::uint64_t downloaded_bytes = 0;
  const bool existed = fs::is_regular_file(package_path, ec);
  if (!gdk_download_package(core, id, gdk_version, resolved, package_path, total_size, mirror, downloaded_bytes, error, bedrock_source)) {
    return error;
  }
  if (total_size == 0) {
    total_size = fs::file_size(package_path, ec);
  }
  const bool is_msixvc_package = text_ends_with_case_insensitive(package_name, ".msixvc");
  const std::string metadata_dump = [&]() {
    nlohmann::json metadata = {
        {"id", id},
        {"type", "release"},
        {"releaseTime", ""},
        {"runtimeManaged", false},
        {"directInstall", true},
        {"storeInstall", is_msixvc_package},
        {"gdkVersion", gdk_version},
        {"package", package_name},
        {"packageBytes", total_size},
        {"packageFamilyName", family_name},
        {"applicationId", application_id},
        {"catalogId", id},
    };
    return metadata.dump(2) + "\n";
  }();
  std::string write_error;
  if (!write_text_atomic(version_dir / "version.json", metadata_dump, write_error)) {
    return failure(kInternalError, "INTERNAL_ERROR", write_error.empty() ? "无法写入基岩版版本元数据" : write_error);
  }
  std::string final_gdk_version = gdk_version;
  std::string final_family_name = family_name;
#ifdef _WIN32
  emit_bedrock_stage(core, id, gdk_version, "verifying", 91.0, "正在校验安装包");
  if (g_bedrock_install_cancel.load()) {
    return failure(kCancelledError, "CANCELLED", "download cancelled");
  }
  if (is_msixvc_package) {
    const fs::path game_dir = version_dir / "game";
    std::error_code game_ec;
    bool extracted = fs::is_regular_file(game_dir / "Minecraft.Windows.exe", game_ec) &&
                     fs::is_regular_file(game_dir / "MicrosoftGame.Config", game_ec);
    if (!extracted) {
      const fs::path cache_dir = acl_dir(core) / "cache" / "msixvc-native";
      fs::create_directories(cache_dir, game_ec);
      const fs::path account_file = cache_dir / "wam-account.dpapi";
      bool need_authorize = !fs::is_regular_file(account_file, game_ec);
      int authorize_attempts = 0;
      std::string extract_error;
      bool install_ok = false;
      for (int attempt = 0; attempt < 2 && !install_ok; ++attempt) {
        if (g_bedrock_install_cancel.load()) {
          extract_error = "download cancelled";
          break;
        }
        if (need_authorize && authorize_attempts < 2) {
          ++authorize_attempts;
          std::string auth_error;
          if (!run_msixvc_authorize_stream(core, id, gdk_version, cache_dir, version_dir, auth_error)) {
            const bool cancelled = auth_error.find("cancelled") != std::string::npos ||
                                   auth_error == "ERR_CANCELED" || auth_error == "ERR_AUTH_TIMEOUT_CANCELED";
            const std::string detail = cancelled ? "已取消安装" : bedrock_msixvc_error_message(auth_error);
            emit_bedrock_stage(core, id, gdk_version, cancelled ? "cancelled" : "error", 92.0,
                               cancelled ? "已取消安装" : "安装失败", detail);
            return failure(cancelled ? kCancelledError : kBedrockNotInstalled,
                           cancelled ? "CANCELLED" : "BEDROCK_INSTALL_FAILED", detail);
          }
          need_authorize = false;
        }
        const auto staging_stamp = std::chrono::duration_cast<std::chrono::milliseconds>(
                                       std::chrono::steady_clock::now().time_since_epoch())
                                       .count();
        const fs::path staging_dir =
            version_dir / ("game.extract-" + std::to_string(attempt) + "-" + std::to_string(staging_stamp));
        std::string extract_raw;
        if (run_msixvc_extract_stream(core, id, gdk_version, package_path, staging_dir, extract_raw)) {
          if (!replace_bedrock_game_dir(staging_dir, game_dir, extract_error)) {
            fs::remove_all(staging_dir, game_ec);
            break;
          }
          install_ok = true;
          break;
        }
        fs::remove_all(staging_dir, game_ec);
        if (g_bedrock_install_cancel.load() || extract_raw.find("cancelled") != std::string::npos ||
            extract_raw == "ERR_CANCELED") {
          extract_error = "download cancelled";
          break;
        }
        if (attempt == 0 && authorize_attempts < 2 && msixvc_error_is_auth(extract_raw)) {
          fs::remove(account_file, game_ec);
          need_authorize = true;
          continue;
        }
        extract_error = extract_raw;
        break;
      }
      if (!install_ok) {
        const bool cancelled = extract_error.find("cancelled") != std::string::npos || extract_error == "ERR_CANCELED";
        const std::string detail = cancelled ? "已取消安装" : bedrock_msixvc_error_message(extract_error);
        emit_bedrock_stage(core, id, gdk_version, cancelled ? "cancelled" : "error", 93.0,
                           cancelled ? "已取消安装" : "安装失败", detail);
        return failure(cancelled ? kCancelledError : kBedrockNotInstalled, cancelled ? "CANCELLED" : "BEDROCK_INSTALL_FAILED",
                       detail);
      }
    }
    emit_bedrock_stage(core, id, gdk_version, "installing", 98.0, "正在准备启动文件");
    nlohmann::json updated_metadata = {
        {"id", id},
        {"type", "release"},
        {"releaseTime", ""},
        {"runtimeManaged", false},
        {"directInstall", true},
        {"storeInstall", true},
        {"extracted", true},
        {"gdkVersion", gdk_version},
        {"package", package_name},
        {"packageBytes", total_size},
        {"packageFamilyName", family_name},
        {"applicationId", application_id},
        {"catalogId", id},
    };
    write_text_atomic(version_dir / "version.json", updated_metadata.dump(2) + "\n", write_error);
    const std::string script =
        "param([string]$Exe, [string]$WorkDir)\r\n"
        "$ErrorActionPreference = \"Stop\"\r\n"
        "Start-Process -FilePath $Exe -WorkingDirectory $WorkDir\r\n";
    write_text_atomic(version_dir / "launch-bedrock.ps1", script, write_error);
  } else {
    const std::string script =
        "param([string]$Package,[string]$FamilyName,[string]$AppId)\r\n"
        "$ErrorActionPreference = \"Stop\"\r\n"
        "$leaf = [System.IO.Path]::GetFileName($Package)\r\n"
        "$expected = ''\r\n"
        "if ($leaf -match '_(\\d+(?:\\.\\d+)+)_') { $expected = $Matches[1] }\r\n"
        "$pkgName = $FamilyName.Split('_')[0]\r\n"
        "$existing = Get-AppxPackage -Name $pkgName -ErrorAction SilentlyContinue | Where-Object { $_.PackageFamilyName -eq $FamilyName } | Sort-Object Version -Descending | Select-Object -First 1\r\n"
        "if (-not ($existing -and $expected -and $existing.Version.ToString().StartsWith($expected))) { Add-AppxPackage -Path $Package -ForceUpdateFromAnyVersion -ForceApplicationShutdown }\r\n"
        "Start-Process (\"shell:AppsFolder\\\" + $FamilyName + \"!\" + $AppId)\r\n";
    write_text_atomic(version_dir / "launch-bedrock.ps1", script, write_error);
    emit_bedrock_stage(core, id, gdk_version, "installing", 98.0, "正在安装游戏文件");
    std::string install_error;
    if (!install_bedrock_appx_package(package_path, family_name, install_error, gdk_version)) {
      emit_bedrock_stage(core, id, gdk_version, "error", 98.0, "安装失败", install_error);
      return failure(kBedrockNotInstalled, "BEDROCK_INSTALL_FAILED",
                     install_error.empty() ? "基岩版安装失败，请重试" : "基岩版安装失败：" + install_error);
    }
  }
#endif
  const auto now = static_cast<unsigned long long>(
      std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count());
  emit_event(core, "bedrock.game.progress", {{"id", id}, {"gdkVersion", final_gdk_version}, {"phase", "installed"},
                                             {"percent", 100.0}, {"downloadedBytes", downloaded_bytes},
                                             {"totalBytes", total_size}, {"mirror", mirror}, {"label", "安装完成"}, {"at", now}});
  return success({
      {"id", id},
      {"gdkVersion", final_gdk_version},
      {"packageName", package_name},
      {"packageFamilyName", final_family_name},
      {"applicationId", application_id},
      {"packageBytes", total_size},
      {"downloadedBytes", downloaded_bytes},
      {"alreadyInstalled", existed},
      {"installed", true},
      {"path", path_utf8(package_path)},
      {"versionDir", path_utf8(version_dir)},
      {"mirror", mirror},
      {"source", resolved.value("source", "microsoft-cdn")},
  });
}

AclResult acl_bedrock_install_cancel(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (request_json != nullptr) {
    if (!parse_object(request_json, request, error)) {
      return error;
    }
    if (!reject_unknown_keys(request, {}, error)) {
      return error;
    }
  }
  const bool active = g_bedrock_install_busy.load();
  if (active) {
    g_bedrock_install_cancel.store(true);
  }
  for (int attempt = 0; attempt < 400 && g_bedrock_install_busy.load(); ++attempt) {
    std::this_thread::sleep_for(std::chrono::milliseconds(40));
  }
  return success({{"cancelled", active}, {"finished", !g_bedrock_install_busy.load()}});
}

AclResult acl_download_source_probe(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error)) {
    return error;
  }
  if (!reject_unknown_keys(request, {"refresh"}, error)) {
    return error;
  }
  bool refresh = false;
  if (request.contains("refresh")) {
    if (!request["refresh"].is_boolean()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "refresh must be a boolean");
    }
    refresh = request["refresh"].get<bool>();
  }
  AppConfig config;
  if (!load_config(core, config, error)) {
    return error;
  }
  const std::string probe_mode = config.downloadSource.empty() ? "auto" : config.downloadSource;
  const DownloadSourceProbe probe = probe_download_sources(core, probe_mode, refresh);
  return success(download_source_probe_json(probe));
}

AclResult acl_catalog_bedrock(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error)) {
    return error;
  }
  if (!reject_unknown_keys(request, {"refresh", "limit"}, error)) {
    return error;
  }
  bool refresh = false;
  int limit = 0;
  if (request.contains("refresh")) {
    if (!request["refresh"].is_boolean()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "refresh must be a boolean");
    }
    refresh = request["refresh"].get<bool>();
  }
  if (request.contains("limit")) {
    if (!request["limit"].is_number_integer()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "limit must be an integer");
    }
    limit = request["limit"].get<int>();
    if (limit < 0 || limit > 5000) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "limit must be between 0 and 5000");
    }
  }
  nlohmann::json feed;
  std::string message;
  const bool feed_ok = fetch_launcher_feed(core, "bedrockPatchNotes.json", refresh, feed, message);
  nlohmann::json mcappx = nlohmann::json::object();
  const bool mcappx_ok = mcappx_load_data(core, refresh, mcappx);
  if (!feed_ok && !mcappx_ok) {
    return failure(kNetworkError, "NETWORK_ERROR", message.empty() ? "无法读取基岩版官方版本目录" : message);
  }
  nlohmann::json versions = nlohmann::json::array();
  std::set<std::string> seen;
  if (feed_ok) {
    if (!feed.contains("entries") || !feed["entries"].is_array()) {
      if (!mcappx_ok) {
        return failure(kNetworkError, "NETWORK_ERROR", "official Bedrock catalog is invalid");
      }
    } else {
      for (const auto& entry : feed["entries"]) {
        if (!entry.is_object() || !entry.contains("version") || !entry["version"].is_string()) {
          continue;
        }
        const std::string id = trim_ascii(entry["version"].get<std::string>());
        if (id.empty() || id.size() > 32 || !seen.insert(id).second) {
          continue;
        }
        const std::string channel = entry.value("patchNoteType", "retail");
        std::string image;
        if (entry.contains("image") && entry["image"].is_object()) {
          const std::string path = entry["image"].value("url", "");
          if (path.rfind("/v2/images/", 0) == 0 && path.find("..") == std::string::npos) {
            const std::string url = "https://launchercontent.mojang.com" + path;
            if (valid_url(url)) {
              image = url;
            }
          }
        }
        std::string release_time = entry.value("date", "");
        if (release_time.size() > 10) {
          release_time = release_time.substr(0, 10);
        }
        versions.push_back({
            {"id", id},
            {"type", channel == "retail" ? "release" : channel},
            {"channel", channel},
            {"releaseTime", release_time},
            {"title", entry.value("title", "")},
            {"image", image},
            {"iconKind", "bedrock"},
        });
      }
    }
  }
  if (mcappx_ok && mcappx.contains("From_mcappx.com") && mcappx["From_mcappx.com"].is_object()) {
    for (auto it = mcappx["From_mcappx.com"].begin(); it != mcappx["From_mcappx.com"].end(); ++it) {
      if (!it.value().is_object()) {
        continue;
      }
      const std::string id = trim_ascii(it.key());
      if (id.empty() || id.size() > 32 || !seen.insert(id).second) {
        continue;
      }
      const auto& entry = it.value();
      if (!entry.contains("Variations") || !entry["Variations"].is_array()) {
        continue;
      }
      bool downloadable = false;
      for (const auto& variation : entry["Variations"]) {
        if (variation.is_object() && variation.value("Arch", "") == "x64" && variation.contains("MetaData") &&
            variation["MetaData"].is_array() && !variation["MetaData"].empty()) {
          downloadable = true;
          break;
        }
      }
      if (!downloadable) {
        continue;
      }
      const std::string raw_type = entry.value("Type", "Release");
      const std::string type = raw_type == "Release" ? "release" : (raw_type == "Preview" ? "preview" : "beta");
      const std::string channel = raw_type == "Release" ? "retail" : "preview";
      std::string release_time = entry.value("Date", "");
      if (release_time.size() > 10) {
        release_time = release_time.substr(0, 10);
      }
      versions.push_back({
          {"id", id},
          {"type", type},
          {"channel", channel},
          {"releaseTime", release_time},
          {"title", id},
          {"image", ""},
          {"iconKind", "bedrock"},
      });
    }
  }
  std::stable_sort(versions.begin(), versions.end(), [](const nlohmann::json& left, const nlohmann::json& right) {
    const std::string left_date = left.value("releaseTime", "");
    const std::string right_date = right.value("releaseTime", "");
    if (left_date != right_date) {
      return left_date > right_date;
    }
    const std::string left_id = left.value("id", "");
    const std::string right_id = right.value("id", "");
    const int compared = gdk_version_compare(left_id, right_id);
    if (compared != 0) {
      return compared > 0;
    }
    return left_id > right_id;
  });
  if (limit > 0 && static_cast<int>(versions.size()) > limit) {
    versions.erase(versions.begin() + limit, versions.end());
  }
  bool direct_available = false;
  attach_gdk_install_info(core, refresh, mcappx_ok ? &mcappx : nullptr, versions, direct_available);
  versions.erase(
      std::remove_if(versions.begin(), versions.end(), [](const nlohmann::json& item) {
        return !item.is_object() || !item.value("directInstall", false);
      }),
      versions.end());
  direct_available = false;
  for (const auto& item : versions) {
    if (item.value("directInstall", false)) {
      direct_available = true;
      break;
    }
  }
  return success({
      {"latest", versions.empty() ? "" : versions[0].value("id", "")},
      {"versions", versions},
      {"source", refresh ? "network" : "cache"},
      {"directInstallAvailable", direct_available},
  });
}


struct BuiltinCapeDef {
  const char* id;
  const char* name;
  const char* url;
};

const std::array<BuiltinCapeDef, 30> kBuiltinCapes = {{
    {"builtin-redstone", "红石披风", "/capes/builtin-redstone.png"},
    {"builtin-diamond", "钻石披风", "/capes/builtin-diamond.png"},
    {"builtin-gold", "黄金披风", "/capes/builtin-gold.png"},
    {"builtin-emerald", "翡翠披风", "/capes/builtin-emerald.png"},
    {"builtin-amethyst", "紫晶披风", "/capes/builtin-amethyst.png"},
    {"builtin-sakura", "樱花披风", "/capes/builtin-sakura.png"},
    {"builtin-official-migrator", "Migrator 披风", "/capes/official-migrator.png"},
    {"builtin-official-pan", "Pan 披风", "/capes/official-pan.png"},
    {"builtin-official-anniversary15", "15 周年披风", "/capes/official-anniversary15.png"},
    {"builtin-official-founder", "创始人披风", "/capes/official-founder.png"},
    {"builtin-official-menace", "Menace 披风", "/capes/official-menace.png"},
    {"builtin-official-common", "Common 披风", "/capes/official-common.png"},
    {"builtin-official-follower", "Follower 披风", "/capes/official-follower.png"},
    {"builtin-official-home", "Home 披风", "/capes/official-home.png"},
    {"builtin-official-copper", "Copper 披风", "/capes/official-copper.png"},
    {"builtin-official-zombie_horse", "僵尸马披风", "/capes/official-zombie_horse.png"},
    {"builtin-official-cherry", "Mojang 樱花披风", "/capes/official-cherry.png"},
    {"builtin-official-purple_heart", "紫心披风", "/capes/official-purple_heart.png"},
    {"builtin-official-yearn", "Yearn 披风", "/capes/official-yearn.png"},
    {"builtin-official-vanilla", "Vanilla 披风", "/capes/official-vanilla.png"},
    {"builtin-official-mojang_office", "Mojang Office 披风", "/capes/official-mojang_office.png"},
    {"builtin-official-builder", "Builder 披风", "/capes/official-builder.png"},
    {"builtin-official-experience", "Minecraft Experience 披风", "/capes/official-experience.png"},
    {"builtin-official-crafter", "Crafter 披风", "/capes/official-crafter.png"},
    {"builtin-official-minecon2011", "MINECON 2011 披风", "/capes/official-minecon2011.png"},
    {"builtin-official-minecon2016", "MINECON 2016 披风", "/capes/official-minecon2016.png"},
    {"builtin-official-moonlight", "Moonlight Trail 披风", "/capes/official-moonlight.png"},
    {"builtin-official-mcc15", "MCC 15 周年披风", "/capes/official-mcc15.png"},
    {"builtin-official-minecon2015", "MINECON 2015 披风", "/capes/official-minecon2015.png"},
    {"builtin-official-minecon2012", "MINECON 2012 披风", "/capes/official-minecon2012.png"},
}};

struct CustomCape {
  std::string id;
  std::string name;
};

fs::path custom_capes_index_path(const AclCore* core) {
  return acl_dir(core) / "capes" / "custom.json";
}

fs::path custom_capes_dir(const AclCore* core) {
  return acl_dir(core) / "capes";
}

bool valid_custom_cape_id(const std::string& id) {
  if (id.rfind("offline-", 0) != 0 || id.size() > 64) {
    return false;
  }
  for (const unsigned char ch : id) {
    if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '-')) {
      return false;
    }
  }
  return true;
}

std::vector<CustomCape> load_custom_capes(const AclCore* core) {
  std::vector<CustomCape> capes;
  const fs::path index_path = custom_capes_index_path(core);
  std::ifstream input(index_path, std::ios::binary);
  if (!input) {
    return capes;
  }
  const nlohmann::json parsed = nlohmann::json::parse(input, nullptr, false);
  if (parsed.is_discarded() || !parsed.is_object() || !parsed.contains("capes") || !parsed["capes"].is_array()) {
    return capes;
  }
  std::error_code ec;
  for (const auto& item : parsed["capes"]) {
    if (!item.is_object() || !item.contains("id") || !item["id"].is_string() || !item.contains("name") || !item["name"].is_string()) {
      continue;
    }
    const std::string id = item["id"].get<std::string>();
    const std::string name = trim_ascii(item["name"].get<std::string>());
    if (!valid_custom_cape_id(id) || name.empty() || name.size() > 96) {
      continue;
    }
    if (!fs::exists(custom_capes_dir(core) / (id + ".png"), ec)) {
      continue;
    }
    capes.push_back({id, name});
  }
  return capes;
}

bool save_custom_capes(const AclCore* core, const std::vector<CustomCape>& capes, std::string& error_message) {
  const fs::path dir = custom_capes_dir(core);
  std::error_code ec;
  fs::create_directories(dir, ec);
  if (ec) {
    error_message = "failed to create cape directory";
    return false;
  }
  nlohmann::json payload = {{"capes", nlohmann::json::array()}};
  for (const auto& cape : capes) {
    payload["capes"].push_back({{"id", cape.id}, {"name", cape.name}});
  }
  const fs::path index_path = custom_capes_index_path(core);
  const fs::path temp = dir / "custom.json.tmp";
  {
    std::ofstream output(temp, std::ios::binary | std::ios::trunc);
    if (!output) {
      error_message = "failed to open custom cape index";
      return false;
    }
    output << payload.dump(2);
    if (!output.good()) {
      error_message = "failed to write custom cape index";
      return false;
    }
  }
  fs::remove(index_path, ec);
  ec.clear();
  fs::rename(temp, index_path, ec);
  if (ec) {
    error_message = "failed to replace custom cape index";
    return false;
  }
  return true;
}

bool builtin_cape_exists(const std::string& id) {
  for (const auto& cape : kBuiltinCapes) {
    if (id == cape.id) {
      return true;
    }
  }
  return false;
}

bool custom_cape_exists(const AclCore* core, const std::string& id) {
  for (const auto& cape : load_custom_capes(core)) {
    if (cape.id == id) {
      return true;
    }
  }
  return false;
}

bool valid_cape_png(const std::vector<std::uint8_t>& bytes) {
  static const std::uint8_t kSignature[8] = {0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A};
  if (bytes.size() < 33 || bytes.size() > 16 * 1024 * 1024) {
    return false;
  }
  if (!std::equal(std::begin(kSignature), std::end(kSignature), bytes.begin())) {
    return false;
  }
  if (bytes[12] != 'I' || bytes[13] != 'H' || bytes[14] != 'D' || bytes[15] != 'R') {
    return false;
  }
  const auto width = read_png_dimension(bytes, 16);
  const auto height = read_png_dimension(bytes, 20);
  return width >= 64 && width <= 2048 && width % 64 == 0 && height * 2 == width;
}

nlohmann::json offline_capes_json(const AclCore* core, const AppConfig& config) {
  nlohmann::json capes = nlohmann::json::array();
  bool selected_exists = config.capeId.empty();
  for (const auto& cape : kBuiltinCapes) {
    const std::string id(cape.id);
    std::string preview_url(cape.url);
    for (const auto& asset : kCapeAssets) {
      if (id == asset.id) {
        preview_url = std::string("data:image/png;base64,") + asset.base64;
        break;
      }
    }
    capes.push_back({{"id", id},
                     {"name", cape.name},
                     {"url", preview_url},
                     {"builtin", true},
                     {"editable", false}});
    if (config.capeId == id) {
      selected_exists = true;
    }
  }
  for (const auto& cape : load_custom_capes(core)) {
    capes.push_back({{"id", cape.id},
                     {"name", cape.name},
                     {"url", png_data_url(custom_capes_dir(core) / (cape.id + ".png"))},
                     {"builtin", false},
                     {"editable", true}});
    if (config.capeId == cape.id) {
      selected_exists = true;
    }
  }
  return {{"capes", capes}, {"selected", selected_exists ? config.capeId : ""}};
}

AclResult acl_capes_list(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error)) {
    return error;
  }
  if (!reject_unknown_keys(request, {}, error)) {
    return error;
  }
  AppConfig config;
  if (!load_config(core, config, error)) {
    return error;
  }
  return success(offline_capes_json(core, config));
}

AclResult acl_cape_select(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error)) {
    return error;
  }
  if (!reject_unknown_keys(request, {"id"}, error)) {
    return error;
  }
  if (!request.contains("id") || !request["id"].is_string()) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "id must be a string");
  }
  const std::string id = trim_ascii(request["id"].get<std::string>());
  if (!id.empty() && !builtin_cape_exists(id) && !custom_cape_exists(core, id)) {
    return failure(kSkinNotFound, "CAPE_NOT_FOUND", "披风不存在");
  }
  AppConfig config;
  if (!load_config(core, config, error)) {
    return error;
  }
  config.capeId = id;
  config.bedrockCapeId = id;
  std::string error_message;
  if (!save_config(core, config, error_message)) {
    return failure(kConfigWriteFailed, "CONFIG_WRITE_FAILED", error_message);
  }
  const bool synced = sync_bedrock_local_skin_pack(core, config);
  nlohmann::json result = offline_capes_json(core, config);
  result["config"] = config_to_json(config);
  result["bedrockSynced"] = synced;
  return success(result);
}

AclResult acl_cape_import(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error)) {
    return error;
  }
  if (!reject_unknown_keys(request, {"name", "dataUrl"}, error)) {
    return error;
  }
  if (!request.contains("dataUrl") || !request["dataUrl"].is_string()) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "dataUrl must be a string");
  }
  std::string name = "离线披风";
  if (request.contains("name")) {
    if (!request["name"].is_string()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "name must be a string");
    }
    name = trim_ascii(request["name"].get<std::string>());
  }
  if (name.empty() || name.size() > 96) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "披风名称不能为空且不能超过 32 个字符");
  }
  const std::string data_url = request["dataUrl"].get<std::string>();
  const std::string prefix = "data:image/png;base64,";
  if (data_url.rfind(prefix, 0) != 0 || data_url.size() > 24 * 1024 * 1024) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "仅支持不超过 16 MB 的 2:1 PNG 披风");
  }
  std::vector<std::uint8_t> bytes;
  if (!base64_decode_std(data_url.substr(prefix.size()), bytes) || !valid_cape_png(bytes)) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "仅支持不超过 16 MB 的 2:1 PNG 披风");
  }
  std::error_code ec;
  const fs::path dir = custom_capes_dir(core);
  fs::create_directories(dir, ec);
  if (ec) {
    return failure(kInternalError, "INTERNAL_ERROR", "无法创建离线披风目录");
  }
  const auto now = static_cast<unsigned long long>(
      std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count());
  std::random_device device;
  std::string id;
  for (int attempt = 0; attempt < 32; ++attempt) {
    std::ostringstream stream;
    stream << "offline-" << std::hex << now << "-" << (device() & 0xFFFFu) << std::dec;
    id = stream.str();
    if (!fs::exists(dir / (id + ".png"), ec)) {
      break;
    }
  }
  if (!valid_custom_cape_id(id)) {
    return failure(kInternalError, "INTERNAL_ERROR", "无法生成离线披风标识");
  }
  const fs::path target = dir / (id + ".png");
  {
    std::ofstream output(target, std::ios::binary | std::ios::trunc);
    if (!output) {
      return failure(kInternalError, "INTERNAL_ERROR", "无法保存离线披风文件");
    }
    output.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (!output.good()) {
      output.close();
      fs::remove(target, ec);
      return failure(kInternalError, "INTERNAL_ERROR", "无法保存离线披风文件");
    }
  }
  std::vector<CustomCape> capes = load_custom_capes(core);
  capes.push_back({id, name});
  std::string error_message;
  if (!save_custom_capes(core, capes, error_message)) {
    fs::remove(target, ec);
    return failure(kInternalError, "INTERNAL_ERROR", error_message);
  }
  AppConfig config;
  if (!load_config(core, config, error)) {
    return error;
  }
  config.capeId = id;
  config.bedrockCapeId = id;
  if (!save_config(core, config, error_message)) {
    return failure(kConfigWriteFailed, "CONFIG_WRITE_FAILED", error_message);
  }
  const bool synced = sync_bedrock_local_skin_pack(core, config);
  nlohmann::json result = offline_capes_json(core, config);
  result["config"] = config_to_json(config);
  result["imported"] = id;
  result["bedrockSynced"] = synced;
  return success(result);
}

AclResult acl_cape_remove(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error)) {
    return error;
  }
  if (!reject_unknown_keys(request, {"id"}, error)) {
    return error;
  }
  if (!request.contains("id") || !request["id"].is_string()) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "id must be a string");
  }
  const std::string id = request["id"].get<std::string>();
  if (!valid_custom_cape_id(id)) {
    return failure(kSkinNotFound, "CAPE_NOT_FOUND", "只能删除本地离线披风");
  }
  const std::vector<CustomCape> capes = load_custom_capes(core);
  std::vector<CustomCape> remaining;
  bool found = false;
  for (const auto& cape : capes) {
    if (cape.id == id) {
      found = true;
    } else {
      remaining.push_back(cape);
    }
  }
  if (!found) {
    return failure(kSkinNotFound, "CAPE_NOT_FOUND", "离线披风不存在");
  }
  std::string error_message;
  if (!save_custom_capes(core, remaining, error_message)) {
    return failure(kInternalError, "INTERNAL_ERROR", error_message);
  }
  std::error_code ec;
  fs::remove(custom_capes_dir(core) / (id + ".png"), ec);
  AppConfig config;
  if (!load_config(core, config, error)) {
    return error;
  }
  if (config.capeId == id || config.bedrockCapeId == id) {
    if (config.capeId == id) {
      config.capeId.clear();
    }
    if (config.bedrockCapeId == id) {
      config.bedrockCapeId.clear();
    }
    if (!save_config(core, config, error_message)) {
      return failure(kConfigWriteFailed, "CONFIG_WRITE_FAILED", error_message);
    }
    sync_bedrock_local_skin_pack(core, config);
  }
  nlohmann::json result = offline_capes_json(core, config);
  result["config"] = config_to_json(config);
  return success(result);
}

std::string build_skin_multipart_body(const std::vector<std::uint8_t>& bytes, const std::string& model, std::string& boundary) {
  const uint64_t serial = static_cast<uint64_t>(
      std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::system_clock::now().time_since_epoch()).count());
  boundary = "----ACLBoundary" + std::to_string(serial);
  std::string body;
  body += "--" + boundary + "\r\nContent-Disposition: form-data; name=\"variant\"\r\n\r\n";
  body += model == "slim" ? "slim" : "classic";
  body += "\r\n--" + boundary + "\r\nContent-Disposition: form-data; name=\"file\"; filename=\"skin.png\"\r\n";
  body += "Content-Type: image/png\r\n\r\n";
  body.append(reinterpret_cast<const char*>(bytes.data()), bytes.size());
  body += "\r\n--" + boundary + "--\r\n";
  return body;
}

AclResult acl_microsoft_profile(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error)) {
    return error;
  }
  if (!reject_unknown_keys(request, {"refresh"}, error)) {
    return error;
  }
  bool refresh = false;
  if (request.contains("refresh")) {
    if (!request["refresh"].is_boolean()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "refresh must be a boolean");
    }
    refresh = request["refresh"].get<bool>();
  }
  AppConfig config;
  if (!load_config(core, config, error)) {
    return error;
  }
  AccountData account = load_account(core);
  if (refresh && account.linked) {
    if (!refresh_account_if_needed(core, config, account, error)) {
      return error;
    }
    if (!refresh_microsoft_profile(core, account, error)) {
      return error;
    }
  }
  return success({
      {"profile", microsoft_profile_json(core, account)},
      {"accounts", accounts_status_json(core, config)},
  });
}

AclResult acl_microsoft_skin_apply(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error)) {
    return error;
  }
  if (!reject_unknown_keys(request, {"dataUrl", "model"}, error)) {
    return error;
  }
  if (!request.contains("dataUrl") || !request["dataUrl"].is_string()) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "dataUrl must be a string");
  }
  std::string model = "wide";
  if (request.contains("model")) {
    if (!request["model"].is_string()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "model must be wide or slim");
    }
    model = request["model"].get<std::string>();
  }
  if (model != "wide" && model != "slim") {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "model must be wide or slim");
  }
  const std::string data_url = request["dataUrl"].get<std::string>();
  const std::string prefix = "data:image/png;base64,";
  if (data_url.rfind(prefix, 0) != 0 || data_url.size() > 1024 * 1024) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "仅支持不超过 512 KB 的 64x64 或 64x32 PNG 皮肤");
  }
  std::vector<std::uint8_t> bytes;
  if (!base64_decode_std(data_url.substr(prefix.size()), bytes) || !valid_skin_png(bytes)) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "仅支持不超过 512 KB 的 64x64 或 64x32 PNG 皮肤");
  }
  AppConfig config;
  if (!load_config(core, config, error)) {
    return error;
  }
  AccountData account = load_account(core);
  if (!account.linked) {
    return failure(kMicrosoftAccountRequired, "MICROSOFT_ACCOUNT_REQUIRED", "请先登录微软账号");
  }
  if (!refresh_account_if_needed(core, config, account, error)) {
    return error;
  }
  std::string boundary;
  const std::string body = build_skin_multipart_body(bytes, model, boundary);
  HttpResponse response;
  std::string message;
  const std::vector<std::string> headers = {"Accept: application/json", "Content-Type: multipart/form-data; boundary=" + boundary,
                                            "Authorization: Bearer " + account.accessToken};
  if (!http_send("POST", microsoft_api_base() + "/minecraft/profile/skins", body, headers, response, message)) {
    return failure(kNetworkError, "NETWORK_ERROR", message);
  }
  if (response.status == 401) {
    return failure(kMicrosoftAuthFailed, "MICROSOFT_AUTH_FAILED", "登录已失效，请重新登录");
  }
  if (response.status != 200 && response.status != 204) {
    std::string detail = "上传皮肤失败（HTTP " + std::to_string(response.status) + "）";
    const nlohmann::json parsed = nlohmann::json::parse(response.body, nullptr, false);
    if (!parsed.is_discarded() && parsed.is_object() && parsed.contains("errorMessage") && parsed["errorMessage"].is_string()) {
      detail += "：" + parsed["errorMessage"].get<std::string>();
    }
    return failure(kMicrosoftAuthFailed, "MICROSOFT_SKIN_FAILED", detail);
  }
  std::error_code ec;
  const fs::path dir = custom_skins_dir(core);
  fs::create_directories(dir, ec);
  if (!ec) {
    std::ofstream output(dir / "microsoft.png", std::ios::binary | std::ios::trunc);
    output.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
  }
  const fs::path account_skin = microsoft_account_skin_path(core, account.id);
  if (!account_skin.empty()) {
    write_binary_file(account_skin, bytes);
  }
  account.skinVariant = model == "slim" ? "SLIM" : "CLASSIC";
  std::string save_error;
  if (!save_account(core, account, save_error)) {
    return failure(kConfigWriteFailed, "CONFIG_WRITE_FAILED", save_error);
  }
  AclResult refresh_error{};
  AccountData refreshed = account;
  if (refresh_microsoft_profile(core, refreshed, refresh_error)) {
    account = refreshed;
  }
  return success({
      {"profile", microsoft_profile_json(core, account)},
      {"accounts", accounts_status_json(core, config)},
      {"message", "已同步到微软账号"},
  });
}

AclResult acl_microsoft_cape_apply(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error)) {
    return error;
  }
  if (!reject_unknown_keys(request, {"capeId"}, error)) {
    return error;
  }
  if (!request.contains("capeId") || !request["capeId"].is_string()) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "capeId must be a string");
  }
  const std::string cape_id = trim_ascii(request["capeId"].get<std::string>());
  if (cape_id.size() > 128 || cape_id.find_first_of("\r\n") != std::string::npos) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "capeId is invalid");
  }
  AppConfig config;
  if (!load_config(core, config, error)) {
    return error;
  }
  AccountData account = load_account(core);
  if (!account.linked) {
    return failure(kMicrosoftAccountRequired, "MICROSOFT_ACCOUNT_REQUIRED", "请先登录微软账号");
  }
  if (!refresh_account_if_needed(core, config, account, error)) {
    return error;
  }
  HttpResponse response;
  std::string message;
  const nlohmann::json body = cape_id.empty() ? nlohmann::json() : nlohmann::json{{"capeId", cape_id}};
  if (!http_json_request(cape_id.empty() ? "DELETE" : "PUT", microsoft_api_base() + "/minecraft/profile/capes/active", body,
                         account.accessToken, response, message)) {
    return failure(kNetworkError, "NETWORK_ERROR", message);
  }
  if (response.status == 401) {
    return failure(kMicrosoftAuthFailed, "MICROSOFT_AUTH_FAILED", "登录已失效，请重新登录");
  }
  if (response.status != 200 && response.status != 204) {
    return failure(kMicrosoftAuthFailed, "MICROSOFT_CAPE_FAILED",
                   "切换披风失败（HTTP " + std::to_string(response.status) + "）");
  }
  if (!refresh_microsoft_profile(core, account, error)) {
    return error;
  }
  return success({
      {"profile", microsoft_profile_json(core, account)},
      {"accounts", accounts_status_json(core, config)},
      {"message", cape_id.empty() ? "已隐藏披风" : "已切换披风"},
  });
}

AclResult acl_accounts_status(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error)) {
    return error;
  }
  if (!reject_unknown_keys(request, {}, error)) {
    return error;
  }
  AppConfig config;
  if (!load_config(core, config, error)) {
    return error;
  }
  return success(accounts_status_json(core, config));
}

AclResult acl_account_begin_authorization(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error)) {
    return error;
  }
  if (!reject_unknown_keys(request, {"redirectUri"}, error)) {
    return error;
  }
  if (!request.contains("redirectUri") || !request["redirectUri"].is_string()) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "redirectUri must be a string");
  }
  const std::string redirect_uri = request["redirectUri"].get<std::string>();
  if (!valid_loopback_redirect(redirect_uri)) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "redirectUri must be a localhost loopback address");
  }
  AppConfig config;
  if (!load_config(core, config, error)) {
    return error;
  }
  if (config.oauthClientId.empty()) {
    return failure(kOAuthNotConfigured, "OAUTH_NOT_CONFIGURED",
                   "微软登录不可用");
  }
  PendingAuthorization pending;
  pending.state = random_pkce_token(16);
  pending.redirectUri = redirect_uri;
  pending.clientId = config.oauthClientId;
  pending.verifier = random_pkce_token(32);
  const long long now = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
  pending.expiresAt = now + 300;
  const auto challenge_digest = sha256_bytes(pending.verifier);
  const std::string challenge = base64url_encode(challenge_digest.data(), challenge_digest.size());
  const std::string auth_url =
      "https://login.microsoftonline.com/consumers/oauth2/v2.0/authorize?client_id=" +
      url_encode(pending.clientId) + "&response_type=code&redirect_uri=" + url_encode(pending.redirectUri) +
      "&response_mode=query&scope=" + url_encode("XboxLive.signin offline_access") + "&state=" +
      url_encode(pending.state) + "&code_challenge=" + url_encode(challenge) +
      "&code_challenge_method=S256&prompt=select_account";
  core->pendingAuthorization = pending;
  return success({
      {"authUrl", auth_url},
      {"redirectUri", pending.redirectUri},
      {"expiresIn", 300},
  });
}

AclResult acl_account_complete_authorization(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error)) {
    return error;
  }
  if (!reject_unknown_keys(request, {"code", "state"}, error)) {
    return error;
  }
  if (!request.contains("code") || !request["code"].is_string()) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "code must be a string");
  }
  if (!request.contains("state") || !request["state"].is_string()) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "state must be a string");
  }
  const std::string code = request["code"].get<std::string>();
  const std::string state = request["state"].get<std::string>();
  if (code.empty() || code.size() > 4096) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "code length is invalid");
  }
  if (state.size() > 512) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "state length is invalid");
  }
  if (!core->pendingAuthorization.has_value()) {
    return failure(kMicrosoftAuthFailed, "MICROSOFT_AUTH_FAILED", "登录会话不存在或已过期");
  }
  const PendingAuthorization pending = *core->pendingAuthorization;
  core->pendingAuthorization.reset();
  const long long now = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
  if (now > pending.expiresAt) {
    return failure(kMicrosoftAuthFailed, "MICROSOFT_AUTH_FAILED", "登录会话已过期");
  }
  if (state != pending.state) {
    return failure(kMicrosoftAuthFailed, "MICROSOFT_AUTH_FAILED", "登录状态校验失败，请重新登录");
  }
  const std::string token_url = "https://login.microsoftonline.com/consumers/oauth2/v2.0/token";
  std::string body = "grant_type=authorization_code&client_id=" + url_encode(pending.clientId) + "&code=" + url_encode(code) +
                     "&redirect_uri=" + url_encode(pending.redirectUri);
  if (!pending.verifier.empty()) {
    body += "&code_verifier=" + url_encode(pending.verifier);
  }
  body += "&scope=" + url_encode("XboxLive.signin offline_access");
  HttpResponse response;
  std::string message;
  if (!http_post_form(token_url, body, response, message)) {
    return failure(kNetworkError, "NETWORK_ERROR", message);
  }
  const nlohmann::json parsed = nlohmann::json::parse(response.body, nullptr, false);
  if (response.status != 200 || parsed.is_discarded() || !parsed.is_object()) {
    std::string detail = "微软授权码换取令牌失败";
    if (!parsed.is_discarded() && parsed.is_object()) {
      detail = parsed.value("error_description", detail);
    }
    return failure(kMicrosoftAuthFailed, "MICROSOFT_AUTH_FAILED", detail);
  }
  const std::string msa_token = parsed.value("access_token", "");
  if (msa_token.empty()) {
    return failure(kMicrosoftAuthFailed, "MICROSOFT_AUTH_FAILED", "微软令牌响应缺少 access_token");
  }
  AccountData account;
  std::string chain_error;
  if (!build_xbox_chain(msa_token, parsed.value("refresh_token", ""), account, chain_error)) {
    const bool missing_profile = chain_error.find("正版") != std::string::npos || chain_error.find("档案") != std::string::npos ||
                                 chain_error.find("权益") != std::string::npos;
    return failure(missing_profile ? kMicrosoftProfileMissing : kMicrosoftAuthFailed, "MICROSOFT_AUTH_FAILED", chain_error);
  }
  std::string save_error;
  if (!save_account(core, account, save_error)) {
    return failure(kConfigWriteFailed, "CONFIG_WRITE_FAILED", save_error);
  }
  cache_microsoft_skin(core, account);
  AppConfig config;
  if (!load_config(core, config, error)) {
    return error;
  }
  return success({
      {"status", "linked"},
      {"account", account_public_json(account)},
      {"accounts", accounts_status_json(core, config)},
  });
}

AclResult acl_account_begin_microsoft(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error)) {
    return error;
  }
  if (!reject_unknown_keys(request, {}, error)) {
    return error;
  }
  AppConfig config;
  if (!load_config(core, config, error)) {
    return error;
  }
  if (config.oauthClientId.empty()) {
    return failure(kOAuthNotConfigured, "OAUTH_NOT_CONFIGURED",
                   "微软登录不可用");
  }
  const std::string body = "client_id=" + url_encode(config.oauthClientId) +
                           "&scope=XboxLive.signin%20offline_access";
  HttpResponse response;
  std::string message;
  if (!http_post_form("https://login.microsoftonline.com/consumers/oauth2/v2.0/devicecode", body, response, message)) {
    return failure(kNetworkError, "NETWORK_ERROR", message);
  }
  const nlohmann::json parsed = nlohmann::json::parse(response.body, nullptr, false);
  if (response.status != 200 || parsed.is_discarded() || !parsed.is_object()) {
    std::string detail = "微软设备码请求失败";
    if (!parsed.is_discarded() && parsed.is_object()) {
      detail = parsed.value("error_description", detail);
    }
    return failure(kMicrosoftAuthFailed, "MICROSOFT_AUTH_FAILED", detail);
  }
  const std::string device_code = parsed.value("device_code", "");
  const std::string user_code = parsed.value("user_code", "");
  std::string verification_uri = parsed.value("verification_uri", "");
  if (verification_uri.empty()) {
    verification_uri = parsed.value("verification_url", "https://microsoft.com/devicelogin");
  }
  if (device_code.empty() || user_code.empty()) {
    return failure(kMicrosoftAuthFailed, "MICROSOFT_AUTH_FAILED", "微软设备码响应缺少必要字段");
  }
  return success({
      {"deviceCode", device_code},
      {"userCode", user_code},
      {"verificationUri", verification_uri},
      {"expiresIn", parsed.value("expires_in", 900)},
      {"interval", parsed.value("interval", 5)},
      {"message", parsed.value("message", "")},
  });
}

AclResult acl_account_poll_microsoft(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error)) {
    return error;
  }
  if (!reject_unknown_keys(request, {"deviceCode"}, error)) {
    return error;
  }
  if (!request.contains("deviceCode") || !request["deviceCode"].is_string()) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "deviceCode must be a string");
  }
  const std::string device_code = request["deviceCode"].get<std::string>();
  if (device_code.empty() || device_code.size() > 4096) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "deviceCode length is invalid");
  }
  AppConfig config;
  if (!load_config(core, config, error)) {
    return error;
  }
  if (config.oauthClientId.empty()) {
    return failure(kOAuthNotConfigured, "OAUTH_NOT_CONFIGURED",
                   "微软登录不可用");
  }
  const std::string body = "grant_type=urn%3Aietf%3Aparams%3Aoauth%3Agrant-type%3Adevice_code&client_id=" +
                           url_encode(config.oauthClientId) + "&device_code=" + url_encode(device_code);
  HttpResponse response;
  std::string message;
  if (!http_post_form("https://login.microsoftonline.com/consumers/oauth2/v2.0/token", body, response, message)) {
    return failure(kNetworkError, "NETWORK_ERROR", message);
  }
  const nlohmann::json parsed = nlohmann::json::parse(response.body, nullptr, false);
  if (response.status != 200) {
    const std::string oauth_error = parsed.is_object() ? parsed.value("error", "") : "";
    if (oauth_error == "authorization_pending") {
      return success({{"status", "pending"}});
    }
    if (oauth_error == "slow_down") {
      return success({{"status", "slow_down"}, {"interval", 10}});
    }
    if (oauth_error == "expired_token") {
      return success({{"status", "expired"}});
    }
    if (oauth_error == "authorization_declined" || oauth_error == "access_denied") {
      return success({{"status", "denied"}, {"message", "用户拒绝了微软账号授权"}});
    }
    std::string detail = parsed.is_object() ? parsed.value("error_description", "微软登录失败") : "微软登录失败";
    return success({{"status", "failed"}, {"message", detail}});
  }
  if (parsed.is_discarded() || !parsed.is_object()) {
    return failure(kMicrosoftAuthFailed, "MICROSOFT_AUTH_FAILED", "微软令牌响应无效");
  }
  const std::string msa_token = parsed.value("access_token", "");
  if (msa_token.empty()) {
    return failure(kMicrosoftAuthFailed, "MICROSOFT_AUTH_FAILED", "微软令牌响应缺少 access_token");
  }
  AccountData account;
  std::string chain_error;
  if (!build_xbox_chain(msa_token, parsed.value("refresh_token", ""), account, chain_error)) {
    const bool missing_profile = chain_error.find("正版") != std::string::npos || chain_error.find("档案") != std::string::npos ||
                                 chain_error.find("权益") != std::string::npos;
    return failure(missing_profile ? kMicrosoftProfileMissing : kMicrosoftAuthFailed, "MICROSOFT_AUTH_FAILED", chain_error);
  }
  std::string save_error;
  if (!save_account(core, account, save_error)) {
    return failure(kConfigWriteFailed, "CONFIG_WRITE_FAILED", save_error);
  }
  schedule_microsoft_skin_cache(acl_dir(core), account);
  return success({
      {"status", "linked"},
      {"account", account_public_json(account)},
      {"accounts", accounts_status_json(core, config)},
  });
}

AclResult acl_account_signout(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error)) {
    return error;
  }
  if (!reject_unknown_keys(request, {}, error)) {
    return error;
  }
  std::error_code ec;
  const std::vector<AccountData> saved = load_saved_accounts(core);
  std::string save_error;
  if (!write_accounts_file(core, AccountData{}, saved, save_error)) {
    return failure(kConfigWriteFailed, "CONFIG_WRITE_FAILED", save_error);
  }
  fs::remove(acl_dir(core) / "skins" / "microsoft.png", ec);
  AppConfig config;
  if (!load_config(core, config, error)) {
    return error;
  }
  return success(accounts_status_json(core, config));
}

AclResult acl_account_switch(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error)) {
    return error;
  }
  if (!reject_unknown_keys(request, {"id"}, error)) {
    return error;
  }
  if (!request.contains("id") || !request["id"].is_string()) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "id is required");
  }
  const std::string id = request["id"].get<std::string>();
  const std::vector<AccountData> saved = load_saved_accounts(core);
  AccountData target;
  bool found = false;
  for (const auto& item : saved) {
    if (item.id == id) {
      target = item;
      found = true;
      break;
    }
  }
  if (!found) {
    return failure(kInvalidArgument, "ACCOUNT_NOT_FOUND", "账号不存在");
  }
  std::vector<AccountData> reordered;
  reordered.reserve(saved.size());
  reordered.push_back(target);
  for (const auto& item : saved) {
    if (item.id != id) {
      reordered.push_back(item);
    }
  }
  std::string save_error;
  if (!write_accounts_file(core, target, reordered, save_error)) {
    return failure(kConfigWriteFailed, "CONFIG_WRITE_FAILED", save_error);
  }
  cache_microsoft_skin(core, target);
  AppConfig config;
  if (!load_config(core, config, error)) {
    return error;
  }
  return success({
      {"status", "linked"},
      {"account", account_public_json(target)},
      {"accounts", accounts_status_json(core, config)},
  });
}

AclResult acl_account_remove(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error)) {
    return error;
  }
  if (!reject_unknown_keys(request, {"id"}, error)) {
    return error;
  }
  if (!request.contains("id") || !request["id"].is_string()) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "id is required");
  }
  const std::string id = request["id"].get<std::string>();
  const std::vector<AccountData> saved = load_saved_accounts(core);
  const AccountData active = load_account(core);
  std::vector<AccountData> remaining;
  bool removed_active = false;
  for (const auto& item : saved) {
    if (item.id == id) {
      if (active.linked && active.id == id) {
        removed_active = true;
      }
      continue;
    }
    remaining.push_back(item);
  }
  AccountData next_active = active;
  if (removed_active) {
    next_active = AccountData{};
  }
  std::string save_error;
  if (!write_accounts_file(core, next_active, remaining, save_error)) {
    return failure(kConfigWriteFailed, "CONFIG_WRITE_FAILED", save_error);
  }
  std::error_code ec;
  const fs::path removed_skin = microsoft_account_skin_path(core, id);
  if (!removed_skin.empty()) {
    fs::remove(removed_skin, ec);
  }
  if (removed_active) {
    fs::remove(acl_dir(core) / "skins" / "microsoft.png", ec);
  }
  AppConfig config;
  if (!load_config(core, config, error)) {
    return error;
  }
  return success(accounts_status_json(core, config));
}

struct BedrockRuntimeInspection {
  acl::bedrock::PlatformPlan plan;
  std::string state;
  bool ready = false;
  bool installed = false;
  bool update_available = false;
  bool prepared = false;
  std::string installed_version;
  std::string installed_runtime_id;
  std::string installed_sha256;
  fs::path previous_install_dir;
  fs::path install_dir;
  fs::path wrapper_path;
  fs::path entry_path;
  fs::path data_dir;
  fs::path marker_path;
};






bool compatibility_has_game_build(const fs::path& directory) {
  std::error_code ec;
  if (!fs::is_directory(directory, ec)) {
    return false;
  }
  if (fs::is_regular_file(directory / "Minecraft.Windows.exe", ec)) {
    return true;
  }
  for (int depth = 0; depth < 3; ++depth) {
    std::vector<fs::path> level;
    for (const auto& entry : fs::directory_iterator(directory, fs::directory_options::skip_permission_denied, ec)) {
      if (ec) {
        break;
      }
      if (entry.is_directory(ec)) {
        level.push_back(entry.path());
      }
    }
    for (const auto& child : level) {
      if (fs::is_regular_file(child / "Minecraft.Windows.exe", ec)) {
        return true;
      }
    }
    if (level.empty()) {
      break;
    }
    
    
    for (const auto& child : level) {
      for (const auto& entry : fs::directory_iterator(child, fs::directory_options::skip_permission_denied, ec)) {
        if (!ec && entry.is_directory(ec) && fs::is_regular_file(entry.path() / "Minecraft.Windows.exe", ec)) {
          return true;
        }
      }
    }
    break;
  }
  return false;
}

bool compatibility_layer_prepared(const BedrockRuntimeInspection& inspection) {
  const auto& plan = inspection.plan;
  if (plan.native) {
    return inspection.ready;
  }
  if (!inspection.ready) {
    return false;
  }
  std::error_code ec;
  if (plan.platform == "linux") {
    const fs::path settings_path = inspection.data_dir / "settings.json";
    std::ifstream input(settings_path, std::ios::binary);
    if (!input.is_open()) {
      return false;
    }
    const nlohmann::json settings = nlohmann::json::parse(input, nullptr, false);
    if (settings.is_discarded() || !settings.is_object()) {
      return false;
    }
    std::string game_dir = settings.value("game_dir", "");
    if (game_dir.empty()) {
      return false;
    }
    fs::path resolved(game_dir);
    if (resolved.is_relative()) {
      resolved = inspection.data_dir / resolved;
    }
    return compatibility_has_game_build(resolved);
  }
  if (plan.platform == "macos") {
    const fs::path instances =
        inspection.data_dir / "localappdata" / "LeviLauncher" / "Instances";
    if (!fs::is_directory(instances, ec)) {
      return false;
    }
    for (const auto& entry : fs::directory_iterator(instances, ec)) {
      if (ec || !entry.is_directory(ec)) {
        continue;
      }
      if (fs::is_regular_file(entry.path() / "version.json", ec) ||
          compatibility_has_game_build(entry.path())) {
        return true;
      }
    }
  }
  return false;
}

struct RuntimeMarker {
  bool exists = false;
  std::string runtime_id;
  std::string version;
  std::string package_sha256;
};

RuntimeMarker read_runtime_marker(const fs::path& path) {
  RuntimeMarker marker;
  std::error_code ec;
  if (!fs::is_regular_file(path, ec)) {
    return marker;
  }
  std::ifstream input(path, std::ios::binary);
  const nlohmann::json parsed = nlohmann::json::parse(input, nullptr, false);
  if (parsed.is_discarded() || !parsed.is_object()) {
    return marker;
  }
  marker.exists = true;
  marker.runtime_id = parsed.value("runtimeId", "");
  marker.version = parsed.value("version", "");
  marker.package_sha256 = parsed.value("packageSha256", "");
  return marker;
}

std::string sha256_file_hex(const fs::path& path, bool& ok) {
  ok = false;
  std::ifstream input(path, std::ios::binary);
  if (!input.is_open()) {
    return {};
  }
  std::string content((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
  if (!input.good() && !input.eof()) {
    return {};
  }
  const auto digest = sha256_bytes(content);
  ok = true;
  return hex_encode(digest.data(), digest.size());
}

BedrockRuntimeInspection inspect_bedrock_runtime(const AclCore* core) {
  BedrockRuntimeInspection inspection;
  inspection.plan = acl::bedrock::detect_current_plan(root_path(core));
  const auto& plan = inspection.plan;
  if (plan.native) {
    inspection.state = plan.compatible() ? "native" : "unsupported";
    inspection.ready = plan.compatible();
    inspection.installed = plan.compatible();
    inspection.prepared = inspection.ready;
    return inspection;
  }
  const fs::path runtimes_root = bedrock_runtime_root(core);
  inspection.install_dir = runtimes_root / plan.installSubdir;
  inspection.wrapper_path = runtimes_root / fs::path(plan.installSubdir).parent_path() / plan.wrapperFileName;
  inspection.entry_path = inspection.install_dir / plan.runtime.entryRelPath;
  inspection.data_dir = inspection.install_dir / plan.dataDirName;
  inspection.marker_path = inspection.install_dir / "runtime.json";
  if (!plan.compatible()) {
    inspection.state = "unsupported";
    return inspection;
  }
  std::error_code ec;
  const RuntimeMarker marker = read_runtime_marker(inspection.marker_path);
  const bool marker_ok = marker.exists && marker.runtime_id == plan.runtime.id &&
                         marker.version == plan.runtime.version &&
                         marker.package_sha256 == plan.runtime.packageSha256;
  const bool entry_ok = fs::exists(inspection.entry_path, ec);
  const bool wrapper_ok = fs::is_regular_file(inspection.wrapper_path, ec);
  if (marker_ok && entry_ok && wrapper_ok) {
    inspection.state = "ready";
    inspection.ready = true;
    inspection.installed = true;
    inspection.installed_version = marker.version;
    inspection.installed_runtime_id = marker.runtime_id;
    inspection.installed_sha256 = marker.package_sha256;
    inspection.prepared = compatibility_layer_prepared(inspection);
    return inspection;
  }
  const fs::path platform_root = inspection.install_dir.parent_path();
  bool found_previous = false;
  std::string best_version;
  for (const auto& entry : fs::directory_iterator(platform_root, ec)) {
    if (ec) {
      break;
    }
    if (!entry.is_directory(ec)) {
      continue;
    }
    const std::string directory_name = path_utf8(entry.path().filename());
    if (directory_name.find(".staging-") != std::string::npos ||
        directory_name.find(".backup-") != std::string::npos) {
      continue;
    }
    const RuntimeMarker candidate = read_runtime_marker(entry.path() / "runtime.json");
    if (!candidate.exists || candidate.runtime_id != plan.runtime.id) {
      continue;
    }
    const bool matches_plan = candidate.version == plan.runtime.version &&
                              candidate.package_sha256 == plan.runtime.packageSha256;
    if (matches_plan) {
      continue;
    }
    if (!found_previous || best_version.empty() ||
        acl::bedrock::version_is_newer(candidate.version, best_version)) {
      found_previous = true;
      best_version = candidate.version;
      inspection.update_available = true;
      inspection.installed = true;
      inspection.installed_version = candidate.version;
      inspection.installed_runtime_id = candidate.runtime_id;
      inspection.installed_sha256 = candidate.package_sha256;
      inspection.previous_install_dir = entry.path();
    }
  }
  if (inspection.update_available) {
    inspection.state = "update_available";
    return inspection;
  }
  if (fs::exists(inspection.install_dir, ec) || fs::exists(inspection.wrapper_path, ec)) {
    inspection.state = "incomplete";
  } else {
    inspection.state = "missing";
  }
  return inspection;
}

nlohmann::json bedrock_compatibility_json(const BedrockRuntimeInspection& inspection) {
  const auto& plan = inspection.plan;
  nlohmann::json requirements = nlohmann::json::array();
  nlohmann::json blocked = nlohmann::json::array();
  for (const auto& requirement : plan.requirements) {
    requirements.push_back({
        {"id", requirement.id},
        {"label", requirement.label},
        {"detail", requirement.detail},
        {"satisfied", requirement.satisfied},
        {"required", requirement.required},
    });
    if (requirement.required && !requirement.satisfied) {
      blocked.push_back(requirement.label + "：" + requirement.detail);
    }
  }
  const auto& runtime = plan.runtime;
  return {
      {"platform", plan.platform},
      {"arch", plan.arch},
      {"native", plan.native},
      {"mode", plan.mode},
      {"compatibilityRequired", !plan.native},
      {"state", inspection.state},
      {"ready", inspection.ready},
      {"installed", inspection.installed},
      {"updateAvailable", inspection.update_available},
      {"installedVersion", inspection.installed_version},
      {"compatible", plan.compatible()},
      {"runtime",
       {
           {"id", runtime.id},
           {"name", runtime.name},
           {"displayName", runtime.displayName},
           {"modeLabel", runtime.modeLabel},
           {"version", runtime.version},
           {"source", runtime.source},
           {"license", runtime.license},
           {"licenseUrl", runtime.licenseUrl},
           {"summary", runtime.summary},
           {"notes", runtime.notes},
           {"packageBytes", runtime.packageBytes},
           {"installedBytes", runtime.installedBytes},
           {"diskRequirementBytes", runtime.diskRequirementBytes},
           {"archiveType", runtime.archiveType},
           {"entryRelPath", runtime.entryRelPath},
       }},
      {"packageBytes", runtime.packageBytes},
      {"installedBytes", runtime.installedBytes},
      {"diskRequirementBytes", runtime.diskRequirementBytes},
      {"licenseUrl", runtime.licenseUrl},
      {"requirements", requirements},
      {"blockedReasons", blocked},
      {"installPath", path_utf8(inspection.install_dir)},
      {"wrapperPath", path_utf8(inspection.wrapper_path)},
      {"entryPath", path_utf8(inspection.entry_path)},
      {"dataDir", path_utf8(inspection.data_dir)},
      {"notice", plan.notice},
      {"requiresMicrosoftAccount", true},
      {"prepared", inspection.prepared},
      {"setupRequired", !plan.native && inspection.ready && !inspection.prepared},
      {"setupHint", plan.native ? "" : "首次使用兼容层需先完成微软账号登录并下载游戏，完成后即可从启动器直接启动"},
  };
}

std::string bedrock_blocked_message(const BedrockRuntimeInspection& inspection) {
  std::string message = "不满足运行要求：";
  bool first = true;
  for (const auto& requirement : inspection.plan.requirements) {
    if (requirement.required && !requirement.satisfied) {
      if (!first) {
        message += "；";
      }
      message += requirement.label + "（" + requirement.detail + "）";
      first = false;
    }
  }
  return message;
}

bool ensure_compat_channel(AclCore* core, std::string& error_message) {
  const fs::path channel_dir = bedrock_dir(core) / "versions" / "release";
  std::error_code ec;
  fs::create_directories(channel_dir, ec);
  if (ec) {
    error_message = "无法创建基岩版兼容层频道目录";
    return false;
  }
  const fs::path metadata_path = channel_dir / "version.json";
  const nlohmann::json metadata = {
      {"id", "release"},
      {"type", "compat"},
      {"releaseTime", ""},
      {"runtimeManaged", true},
  };
  const fs::path temp_path = channel_dir / "version.json.tmp";
  {
    std::ofstream output(temp_path, std::ios::binary | std::ios::trunc);
    if (!output.is_open()) {
      error_message = "无法写入基岩版兼容层频道信息";
      return false;
    }
    output << metadata.dump(2);
    output.close();
    if (!output.good()) {
      error_message = "无法写入基岩版兼容层频道信息";
      return false;
    }
  }
  fs::remove(metadata_path, ec);
  ec.clear();
  fs::rename(temp_path, metadata_path, ec);
  if (ec) {
    error_message = "无法保存基岩版兼容层频道信息";
    return false;
  }
  AclResult error{};
  AppConfig config;
  if (!load_config(core, config, error)) {
    error_message = "无法读取启动器配置";
    return false;
  }
  if (config.selectedBedrockVersion.empty()) {
    config.selectedBedrockVersion = "release";
    if (!save_config(core, config, error_message)) {
      return false;
    }
  }
  return true;
}

bool write_bedrock_wrapper(const BedrockRuntimeInspection& inspection, std::string& error_message) {
  const auto& plan = inspection.plan;
  const auto quote = [](const std::string& value) {
#ifdef _WIN32
    return shell_quote_double(value);
#else
    return shell_quote_single(value);
#endif
  };
  const std::string data_dir = path_utf8(inspection.data_dir);
  const std::string entry = path_utf8(inspection.entry_path);
  std::string script = "#!/bin/sh\n";
  script += "# Generated by All Craft Launcher. Updated automatically on compatibility layer changes.\n";
  if (plan.platform == "linux") {
    script += "mkdir -p " + quote(data_dir) + " " + quote(data_dir + "/cache/mesa-shaders") + "\n";
    script += "export BOL_HOME=" + quote(data_dir) + "\n";
    
    
    
    script += "if [ ! -e /dev/fuse ] || { ! command -v fusermount3 >/dev/null 2>&1 && ! command -v fusermount >/dev/null 2>&1; } || ! ldconfig -p 2>/dev/null | grep -q 'libfuse.so.2'; then\n";
    script += "  export APPIMAGE_EXTRACT_AND_RUN=1\n";
    script += "fi\n";
    
    
    script += "export MESA_SHADER_CACHE_DIR=" + quote(data_dir + "/cache/mesa-shaders") + "\n";
    script += "export MESA_DISK_CACHE_SINGLE_FILE=1\n";
    
    
    
    script += "if [ -S /run/gamemode.socket ] && command -v gamemoderun >/dev/null 2>&1; then\n";
    script += "  exec gamemoderun " + quote(entry) + " \"$@\"\n";
    script += "fi\n";
  } else if (plan.platform == "macos") {
    script += "mkdir -p " + quote(data_dir + "/home") + " " + quote(data_dir + "/appdata") + " " +
              quote(data_dir + "/localappdata") + "\n";
    script += "export HOME=" + quote(data_dir + "/home") + "\n";
    script += "export APPDATA=" + quote(data_dir + "/appdata") + "\n";
    script += "export LOCALAPPDATA=" + quote(data_dir + "/localappdata") + "\n";
    
    
    script += "if command -v caffeinate >/dev/null 2>&1; then\n";
    script += "  caffeinate -i -w $$ >/dev/null 2>&1 &\n";
    script += "fi\n";
  }
  script += "exec " + quote(entry) + " \"$@\"\n";
  std::error_code ec;
  fs::create_directories(inspection.wrapper_path.parent_path(), ec);
  if (ec) {
    error_message = "无法创建兼容层运行目录";
    return false;
  }
  const fs::path temp_path = path_utf8(inspection.wrapper_path) + ".tmp";
  {
    std::ofstream output(temp_path, std::ios::binary | std::ios::trunc);
    if (!output.is_open()) {
      error_message = "无法写入兼容层启动脚本";
      return false;
    }
    output << script;
    output.close();
    if (!output.good()) {
      error_message = "无法写入兼容层启动脚本";
      return false;
    }
  }
  fs::permissions(temp_path, fs::perms::owner_all, fs::perm_options::add, ec);
  ec.clear();
  fs::remove(inspection.wrapper_path, ec);
  ec.clear();
  fs::rename(temp_path, inspection.wrapper_path, ec);
  if (ec) {
    error_message = "无法保存兼容层启动脚本";
    return false;
  }
  return true;
}

bool prepare_bedrock_runtime_stage(const fs::path& archive_path, const fs::path& stage_dir,
                                   const acl::bedrock::RuntimePackage& runtime, std::string& error_message) {
  std::error_code ec;
  fs::create_directories(stage_dir, ec);
  if (ec) {
    error_message = "无法创建兼容层安装目录";
    return false;
  }
  const auto quote = [](const std::string& value) {
#ifdef _WIN32
    return shell_quote_double(value);
#else
    return shell_quote_single(value);
#endif
  };
  if (runtime.archiveType == "file") {
    const fs::path target = stage_dir / runtime.entryRelPath;
    fs::create_directories(target.parent_path(), ec);
    if (ec) {
      error_message = "无法创建兼容层目录";
      return false;
    }
    fs::copy_file(archive_path, target, fs::copy_options::overwrite_existing, ec);
    if (ec) {
      error_message = "无法复制兼容层程序到安装目录";
      return false;
    }
    fs::permissions(target, fs::perms::owner_all, fs::perm_options::add, ec);
  } else if (runtime.archiveType == "tar.gz") {
#ifdef _WIN32
    const std::string command = "tar -xzf " + quote(path_utf8(archive_path)) + " -C " + quote(path_utf8(stage_dir)) + " >NUL 2>NUL";
#else
    const std::string command = "tar -xzf " + quote(path_utf8(archive_path)) + " -C " + quote(path_utf8(stage_dir)) + " >/dev/null 2>&1";
#endif
    if (run_shell_command(command.c_str()) != 0) {
      error_message = "兼容层压缩包解压失败";
      return false;
    }
  } else if (runtime.archiveType == "dmg") {
#ifdef __APPLE__
    const fs::path mount_dir = fs::temp_directory_path() / ("acl-dmg-" + std::to_string(epoch_seconds_now()));
    fs::remove_all(mount_dir, ec);
    fs::create_directories(mount_dir, ec);
    const std::string attach = "hdiutil attach -nobrowse -readonly -mountpoint " + quote(path_utf8(mount_dir)) + " " +
                               quote(path_utf8(archive_path)) + " >/dev/null 2>&1";
    if (run_shell_command(attach.c_str()) != 0) {
      fs::remove_all(mount_dir, ec);
      error_message = "无法挂载 macOS 兼容层安装包";
      return false;
    }
    fs::path app_source;
    for (const auto& item : fs::directory_iterator(mount_dir, ec)) {
      if (item.is_directory(ec) && item.path().extension() == ".app") {
        app_source = item.path();
        break;
      }
    }
    if (app_source.empty()) {
      run_shell_command(("hdiutil detach " + quote(path_utf8(mount_dir)) + " >/dev/null 2>&1").c_str());
      fs::remove_all(mount_dir, ec);
      error_message = "macOS 兼容层安装包内未找到应用程序";
      return false;
    }
    const fs::path app_target = stage_dir / app_source.filename();
    bool copied = false;
    std::error_code ditto_ec;
    if (fs::exists("/usr/bin/ditto", ditto_ec)) {
      const std::string ditto = "/usr/bin/ditto " + quote(path_utf8(app_source)) + " " + quote(path_utf8(app_target)) +
                                " >/dev/null 2>&1";
      copied = run_shell_command(ditto) == 0 && fs::exists(app_target, ditto_ec);
    }
    if (!copied) {
      fs::remove_all(app_target, ditto_ec);
      ditto_ec.clear();
      fs::copy(app_source, app_target, fs::copy_options::recursive | fs::copy_options::overwrite_existing, ditto_ec);
      copied = !ditto_ec && fs::exists(app_target, ditto_ec);
    }
    run_shell_command("hdiutil detach " + quote(path_utf8(mount_dir)) + " >/dev/null 2>&1");
    fs::remove_all(mount_dir, ec);
    if (!copied) {
      error_message = "无法复制 macOS 兼容层到 ACL 目录";
      return false;
    }
#else
    error_message = "DMG 兼容层安装包只能在 macOS 上配置";
    return false;
#endif
  } else {
    error_message = "不支持的兼容层安装包格式";
    return false;
  }
  if (!fs::exists(stage_dir / runtime.entryRelPath, ec)) {
    error_message = "兼容层安装完成后未找到入口程序";
    return false;
  }
  return true;
}

std::string normalize_github_repo_url(const std::string& source) {
  std::string value = source;
  const std::string prefix = "https://github.com/";
  if (value.rfind(prefix, 0) != 0) {
    return {};
  }
  while (!value.empty() && value.back() == '/') {
    value.pop_back();
  }
  std::string rest = value.substr(prefix.size());
  if (rest.size() > 6 && rest.compare(rest.size() - 4, 4, ".git") == 0) {
    rest.erase(rest.size() - 4);
  }
  const std::size_t slash = rest.find('/');
  if (slash == std::string::npos || slash == 0 || slash + 1 >= rest.size() || rest.find('/', slash + 1) != std::string::npos) {
    return {};
  }
  const auto valid_part = [](const std::string& part) {
    if (part.empty() || part == "." || part == ".." || part.size() > 100) {
      return false;
    }
    for (const unsigned char ch : part) {
      if (std::isalnum(ch) == 0 && ch != '-' && ch != '_' && ch != '.') {
        return false;
      }
    }
    return true;
  };
  const std::string owner = rest.substr(0, slash);
  const std::string repo = rest.substr(slash + 1);
  if (!valid_part(owner) || !valid_part(repo)) {
    return {};
  }
  return prefix + owner + "/" + repo;
}

bool write_text_atomic(const fs::path& path, const std::string& content, std::string& error_message) {
  std::error_code ec;
  fs::create_directories(path.parent_path(), ec);
  if (ec) {
    error_message = "无法创建目录";
    return false;
  }
  const fs::path temp_path = path_utf8(path) + ".tmp-" + std::to_string(epoch_seconds_now());
  {
    std::ofstream output(temp_path, std::ios::binary | std::ios::trunc);
    if (!output.is_open()) {
      error_message = "无法写入文件";
      return false;
    }
    output << content;
    output.close();
    if (!output.good()) {
      fs::remove(temp_path, ec);
      error_message = "无法写入文件";
      return false;
    }
  }
  fs::remove(path, ec);
  ec.clear();
  fs::rename(temp_path, path, ec);
  if (ec) {
    fs::remove(temp_path, ec);
    error_message = "无法替换文件";
    return false;
  }
  return true;
}

std::string read_text_limited(const fs::path& path, std::size_t max_bytes) {
  std::ifstream input(path, std::ios::binary);
  if (!input.is_open()) {
    return {};
  }
  std::string content;
  char buffer[8192];
  while (input.good()) {
    input.read(buffer, sizeof(buffer));
    const std::streamsize got = input.gcount();
    if (got <= 0) {
      break;
    }
    if (content.size() + static_cast<std::size_t>(got) > max_bytes) {
      return {};
    }
    content.append(buffer, static_cast<std::size_t>(got));
  }
  return content;
}

bool github_fetch_text(const std::string& url, const fs::path& target, std::string& error_message,
                       int max_seconds = 12) {
  if (url.rfind("https://github.com/", 0) != 0 || url.find_first_of("\r\n\"'`$\\") != std::string::npos) {
    error_message = "发布源地址无效";
    return false;
  }
  const auto quote = [](const std::string& value) {
#ifdef _WIN32
    return shell_quote_double(value);
#else
    return shell_quote_single(value);
#endif
  };
#ifdef _WIN32
  const std::string redirect = " >NUL 2>NUL";
#else
  const std::string redirect = " >/dev/null 2>&1";
#endif
  std::error_code ec;
  fs::create_directories(target.parent_path(), ec);
  const fs::path part_path = path_utf8(target) + ".part";
  fs::remove(part_path, ec);
  const std::string command = "curl -fsSL --connect-timeout 4 --max-time " + std::to_string(max_seconds) +
                              " -o " + quote(path_utf8(part_path)) + " " + quote(url) + redirect;
  if (run_shell_command(command.c_str()) != 0 || !fs::is_regular_file(part_path, ec)) {
    fs::remove(part_path, ec);
    error_message = "网络请求失败";
    return false;
  }
  fs::remove(target, ec);
  ec.clear();
  fs::rename(part_path, target, ec);
  if (ec) {
    fs::remove(part_path, ec);
    error_message = "无法保存发布信息";
    return false;
  }
  return true;
}

bool parse_unsigned_decimal(const std::string& text, std::uint64_t& value) {
  std::size_t begin = 0;
  while (begin < text.size() && (text[begin] == ' ' || text[begin] == '\t')) {
    ++begin;
  }
  std::size_t end = text.size();
  while (end > begin && (text[end - 1] == ' ' || text[end - 1] == '\t' || text[end - 1] == '\r' ||
                         text[end - 1] == '\n')) {
    --end;
  }
  if (begin >= end || end - begin > 20) {
    return false;
  }
  std::uint64_t result = 0;
  for (std::size_t index = begin; index < end; ++index) {
    const char ch = text[index];
    if (ch < '0' || ch > '9') {
      return false;
    }
    const std::uint64_t digit = static_cast<std::uint64_t>(ch - '0');
    if (result > (std::numeric_limits<std::uint64_t>::max() - digit) / 10ULL) {
      return false;
    }
    result = result * 10ULL + digit;
  }
  value = result;
  return true;
}

bool read_header_size(const fs::path& headers_path, const std::string& header_name, std::uint64_t& value) {
  std::ifstream input(headers_path, std::ios::binary);
  if (!input.is_open()) {
    return false;
  }
  bool found = false;
  std::string line;
  while (std::getline(input, line)) {
    if (!line.empty() && line.back() == '\r') {
      line.pop_back();
    }
    const std::string lower = to_lower_ascii(line);
    if (lower.rfind(header_name, 0) == 0) {
      std::uint64_t parsed = 0;
      if (parse_unsigned_decimal(line.substr(header_name.size()), parsed) && parsed > 0) {
        value = parsed;
        found = true;
      }
    }
  }
  return found;
}

bool github_fetch_asset_size(const std::string& url, std::uint64_t& size, std::string& error_message) {
  if (url.rfind("https://github.com/", 0) != 0 || url.find_first_of("\r\n\"'`$\\") != std::string::npos) {
    error_message = "安装包地址无效";
    return false;
  }
  const auto quote = [](const std::string& value) {
#ifdef _WIN32
    return shell_quote_double(value);
#else
    return shell_quote_single(value);
#endif
  };
#ifdef _WIN32
  const std::string redirect = " >NUL 2>NUL";
  const std::string null_device = "NUL";
#else
  const std::string redirect = " >/dev/null 2>&1";
  const std::string null_device = "/dev/null";
#endif
  const fs::path headers_path = fs::temp_directory_path() / ("acl-runtime-headers-" + std::to_string(epoch_seconds_now()) + ".txt");
  std::error_code ec;
  fs::remove(headers_path, ec);
  const std::string command = "curl -fsSLI --connect-timeout 4 --max-time 12 -D " + quote(path_utf8(headers_path)) + " -o " +
                              null_device + " " + quote(url) + redirect;
  bool ok = run_shell_command(command.c_str()) == 0 && fs::is_regular_file(headers_path, ec) &&
            read_header_size(headers_path, "content-length:", size);
  if (!ok) {
    fs::remove(headers_path, ec);
    const std::string range_command = "curl -fsSL --connect-timeout 4 --max-time 12 --range 0-0 -D " +
                                      quote(path_utf8(headers_path)) + " -o " + null_device + " " + quote(url) + redirect;
    ok = run_shell_command(range_command.c_str()) == 0 && fs::is_regular_file(headers_path, ec);
    if (ok) {
      std::ifstream input(headers_path, std::ios::binary);
      std::string line;
      while (std::getline(input, line)) {
        if (!line.empty() && line.back() == '\r') {
          line.pop_back();
        }
        const std::string lower = to_lower_ascii(line);
        const std::string header = "content-range:";
        if (lower.rfind(header, 0) == 0) {
          const std::size_t slash = line.rfind('/');
          std::uint64_t parsed = 0;
          if (slash != std::string::npos && parse_unsigned_decimal(line.substr(slash + 1), parsed) && parsed > 0) {
            size = parsed;
            break;
          }
        }
      }
      ok = size > 0;
    }
  }
  fs::remove(headers_path, ec);
  if (!ok || size == 0 || size > 8ULL * 1024ULL * 1024ULL * 1024ULL) {
    error_message = "无法获取安装包大小";
    return false;
  }
  return true;
}

bool refresh_runtime_latest(AclCore* core, bool force, bool& checked, std::string& error_message) {
  checked = false;
  const fs::path root = root_path(core);
  std::error_code ec;
  const fs::path latest_file = root / "ACL" / "runtime-latest.json";
  if (fs::is_regular_file(root / "ACL" / "runtime-catalog.json", ec)) {
    return true;
  }
  const acl::bedrock::PlatformPlan base_plan = acl::bedrock::detect_current_plan(root);
  if (base_plan.native || !base_plan.compatible()) {
    return true;
  }
  const fs::path acl_root = root / "ACL";
  fs::create_directories(acl_root, ec);
  const fs::path check_file = acl_root / "runtime-release-check.json";
  const long long now = epoch_seconds_now();
  if (fs::is_regular_file(check_file, ec)) {
    std::ifstream input(check_file, std::ios::binary);
    const nlohmann::json parsed = nlohmann::json::parse(input, nullptr, false);
    if (!parsed.is_discarded() && parsed.is_object() && parsed.value("platform", "") == base_plan.platform) {
      const long long checked_at = parsed.value("checkedAt", 0LL);
      if (!force && checked_at > 0 && checked_at <= now + 300 && now - checked_at < 3600) {
        return true;
      }
    }
  }
  const std::string repo_url = normalize_github_repo_url(base_plan.runtime.source);
  if (repo_url.empty()) {
    error_message = "未找到可信的兼容层发布源";
    return false;
  }
  const long long refresh_deadline = epoch_seconds_now() + 25;
  const fs::path cache_dir = acl_root / "cache" / "runtimes";
  const fs::path atom_path = cache_dir / "release-feed.atom";
  std::string fetch_error;
  if (!github_fetch_text(repo_url + "/releases.atom", atom_path, fetch_error)) {
    error_message = "无法查询兼容层最新版本：" + fetch_error;
    return false;
  }
  const std::string atom_xml = read_text_limited(atom_path, 4 * 1024 * 1024);
  if (atom_xml.empty()) {
    error_message = "兼容层发布信息为空或过大";
    return false;
  }
  const std::vector<std::string> tags = acl::bedrock::parse_release_feed_tags(atom_xml);
  if (tags.empty()) {
    error_message = "兼容层发布信息中没有可用版本";
    return false;
  }
  bool selected_found = false;
  acl::bedrock::ReleaseAsset selected_asset;
  std::string selected_tag;
  std::size_t inspected = 0;
  for (const auto& tag : tags) {
    if (inspected >= 6 || epoch_seconds_now() >= refresh_deadline) {
      break;
    }
    ++inspected;
    const fs::path assets_path = cache_dir / "release-assets.html";
    if (!github_fetch_text(repo_url + "/releases/expanded_assets/" + tag, assets_path, fetch_error, 10)) {
      continue;
    }
    const std::string html = read_text_limited(assets_path, 4 * 1024 * 1024);
    if (html.empty()) {
      continue;
    }
    const auto assets = acl::bedrock::parse_release_assets(html, repo_url, tag);
    const auto chosen = acl::bedrock::select_runtime_asset(base_plan.platform, assets);
    if (chosen.has_value()) {
      selected_found = true;
      selected_asset = *chosen;
      selected_tag = tag;
      break;
    }
  }
  if (!selected_found) {
    error_message = "未在兼容层发布页找到匹配当前平台的安装包";
    return false;
  }
  const std::string version = acl::bedrock::normalize_release_version(selected_tag);
  if (version.empty() || !acl::bedrock::valid_sha256(selected_asset.sha256)) {
    error_message = "兼容层发布信息校验失败";
    return false;
  }
  const auto write_check_state = [&](bool has_update) {
    nlohmann::json state = {
        {"checkedAt", now},
        {"platform", base_plan.platform},
        {"tag", selected_tag},
        {"version", version},
        {"assetName", selected_asset.name},
        {"hasUpdate", has_update},
    };
    std::string ignored;
    write_text_atomic(check_file, state.dump(2) + "\n", ignored);
  };
  const bool newer = acl::bedrock::version_is_newer(version, base_plan.runtime.version);
  const bool same_version = version == base_plan.runtime.version;
  const bool same_sha = same_version &&
                        to_lower_ascii(selected_asset.sha256) == to_lower_ascii(base_plan.runtime.packageSha256);
  if (!newer && !same_version) {
    write_check_state(false);
    checked = true;
    return true;
  }
  if (same_sha) {
    write_check_state(false);
    checked = true;
    return true;
  }
  std::uint64_t package_bytes = 0;
  if (!github_fetch_asset_size(selected_asset.url, package_bytes, fetch_error)) {
    error_message = "无法读取兼容层安装包大小：" + fetch_error;
    return false;
  }
  const std::string archive_type = base_plan.platform == "linux" ? "file" : base_plan.runtime.archiveType;
  const std::string entry_rel =
      base_plan.platform == "linux" ? selected_asset.name : base_plan.runtime.entryRelPath;
  const nlohmann::json latest = {
      {"generatedAt", now},
      {"tag", selected_tag},
      {"platforms",
       {
           {base_plan.platform,
            {
                {"runtimeId", base_plan.runtime.id},
                {"version", version},
                {"packageUrl", selected_asset.url},
                {"packageSha256", to_lower_ascii(selected_asset.sha256)},
                {"packageBytes", package_bytes},
                {"installedBytes", base_plan.runtime.installedBytes},
                {"archiveType", archive_type},
                {"archiveFileName", selected_asset.name},
                {"entryRelPath", entry_rel},
                {"launchArgs", base_plan.launchArgs},
            }},
       }},
  };
  if (!write_text_atomic(latest_file, latest.dump(2) + "\n", fetch_error)) {
    error_message = "无法保存兼容层最新版本清单：" + fetch_error;
    return false;
  }
  const acl::bedrock::PlatformPlan verified_plan = acl::bedrock::detect_current_plan(root);
  if (verified_plan.runtime.version != version ||
      to_lower_ascii(verified_plan.runtime.packageSha256) != to_lower_ascii(selected_asset.sha256)) {
    fs::remove(latest_file, ec);
    error_message = "兼容层最新版本清单校验失败";
    return false;
  }
  write_check_state(true);
  checked = true;
  return true;
}

void rewrite_json_prefix(nlohmann::json& value, const std::string& old_prefix, const std::string& new_prefix) {
  if (value.is_string()) {
    const std::string text = value.get<std::string>();
    if (text.rfind(old_prefix, 0) == 0 &&
        (text.size() == old_prefix.size() || text[old_prefix.size()] == '/' || text[old_prefix.size()] == '\\')) {
      value = new_prefix + text.substr(old_prefix.size());
    }
    return;
  }
  if (value.is_object()) {
    for (auto& item : value.items()) {
      rewrite_json_prefix(item.value(), old_prefix, new_prefix);
    }
    return;
  }
  if (value.is_array()) {
    for (auto& item : value) {
      rewrite_json_prefix(item, old_prefix, new_prefix);
    }
  }
}

void rewrite_compat_settings_paths(const fs::path& new_data_dir, const fs::path& old_data_dir) {
  
  
  
  
  
  std::error_code ec;
  const std::string old_prefix = path_utf8(old_data_dir);
  const std::string new_prefix = path_utf8(new_data_dir);
  const fs::path content_link = new_data_dir / "content";
  if (fs::is_symlink(content_link, ec)) {
    const fs::path link_target = fs::read_symlink(content_link, ec);
    if (!ec) {
      const std::string target_text = path_utf8(link_target);
      if (target_text.rfind(old_prefix, 0) == 0 &&
          (target_text.size() == old_prefix.size() || target_text[old_prefix.size()] == '/' ||
           target_text[old_prefix.size()] == '\\')) {
        fs::remove(content_link, ec);
        ec.clear();
        fs::create_symlink(fs::path(new_prefix + target_text.substr(old_prefix.size())), content_link, ec);
      }
    }
  }
  const fs::path settings_path = new_data_dir / "settings.json";
  ec.clear();
  if (!fs::is_regular_file(settings_path, ec)) {
    return;
  }
  std::ifstream input(settings_path, std::ios::binary);
  nlohmann::json settings = nlohmann::json::parse(input, nullptr, false);
  if (settings.is_discarded() || !settings.is_object()) {
    return;
  }
  rewrite_json_prefix(settings, old_prefix, new_prefix);
  const fs::path temp_path = path_utf8(settings_path) + ".acl-tmp";
  {
    std::ofstream output(temp_path, std::ios::binary | std::ios::trunc);
    if (!output.is_open()) {
      return;
    }
    output << settings.dump(2);
    output.close();
    if (!output.good()) {
      fs::remove(temp_path, ec);
      return;
    }
  }
  fs::remove(settings_path, ec);
  ec.clear();
  fs::rename(temp_path, settings_path, ec);
  if (ec) {
    fs::remove(temp_path, ec);
  }
}

bool move_compat_runtime_data(const fs::path& source_dir, const fs::path& target_dir, const std::string& data_dir_name,
                              std::string& error_message) {
  std::error_code ec;
  const fs::path source = source_dir / data_dir_name;
  if (!fs::exists(source, ec)) {
    return true;
  }
  const fs::path target = target_dir / data_dir_name;
  fs::remove_all(target, ec);
  ec.clear();
  
  
  
  
  fs::rename(source, target, ec);
  if (!ec) {
    rewrite_compat_settings_paths(target, source);
    return true;
  }
  ec.clear();
  fs::copy(source, target, fs::copy_options::recursive | fs::copy_options::copy_symlinks, ec);
  if (ec) {
    
    std::error_code cleanup_ec;
    fs::remove_all(target, cleanup_ec);
    error_message = "无法迁移兼容层数据目录：" + ec.message();
    return false;
  }
  rewrite_compat_settings_paths(target, source);
  fs::remove_all(source, ec);
  return true;
}

bool install_bedrock_runtime_impl(AclCore* core, bool force, nlohmann::json& payload, AclResult& error) {
  std::error_code ec;
  fs::create_directories(root_path(core) / "ACL", ec);
  BedrockRuntimeInspection inspection = inspect_bedrock_runtime(core);
  const auto& plan = inspection.plan;
  if (inspection.plan.native) {
    if (!plan.compatible()) {
      error = failure(kCompatibilityUnsupported, "COMPATIBILITY_UNSUPPORTED", bedrock_blocked_message(inspection));
      return false;
    }
    payload = bedrock_compatibility_json(inspection);
    payload["alreadyInstalled"] = true;
    payload["verified"] = true;
    payload["downloadedBytes"] = 0ULL;
    return true;
  }
  if (!plan.compatible()) {
    error = failure(kCompatibilityUnsupported, "COMPATIBILITY_UNSUPPORTED", bedrock_blocked_message(inspection));
    return false;
  }
  if (!force && inspection.ready) {
    payload = bedrock_compatibility_json(inspection);
    payload["alreadyInstalled"] = true;
    payload["verified"] = true;
    payload["downloadedBytes"] = 0ULL;
    return true;
  }
  const auto& runtime = plan.runtime;
  const fs::path cache_dir = acl_dir(core) / "cache" / "runtimes";
  fs::create_directories(cache_dir, ec);
  if (ec) {
    error = failure(kDirCreateFailed, "DIR_CREATE_FAILED", "无法创建兼容层下载缓存目录");
    return false;
  }
  const fs::path archive_path = cache_dir / runtime.archiveFileName;
  bool archive_ok = false;
  if (fs::is_regular_file(archive_path, ec) && fs::file_size(archive_path, ec) == runtime.packageBytes) {
    bool hashed = false;
    const std::string digest = sha256_file_hex(archive_path, hashed);
    archive_ok = hashed && to_lower_ascii(digest) == to_lower_ascii(runtime.packageSha256);
  }
  if (!archive_ok) {
    fs::remove(archive_path, ec);
    std::string download_error;
    if (!run_curl_download(runtime.packageUrl, archive_path, download_error, effective_download_speed_limit(core))) {
      error = failure(kDownloadFailed, "DOWNLOAD_FAILED", "兼容层下载失败：" + download_error);
      return false;
    }
  }
  bool hashed = false;
  const std::string digest = sha256_file_hex(archive_path, hashed);
  if (!hashed) {
    error = failure(kHashMismatch, "HASH_MISMATCH", "无法读取兼容层安装包以校验 SHA-256");
    return false;
  }
  if (to_lower_ascii(digest) != to_lower_ascii(runtime.packageSha256)) {
    fs::remove(archive_path, ec);
    error = failure(kHashMismatch, "HASH_MISMATCH", "兼容层校验失败，已删除下载文件");
    return false;
  }
  if (fs::file_size(archive_path, ec) != runtime.packageBytes) {
    fs::remove(archive_path, ec);
    error = failure(kHashMismatch, "HASH_MISMATCH", "兼容层安装包大小与清单不一致");
    return false;
  }
  const fs::path runtimes_root = bedrock_runtime_root(core);
  fs::create_directories(inspection.install_dir.parent_path(), ec);
  if (ec) {
    error = failure(kDirCreateFailed, "DIR_CREATE_FAILED", "无法创建 ACL 兼容层目录");
    return false;
  }
  static std::atomic<std::uint64_t> stage_counter{0};
  const fs::path stage_dir = path_utf8(inspection.install_dir) + ".staging-" +
                             std::to_string(stage_counter.fetch_add(1, std::memory_order_relaxed) + 1);
  fs::remove_all(stage_dir, ec);
  std::string stage_error;
  if (!prepare_bedrock_runtime_stage(archive_path, stage_dir, runtime, stage_error)) {
    fs::remove_all(stage_dir, ec);
    error = failure(kCompatibilityInstallFailed, "COMPATIBILITY_INSTALL_FAILED", stage_error);
    return false;
  }
  const nlohmann::json marker = {
      {"runtimeId", runtime.id},
      {"version", runtime.version},
      {"packageSha256", runtime.packageSha256},
      {"platform", plan.platform},
      {"source", runtime.source},
      {"installedAt", epoch_seconds_now()},
  };
  {
    std::ofstream output(stage_dir / "runtime.json", std::ios::binary | std::ios::trunc);
    if (!output.is_open()) {
      fs::remove_all(stage_dir, ec);
      error = failure(kCompatibilityInstallFailed, "COMPATIBILITY_INSTALL_FAILED", "无法写入兼容层状态文件");
      return false;
    }
    output << marker.dump(2);
    output.close();
    if (!output.good()) {
      fs::remove_all(stage_dir, ec);
      error = failure(kCompatibilityInstallFailed, "COMPATIBILITY_INSTALL_FAILED", "无法写入兼容层状态文件");
      return false;
    }
  }
  const std::string previous_version = inspection.installed_version;
  const fs::path backup_dir = path_utf8(inspection.install_dir) + ".backup-" +
                              std::to_string(stage_counter.fetch_add(1, std::memory_order_relaxed) + 1);
  fs::remove_all(backup_dir, ec);
  ec.clear();
  bool moved_existing = false;
  if (fs::exists(inspection.install_dir, ec)) {
    ec.clear();
    fs::rename(inspection.install_dir, backup_dir, ec);
    if (ec) {
      fs::remove_all(stage_dir, ec);
      error = failure(kCompatibilityInstallFailed, "COMPATIBILITY_INSTALL_FAILED", "无法备份现有兼容层安装目录");
      return false;
    }
    moved_existing = true;
  }
  ec.clear();
  const bool old_wrapper_existed = fs::is_regular_file(inspection.wrapper_path, ec);
  const std::string old_wrapper_content = old_wrapper_existed ? read_text_limited(inspection.wrapper_path, 1024 * 1024) : "";
  
  
  
  fs::path legacy_data_source;
  if (moved_existing) {
    legacy_data_source = backup_dir;
  } else if (!inspection.previous_install_dir.empty() && fs::exists(inspection.previous_install_dir, ec)) {
    legacy_data_source = inspection.previous_install_dir;
  }
  fs::rename(stage_dir, inspection.install_dir, ec);
  if (ec) {
    if (moved_existing) {
      std::error_code restore_ec;
      fs::rename(backup_dir, inspection.install_dir, restore_ec);
    }
    fs::remove_all(stage_dir, ec);
    error = failure(kCompatibilityInstallFailed, "COMPATIBILITY_INSTALL_FAILED", "无法启用兼容层安装目录");
    return false;
  }
  const auto rollback = [&]() {
    std::error_code rollback_ec;
    if (!legacy_data_source.empty()) {
      const fs::path migrated = inspection.install_dir / plan.dataDirName;
      const fs::path original = legacy_data_source / plan.dataDirName;
      if (fs::exists(migrated, rollback_ec) && !fs::exists(original, rollback_ec)) {
        std::error_code data_ec;
        fs::rename(migrated, original, data_ec);
        if (data_ec) {
          data_ec.clear();
          fs::copy(migrated, original, fs::copy_options::recursive | fs::copy_options::copy_symlinks, data_ec);
        }
        if (!data_ec) {
          rewrite_compat_settings_paths(original, migrated);
        }
      }
    }
    fs::remove_all(inspection.install_dir, rollback_ec);
    if (moved_existing) {
      fs::rename(backup_dir, inspection.install_dir, rollback_ec);
    }
    if (old_wrapper_existed) {
      std::string restore_error;
      write_text_atomic(inspection.wrapper_path, old_wrapper_content, restore_error);
      fs::permissions(inspection.wrapper_path, fs::perms::owner_all, fs::perm_options::add, rollback_ec);
    } else {
      fs::remove(inspection.wrapper_path, rollback_ec);
    }
  };
  std::string wrapper_error;
  if (!write_bedrock_wrapper(inspection, wrapper_error)) {
    rollback();
    error = failure(kCompatibilityInstallFailed, "COMPATIBILITY_INSTALL_FAILED", wrapper_error);
    return false;
  }
  if (!legacy_data_source.empty()) {
    std::string data_error;
    if (!move_compat_runtime_data(legacy_data_source, inspection.install_dir, plan.dataDirName, data_error)) {
      rollback();
      error = failure(kCompatibilityInstallFailed, "COMPATIBILITY_INSTALL_FAILED", data_error);
      return false;
    }
  }
  std::string channel_error;
  if (!ensure_compat_channel(core, channel_error)) {
    rollback();
    error = failure(kCompatibilityInstallFailed, "COMPATIBILITY_INSTALL_FAILED", channel_error);
    return false;
  }
  if (moved_existing) {
    fs::remove_all(backup_dir, ec);
  }
  const fs::path platform_root = inspection.install_dir.parent_path();
  for (const auto& entry : fs::directory_iterator(platform_root, ec)) {
    if (ec) {
      break;
    }
    if (!entry.is_directory(ec)) {
      continue;
    }
    const fs::path candidate_dir = entry.path();
    if (candidate_dir == inspection.install_dir) {
      continue;
    }
    const std::string directory_name = path_utf8(candidate_dir.filename());
    if (directory_name.find(".staging-") != std::string::npos ||
        directory_name.find(".backup-") != std::string::npos) {
      continue;
    }
    const RuntimeMarker old_marker = read_runtime_marker(candidate_dir / "runtime.json");
    if (old_marker.exists && old_marker.runtime_id == runtime.id) {
      fs::remove_all(candidate_dir, ec);
    }
  }
  inspection = inspect_bedrock_runtime(core);
  payload = bedrock_compatibility_json(inspection);
  payload["alreadyInstalled"] = false;
  payload["verified"] = true;
  payload["downloadedBytes"] = runtime.packageBytes;
  if (!previous_version.empty()) {
    payload["previousVersion"] = previous_version;
  }
  return true;
}

AclResult acl_bedrock_compatibility(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error)) {
    return error;
  }
  if (!reject_unknown_keys(request, {}, error)) {
    return error;
  }
  std::error_code ec;
  fs::create_directories(root_path(core) / "ACL", ec);
  const BedrockRuntimeInspection inspection = inspect_bedrock_runtime(core);
  return success(bedrock_compatibility_json(inspection));
}

long long open_compatibility_manager(const BedrockRuntimeInspection& inspection, std::string& error_message) {
  std::vector<std::string> args;
  if (inspection.plan.platform == "linux") {
    
    
    args.push_back("gui");
  }
  return spawn_detached(path_utf8(inspection.wrapper_path), args, path_utf8(inspection.install_dir), error_message);
}

AclResult acl_bedrock_runtime_open(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error) || !reject_unknown_keys(request, {}, error)) {
    return error;
  }
  const BedrockRuntimeInspection inspection = inspect_bedrock_runtime(core);
  if (inspection.plan.native) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "当前平台无需兼容层");
  }
  if (!inspection.plan.compatible()) {
    return failure(kCompatibilityUnsupported, "COMPATIBILITY_UNSUPPORTED", bedrock_blocked_message(inspection));
  }
  if (!inspection.ready) {
    return failure(kCompatibilityLayerRequired, "COMPATIBILITY_LAYER_REQUIRED",
                   "需要先安装兼容层：" + inspection.plan.runtime.displayName);
  }
  std::string message;
  const long long pid = open_compatibility_manager(inspection, message);
  if (pid < 0) {
    return failure(kLaunchFailed, "LAUNCH_FAILED",
                   message.empty() ? "无法打开兼容层设置" : "无法打开兼容层设置：" + message);
  }
  nlohmann::json payload = bedrock_compatibility_json(inspection);
  payload["managerPid"] = pid;
  return success(payload);
}

AclResult acl_bedrock_runtime_install(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error)) {
    return error;
  }
  if (!reject_unknown_keys(request, {"force"}, error)) {
    return error;
  }
  bool force = false;
  if (request.contains("force")) {
    if (!request["force"].is_boolean()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "force must be a boolean");
    }
    force = request["force"].get<bool>();
  }
  if (!begin_global_download_task()) {
    return failure(kInstallBusy, "INSTALL_BUSY", "当前已有下载任务进行中，请等待完成或取消后再试");
  }
  GlobalDownloadTaskGuard global_download_guard;
  nlohmann::json payload;
  if (!install_bedrock_runtime_impl(core, force, payload, error)) {
    return error;
  }
  return success(payload);
}


AclResult acl_bedrock_runtime_uninstall(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error)) {
    return error;
  }
  if (!reject_unknown_keys(request, {}, error)) {
    return error;
  }
  BedrockRuntimeInspection inspection = inspect_bedrock_runtime(core);
  if (inspection.plan.native) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "当前平台无需安装兼容层");
  }
  const auto& plan = inspection.plan;
  std::error_code ec;
  std::uint64_t removed_bytes = 0;
  std::vector<fs::path> targets;
  if (fs::exists(inspection.install_dir, ec)) {
    targets.push_back(inspection.install_dir);
  }
  if (!inspection.previous_install_dir.empty() && fs::exists(inspection.previous_install_dir, ec)) {
    targets.push_back(inspection.previous_install_dir);
  }
  const fs::path platform_root = inspection.install_dir.parent_path();
  const std::string target_name = path_utf8(inspection.install_dir.filename());
  if (fs::is_directory(platform_root, ec)) {
    for (const auto& entry : fs::directory_iterator(platform_root, ec)) {
      if (ec) {
        break;
      }
      if (!entry.is_directory(ec)) {
        continue;
      }
      const fs::path candidate = entry.path();
      if (std::find(targets.begin(), targets.end(), candidate) != targets.end()) {
        continue;
      }
      const std::string name = path_utf8(candidate.filename());
      const RuntimeMarker marker = read_runtime_marker(candidate / "runtime.json");
      const bool related_install = marker.exists && marker.runtime_id == plan.runtime.id;
      const bool staging_or_backup = (name.rfind(target_name + ".staging-", 0) == 0 || name.rfind(target_name + ".backup-", 0) == 0);
      if (related_install || staging_or_backup) {
        targets.push_back(candidate);
      }
    }
  }
  for (const auto& target : targets) {
    removed_bytes += directory_total_bytes(target);
    fs::remove_all(target, ec);
  }
  if (fs::is_regular_file(inspection.wrapper_path, ec)) {
    const std::uint64_t wrapper_bytes = fs::file_size(inspection.wrapper_path, ec);
    if (!ec) {
      removed_bytes += wrapper_bytes;
    }
    ec.clear();
    fs::remove(inspection.wrapper_path, ec);
  }
  const fs::path compat_version_dir = bedrock_dir(core) / "versions" / "release";
  bool managed_channel = false;
  {
    std::ifstream channel_input(compat_version_dir / "version.json", std::ios::binary);
    if (channel_input.is_open()) {
      nlohmann::json channel = nlohmann::json::parse(channel_input, nullptr, false);
      managed_channel = !channel.is_discarded() && channel.is_object() && channel.value("runtimeManaged", false);
    }
  }
  if (managed_channel) {
    removed_bytes += directory_total_bytes(compat_version_dir);
    fs::remove_all(compat_version_dir, ec);
  }
  AppConfig config;
  if (load_config(core, config, error)) {
    if (config.selectedBedrockVersion == "release" && managed_channel) {
      config.selectedBedrockVersion.clear();
      std::string save_error;
      if (!save_config(core, config, save_error)) {
        return failure(kConfigWriteFailed, "CONFIG_WRITE_FAILED", save_error);
      }
    }
  }
  const std::string uninstalled_version = inspection.installed_version;
  inspection = inspect_bedrock_runtime(core);
  nlohmann::json payload = bedrock_compatibility_json(inspection);
  payload["uninstalled"] = !targets.empty() || managed_channel;
  payload["uninstalledVersion"] = uninstalled_version;
  payload["removedBytes"] = removed_bytes;
  return success(payload);
}

bool auto_update_bedrock_runtime_impl(AclCore* core, bool force_check, nlohmann::json& payload, AclResult& error) {
  std::error_code ec;
  fs::create_directories(root_path(core) / "ACL", ec);
  const BedrockRuntimeInspection before = inspect_bedrock_runtime(core);
  if (before.plan.native) {
    payload = bedrock_compatibility_json(before);
    payload["updated"] = false;
    payload["checked"] = false;
    payload["previousVersion"] = before.installed_version;
    payload["latestVersion"] = before.plan.runtime.version;
    return true;
  }
  bool checked = false;
  std::string refresh_error;
  if (before.plan.compatible()) {
    emit_event(core, "bedrock.runtime.progress", {{"phase", "checking"}, {"runtimeName", before.plan.runtime.name},
                                                  {"version", before.plan.runtime.version}});
    refresh_runtime_latest(core, force_check, checked, refresh_error);
  }
  BedrockRuntimeInspection current = inspect_bedrock_runtime(core);
  const std::string previous_version = current.installed_version;
  const std::string latest_version = current.plan.runtime.version;
  bool updated = false;
  if (current.plan.compatible() && current.update_available) {
    emit_event(core, "bedrock.runtime.progress",
               {{"phase", "updating"},
                {"runtimeName", current.plan.runtime.name},
                {"fromVersion", previous_version},
                {"toVersion", current.plan.runtime.version}});
    nlohmann::json install_payload;
    AclResult install_error{};
    if (!install_bedrock_runtime_impl(core, false, install_payload, install_error)) {
      std::string inner_code = "COMPATIBILITY_INSTALL_FAILED";
      std::string inner_message = "兼容层更新失败";
      if (install_error.json != nullptr) {
        const nlohmann::json parsed = nlohmann::json::parse(install_error.json, nullptr, false);
        if (!parsed.is_discarded() && parsed.is_object() && parsed.contains("error") && parsed["error"].is_object()) {
          inner_code = parsed["error"].value("code", inner_code);
          inner_message = parsed["error"].value("message", inner_message);
        }
        acl_free_string(install_error.json);
      }
      error = failure(static_cast<int32_t>(install_error.code), inner_code, "兼容层更新失败：" + inner_message);
      return false;
    }
    payload = install_payload;
    updated = true;
  } else {
    payload = bedrock_compatibility_json(current);
  }
  payload["updated"] = updated;
  payload["checked"] = checked;
  payload["previousVersion"] = previous_version;
  payload["latestVersion"] = latest_version;
  if (!refresh_error.empty()) {
    payload["checkError"] = refresh_error;
  }
  if (updated) {
    const BedrockRuntimeInspection after = inspect_bedrock_runtime(core);
    payload["latestVersion"] = after.plan.runtime.version;
    emit_event(core, "bedrock.runtime.updated", {{"from", previous_version}, {"to", after.plan.runtime.version}});
  }
  return true;
}

AclResult acl_bedrock_runtime_auto_update(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error)) {
    return error;
  }
  if (!reject_unknown_keys(request, {"force"}, error)) {
    return error;
  }
  bool force = false;
  if (request.contains("force")) {
    if (!request["force"].is_boolean()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "force must be a boolean");
    }
    force = request["force"].get<bool>();
  }
  nlohmann::json payload;
  if (!auto_update_bedrock_runtime_impl(core, force, payload, error)) {
    return error;
  }
  return success(payload);
}

AclResult acl_launch_prepare(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error)) {
    return error;
  }
  if (!reject_unknown_keys(request, {"edition"}, error)) {
    return error;
  }
  if (!request.contains("edition") || !request["edition"].is_string() ||
      !valid_edition(request["edition"].get<std::string>())) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "edition must be java or bedrock");
  }
  const std::string edition = request["edition"].get<std::string>();
  AppConfig config;
  if (!load_config(core, config, error)) {
    return error;
  }
  const std::string selected = edition == "java" ? config.selectedJavaVersion : config.selectedBedrockVersion;
  if (selected.empty()) {
    return failure(kVersionNotSelected, "VERSION_NOT_SELECTED", "请先选择游戏版本");
  }
  const nlohmann::json versions = scan_versions(core, edition);
  if (!version_exists(versions, selected)) {
    return failure(kVersionNotFound, "VERSION_NOT_FOUND", "所选版本已不存在");
  }
  if (edition == "bedrock") {
    const AccountData account = load_account(core);
    if (!account.linked) {
      return failure(kMicrosoftAccountRequired, "MICROSOFT_ACCOUNT_REQUIRED", "请先登录微软账号");
    }
#ifdef _WIN32
    bool selected_executable = false;
    for (const auto& version : versions) {
      if (version.is_object() && version.value("id", "") == selected) {
        selected_executable = version.value("hasExecutable", false);
        break;
      }
    }
    if (!selected_executable) {
      return failure(kBedrockNotInstalled, "BEDROCK_NOT_INSTALLED",
                     "基岩版尚未安装，请选择支持启动器内安装的 UWP 版本安装");
    }
#endif
    BedrockRuntimeInspection compatibility = inspect_bedrock_runtime(core);
    if (!compatibility.plan.compatible()) {
      return failure(kCompatibilityUnsupported, "COMPATIBILITY_UNSUPPORTED", bedrock_blocked_message(compatibility));
    }
    if (!compatibility.plan.native) {
      nlohmann::json update_payload;
      AclResult update_error{};
      if (!auto_update_bedrock_runtime_impl(core, false, update_payload, update_error)) {
        return update_error;
      }
      compatibility = inspect_bedrock_runtime(core);
    }
    if (!compatibility.ready) {
      return failure(kCompatibilityLayerRequired, "COMPATIBILITY_LAYER_REQUIRED",
                     "需要先安装兼容层：" + compatibility.plan.runtime.displayName);
    }
    if (!compatibility.plan.native && !compatibility.prepared) {
      return failure(kCompatibilitySetupRequired, "COMPATIBILITY_SETUP_REQUIRED",
                     "兼容层首次使用需要先完成设置：请在兼容层中登录微软账号并下载游戏，完成后返回启动器再次启动");
    }
    return success({
        {"edition", "bedrock"},
        {"version", selected},
        {"ready", true},
        {"launchable", true},
        {"requiresMicrosoftAccount", true},
        {"requiresCompatibilityLayer", !compatibility.plan.native},
        {"compatibilityLayer", compatibility.plan.runtime.displayName},
        {"compatibility", bedrock_compatibility_json(compatibility)},
        {"account", account_public_json(account)},
    });
  }
  const fs::path metadata_path = java_dir(core) / "versions" / selected / (selected + ".json");
  std::error_code meta_ec;
  if (!fs::exists(metadata_path, meta_ec)) {
    return failure(kVersionMetadataInvalid, "VERSION_METADATA_INVALID", "版本文件缺失，请在工具检测中修复");
  }
  std::ifstream metadata_input(metadata_path, std::ios::binary);
  const nlohmann::json metadata = nlohmann::json::parse(metadata_input, nullptr, false);
  if (metadata.is_discarded() || !metadata.is_object()) {
    return failure(kVersionMetadataInvalid, "VERSION_METADATA_INVALID", "版本文件损坏，请在工具检测中修复");
  }
  if (!metadata.contains("mainClass") || !metadata["mainClass"].is_string() ||
      metadata["mainClass"].get<std::string>().empty()) {
    return failure(kVersionMetadataInvalid, "VERSION_METADATA_INVALID", "版本文件无效或缺少主类，请在工具检测中修复");
  }
  int32_t java_error_code = kOk;
  std::string java_error_key;
  std::string java_error_message;
  const ResolvedJavaRuntime runtime = resolve_java_runtime_for_version(core, config, metadata, selected, config.autoDownloadJava,
                                                                       java_error_code, java_error_key, java_error_message);
  if (!runtime.ok) {
    return failure(java_error_code != kOk ? java_error_code : kJavaNotFound,
                   java_error_key.empty() ? "JAVA_NOT_FOUND" : java_error_key,
                   java_error_message.empty() ? "Java 运行环境不可用" : java_error_message);
  }
  const int allocated_memory_mb = effective_memory_mb(config);
  return success({
      {"edition", "java"},
      {"version", selected},
      {"ready", true},
      {"launchable", true},
      {"requiresMicrosoftAccount", false},
      {"javaReady", true},
      {"javaMajor", runtime.major},
      {"requiredJavaMajor", runtime.requiredMajor},
      {"javaSource", runtime.source},
      {"javaDownloaded", runtime.downloaded},
      {"memoryMb", allocated_memory_mb},
      {"memoryAuto", config.memoryAuto},
  });
}

AclResult acl_java_ensure(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error)) {
    return error;
  }
  if (!reject_unknown_keys(request, {"id"}, error)) {
    return error;
  }
  AppConfig config;
  if (!load_config(core, config, error)) {
    return error;
  }
  std::string version = config.selectedJavaVersion;
  if (request.contains("id")) {
    if (!request["id"].is_string() || request["id"].get<std::string>().empty() || !safe_relative_path(request["id"].get<std::string>())) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "id must be a valid version id");
    }
    version = request["id"].get<std::string>();
  }
  if (version.empty()) {
    return failure(kVersionNotSelected, "VERSION_NOT_SELECTED", "请先选择 Java 版本");
  }
  const fs::path metadata_path = java_dir(core) / "versions" / version / (version + ".json");
  std::error_code ec;
  if (!fs::exists(metadata_path, ec)) {
    return failure(kVersionMetadataInvalid, "VERSION_METADATA_INVALID", "Java 版本元数据缺失");
  }
  std::ifstream input(metadata_path, std::ios::binary);
  const nlohmann::json metadata = nlohmann::json::parse(input, nullptr, false);
  if (metadata.is_discarded() || !metadata.is_object()) {
    return failure(kVersionMetadataInvalid, "VERSION_METADATA_INVALID", "Java 版本元数据损坏");
  }
  int32_t java_error_code = kOk;
  std::string java_error_key;
  std::string java_error_message;
  const ResolvedJavaRuntime runtime = resolve_java_runtime_for_version(core, config, metadata, version, true, java_error_code,
                                                                       java_error_key, java_error_message);
  if (!runtime.ok) {
    return failure(java_error_code != kOk ? java_error_code : kJavaNotFound,
                   java_error_key.empty() ? "JAVA_NOT_FOUND" : java_error_key,
                   java_error_message.empty() ? "Java 运行环境不可用" : java_error_message);
  }
  return success({
      {"version", version},
      {"major", runtime.major},
      {"requiredMajor", runtime.requiredMajor},
      {"executable", runtime.executable},
      {"source", runtime.source},
      {"javaVersion", runtime.version},
      {"component", runtime.component},
      {"downloaded", runtime.downloaded},
      {"reused", !runtime.downloaded},
      {"managed", runtime.executable.find(path_utf8((acl_dir(core) / "runtimes" / "java"))) != std::string::npos},
  });
}

AclResult acl_java_prepare(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error)) {
    return error;
  }
  if (!reject_unknown_keys(request, {"username", "quickPlayMultiplayer", "quickPlaySingleplayer"}, error)) {
    return error;
  }
  const auto prepared = prepare_java_request(core, request, error);
  if (!prepared.has_value()) {
    return error;
  }
  return success(*prepared);
}

AclResult acl_java_launch(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error)) {
    return error;
  }
  if (!reject_unknown_keys(request, {"username", "quickPlayMultiplayer", "quickPlaySingleplayer"}, error)) {
    return error;
  }
  const auto prepared = prepare_java_request(core, request, error);
  if (!prepared.has_value()) {
    return error;
  }
  const std::string executable = (*prepared)["executable"].get<std::string>();
  std::vector<std::string> args;
  for (const auto& item : (*prepared)["args"]) {
    args.push_back(item.get<std::string>());
  }
  const std::string working_directory = (*prepared)["workingDirectory"].get<std::string>();
  {
    AppConfig gpu_config;
    AclResult gpu_error{};
    if (load_config(core, gpu_config, gpu_error)) {
      apply_windows_gpu_preference(executable, gpu_config.useHighPerformanceGpu);
    }
  }
  std::string message;
  const fs::path launch_log = path_from_utf8(working_directory) / "logs" / "acl-launch.log";
  {
    std::error_code log_dir_ec;
    fs::create_directories(launch_log.parent_path(), log_dir_ec);
  }
  const long long pid = spawn_server_process(executable, args, working_directory, launch_log, message);
  if (pid < 0) {
    return failure(kLaunchFailed, "LAUNCH_FAILED", message);
  }
  apply_process_priority(pid, (*prepared).value("processPriority", "normal"));
  optimize_windows_game_process(pid, (*prepared).value("processPriority", "normal"));
  trim_current_process_working_set();
  const std::string launched_version = (*prepared)["version"].get<std::string>();
  emit_event(core, "launch.started", {{"edition", "java"}, {"version", launched_version}, {"pid", pid}});
  auto launch_state = std::make_shared<JavaLaunchState>();
  launch_state->pid = pid;
  launch_state->version = launched_version;
  AclEventSink sink = nullptr;
  void* sink_user_data = nullptr;
  {
    std::lock_guard<std::mutex> lock(core->mutex);
    core->activeJavaLaunch = launch_state;
    sink = core->sink;
    sink_user_data = core->sink_user_data;
  }
  start_game_exit_watch(pid, launched_version, sink, sink_user_data, launch_state);
  return success({
      {"edition", "java"},
      {"version", launched_version},
      {"pid", pid},
  });
}

AclResult acl_java_install(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error)) {
    return error;
  }
  if (!reject_unknown_keys(request, {"id", "loader", "loaderVersion", "refreshLoader"}, error)) {
    return error;
  }
  if (!request.contains("id") || !request["id"].is_string()) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "id must be a string");
  }
  const std::string id = request["id"].get<std::string>();
  if (!safe_relative_path(id) || id.find('/') != std::string::npos || id.find('\\') != std::string::npos || id == "." || id.size() > 128) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "id is invalid");
  }
  std::string loader = "vanilla";
  std::string loader_version;
  bool refresh_loader = false;
  if (request.contains("loader")) {
    if (!request["loader"].is_string()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "loader must be a string");
    }
    loader = lowercase_ascii(request["loader"].get<std::string>());
    if (loader != "vanilla" && loader != "fabric" && loader != "forge" && loader != "quilt" && loader != "neoforge") {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "unsupported loader");
    }
  }
  if (request.contains("loaderVersion")) {
    if (!request["loaderVersion"].is_string()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "loaderVersion must be a string");
    }
    loader_version = request["loaderVersion"].get<std::string>();
  }
  if (request.contains("refreshLoader")) {
    if (!request["refreshLoader"].is_boolean()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "refreshLoader must be a boolean");
    }
    refresh_loader = request["refreshLoader"].get<bool>();
  }
  if (!begin_global_download_task()) {
    return failure(kInstallBusy, "INSTALL_BUSY", "当前已有下载任务进行中，请等待完成或取消后再试");
  }
  GlobalDownloadTaskGuard global_download_guard;
  if (g_java_install_busy.exchange(true)) {
    return failure(kInstallBusy, "INSTALL_BUSY", "当前已有下载任务进行中，请等待完成或取消后再试");
  }
  g_java_install_cancel.store(false);
  struct InstallBusyReset {
    std::atomic<bool>& busy;
    std::atomic<bool>& cancel;
    ~InstallBusyReset() {
      busy.store(false);
      cancel.store(false);
    }
  } busy_reset{g_java_install_busy, g_java_install_cancel};
  nlohmann::json dirs;
  std::string dir_error;
  if (!ensure_directories(core, dirs, dir_error)) {
    return failure(kDirCreateFailed, "DIR_CREATE_FAILED", dir_error);
  }
  const fs::path versions_root = java_dir(core) / "versions";
  auto version_dir_complete = [](const fs::path& directory, const std::string& id) {
    std::error_code check_ec;
    if (!fs::is_regular_file(directory / (id + ".json"), check_ec)) {
      return false;
    }
    for (const auto& child : fs::directory_iterator(directory, check_ec)) {
      if (!child.is_regular_file(check_ec) || child.path().extension() != ".jar") {
        continue;
      }
      const auto jar_size = child.file_size(check_ec);
      if (!check_ec && jar_size > 0) {
        return true;
      }
    }
    return false;
  };
  std::set<std::string> complete_versions;
  {
    std::error_code scan_ec;
    if (fs::is_directory(versions_root, scan_ec)) {
      for (const auto& entry : fs::directory_iterator(versions_root, scan_ec)) {
        if (!entry.is_directory(scan_ec)) {
          continue;
        }
        const std::string folder = path_utf8(entry.path().filename());
        if (version_dir_complete(entry.path(), folder)) {
          complete_versions.insert(folder);
        }
      }
    }
  }
  const fs::path base_dir = versions_root / id;
  const bool base_complete_before = version_dir_complete(base_dir, id);
  std::error_code legacy_base_ec;
  fs::remove_all(java_dir(core) / ".acl-base", legacy_base_ec);
  if (loader == "vanilla") {
    std::error_code marker_remove_ec;
    fs::remove(base_dir / ".acl-base-only", marker_remove_ec);
  }
  std::vector<std::string> tracked_paths;
  auto cleanup_install = [&](bool remove_new_complete) {
    std::error_code cleanup_ec;
    if (fs::is_directory(versions_root, cleanup_ec)) {
      for (const auto& entry : fs::directory_iterator(versions_root, cleanup_ec)) {
        if (!entry.is_directory(cleanup_ec)) {
          continue;
        }
        const std::string folder = path_utf8(entry.path().filename());
        if (complete_versions.count(folder) != 0) {
          continue;
        }
        if (!remove_new_complete && version_dir_complete(entry.path(), folder)) {
          continue;
        }
        fs::remove_all(entry.path(), cleanup_ec);
      }
    }
  };
  nlohmann::json summary;
  int32_t error_code = kInternalError;
  std::string error_key = "INTERNAL_ERROR";
  std::string error_message;
  if (!install_java_version(core, id, summary, error_code, error_key, error_message, &g_java_install_cancel, &tracked_paths)) {
    if (g_java_install_cancel.load() || error_key == "CANCELLED") {
      cleanup_install(true);
      return failure(kCancelledError, "CANCELLED", "download cancelled");
    }
    cleanup_install(false);
    return failure(error_code, error_key, error_message);
  }
  if (!install_java_loader(core, id, loader, loader_version, refresh_loader, summary, error_code, error_key, error_message,
                           &g_java_install_cancel, &tracked_paths, &base_dir)) {
    if (g_java_install_cancel.load() || error_key == "CANCELLED") {
      cleanup_install(true);
      return failure(kCancelledError, "CANCELLED", "download cancelled");
    }
    cleanup_install(false);
    return failure(error_code, error_key, error_message);
  }
  if (g_java_install_cancel.load()) {
    cleanup_install(true);
    return failure(kCancelledError, "CANCELLED", "download cancelled");
  }
  if (loader != "vanilla" && !base_complete_before) {
    std::error_code base_remove_ec;
    fs::remove_all(base_dir, base_remove_ec);
  }
  apply_game_language(java_dir(core), "zh_cn");
  emit_java_install_progress(core, id, "done", 100.0, 0, 0, 0, "安装完成");
  return success(summary);
}

AclResult acl_java_install_cancel(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (request_json != nullptr) {
    if (!parse_object(request_json, request, error)) {
      return error;
    }
    if (!reject_unknown_keys(request, {}, error)) {
      return error;
    }
  }
  const bool active = g_java_install_busy.load();
  if (active) {
    g_java_install_cancel.store(true);
  }
  for (int attempt = 0; attempt < 400 && g_java_install_busy.load(); ++attempt) {
    std::this_thread::sleep_for(std::chrono::milliseconds(40));
  }
  return success({{"cancelled", active}, {"finished", !g_java_install_busy.load()}});
}

void purge_files_keep_directories(const fs::path& root) {
  std::error_code ec;
  if (!fs::is_directory(root, ec)) {
    return;
  }
  for (const auto& entry : fs::directory_iterator(root, fs::directory_options::skip_permission_denied, ec)) {
    if (ec) {
      break;
    }
    std::error_code type_ec;
    if (entry.is_directory(type_ec) && !type_ec) {
      purge_files_keep_directories(entry.path());
    } else if (entry.is_regular_file(type_ec) || entry.is_symlink(type_ec)) {
      std::error_code remove_ec;
      fs::remove(entry.path(), remove_ec);
    }
  }
}

AclResult acl_version_remove(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error)) {
    return error;
  }
  if (!reject_unknown_keys(request, {"edition", "id"}, error)) {
    return error;
  }
  if (!request.contains("edition") || !request["edition"].is_string() ||
      !valid_edition(request["edition"].get<std::string>())) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "edition must be java or bedrock");
  }
  if (!request.contains("id") || !request["id"].is_string()) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "id must be a string");
  }
  const std::string edition = request["edition"].get<std::string>();
  const std::string id = request["id"].get<std::string>();
  const nlohmann::json versions = scan_versions(core, edition);
  if (!version_exists(versions, id)) {
    return failure(kVersionNotFound, "VERSION_NOT_FOUND", "version does not exist for the selected edition");
  }
  fs::path target_dir = java_dir(core) / "versions" / id;
  if (edition == "bedrock") {
    bool found_dir = false;
    const fs::path versions_dir = bedrock_dir(core) / "versions";
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator(versions_dir, ec)) {
      if (ec || !entry.is_directory(ec)) {
        continue;
      }
      const fs::path metadata = entry.path() / "version.json";
      if (fs::exists(metadata, ec)) {
        std::ifstream input(metadata, std::ios::binary);
        nlohmann::json parsed = nlohmann::json::parse(input, nullptr, false);
        if (!parsed.is_discarded() && parsed.is_object() && parsed.value("id", "") == id) {
          target_dir = entry.path();
          found_dir = true;
          break;
        }
      }
      if (path_utf8(entry.path().filename()) == id) {
        target_dir = entry.path();
        found_dir = true;
      }
    }
    if (!found_dir) {
      return failure(kVersionNotFound, "VERSION_NOT_FOUND", "version directory is missing");
    }
  }
  std::error_code ec;
  fs::remove_all(target_dir, ec);
  if (ec) {
    return failure(kConfigWriteFailed, "CONFIG_WRITE_FAILED", "failed to remove version files");
  }
  bool removed_resources = false;
  if (edition == "bedrock") {
    bool bedrock_remaining = false;
    const fs::path bedrock_versions_root = bedrock_dir(core) / "versions";
    for (const auto& entry : fs::directory_iterator(bedrock_versions_root, fs::directory_options::skip_permission_denied, ec)) {
      if (ec) {
        break;
      }
      std::error_code type_ec;
      if (entry.is_directory(type_ec) && !type_ec) {
        bool has_file = false;
        for (const auto& child : fs::directory_iterator(entry.path(), type_ec)) {
          (void)child;
          if (!type_ec) {
            has_file = true;
            break;
          }
        }
        if (has_file) {
          bedrock_remaining = true;
          break;
        }
      }
    }
    if (!bedrock_remaining) {
      purge_files_keep_directories(bedrock_dir(core));
      removed_resources = true;
    }
  }
  if (edition == "java") {
    bool remaining = false;
    const fs::path versions_root = java_dir(core) / "versions";
    for (const auto& entry : fs::directory_iterator(versions_root, fs::directory_options::skip_permission_denied, ec)) {
      if (ec) {
        break;
      }
      std::error_code type_ec;
      if (entry.is_directory(type_ec) && !type_ec && path_utf8(entry.path().filename()) != id) {
        std::error_code marker_ec;
        if (fs::exists(entry.path() / ".acl-base-only", marker_ec)) {
          continue;
        }
        if (fs::is_regular_file(entry.path() / "version.json", type_ec) || fs::is_regular_file(entry.path() / (path_utf8(entry.path().filename()) + ".jar"), type_ec)) {
          remaining = true;
          break;
        }
      }
    }
    if (!remaining) {
      purge_files_keep_directories(java_dir(core));
      removed_resources = true;
    }
  }
  AppConfig config;
  if (!load_config(core, config, error)) {
    return error;
  }
  if (edition == "java" && config.selectedJavaVersion == id) {
    config.selectedJavaVersion.clear();
  }
  if (edition == "bedrock" && config.selectedBedrockVersion == id) {
    config.selectedBedrockVersion.clear();
  }
  std::string save_error;
  if (!save_config(core, config, save_error)) {
    return failure(kConfigWriteFailed, "CONFIG_WRITE_FAILED", save_error);
  }
  return success({
      {"edition", edition},
      {"id", id},
      {"removed", true},
      {"removedResources", removed_resources},
      {"config", config_to_json(config)},
  });
}

AclResult acl_version_meta_update(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error)) {
    return error;
  }
  if (!reject_unknown_keys(request, {"edition", "id", "name", "description", "favorite", "icon", "category"}, error)) {
    return error;
  }
  if (!request.contains("edition") || !request["edition"].is_string() || !valid_edition(request["edition"].get<std::string>())) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "edition must be java or bedrock");
  }
  if (!request.contains("id") || !request["id"].is_string() || request["id"].get<std::string>().empty()) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "id is required");
  }
  const std::string edition = request["edition"].get<std::string>();
  const std::string id = request["id"].get<std::string>();
  const nlohmann::json versions = scan_versions(core, edition);
  if (!version_exists(versions, id)) {
    return failure(kVersionNotFound, "VERSION_NOT_FOUND", "version does not exist for the selected edition");
  }
  nlohmann::json map = load_version_meta_map(core);
  const std::string key = version_meta_key(edition, id);
  nlohmann::json entry = version_meta_entry(map, edition, id);
  auto read_field = [&](const char* field, std::size_t max_length, std::string& output) -> bool {
    if (!request.contains(field)) {
      return true;
    }
    if (!request[field].is_string()) {
      return false;
    }
    output = trim_ascii(request[field].get<std::string>());
    return output.size() <= max_length && output.find_first_of("\r\n") == std::string::npos;
  };
  std::string name = entry.value("name", "");
  std::string description = entry.value("description", "");
  std::string icon = entry.value("icon", "");
  std::string category = entry.value("category", "");
  if (!read_field("name", 64, name) || !read_field("description", 200, description) ||
      !read_field("icon", 64, icon) || !read_field("category", 32, category)) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "版本信息内容无效");
  }
  bool favorite = entry.value("favorite", false);
  if (request.contains("favorite")) {
    if (!request["favorite"].is_boolean()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "favorite must be a boolean");
    }
    favorite = request["favorite"].get<bool>();
  }
  if (name.empty() && description.empty() && icon.empty() && category.empty() && !favorite) {
    map.erase(key);
  } else {
    map[key] = {{"name", name}, {"description", description}, {"favorite", favorite}, {"icon", icon}, {"category", category}};
  }
  std::string write_error;
  if (!write_text_atomic_full(acl_dir(core) / "version_meta.json", map.dump(2), write_error)) {
    return failure(kConfigWriteFailed, "CONFIG_WRITE_FAILED", write_error);
  }
  return success({{"meta", version_meta_entry(map, edition, id)}});
}

std::string safe_export_name(const std::string& value) {
  std::string out;
  for (const unsigned char ch : value) {
    if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '-' || ch == '_' ||
        ch == '.') {
      out.push_back(static_cast<char>(ch));
    } else {
      out.push_back('_');
    }
  }
  if (out.empty()) {
    out = "version";
  }
  return out;
}

std::string shell_quote_script(const std::string& value, bool windows) {
  if (windows) {
    std::string out = "\"";
    for (const char ch : value) {
      if (ch == '"') {
        out += "\\\"";
      } else {
        out.push_back(ch);
      }
    }
    out += "\"";
    return out;
  }
  std::string out = "'";
  for (const char ch : value) {
    if (ch == '\'') {
      out += "'\\''";
    } else {
      out.push_back(ch);
    }
  }
  out += "'";
  return out;
}

AclResult acl_version_export_script(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error)) {
    return error;
  }
  if (!reject_unknown_keys(request, {"edition", "id"}, error)) {
    return error;
  }
  if (!request.contains("edition") || !request["edition"].is_string() || request["edition"].get<std::string>() != "java") {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "仅支持 Java 版导出启动脚本");
  }
  if (!request.contains("id") || !request["id"].is_string() || request["id"].get<std::string>().empty()) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "id is required");
  }
  const std::string id = request["id"].get<std::string>();
  const nlohmann::json versions = scan_java_versions(core);
  if (!version_exists(versions, id)) {
    return failure(kVersionNotFound, "VERSION_NOT_FOUND", "version does not exist for the selected edition");
  }
  AppConfig config;
  if (!load_config(core, config, error)) {
    return error;
  }
  config.selectedJavaVersion = id;
  config.verifyBeforeLaunch = false;
  const auto prepared = prepare_java_request(core, nlohmann::json::object(), error, &config);
  if (!prepared.has_value()) {
    return error;
  }
  const std::string executable = (*prepared)["executable"].get<std::string>();
  const std::string working_directory = (*prepared)["workingDirectory"].get<std::string>();
  std::vector<std::string> args;
  for (const auto& item : (*prepared)["args"]) {
    if (item.is_string()) {
      args.push_back(item.get<std::string>());
    } else {
      args.push_back(item.dump());
    }
  }
#ifdef _WIN32
  const bool windows_script = true;
  const std::string extension = ".bat";
#else
  const bool windows_script = false;
  const std::string extension = ".sh";
#endif
  std::string script;
  if (windows_script) {
    script += "@echo off\r\nchcp 65001 >nul\r\n";
    script += "cd /d " + shell_quote_script(working_directory, true) + "\r\n";
    script += shell_quote_script(executable, true);
    for (const auto& arg : args) {
      script += " " + shell_quote_script(arg, true);
    }
    script += " %*\r\n";
  } else {
    script += "#!/bin/sh\n";
    script += "cd " + shell_quote_script(working_directory, false) + " || exit 1\n";
    script += "exec " + shell_quote_script(executable, false);
    for (const auto& arg : args) {
      script += " " + shell_quote_script(arg, false);
    }
    script += " \"$@\"\n";
  }
  const fs::path exports_dir = root_path(core) / "exports";
  std::error_code ec;
  fs::create_directories(exports_dir, ec);
  if (ec) {
    return failure(kConfigWriteFailed, "CONFIG_WRITE_FAILED", "无法创建导出目录");
  }
  const std::string filename = safe_export_name(id) + "-launch" + extension;
  const fs::path target = exports_dir / filename;
  std::string write_error;
  if (!write_text_atomic_full(target, script, write_error)) {
    return failure(kConfigWriteFailed, "CONFIG_WRITE_FAILED", write_error);
  }
#ifndef _WIN32
  fs::permissions(target, fs::perms::owner_all | fs::perms::group_read | fs::perms::group_exec | fs::perms::others_read |
                              fs::perms::others_exec,
                  fs::perm_options::replace, ec);
#endif
  return success({{"path", path_utf8(target)}, {"filename", filename}, {"format", windows_script ? "bat" : "sh"}});
}

void append_zip_u16(std::vector<std::uint8_t>& out, std::uint16_t value) {
  out.push_back(static_cast<std::uint8_t>(value & 0xFF));
  out.push_back(static_cast<std::uint8_t>((value >> 8) & 0xFF));
}

void append_zip_u32(std::vector<std::uint8_t>& out, std::uint32_t value) {
  out.push_back(static_cast<std::uint8_t>(value & 0xFF));
  out.push_back(static_cast<std::uint8_t>((value >> 8) & 0xFF));
  out.push_back(static_cast<std::uint8_t>((value >> 16) & 0xFF));
  out.push_back(static_cast<std::uint8_t>((value >> 24) & 0xFF));
}

std::uint32_t zip_crc32(const std::vector<std::uint8_t>& data) {
  std::uint32_t crc = 0xFFFFFFFFu;
  for (const std::uint8_t byte : data) {
    crc ^= byte;
    for (int bit = 0; bit < 8; ++bit) {
      crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
  }
  return crc ^ 0xFFFFFFFFu;
}

struct ZipPendingEntry {
  std::string name;
  std::vector<std::uint8_t> data;
  std::uint32_t crc = 0;
};

bool write_store_zip(const fs::path& target, const std::vector<ZipPendingEntry>& entries, std::string& error_message) {
  std::vector<std::uint8_t> out;
  struct CentralRecord {
    std::string name;
    std::uint32_t crc;
    std::uint32_t size;
    std::uint32_t offset;
  };
  std::vector<CentralRecord> central;
  for (const auto& entry : entries) {
    if (entry.name.size() > 0xFFFF || entry.data.size() > 0x7FFFFFFFu) {
      error_message = "file is too large";
      return false;
    }
    CentralRecord record;
    record.name = entry.name;
    record.crc = entry.crc;
    record.size = static_cast<std::uint32_t>(entry.data.size());
    record.offset = static_cast<std::uint32_t>(out.size());
    append_zip_u32(out, 0x04034b50u);
    append_zip_u16(out, 20);
    append_zip_u16(out, 0x0800);
    append_zip_u16(out, 0);
    append_zip_u16(out, 0);
    append_zip_u16(out, 0);
    append_zip_u32(out, record.crc);
    append_zip_u32(out, record.size);
    append_zip_u32(out, record.size);
    append_zip_u16(out, static_cast<std::uint16_t>(entry.name.size()));
    append_zip_u16(out, 0);
    out.insert(out.end(), entry.name.begin(), entry.name.end());
    out.insert(out.end(), entry.data.begin(), entry.data.end());
    central.push_back(std::move(record));
  }
  const std::uint32_t central_offset = static_cast<std::uint32_t>(out.size());
  for (const auto& record : central) {
    append_zip_u32(out, 0x02014b50u);
    append_zip_u16(out, 20);
    append_zip_u16(out, 20);
    append_zip_u16(out, 0x0800);
    append_zip_u16(out, 0);
    append_zip_u16(out, 0);
    append_zip_u16(out, 0);
    append_zip_u32(out, record.crc);
    append_zip_u32(out, record.size);
    append_zip_u32(out, record.size);
    append_zip_u16(out, static_cast<std::uint16_t>(record.name.size()));
    append_zip_u16(out, 0);
    append_zip_u16(out, 0);
    append_zip_u16(out, 0);
    append_zip_u16(out, 0);
    append_zip_u32(out, 0);
    append_zip_u32(out, record.offset);
    out.insert(out.end(), record.name.begin(), record.name.end());
  }
  const std::uint32_t central_size = static_cast<std::uint32_t>(out.size()) - central_offset;
  append_zip_u32(out, 0x06054b50u);
  append_zip_u16(out, 0);
  append_zip_u16(out, 0);
  append_zip_u16(out, static_cast<std::uint16_t>(central.size()));
  append_zip_u16(out, static_cast<std::uint16_t>(central.size()));
  append_zip_u32(out, central_size);
  append_zip_u32(out, central_offset);
  append_zip_u16(out, 0);
  std::error_code ec;
  fs::create_directories(target.parent_path(), ec);
  const fs::path temp = target.parent_path() / (path_utf8(target.filename()) + ".tmp");
  {
    std::ofstream output(temp, std::ios::binary | std::ios::trunc);
    if (!output) {
      error_message = "failed to open archive";
      return false;
    }
    output.write(reinterpret_cast<const char*>(out.data()), static_cast<std::streamsize>(out.size()));
    if (!output.good()) {
      error_message = "failed to write archive";
      return false;
    }
  }
  fs::remove(target, ec);
  ec.clear();
  fs::rename(temp, target, ec);
  if (ec) {
    error_message = "failed to replace archive";
    return false;
  }
  return true;
}

std::string safe_modpack_label(const std::string& value) {
  std::string out;
  for (const unsigned char ch : value) {
    if (ch < 0x20 || ch == '<' || ch == '>' || ch == ':' || ch == '"' || ch == '/' || ch == '\\' || ch == '|' ||
        ch == '?' || ch == '*') {
      out.push_back('_');
    } else {
      out.push_back(static_cast<char>(ch));
    }
  }
  while (!out.empty() && (out.back() == ' ' || out.back() == '.')) {
    out.pop_back();
  }
  std::size_t start = 0;
  while (start < out.size() && (out[start] == ' ' || out[start] == '.')) {
    ++start;
  }
  out = out.substr(start);
  if (out.size() > 120) {
    out.resize(120);
    while (!out.empty()) {
      const unsigned char tail = static_cast<unsigned char>(out.back());
      if ((tail & 0x80) == 0) {
        break;
      }
      std::size_t pos = out.size() - 1;
      while (pos > 0 && (static_cast<unsigned char>(out[pos]) & 0xC0) == 0x80) {
        --pos;
      }
      const unsigned char lead = static_cast<unsigned char>(out[pos]);
      const std::size_t need = (lead & 0xE0) == 0xC0 ? 2 : (lead & 0xF0) == 0xE0 ? 3 : (lead & 0xF8) == 0xF0 ? 4 : 1;
      if (out.size() - pos >= need) {
        break;
      }
      out.resize(pos);
    }
    while (!out.empty() && (out.back() == ' ' || out.back() == '.')) {
      out.pop_back();
    }
  }
  if (out.empty()) {
    return "modpack";
  }
  return out;
}

AclResult acl_version_export_modpack(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error)) {
    return error;
  }
  if (!reject_unknown_keys(request, {"edition", "id", "name", "description", "author", "version"}, error)) {
    return error;
  }
  if (!request.contains("edition") || !request["edition"].is_string() || !valid_edition(request["edition"].get<std::string>())) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "edition must be java or bedrock");
  }
  if (!request.contains("id") || !request["id"].is_string() || request["id"].get<std::string>().empty()) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "id is required");
  }
  auto utf8_char_count = [](const std::string& text) -> std::size_t {
    std::size_t count = 0;
    for (const unsigned char ch : text) {
      if ((ch & 0xC0) != 0x80) {
        ++count;
      }
    }
    return count;
  };
  auto optional_text = [&](const char* key, std::size_t max_length, std::string& out, std::string& invalid_reason) -> bool {
    out.clear();
    if (!request.contains(key)) {
      return true;
    }
    if (!request[key].is_string()) {
      invalid_reason = std::string(key) + " must be a string";
      return false;
    }
    out = trim_ascii(request[key].get<std::string>());
    if (utf8_char_count(out) > max_length) {
      invalid_reason = std::string(key) + " is too long";
      return false;
    }
    return true;
  };
  std::string request_name;
  std::string request_description;
  std::string request_author;
  std::string request_version;
  std::string invalid_reason;
  if (!optional_text("name", 80, request_name, invalid_reason) ||
      !optional_text("description", 600, request_description, invalid_reason) ||
      !optional_text("author", 60, request_author, invalid_reason) ||
      !optional_text("version", 40, request_version, invalid_reason)) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", invalid_reason);
  }
  const std::string edition = request["edition"].get<std::string>();
  const std::string id = request["id"].get<std::string>();
  const nlohmann::json versions = scan_versions(core, edition);
  if (!version_exists(versions, id)) {
    return failure(kVersionNotFound, "VERSION_NOT_FOUND", "version does not exist for the selected edition");
  }
  AppConfig config;
  if (!load_config(core, config, error)) {
    return error;
  }
  fs::path base_dir;
  std::vector<std::string> include_dirs;
  if (edition == "java") {
    base_dir = version_game_dir(core, config, id);
    include_dirs = {"mods", "config", "resourcepacks", "shaderpacks"};
  } else {
    base_dir = bedrock_dir(core) / "com.mojang";
    include_dirs = {"behavior_packs", "resource_packs", "skin_packs"};
  }
  std::vector<ZipPendingEntry> entries;
  std::size_t included_files = 0;
  std::uint64_t included_bytes = 0;
  for (const auto& dir_name : include_dirs) {
    const fs::path root = base_dir / dir_name;
    std::error_code ec;
    if (!fs::is_directory(root, ec)) {
      continue;
    }
    for (const auto& entry : fs::recursive_directory_iterator(root, fs::directory_options::skip_permission_denied, ec)) {
      if (ec) {
        break;
      }
      if (!entry.is_regular_file(ec)) {
        continue;
      }
      const std::uintmax_t size = entry.file_size(ec);
      if (ec || size > 128ULL * 1024ULL * 1024ULL || included_files >= 2500 || included_bytes + size > 300ULL * 1024ULL * 1024ULL) {
        continue;
      }
      std::ifstream input(entry.path(), std::ios::binary);
      if (!input) {
        continue;
      }
      std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
      input.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
      if (static_cast<std::size_t>(input.gcount()) != bytes.size()) {
        continue;
      }
      const fs::path relative = fs::relative(entry.path(), base_dir, ec);
      if (ec) {
        continue;
      }
      ZipPendingEntry pending;
      pending.name = "overrides/" + path_utf8(relative);
      for (char& ch : pending.name) {
        if (ch == '\\') {
          ch = '/';
        }
      }
      pending.data = std::move(bytes);
      pending.crc = zip_crc32(pending.data);
      included_bytes += pending.data.size();
      included_files += 1;
      entries.push_back(std::move(pending));
    }
  }
  const nlohmann::json meta_entry = version_meta_entry(load_version_meta_map(core), edition, id);
  const std::string meta_name = meta_entry.value("name", id);
  const std::string pack_name = request_name.empty() ? (meta_name.empty() ? id : meta_name) : request_name;
  const std::string pack_description = request_description.empty() ? meta_entry.value("description", "") : request_description;
  const std::string pack_author = request_author;
  const std::string pack_version = request_version.empty() ? "1.0.0" : request_version;
  nlohmann::json manifest = {
      {"format", "acl-modpack"},
      {"formatVersion", 1},
      {"name", pack_name},
      {"description", pack_description},
      {"author", pack_author},
      {"packVersion", pack_version},
      {"edition", edition},
      {"version", id},
      {"files", included_files},
  };
  for (const auto& item : versions) {
    if (item.value("id", "") == id) {
      manifest["mcVersion"] = item.value("mcVersion", "");
      manifest["loader"] = item.value("loader", "");
      manifest["loaderVersion"] = item.value("loaderVersion", "");
      manifest["type"] = item.value("type", "release");
      break;
    }
  }
  const std::string manifest_text = manifest.dump(2);
  ZipPendingEntry manifest_entry;
  manifest_entry.name = "manifest.json";
  manifest_entry.data.assign(manifest_text.begin(), manifest_text.end());
  manifest_entry.crc = zip_crc32(manifest_entry.data);
  entries.insert(entries.begin(), std::move(manifest_entry));
  const fs::path exports_dir = root_path(core) / "exports";
  std::error_code export_ec;
  fs::create_directories(exports_dir, export_ec);
  if (export_ec) {
    return failure(kConfigWriteFailed, "CONFIG_WRITE_FAILED", "无法创建导出目录");
  }
  const std::string base_name = safe_modpack_label(pack_name) + "-" + safe_modpack_label(pack_version);
  std::string filename = base_name + ".zip";
  for (int suffix = 2; fs::exists(exports_dir / filename, export_ec) && suffix < 1000; ++suffix) {
    filename = base_name + "-" + std::to_string(suffix) + ".zip";
  }
  const fs::path target = exports_dir / filename;
  std::string write_error;
  if (!write_store_zip(target, entries, write_error)) {
    return failure(kConfigWriteFailed, "CONFIG_WRITE_FAILED", write_error);
  }
  std::error_code size_ec;
  const std::uintmax_t total_bytes = fs::file_size(target, size_ec);
  return success({{"path", path_utf8(target)},
                  {"filename", filename},
                  {"files", included_files},
                  {"bytes", size_ec ? static_cast<std::uint64_t>(0) : static_cast<std::uint64_t>(total_bytes)}});
}

std::string cached_file_sha1(AclCore* core, const fs::path& target, std::uint64_t bytes) {
  std::error_code ec;
  const auto mtime = fs::last_write_time(target, ec).time_since_epoch().count();
  const std::string key = path_utf8(target) + "|" + std::to_string(static_cast<unsigned long long>(bytes)) + "|" +
                          std::to_string(static_cast<long long>(mtime));
  const fs::path cache_dir = acl_dir(core) / "cache" / "version-hash";
  fs::create_directories(cache_dir, ec);
  const fs::path cache_file = cache_dir / (sha1_hex(key) + ".txt");
  {
    std::ifstream input(cache_file, std::ios::binary);
    std::string stored;
    if (input && std::getline(input, stored)) {
      stored = trim_ascii(stored);
      if (stored.size() == 40) {
        return stored;
      }
    }
  }
  std::string digest;
  if (!sha1_file(target, digest)) {
    return "";
  }
  std::string write_error;
  write_text_atomic(cache_file, digest + "\n", write_error);
  return digest;
}

AclResult acl_version_hash(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error)) {
    return error;
  }
  if (!reject_unknown_keys(request, {"edition", "id"}, error)) {
    return error;
  }
  if (!request.contains("edition") || !request["edition"].is_string() ||
      !valid_edition(request["edition"].get<std::string>())) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "edition must be java or bedrock");
  }
  if (!request.contains("id") || !request["id"].is_string()) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "id must be a string");
  }
  const std::string edition = request["edition"].get<std::string>();
  const std::string id = request["id"].get<std::string>();
  const nlohmann::json versions = scan_versions(core, edition);
  if (!version_exists(versions, id)) {
    return failure(kVersionNotFound, "VERSION_NOT_FOUND", "version does not exist for the selected edition");
  }
  fs::path target = java_dir(core) / "versions" / id / (id + ".jar");
  fs::path version_dir = java_dir(core) / "versions" / id;
  bool runtime_managed = false;
  bool direct_install = false;
  if (edition == "bedrock") {
    target.clear();
    version_dir.clear();
    const fs::path versions_dir = bedrock_dir(core) / "versions";
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator(versions_dir, ec)) {
      if (ec || !entry.is_directory(ec)) {
        continue;
      }
      const fs::path metadata = entry.path() / "version.json";
      bool matches = path_utf8(entry.path().filename()) == id;
      bool entry_runtime_managed = false;
      bool entry_direct_install = false;
      bool entry_store_install = false;
      std::string entry_package;
      if (fs::exists(metadata, ec)) {
        std::ifstream input(metadata, std::ios::binary);
        nlohmann::json parsed = nlohmann::json::parse(input, nullptr, false);
        if (!parsed.is_discarded() && parsed.is_object()) {
          entry_runtime_managed = parsed.value("runtimeManaged", false);
          entry_direct_install = parsed.value("directInstall", false);
          entry_store_install = parsed.value("storeInstall", false);
          entry_package = parsed.value("package", "");
          if (parsed.value("id", "") == id) {
            matches = true;
          }
        }
      }
      if (!matches) {
        continue;
      }
      version_dir = entry.path();
      runtime_managed = entry_runtime_managed;
      direct_install = entry_direct_install;
      if (runtime_managed) {
        target = entry.path() / "version.json";
        break;
      }
      if (fs::is_regular_file(entry.path() / "Minecraft.Windows.exe", ec)) {
        target = entry.path() / "Minecraft.Windows.exe";
        break;
      }
      
      
      
      
      
      if (entry_direct_install && !entry_store_install && !entry_package.empty()) {
        const fs::path package_path = entry.path() / entry_package;
        if (fs::is_regular_file(package_path, ec)) {
          target = package_path;
          break;
        }
      }
      for (const fs::path& candidate : {entry.path() / "game" / "Minecraft.Windows.exe",
                                        entry.path() / "game" / "AppxManifest.xml",
                                        entry.path() / "AppxManifest.xml"}) {
        if (fs::is_regular_file(candidate, ec)) {
          target = candidate;
          break;
        }
      }
      if (target.empty()) {
        std::error_code walk_ec;
        for (const auto& child : fs::recursive_directory_iterator(
                 entry.path(), fs::directory_options::skip_permission_denied, walk_ec)) {
          if (walk_ec) {
            break;
          }
          if (child.is_regular_file(walk_ec) && child.path().filename() == "Minecraft.Windows.exe") {
            target = child.path();
            break;
          }
        }
      }
      if (target.empty() && fs::is_regular_file(metadata, ec)) {
        
        
        target = metadata;
      }
      break;
    }
  }
  std::string digest;
  std::error_code ec;
  if (target.empty() || !fs::exists(target, ec) || !fs::is_regular_file(target, ec)) {
    return failure(kVersionMetadataInvalid, "VERSION_METADATA_INVALID", "version executable or jar is missing");
  }
  const std::uint64_t bytes = fs::file_size(target, ec);
  if (bytes > 32ULL * 1024 * 1024) {
    digest = cached_file_sha1(core, target, bytes);
  } else {
    sha1_file(target, digest);
  }
  if (digest.empty()) {
    return failure(kVersionMetadataInvalid, "VERSION_METADATA_INVALID", "version executable or jar is missing");
  }
  const std::uint64_t version_bytes = directory_total_bytes(version_dir);
  const std::uint64_t libraries_bytes = edition == "java" ? directory_total_bytes(java_dir(core) / "libraries") : 0;
  const std::uint64_t assets_bytes = edition == "java" ? directory_total_bytes(java_dir(core) / "assets") : 0;
  const std::uint64_t total_bytes = version_bytes + libraries_bytes + assets_bytes;
  return success({
      {"edition", edition},
      {"id", id},
      {"file", path_utf8(target)},
      {"sha1", digest},
      {"bytes", bytes},
      {"coreBytes", runtime_managed ? 0ULL : bytes},
      {"versionBytes", version_bytes},
      {"librariesBytes", libraries_bytes},
      {"assetsBytes", assets_bytes},
      {"totalBytes", total_bytes},
      {"runtimeManaged", runtime_managed},
      {"directInstall", direct_install},
  });
}

AclResult acl_java_detect(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error)) {
    return error;
  }
  if (!reject_unknown_keys(request, {}, error)) {
    return error;
  }
  AppConfig config;
  if (!load_config(core, config, error)) {
    return error;
  }
  JavaDetection detection;
  std::string source = "none";
  bool managed = false;
  if (!config.javaPath.empty()) {
    detection = detect_java_at_path(config.javaPath);
    source = detection.available ? "configured" : "none";
  } else {
    detection = detect_java_runtime(config);
    source = detection.available ? "system" : "none";
  }
  std::vector<JavaDetection> managed_candidates;
  JavaDetection best_managed;
  int best_major = -1;
  {
    std::error_code scan_ec;
    const fs::path root = java_runtime_root_dir(core);
    if (fs::exists(root, scan_ec) && fs::is_directory(root, scan_ec)) {
      for (const auto& entry : fs::directory_iterator(root, scan_ec)) {
        if (scan_ec || !entry.is_directory()) {
          continue;
        }
        const std::string name = path_utf8(entry.path().filename());
        if (name.rfind("java-", 0) != 0) {
          continue;
        }
        const fs::path executable = managed_java_executable_path(entry.path());
        if (!fs::exists(executable, scan_ec)) {
          continue;
        }
        JavaDetection candidate = detect_java_at_path(path_utf8(executable));
        if (!candidate.available || candidate.major <= 0) {
          continue;
        }
        managed_candidates.push_back(candidate);
        if (candidate.major > best_major) {
          best_major = candidate.major;
          best_managed = candidate;
        }
      }
    }
  }
  if (config.javaPath.empty() && !config.selectedJavaVersion.empty()) {
    const fs::path metadata_path = java_dir(core) / "versions" / config.selectedJavaVersion / (config.selectedJavaVersion + ".json");
    std::ifstream metadata_input(metadata_path, std::ios::binary);
    const nlohmann::json metadata = nlohmann::json::parse(metadata_input, nullptr, false);
    if (!metadata.is_discarded() && metadata.is_object()) {
      int32_t detect_error_code = kOk;
      std::string detect_error_key;
      std::string detect_error_message;
      const ResolvedJavaRuntime runtime = resolve_java_runtime_for_version(core, config, metadata, config.selectedJavaVersion, false,
                                                                           detect_error_code, detect_error_key, detect_error_message);
      if (runtime.ok) {
        detection = detect_java_at_path(runtime.executable);
        source = runtime.source;
        managed = runtime.source == "managed";
      }
    }
  }
  std::vector<JavaDetection> discovered_candidates;
  if (config.javaPath.empty() && !detection.available) {
    if (best_managed.available) {
      detection = best_managed;
      source = "managed";
      managed = true;
    } else {
      const std::optional<JavaDetection> discovered = find_discovered_java(core, config, 0);
      if (discovered.has_value()) {
        detection = *discovered;
        source = "system";
      }
    }
  }
  discovered_candidates = discover_java_candidates(core, config);
  nlohmann::json candidates = nlohmann::json::array();
  std::set<std::string> emitted;
  auto push_candidate = [&](const JavaDetection& item, const std::string& item_source) {
    if (!item.available || item.major <= 0 || item.path.empty()) {
      return;
    }
    const std::string key = lowercase_ascii(item.path);
    if (!emitted.insert(key).second) {
      return;
    }
    candidates.push_back({
        {"path", item.path},
        {"version", item.version},
        {"major", item.major},
        {"source", item_source},
    });
  };
  if (detection.available) {
    push_candidate(detection, source);
  }
  for (const JavaDetection& item : managed_candidates) {
    push_candidate(item, "managed");
  }
  for (const JavaDetection& item : discovered_candidates) {
    push_candidate(item, "system");
  }
  return success({
      {"path", detection.path},
      {"available", detection.available},
      {"version", detection.version},
      {"major", detection.major},
      {"raw", detection.raw.size() > 400 ? detection.raw.substr(0, 400) : detection.raw},
      {"source", source},
      {"managed", managed},
      {"candidates", candidates},
  });
}


std::string modbay_base_url() {
  const char* override_url = std::getenv("ACL_MODBAY_BASE_URL");
  if (override_url != nullptr && override_url[0] != '\0') {
    std::string value = override_url;
    while (!value.empty() && value.back() == '/') {
      value.pop_back();
    }
    return value;
  }
  return "https://modbay.org";
}

std::string html_entity_decode(const std::string& input) {
  static const std::vector<std::pair<std::string, std::string>> entities = {
      {"&amp;", "&"}, {"&quot;", "\""}, {"&#039;", "'"}, {"&#39;", "'"}, {"&apos;", "'"},
      {"&lt;", "<"}, {"&gt;", ">"}, {"&nbsp;", " "}, {"&mdash;", "-"}, {"&ndash;", "-"},
      {"&hellip;", "..."}, {"&laquo;", "\""}, {"&raquo;", "\""},
  };
  std::string output = input;
  for (const auto& item : entities) {
    std::size_t pos = 0;
    while ((pos = output.find(item.first, pos)) != std::string::npos) {
      output.replace(pos, item.first.size(), item.second);
      pos += item.second.size();
    }
  }
  return trim_ascii(output);
}

std::string html_strip_tags(const std::string& input) {
  std::string output;
  output.reserve(input.size());
  bool in_tag = false;
  for (const char ch : input) {
    if (ch == '<') {
      in_tag = true;
      continue;
    }
    if (ch == '>') {
      in_tag = false;
      continue;
    }
    if (!in_tag) {
      output.push_back(ch);
    }
  }
  return html_entity_decode(output);
}

bool regex_first(const std::string& text, const std::string& pattern, std::smatch& match) {
  try {
    std::regex expression(pattern, std::regex::icase);
    return std::regex_search(text, match, expression);
  } catch (const std::regex_error&) {
    return false;
  }
}

std::string regex_group(const std::string& text, const std::string& pattern, int group = 1) {
  std::smatch match;
  if (!regex_first(text, pattern, match) || static_cast<std::size_t>(group) >= match.size()) {
    return "";
  }
  return html_entity_decode(match[group].str());
}

std::string modbay_absolute(const std::string& base, const std::string& value) {
  if (value.empty()) {
    return value;
  }
  if (value.rfind("http://", 0) == 0 || value.rfind("https://", 0) == 0) {
    return value;
  }
  if (!value.empty() && value[0] == '/') {
    return base + value;
  }
  return base + "/" + value;
}

int modbay_stat_number(const std::string& block, const std::string& icon_class) {
  const std::size_t icon = block.find(icon_class);
  if (icon == std::string::npos) {
    return 0;
  }
  const std::size_t text_pos = block.find("post-card__stat-item-text", icon);
  if (text_pos == std::string::npos || text_pos > icon + 900) {
    return 0;
  }
  const std::size_t open = block.find('>', text_pos);
  const std::size_t close = open == std::string::npos ? std::string::npos : block.find('<', open + 1);
  if (open == std::string::npos || close == std::string::npos) {
    return 0;
  }
  std::string digits;
  for (const char ch : block.substr(open + 1, close - open - 1)) {
    if (ch >= '0' && ch <= '9') {
      digits.push_back(ch);
    }
  }
  return digits.empty() ? 0 : std::atoi(digits.c_str());
}

std::string modbay_category_from_url(const std::string& url) {
  if (url.find("/mods/") != std::string::npos) return "mods";
  if (url.find("/textures/") != std::string::npos) return "textures";
  if (url.find("/maps/") != std::string::npos) return "maps";
  return "mods";
}

std::string modbay_category_label(const std::string& category) {
  if (category == "textures") return "材质";
  if (category == "maps") return "地图";
  return "模组";
}

bool modbay_fetch_page(const std::string& url, std::string& body, std::string& error_message,
                       const std::string& cookie = "") {
  HttpResponse response;
  std::vector<std::string> headers = {"Accept: text/html", "User-Agent: Mozilla/5.0 (Windows NT 10.0; Win64; x64) AllCraftLauncher/1.0"};
  if (!cookie.empty()) {
    headers.push_back("Cookie: " + cookie);
  }
  if (!http_send("GET", url, "", headers, response, error_message, 10, 25)) {
    error_message = error_message.empty() ? "资源站连接失败" : error_message;
    return false;
  }
  if (response.status < 200 || response.status >= 300) {
    error_message = "资源站请求失败（HTTP " + std::to_string(response.status) + "）";
    return false;
  }
  body = std::move(response.body);
  return true;
}

nlohmann::json parse_modbay_cards(const std::string& html, const std::string& base, const std::string& category_filter) {
  nlohmann::json items = nlohmann::json::array();
  std::size_t cursor = 0;
  while (true) {
    const std::size_t start = html.find("<article class=\"post-card", cursor);
    if (start == std::string::npos) {
      break;
    }
    const std::size_t end = html.find("</article>", start);
    if (end == std::string::npos) {
      break;
    }
    cursor = end + 10;
    const std::string block = html.substr(start, end - start);
    std::smatch title_match;
    if (!regex_first(block, "post-card__title\"[^>]*>\\s*<a[^>]*href=\"([^\"]+)\"[^>]*>([^<]*)</a>", title_match)) {
      continue;
    }
    const std::string url = title_match[1].str();
    const std::string title = html_entity_decode(title_match[2].str());
    const std::string category = modbay_category_from_url(url);
    std::string wanted_category = category_filter;
    if (wanted_category == "shaders") {
      wanted_category = "textures";
    }
    if (!wanted_category.empty() && category != wanted_category) {
      continue;
    }
    std::string id = regex_group(url, "/(mods|textures|maps)/(\\d+)-", 2);
    if (id.empty()) {
      id = regex_group(url, "/(mods|textures|maps)/(\\d+)", 2);
    }
    if (id.empty()) {
      continue;
    }
    std::string descr = regex_group(block, "<p class=\"post-card__descr\">([\\s\\S]*?)</p>");
    if (descr.empty()) {
      descr = regex_group(block, "post-card__descr\"[^>]*>([\\s\\S]*?)</p>");
    }
    descr = html_strip_tags(descr);
    const std::string author = regex_group(block, "post-card__name\"[^>]*>([^<]+)<");
    std::string image;
    const std::string link_img = regex_group(block, "(<a class=\"post-card__link-img\"[\\s\\S]*?</a>)");
    if (!link_img.empty()) {
      image = regex_group(link_img, "data-srcset=\"([^\" ]+)");
      if (image.find("circle.svg") != std::string::npos) {
        image.clear();
      }
      if (image.empty()) {
        image = regex_group(link_img, "data-src=\"([^\"]+)\"");
      }
      if (image.empty()) {
        image = regex_group(link_img, "src=\"(/uploads/posts/[^\"]+)\"");
      }
      if (image.empty()) {
        image = regex_group(link_img, "src=\"([^\"]+)\"");
      }
    }
    if (image.rfind("//modbay.org/", 0) == 0) {
      image = "https:" + image;
    } else if (image.rfind("http://modbay.org/", 0) == 0) {
      image = "https://" + image.substr(7);
    }
    if (image.find("circle.svg") != std::string::npos || image.find("/uploads/fotos/") != std::string::npos ||
        (image.rfind("/uploads/", 0) != 0 && image.rfind(modbay_base_url() + "/uploads/", 0) != 0)) {
      image.clear();
    }
    std::string date_text = regex_group(block, "<time[^>]*datetime=\"([^\"]+)\"");
    if (date_text.empty()) {
      date_text = regex_group(block, "post-card__time\"[^>]*>([^<]+)<");
    }
    std::string time_text = regex_group(block, "<time[^>]*>([^<]*)</time>");
    if (time_text.empty()) {
      time_text = date_text;
    }
    int likes = 0;
    {
      std::smatch like_match;
      if (regex_first(block, "ratingtypeplus\"\\s*>\\s*([0-9]+)", like_match)) {
        likes = std::atoi(like_match[1].str().c_str());
      }
    }
    const int downloads = modbay_stat_number(block, "icon--eye");
    const int comments = modbay_stat_number(block, "icon--comment");
    items.push_back({
        {"id", "modbay-" + category + "-" + id},
        {"remoteId", id},
        {"title", title},
        {"description", descr},
        {"author", author},
        {"icon", modbay_absolute(base, image)},
        {"cover", modbay_absolute(base, image)},
        {"url", modbay_absolute(base, url)},
        {"category", category},
        {"categoryLabel", modbay_category_label(category)},
        {"likes", likes},
        {"downloads", downloads},
        {"follows", comments},
        {"dateModified", date_text.empty() ? time_text : date_text},
        {"dateCreated", date_text.empty() ? time_text : date_text},
    });
  }
  return items;
}

int parse_modbay_pages(const std::string& html) {
  int pages = 1;
  try {
    std::regex page_re("(?:page/|list_submit\\()(\\d+)", std::regex::icase);
    for (std::sregex_iterator it(html.begin(), html.end(), page_re), end; it != end; ++it) {
      const int value = std::atoi((*it)[1].str().c_str());
      if (value > pages && value < 5000) {
        pages = value;
      }
    }
    std::smatch active_match;
    if (regex_first(html, "<span class=\"active\">\\s*(\\d+)\\s*</span>", active_match)) {
      const int active = std::atoi(active_match[1].str().c_str());
      if (active > pages) pages = active;
    }
  } catch (const std::regex_error&) {
  }
  return pages;
}

nlohmann::json bedrock_addon_list_payload(const AclCore* core) {
  const fs::path base = bedrock_dir(core) / "com.mojang";
  const std::vector<std::pair<std::string, std::string>> roots = {
      {"resource", "resource_packs"},
      {"behavior", "behavior_packs"},
      {"skin", "skin_packs"},
      {"resource", "development_resource_packs"},
      {"behavior", "development_behavior_packs"},
  };
  nlohmann::json packs = nlohmann::json::array();
  for (const auto& item : roots) {
    std::error_code ec;
    const fs::path root = base / item.second;
    if (!fs::is_directory(root, ec)) {
      continue;
    }
    for (const auto& entry : fs::directory_iterator(root, ec)) {
      if (ec || !entry.is_directory(ec)) {
        continue;
      }
      const fs::path manifest_path = entry.path() / "manifest.json";
      nlohmann::json manifest;
      {
        std::ifstream input(manifest_path, std::ios::binary);
        if (!input) {
          continue;
        }
        manifest = nlohmann::json::parse(input, nullptr, false);
      }
      if (manifest.is_discarded() || !manifest.is_object()) {
        continue;
      }
      const auto header = manifest.contains("header") && manifest["header"].is_object() ? manifest["header"] : nlohmann::json::object();
      std::string version = "1.0.0";
      if (header.contains("version") && header["version"].is_array()) {
        version.clear();
        for (const auto& part : header["version"]) {
          if (!version.empty()) version += ".";
          version += std::to_string(part.get<int>());
        }
      } else if (header.contains("version") && header["version"].is_string()) {
        version = header["version"].get<std::string>();
      }
      std::uint64_t bytes = 0;
      std::error_code size_ec;
      for (fs::recursive_directory_iterator it(entry.path(), fs::directory_options::skip_permission_denied, size_ec), end; !size_ec && it != end; it.increment(size_ec)) {
        if (it->is_regular_file(size_ec)) {
          bytes += it->file_size(size_ec);
        }
      }
      std::string icon;
      const fs::path icon_path = entry.path() / "pack_icon.png";
      if (fs::is_regular_file(icon_path, size_ec)) {
        icon = png_data_url(icon_path);
      }
      packs.push_back({
          {"id", header.value("uuid", path_utf8(entry.path().filename()))},
          {"name", header.value("name", path_utf8(entry.path().filename()))},
          {"description", header.value("description", "")},
          {"version", version},
          {"kind", item.first},
          {"folder", path_utf8(entry.path().filename())},
          {"bytes", bytes},
          {"icon", icon},
      });
    }
  }
  return {{"packs", packs}, {"directories", {
      {"resource", path_utf8(base / "resource_packs")},
      {"behavior", path_utf8(base / "behavior_packs")},
      {"skin", path_utf8(base / "skin_packs")},
  }}};
}


std::string modbay_truncate_utf8(const std::string& input, std::size_t max_bytes) {
  if (input.size() <= max_bytes) {
    return input;
  }
  std::size_t cut = max_bytes;
  while (cut > 0 && (static_cast<unsigned char>(input[cut]) & 0xC0) == 0x80) {
    --cut;
  }
  return input.substr(0, cut);
}

nlohmann::json modbay_parse_detail(const std::string& html, const std::string& base) {
  nlohmann::json info = {{"cover", ""}, {"description", ""}, {"tags", nlohmann::json::array()},
                         {"versions", nlohmann::json::array()}, {"downloads", nlohmann::json::array()}};
  std::string cover;
  const std::size_t cover_at = html.find("article__cover");
  if (cover_at != std::string::npos) {
    const std::size_t tag_open = html.rfind("<img", cover_at);
    const std::size_t tag_close = html.find('>', cover_at);
    if (tag_open != std::string::npos && tag_close != std::string::npos && tag_open < cover_at) {
      const std::string cover_tag = html.substr(tag_open, tag_close - tag_open + 1);
      cover = regex_group(cover_tag, "src=\"([^\"]+)\"");
      if (cover.empty()) {
        cover = regex_group(cover_tag, "data-src=\"([^\"]+)\"");
      }
    }
  }
  if (!cover.empty()) {
    info["cover"] = modbay_absolute(base, cover);
  }
  const std::size_t content = html.find("article__row--content");
  if (content != std::string::npos) {
    const std::size_t desc_start = html.find("<div class=\"article__section", content);
    if (desc_start != std::string::npos) {
      const std::size_t desc_end = html.find("article__title", desc_start);
      const std::size_t length = desc_end == std::string::npos ? 4000 : std::min<std::size_t>(4000, desc_end - desc_start);
      std::string raw = html_strip_tags(html.substr(desc_start, length));
      std::string compact;
      compact.reserve(raw.size());
      bool space = false;
      for (const char ch : raw) {
        if (ch == ' ' || ch == '\n' || ch == '\r' || ch == '\t') {
          space = !compact.empty();
          continue;
        }
        if (space) {
          compact.push_back(' ');
          space = false;
        }
        compact.push_back(ch);
      }
      info["description"] = modbay_truncate_utf8(compact, 640);
    }
  }
  const std::size_t tags_at = html.find("class=\"article__tags\"");
  if (tags_at != std::string::npos) {
    const std::size_t end_pos = html.find("</div>", tags_at);
    const std::string segment = html.substr(tags_at, end_pos == std::string::npos ? 1200 : end_pos - tags_at);
    std::regex tag_re("<a[^>]*>([^<]+)</a>", std::regex::icase);
    for (std::sregex_iterator it(segment.begin(), segment.end(), tag_re), end; it != end; ++it) {
      const std::string text = trim_ascii(html_entity_decode((*it)[1].str()));
      if (!text.empty() && info["tags"].size() < 8) info["tags"].push_back(text);
    }
  }
  const std::size_t versions_at = html.find("id=\"supported-versions\"");
  if (versions_at != std::string::npos) {
    const std::size_t end_pos = html.find("</div>", versions_at);
    const std::string segment = html.substr(versions_at, end_pos == std::string::npos ? 4000 : std::min<std::size_t>(4000, end_pos - versions_at));
    std::regex version_re("<a[^>]*>([^<]+)</a>", std::regex::icase);
    for (std::sregex_iterator it(segment.begin(), segment.end(), version_re), end; it != end; ++it) {
      const std::string text = trim_ascii(html_entity_decode((*it)[1].str()));
      if (!text.empty() && info["versions"].size() < 64) info["versions"].push_back(text);
    }
  }
  std::size_t cursor = 0;
  while (true) {
    const std::size_t marker = html.find("article__downloads-link", cursor);
    if (marker == std::string::npos) break;
    const std::size_t tag_start = html.rfind("<a", marker);
    const std::size_t tag_end = html.find('>', marker);
    const std::size_t close = html.find("</a>", tag_end == std::string::npos ? marker : tag_end);
    if (tag_start == std::string::npos || tag_end == std::string::npos || close == std::string::npos) break;
    cursor = close + 4;
    const std::string open_tag = html.substr(tag_start, tag_end - tag_start + 1);
    std::string href = regex_group(open_tag, "href=\"([^\"]+)\"");
    if (href.empty()) continue;
    href = modbay_absolute(base, html_entity_decode(href));
    const std::string inner = html.substr(tag_end + 1, close - tag_end - 1);
    std::string label = regex_group(inner, "article__downloads-text-primary\"[^>]*>([^<]*)<");
    if (label.empty()) label = trim_ascii(html_strip_tags(inner));
    const std::string meta = regex_group(inner, "article__downloads-text-secondary\"[^>]*>([^<]*)<");
    const bool internal = href.rfind(base + "/download/id", 0) == 0;
    if (!internal) {
      continue;
    }
    info["downloads"].push_back({{"href", href}, {"label", modbay_truncate_utf8(trim_ascii(label), 120)}, {"meta", modbay_truncate_utf8(trim_ascii(meta), 120)}, {"internal", internal}});
  }
  return info;
}

bool modbay_load_detail(const std::string& base, const std::string& url, nlohmann::json& info) {
  static std::mutex cache_mutex;
  static std::map<std::string, nlohmann::json> cache;
  {
    std::lock_guard<std::mutex> lock(cache_mutex);
    const auto found = cache.find(url);
    if (found != cache.end()) {
      info = found->second;
      return true;
    }
  }
  std::string html;
  std::string error_message;
  if (!modbay_fetch_page(url, html, error_message)) {
    return false;
  }
  nlohmann::json parsed = modbay_parse_detail(html, base);
  {
    std::lock_guard<std::mutex> lock(cache_mutex);
    cache[url] = parsed;
  }
  info = std::move(parsed);
  return true;
}

int modbay_sort_code(const std::string& sort) {
  if (sort == "downloads") return 3;
  if (sort == "follows") return 7;
  if (sort == "updated" || sort == "newest") return 2;
  return 0;
}

std::string modbay_fetch_sort_cookie(const std::string& base, int sort_code) {
  if (sort_code <= 0) {
    return "";
  }
  HttpResponse response;
  std::string error;
  std::vector<std::string> headers;
  const std::string body = "act=sort&sort=" + std::to_string(sort_code);
  if (!http_send("POST", base + "/engine/ajax/controller.php?mod=ltsb", body,
                 {"Accept: */*", "Content-Type: application/x-www-form-urlencoded",
                  "User-Agent: Mozilla/5.0 (Windows NT 10.0; Win64; x64) AllCraftLauncher/1.0"},
                 response, error, 8, 15, &headers)) {
    return "";
  }
  if (response.status < 200 || response.status >= 300) {
    return "";
  }
  for (const auto& line : headers) {
    if (lowercase_ascii(line).rfind("set-cookie:", 0) != 0) {
      continue;
    }
    const std::size_t pos = line.find("PHPSESSID=");
    if (pos == std::string::npos) {
      continue;
    }
    const std::size_t end = line.find(';', pos);
    return line.substr(pos, end == std::string::npos ? std::string::npos : end - pos);
  }
  return "";
}

void sort_modbay_search_items(nlohmann::json& items, const std::string& sort) {
  if (!items.is_array() || sort.empty() || sort == "relevance") {
    return;
  }
  if (sort == "downloads") {
    std::stable_sort(items.begin(), items.end(), [](const nlohmann::json& left, const nlohmann::json& right) {
      return left.value("downloads", 0) > right.value("downloads", 0);
    });
    return;
  }
  if (sort == "follows") {
    std::stable_sort(items.begin(), items.end(), [](const nlohmann::json& left, const nlohmann::json& right) {
      return left.value("follows", 0) > right.value("follows", 0);
    });
    return;
  }
  if (sort == "updated" || sort == "newest") {
    std::stable_sort(items.begin(), items.end(), [](const nlohmann::json& left, const nlohmann::json& right) {
      return left.value("dateCreated", std::string()) > right.value("dateCreated", std::string());
    });
  }
}

AclResult acl_bedrock_resource_search(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (request_json != nullptr && request_json[0] != '\0') {
    if (!parse_object(request_json, request, error)) {
      return error;
    }
  }
  if (!reject_unknown_keys(request, {"category", "page", "q", "sort"}, error)) {
    return error;
  }
  std::string category = request.value("category", "mods");
  if (category != "mods" && category != "textures" && category != "maps" && category != "shaders") {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "category must be mods, textures, maps or shaders");
  }
  int page = 1;
  if (request.contains("page")) {
    if (!request["page"].is_number_integer()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "page must be an integer");
    }
    page = request["page"].get<int>();
    if (page < 1 || page > 500) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "page must be between 1 and 500");
    }
  }
  const std::string query = trim_ascii(request.value("q", ""));
  if (query.size() > 80) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "query is too long");
  }
  const std::string sort = trim_ascii(request.value("sort", "downloads"));
  if (sort != "relevance" && sort != "downloads" && sort != "follows" && sort != "updated" && sort != "newest") {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "sort must be relevance, downloads, follows, updated or newest");
  }
  const std::string base = modbay_base_url();
  const bool search_mode = !query.empty() || category == "shaders";
  const int sort_code = search_mode ? 0 : modbay_sort_code(sort);
  const std::string sort_cookie = modbay_fetch_sort_cookie(base, sort_code);
  std::string url;
  if (search_mode) {
    std::string story = query;
    if (category == "shaders") {
      story = query.empty() ? "shader pack" : ("shader " + query);
    }
    url = base + "/index.php?do=search&full_search=1&subaction=search&story=" + url_encode(story);
    if (page > 1) {
      url += "&search_start=" + std::to_string((page - 1) * 10) + "&result_from=" + std::to_string((page - 1) * 10 + 1);
    }
  } else {
    url = base + "/" + category + "/";
    if (page > 1) {
      url += "page/" + std::to_string(page) + "/";
    }
  }
  std::string html;
  std::string fetch_error;
  if (!modbay_fetch_page(url, html, fetch_error, sort_cookie)) {
    return failure(kNetworkError, "NETWORK_ERROR", fetch_error.empty() ? "资源站连接失败" : fetch_error);
  }
  nlohmann::json parsed = parse_modbay_cards(html, base, category);
  if (search_mode && parsed.empty()) {
    parsed = parse_modbay_cards(html, base, "");
    if (category == "shaders") {
      nlohmann::json filtered = nlohmann::json::array();
      for (const auto& item : parsed) {
        if (item.value("category", "") == "textures") filtered.push_back(item);
      }
      parsed = filtered;
    }
  }
  nlohmann::json items = nlohmann::json::array();
  for (const auto& parsed_item : parsed) {
    nlohmann::json item = parsed_item;
    item["tags"] = nlohmann::json::array();
    item["versions"] = nlohmann::json::array();
    item["downloadsList"] = nlohmann::json::array();
    if (category == "shaders") {
      item["category"] = "shaders";
      item["categoryLabel"] = "光影";
    }
    items.push_back(item);
  }
  sort_modbay_search_items(items, sort);
  int pages = parse_modbay_pages(html);
  if (pages < page) pages = page;
  if (search_mode && items.empty() && page > 1) {
    pages = page - 1;
  }
  const int total = pages <= 1 ? static_cast<int>(items.size()) : (pages - 1) * 10 + static_cast<int>(items.size());
  return success({
      {"items", items},
      {"page", page},
      {"pages", pages},
      {"total", total},
      {"category", category},
      {"query", query},
  });
}

AclResult acl_bedrock_resource_detail(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (request_json != nullptr && request_json[0] != '\0') {
    if (!parse_object(request_json, request, error)) {
      return error;
    }
  }
  if (!reject_unknown_keys(request, {"url"}, error)) {
    return error;
  }
  const std::string base = modbay_base_url();
  const std::string detail_url = trim_ascii(request.value("url", ""));
  const bool known_category = detail_url.rfind(base + "/mods/", 0) == 0 ||
                              detail_url.rfind(base + "/textures/", 0) == 0 ||
                              detail_url.rfind(base + "/maps/", 0) == 0;
  if (!known_category || detail_url.size() > 1024) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "资源链接无效");
  }
  nlohmann::json info;
  std::string detail_error;
  if (!modbay_load_detail(base, detail_url, info)) {
    return failure(kNetworkError, "NETWORK_ERROR", detail_error.empty() ? "资源详情加载失败" : detail_error);
  }
  nlohmann::json downloads_list = nlohmann::json::array();
  std::vector<std::string> seen_hrefs;
  if (info.contains("downloads") && info["downloads"].is_array()) {
    for (const auto& link : info["downloads"]) {
      const std::string href = link.value("href", "");
      if (href.empty() || href.size() > 1024) {
        continue;
      }
      const bool internal = href.rfind(base + "/download/id", 0) == 0;
      const bool mirror = href.rfind(base + "/download/mirror/", 0) == 0;
      if (!internal && !mirror) {
        continue;
      }
      if (std::find(seen_hrefs.begin(), seen_hrefs.end(), href) != seen_hrefs.end()) {
        continue;
      }
      seen_hrefs.push_back(href);
      downloads_list.push_back({
          {"href", href},
          {"label", link.value("label", "")},
          {"meta", link.value("meta", "")},
          {"internal", internal},
      });
      if (downloads_list.size() >= 24) {
        break;
      }
    }
  }
  return success({
      {"cover", info.value("cover", "")},
      {"description", info.value("description", "")},
      {"tags", info.value("tags", nlohmann::json::array())},
      {"versions", info.value("versions", nlohmann::json::array())},
      {"downloadsList", downloads_list},
  });
}

AclResult acl_bedrock_addon_list(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (request_json != nullptr) {
    if (!parse_object(request_json, request, error)) {
      return error;
    }
  }
  return success(bedrock_addon_list_payload(core));
}

AclResult acl_bedrock_addon_remove(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error)) {
    return error;
  }
  if (!reject_unknown_keys(request, {"kind", "folder"}, error)) {
    return error;
  }
  const std::string kind = request.value("kind", "");
  const std::string folder = request.value("folder", "");
  if (folder.empty() || folder.find('/') != std::string::npos || folder.find('\\') != std::string::npos || folder == "." || folder == "..") {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "folder name is invalid");
  }
  std::string root_name;
  if (kind == "resource") root_name = "resource_packs";
  else if (kind == "behavior") root_name = "behavior_packs";
  else if (kind == "skin") root_name = "skin_packs";
  else return failure(kInvalidArgument, "INVALID_ARGUMENT", "kind is invalid");
  const fs::path target = bedrock_dir(core) / "com.mojang" / root_name / folder;
  std::error_code ec;
  if (!fs::is_directory(target, ec)) {
    return failure(kInvalidArgument, "ADDON_NOT_FOUND", "基岩版资源不存在");
  }
  fs::remove_all(target, ec);
  if (ec) {
    return failure(kInternalError, "INTERNAL_ERROR", "无法删除基岩版资源");
  }
  return success(bedrock_addon_list_payload(core));
}

std::string bedrock_addon_kind(const nlohmann::json& manifest) {
  if (manifest.contains("modules") && manifest["modules"].is_array()) {
    for (const auto& module : manifest["modules"]) {
      if (!module.is_object()) continue;
      const std::string type = lowercase_ascii(module.value("type", ""));
      if (type == "resources") return "resource";
      if (type == "data" || type == "script" || type == "javascript") return "behavior";
      if (type == "skin_pack") return "skin";
    }
  }
  return "";
}

void collect_bedrock_manifests(const fs::path& dir, int depth, std::vector<fs::path>& found) {
  std::error_code ec;
  if (fs::is_regular_file(dir / "manifest.json", ec)) {
    found.push_back(dir);
    return;
  }
  if (depth <= 0) {
    return;
  }
  for (const auto& entry : fs::directory_iterator(dir, fs::directory_options::skip_permission_denied, ec)) {
    if (!ec && entry.is_directory(ec)) {
      collect_bedrock_manifests(entry.path(), depth - 1, found);
    }
  }
}

AclResult acl_bedrock_cape_select(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error) || !reject_unknown_keys(request, {"id"}, error)) {
    return error;
  }
  if (!request.contains("id") || !request["id"].is_string()) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "id must be a string");
  }
  const std::string id = trim_ascii(request["id"].get<std::string>());
  if (!id.empty() && !builtin_cape_exists(id) && !custom_cape_exists(core, id)) {
    return failure(kSkinNotFound, "CAPE_NOT_FOUND", "披风不存在");
  }
  AppConfig config;
  if (!load_config(core, config, error)) {
    return error;
  }
  config.capeId = id;
  config.bedrockCapeId = id;
  std::string error_message;
  if (!save_config(core, config, error_message)) {
    return failure(kConfigWriteFailed, "CONFIG_WRITE_FAILED", error_message);
  }
  const bool synced = sync_bedrock_local_skin_pack(core, config);
  return success({{"config", config_to_json(config)}, {"bedrockCapeId", id}, {"synced", synced}});
}

AclResult acl_bedrock_addon_import(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error)) {
    return error;
  }
  if (!reject_unknown_keys(request, {"url", "referer", "path"}, error)) {
    return error;
  }
  const std::string url = trim_ascii(request.value("url", ""));
  const std::string referer = trim_ascii(request.value("referer", ""));
  const std::string local_path = trim_ascii(request.value("path", ""));
  if (local_path.empty() && (!valid_url(url) || url.size() > 1024)) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "请输入有效的下载链接或选择本地文件");
  }
  std::error_code ec;
  const fs::path cache = acl_dir(core) / "cache" / "bedrock-addons";
  fs::create_directories(cache, ec);
  const fs::path archive = cache / "download.zip";
  const fs::path extract_dir = cache / "extract";
  fs::remove(archive, ec);
  fs::remove_all(extract_dir, ec);
  if (!local_path.empty()) {
    const fs::path source = path_from_utf8(local_path);
    if (!fs::is_regular_file(source, ec)) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "选择的本地文件不存在");
    }
    fs::copy_file(source, archive, fs::copy_options::overwrite_existing, ec);
    if (ec) {
      return failure(kDownloadFailed, "IMPORT_FAILED", "无法读取本地附加包文件");
    }
  } else {
    std::string download_error;
    if (!run_curl_download(url, path_utf8(archive), download_error, 0, referer)) {
      return failure(kDownloadFailed, "DOWNLOAD_FAILED", download_error.empty() ? "下载失败" : download_error);
    }
  }
  fs::create_directories(extract_dir, ec);
#ifdef _WIN32
  const std::string command = "tar -xf " + shell_quote_double(path_utf8(archive)) + " -C " + shell_quote_double(path_utf8(extract_dir)) + " >NUL 2>NUL";
#else
  const std::string command = "unzip -qo " + shell_quote_single(path_utf8(archive)) + " -d " + shell_quote_single(path_utf8(extract_dir)) + " >/dev/null 2>&1";
#endif
  if (run_shell_command(command) != 0) {
    fs::remove(archive, ec);
    fs::remove_all(extract_dir, ec);
    return failure(kDownloadFailed, "ARCHIVE_INVALID", "资源包不是有效的 .mcpack、.mcaddon 或 .zip 文件");
  }
  std::vector<fs::path> manifests;
  collect_bedrock_manifests(extract_dir, 3, manifests);
  int imported = 0;
  for (const auto& pack_dir : manifests) {
    nlohmann::json manifest;
    {
      std::ifstream input(pack_dir / "manifest.json", std::ios::binary);
      manifest = nlohmann::json::parse(input, nullptr, false);
    }
    if (manifest.is_discarded() || !manifest.is_object()) continue;
    const std::string kind = bedrock_addon_kind(manifest);
    if (kind.empty()) continue;
    const std::string root_name = kind == "resource" ? "resource_packs" : (kind == "behavior" ? "behavior_packs" : "skin_packs");
    const auto header = manifest.contains("header") && manifest["header"].is_object() ? manifest["header"] : nlohmann::json::object();
    std::string base_name = header.value("uuid", path_utf8(pack_dir.filename()));
    std::string folder;
    for (const unsigned char ch : base_name) {
      if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '-' || ch == '_' || ch == '.') {
        folder.push_back(static_cast<char>(ch));
      } else {
        folder.push_back('-');
      }
    }
    if (folder.empty()) folder = "pack";
    if (folder.size() > 64) folder.resize(64);
    const fs::path root = bedrock_dir(core) / "com.mojang" / root_name;
    fs::create_directories(root, ec);
    fs::path target = root / folder;
    int suffix = 2;
    while (fs::exists(target, ec) && suffix < 500) {
      target = root / (folder + "-" + std::to_string(suffix));
      ++suffix;
    }
    fs::copy(pack_dir, target, fs::copy_options::recursive, ec);
    if (!ec) {
      ++imported;
    }
  }
  fs::remove(archive, ec);
  fs::remove_all(extract_dir, ec);
  if (imported == 0) {
    return failure(kInvalidArgument, "ADDON_INVALID", "压缩包内没有可安装的基岩版资源或行为包");
  }
  nlohmann::json payload = bedrock_addon_list_payload(core);
  payload["imported"] = imported;
  return success(payload);
}


AclResult acl_bedrock_resource_install(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error)) {
    return error;
  }
  if (!reject_unknown_keys(request, {"url", "title", "href"}, error)) {
    return error;
  }
  const std::string base = modbay_base_url();
  const std::string detail_url = trim_ascii(request.value("url", ""));
  if (detail_url.empty() || detail_url.size() > 1024 || detail_url.rfind(base + "/", 0) != 0) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "资源链接无效");
  }
  if (!begin_global_download_task()) {
    return failure(kInstallBusy, "INSTALL_BUSY", "当前已有下载任务进行中，请等待完成或取消后再试");
  }
  GlobalDownloadTaskGuard global_download_guard;
  auto install_internal_href = [&](const std::string& download_href) -> AclResult {
    std::string gate_html;
    std::string gate_error;
    if (!modbay_fetch_page(download_href, gate_html, gate_error)) {
      return failure(kNetworkError, "NETWORK_ERROR", gate_error.empty() ? "资源下载页连接失败" : gate_error);
    }
    std::smatch final_match;
    if (!regex_first(gate_html, "finalHref\\s*=\\s*\"([^\"]+)\"", final_match)) {
      return failure(kDownloadFailed, "DOWNLOAD_FAILED", "未找到资源下载地址");
    }
    const std::string final_url = modbay_absolute(base, html_entity_decode(final_match[1].str()));
    nlohmann::json import_request = {{"url", final_url}, {"referer", download_href}};
    return acl_bedrock_addon_import(core, import_request.dump().c_str());
  };
  const std::string chosen_href = trim_ascii(request.value("href", ""));
  if (!chosen_href.empty()) {
    if (chosen_href.size() > 1024 || chosen_href.rfind(base + "/download/id", 0) != 0) {
      return failure(kInvalidArgument, "RESOURCE_UNAVAILABLE", "仅支持启动器内的资源下载");
    }
    return install_internal_href(chosen_href);
  }
  std::string detail_html;
  std::string fetch_error;
  if (!modbay_fetch_page(detail_url, detail_html, fetch_error)) {
    return failure(kNetworkError, "NETWORK_ERROR", fetch_error.empty() ? "资源站连接失败" : fetch_error);
  }
  std::string internal_href;
  std::string mirror_href;
  std::size_t cursor = 0;
  while (true) {
    const std::size_t marker = detail_html.find("article__downloads-link", cursor);
    if (marker == std::string::npos) break;
    const std::size_t tag_start = detail_html.rfind("<a", marker);
    const std::size_t tag_end = detail_html.find('>', marker);
    if (tag_start == std::string::npos || tag_end == std::string::npos) break;
    cursor = tag_end + 1;
    const std::string open_tag = detail_html.substr(tag_start, tag_end - tag_start + 1);
    std::string href = regex_group(open_tag, "href=\"([^\"]+)\"");
    if (href.empty()) continue;
    href = modbay_absolute(base, html_entity_decode(href));
    if (internal_href.empty() && href.rfind(base + "/download/id", 0) == 0) {
      internal_href = href;
    } else if (mirror_href.empty() && href.rfind(base + "/download/mirror/", 0) == 0) {
      mirror_href = href;
    }
  }
  if (!internal_href.empty()) {
    return install_internal_href(internal_href);
  }
  if (!mirror_href.empty()) {
    return failure(kInvalidArgument, "RESOURCE_UNAVAILABLE", "该资源暂不支持启动器内下载");
  }
  return failure(kInvalidArgument, "RESOURCE_UNAVAILABLE", "该资源没有可用下载");
}

#ifdef _WIN32
std::vector<DWORD> find_bedrock_process_ids();



fs::path bedrock_direct_game_dir(const fs::path& version_dir, fs::path* executable_out = nullptr) {
  std::error_code ec;
  for (const fs::path& candidate_dir : {version_dir / "game", version_dir}) {
    const fs::path exe = candidate_dir / "Minecraft.Windows.exe";
    if (fs::is_regular_file(exe, ec) && fs::is_regular_file(candidate_dir / "MicrosoftGame.Config", ec)) {
      if (executable_out != nullptr) {
        *executable_out = exe;
      }
      return candidate_dir;
    }
  }
  return {};
}

bool repair_bedrock_gdk_install(AclCore* core, const fs::path& version_dir, const std::string& id,
                                nlohmann::json& metadata, std::string& error_out, std::string& family_out) {
  g_bedrock_install_cancel.store(false);
  std::error_code ec;
  const fs::path game_dir = version_dir / "game";
  const std::string package_name = metadata.value("package", "");
  const std::string gdk_version = metadata.value("gdkVersion", id);
  const bool has_game = fs::is_regular_file(game_dir / "Minecraft.Windows.exe", ec) &&
                        fs::is_regular_file(game_dir / "MicrosoftGame.Config", ec);
  if (!has_game) {
    const fs::path package_path = version_dir / package_name;
    if (package_name.empty() || !fs::is_regular_file(package_path, ec)) {
      error_out = "游戏文件不完整，请重新下载并安装此版本";
      return false;
    }
    const fs::path cache_dir = acl_dir(core) / "cache" / "msixvc-native";
    fs::create_directories(cache_dir, ec);
    const fs::path account_file = cache_dir / "wam-account.dpapi";
    bool need_authorize = !fs::is_regular_file(account_file, ec);
    std::string extract_error;
    bool extracted = false;
    for (int attempt = 0; attempt < 2 && !extracted; ++attempt) {
      if (need_authorize) {
        std::string auth_error;
        if (!run_msixvc_authorize_stream(core, id, gdk_version, cache_dir, version_dir, auth_error)) {
          const bool cancelled = auth_error.find("cancelled") != std::string::npos ||
                                 auth_error == "ERR_CANCELED" || auth_error == "ERR_AUTH_TIMEOUT_CANCELED";
          error_out = cancelled ? "已取消" : bedrock_msixvc_error_message(auth_error);
          return false;
        }
        need_authorize = false;
      }
      const auto stamp = std::chrono::duration_cast<std::chrono::milliseconds>(
                             std::chrono::steady_clock::now().time_since_epoch())
                             .count();
      const fs::path staging_dir = version_dir / ("game.repair-" + std::to_string(stamp));
      std::string extract_raw;
      if (run_msixvc_extract_stream(core, id, gdk_version, package_path, staging_dir, extract_raw)) {
        if (!fs::is_regular_file(staging_dir / "MicrosoftGame.Config", ec)) {
          extract_error = "解包结果不完整，请重新下载并安装此版本";
          fs::remove_all(staging_dir, ec);
          break;
        }
        if (!replace_bedrock_game_dir(staging_dir, game_dir, extract_error)) {
          fs::remove_all(staging_dir, ec);
          break;
        }
        extracted = true;
        break;
      }
      fs::remove_all(staging_dir, ec);
      if (extract_raw.find("cancelled") != std::string::npos || extract_raw == "ERR_CANCELED") {
        extract_error = "已取消";
        break;
      }
      if (attempt == 0 && msixvc_error_is_auth(extract_raw)) {
        fs::remove(account_file, ec);
        need_authorize = true;
        continue;
      }
      extract_error = bedrock_msixvc_error_message(extract_raw);
      break;
    }
    if (!extracted) {
      error_out = extract_error.empty() ? "游戏文件解包失败，请重新下载并安装此版本" : extract_error;
      return false;
    }
  }
  
  
  family_out = metadata.value("packageFamilyName", family_out);
  metadata["extracted"] = true;
  metadata["directInstall"] = true;
  metadata["storeInstall"] = true;
  std::string write_error;
  write_text_atomic(version_dir / "version.json", metadata.dump(2) + "\n", write_error);
  return true;
}

namespace {
const GUID kAclApplicationActivationManagerClsid = {0x45ba127d, 0x10a8, 0x46ea,
                                                     {0x8a, 0xb7, 0x56, 0xea, 0x90, 0x78, 0x94, 0x3c}};
const GUID kAclApplicationActivationManagerIid = {0x2e941141, 0x7f97, 0x4756,
                                                   {0xba, 0x1d, 0x9d, 0xec, 0xde, 0x89, 0x4a, 0x3d}};

struct AclApplicationActivationManager : public IUnknown {
  virtual HRESULT STDMETHODCALLTYPE ActivateApplication(LPCWSTR app_user_model_id, LPCWSTR arguments, DWORD options,
                                                       DWORD* process_id) = 0;
  virtual HRESULT STDMETHODCALLTYPE ActivateForFile(LPCWSTR app_user_model_id, void* item_array, LPCWSTR verb,
                                                   DWORD* process_id) = 0;
  virtual HRESULT STDMETHODCALLTYPE ActivateForProtocol(LPCWSTR app_user_model_id, void* item_array,
                                                       DWORD* process_id) = 0;
};

std::string format_hresult_hex(HRESULT hr) {
  char buffer[16] = {0};
  std::snprintf(buffer, sizeof(buffer), "0x%08X", static_cast<unsigned int>(hr));
  return buffer;
}

bool activate_windows_packaged_app(const std::string& app_user_model_id, long long& activated_pid, std::string& error_out) {
  activated_pid = -1;
  const HRESULT init_hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  AclApplicationActivationManager* manager = nullptr;
  const HRESULT create_hr = CoCreateInstance(kAclApplicationActivationManagerClsid, nullptr, CLSCTX_ALL,
                                             kAclApplicationActivationManagerIid, reinterpret_cast<void**>(&manager));
  if (FAILED(create_hr) || manager == nullptr) {
    if (SUCCEEDED(init_hr)) {
      CoUninitialize();
    }
    error_out = "CoCreateInstance " + format_hresult_hex(create_hr);
    return false;
  }
  const std::wstring wide_aumid = utf8_to_wide(app_user_model_id);
  DWORD process_id = 0;
  const HRESULT activate_hr = manager->ActivateApplication(wide_aumid.c_str(), L"", 0, &process_id);
  manager->Release();
  if (SUCCEEDED(init_hr)) {
    CoUninitialize();
  }
  if (FAILED(activate_hr)) {
    error_out = "ActivateApplication " + format_hresult_hex(activate_hr);
    return false;
  }
  if (process_id != 0) {
    activated_pid = static_cast<long long>(process_id);
  }
  return true;
}

bool wait_for_new_bedrock_pid(const std::vector<DWORD>& pids_before, long long activated_pid, long long& pid_out,
                              int timeout_ms = 12000) {
  if (activated_pid > 0) {
    pid_out = activated_pid;
    return true;
  }
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);
  while (std::chrono::steady_clock::now() < deadline) {
    for (const DWORD candidate : find_bedrock_process_ids()) {
      if (std::find(pids_before.begin(), pids_before.end(), candidate) == pids_before.end()) {
        pid_out = static_cast<long long>(candidate);
        return true;
      }
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
  }
  return false;
}

bool launch_bedrock_packaged_target(const std::string& app_user_model_id, const std::string& shell_target,
                                    const fs::path& working_dir, const std::vector<DWORD>& pids_before, long long& pid_out,
                                    std::string& error_out) {
  long long activated_pid = -1;
  std::string activation_error;
  if (activate_windows_packaged_app(app_user_model_id, activated_pid, activation_error)) {
    if (wait_for_new_bedrock_pid(pids_before, activated_pid, pid_out)) {
      return true;
    }
    error_out = "基岩版激活后未检测到游戏进程";
    return false;
  }
  std::string spawn_error;
  const long long shell_pid = spawn_detached(
      "powershell.exe",
      {"-NoProfile", "-NonInteractive", "-ExecutionPolicy", "Bypass", "-Command", "Start-Process \"" + shell_target + "\""},
      path_utf8(working_dir), spawn_error);
  if (shell_pid >= 0 && wait_for_new_bedrock_pid(pids_before, -1, pid_out)) {
    return true;
  }
  error_out = activation_error.empty() ? (spawn_error.empty() ? "无法启动基岩版" : spawn_error) : activation_error;
  return false;
}

void set_acl_process_memory_and_power(HANDLE process, bool background_launcher) {
  const auto set_process_information = resolve_set_process_information();
  if (set_process_information == nullptr) {
    return;
  }
  ULONG memory_priority = background_launcher ? 2u : 5u;
  set_process_information(process, 0, &memory_priority, sizeof(memory_priority));
  AclPowerThrottlingState throttling{1, 5, static_cast<ULONG>(background_launcher ? 1 : 0)};
  set_process_information(process, 4, &throttling, sizeof(throttling));
}

void enter_launcher_background_while_bedrock_runs() {
  HANDLE self = GetCurrentProcess();
  if (self != nullptr) {
    SetPriorityClass(self, BELOW_NORMAL_PRIORITY_CLASS);
    set_acl_process_memory_and_power(self, true);
    SetProcessWorkingSetSize(self, static_cast<SIZE_T>(-1), static_cast<SIZE_T>(-1));
  }
  std::thread([]() {
    while (true) {
      std::this_thread::sleep_for(std::chrono::seconds(3));
      if (find_bedrock_process_ids().empty()) {
        break;
      }
    }
    HANDLE process = GetCurrentProcess();
    SetPriorityClass(process, NORMAL_PRIORITY_CLASS);
    set_acl_process_memory_and_power(process, false);
  }).detach();
}

void schedule_bedrock_process_optimization(long long primary_pid, const std::string& priority, bool high_performance_gpu) {
  optimize_windows_game_process(primary_pid, priority, high_performance_gpu);
  std::thread([priority, high_performance_gpu]() {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(12);
    while (std::chrono::steady_clock::now() < deadline) {
      std::this_thread::sleep_for(std::chrono::seconds(2));
      for (const DWORD game_pid : find_bedrock_process_ids()) {
        optimize_windows_game_process(static_cast<long long>(game_pid), priority, high_performance_gpu);
      }
    }
  }).detach();
}
}
#endif

AclResult acl_bedrock_launch(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error)) {
    return error;
  }
  if (!reject_unknown_keys(request, {"uri"}, error)) {
    return error;
  }
  std::string launch_uri;
  if (request.contains("uri") && request["uri"].is_string()) {
    launch_uri = trim_ascii(request["uri"].get<std::string>());
    if (launch_uri.size() > 1024 || launch_uri.rfind("minecraft://", 0) != 0) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "uri is invalid");
    }
    for (const char ch : launch_uri) {
      if (ch == '\r' || ch == '\n' || ch == '\0' || ch == '"') {
        return failure(kInvalidArgument, "INVALID_ARGUMENT", "uri is invalid");
      }
    }

  }
  AppConfig config;
  if (!load_config(core, config, error)) {
    return error;
  }
  if (config.selectedBedrockVersion.empty()) {
    return failure(kVersionNotSelected, "VERSION_NOT_SELECTED", "请先选择基岩版版本");
  }
  const AccountData account = load_account(core);
  if (!account.linked) {
    return failure(kMicrosoftAccountRequired, "MICROSOFT_ACCOUNT_REQUIRED", "请先登录微软账号");
  }
  fs::path found_dir;
  const std::string id = config.selectedBedrockVersion;
  const fs::path versions_dir = bedrock_dir(core) / "versions";
  std::error_code ec;
  for (const auto& entry : fs::directory_iterator(versions_dir, ec)) {
    if (ec || !entry.is_directory(ec)) {
      continue;
    }
    bool matches = path_utf8(entry.path().filename()) == id;
    const fs::path metadata = entry.path() / "version.json";
    if (fs::exists(metadata, ec)) {
      std::ifstream input(metadata, std::ios::binary);
      nlohmann::json parsed = nlohmann::json::parse(input, nullptr, false);
      if (!parsed.is_discarded() && parsed.is_object() && parsed.value("id", "") == id) {
        matches = true;
      }
    }
    if (matches) {
      found_dir = entry.path();
      break;
    }
  }
  if (found_dir.empty()) {
    return failure(kVersionNotFound, "VERSION_NOT_FOUND", "所选基岩版版本已不存在");
  }
  std::string message;
  long long pid = -1;
  std::string compatibility_mode = "native";
  std::string compatibility_layer;
  bool requires_compatibility_layer = false;
#ifdef _WIN32
  fs::path direct_executable;
  fs::path direct_game_dir = bedrock_direct_game_dir(found_dir, &direct_executable);
  const fs::path metadata_path = found_dir / "version.json";
  nlohmann::json metadata = nlohmann::json::object();
  bool metadata_valid = false;
  if (fs::exists(metadata_path, ec)) {
    std::ifstream input(metadata_path, std::ios::binary);
    metadata = nlohmann::json::parse(input, nullptr, false);
    metadata_valid = !metadata.is_discarded() && metadata.is_object();
  }
  if (direct_game_dir.empty() && metadata_valid) {
    const std::string package_name = metadata.value("package", "");
    const bool store_install =
        metadata.value("storeInstall", false) || text_ends_with_case_insensitive(package_name, ".msixvc");
    if (store_install && !package_name.empty() && fs::is_regular_file(found_dir / package_name, ec)) {
      std::string preparation_error;
      std::string family_name = metadata.value("packageFamilyName", "Microsoft.MinecraftUWP_8wekyb3d8bbwe");
      if (!repair_bedrock_gdk_install(core, found_dir, id, metadata, preparation_error, family_name)) {
        return failure(kBedrockNotInstalled, "BEDROCK_NOT_INSTALLED",
                       preparation_error.empty() ? "基岩版文件不完整，请重新下载安装" : preparation_error);
      }
      direct_game_dir = bedrock_direct_game_dir(found_dir, &direct_executable);
    }
  }
  if (!direct_game_dir.empty()) {
    
    
    
    apply_windows_gpu_preference(path_utf8(direct_executable), config.useHighPerformanceGpu);
    std::vector<std::string> launch_args;
    if (!launch_uri.empty()) {
      launch_args.push_back(launch_uri);
    }
    pid = spawn_detached(path_utf8(direct_executable), launch_args, path_utf8(direct_game_dir), message);
  } else {
    if (!metadata_valid) {
      return failure(kBedrockNotInstalled, "BEDROCK_NOT_INSTALLED", "未安装基岩版");
    }
    const fs::path extracted_executable = found_dir / "game" / "Minecraft.Windows.exe";
    std::string package_name = metadata.value("package", "");
    std::string family_name_raw = metadata.value("packageFamilyName", "");
    std::string family_name = family_name_raw.empty() ? "Microsoft.MinecraftUWP_8wekyb3d8bbwe" : family_name_raw;
    std::string application_id = metadata.value("applicationId", "App");
    const bool store_install =
        metadata.value("storeInstall", false) || text_ends_with_case_insensitive(package_name, ".msixvc");
    const std::vector<DWORD> pids_before = find_bedrock_process_ids();
    if (!metadata.value("directInstall", false) && !store_install) {
      return failure(kBedrockNotInstalled, "BEDROCK_NOT_INSTALLED", "未安装基岩版");
    }
    if (store_install) {
      const fs::path extracted_exe = found_dir / "game" / "Minecraft.Windows.exe";
      const fs::path extracted_config = found_dir / "game" / "MicrosoftGame.Config";
      const bool extracted = fs::is_regular_file(extracted_exe, ec) && fs::is_regular_file(extracted_config, ec);
      if (extracted) {
        apply_windows_gpu_preference(path_utf8(extracted_exe), config.useHighPerformanceGpu);
        std::vector<std::string> launch_args;
        if (!launch_uri.empty()) {
          launch_args.push_back(launch_uri);
        }
        pid = spawn_detached(path_utf8(extracted_exe), launch_args, path_utf8(found_dir / "game"), message);
      } else {
        
        if (package_name.empty() || !fs::is_regular_file(found_dir / package_name, ec)) {
          return failure(kBedrockNotInstalled, "BEDROCK_NOT_INSTALLED", "基岩版文件不完整，请重新下载安装");
        }
        std::string preparation_error;
        if (!repair_bedrock_gdk_install(core, found_dir, id, metadata, preparation_error, family_name)) {
          return failure(kBedrockNotInstalled, "BEDROCK_NOT_INSTALLED",
                         preparation_error.empty() ? "该版本尚未完成解包注册，请重新下载安装或重试" : preparation_error);
        }
        if (!bedrock_direct_game_dir(found_dir, &direct_executable).empty()) {
          apply_windows_gpu_preference(path_utf8(direct_executable), config.useHighPerformanceGpu);
          std::vector<std::string> launch_args;
          if (!launch_uri.empty()) {
            launch_args.push_back(launch_uri);
          }
          pid = spawn_detached(path_utf8(direct_executable), launch_args, path_utf8(direct_executable.parent_path()), message);
        } else {
          application_id = metadata.value("applicationId", application_id);
          std::string activation_error;
          if (!launch_bedrock_packaged_target(family_name + "!" + application_id,
                                              "shell:AppsFolder\\" + family_name + "!" + application_id,
                                              found_dir, pids_before, pid, activation_error)) {
            return failure(kLaunchFailed, "BEDROCK_ACTIVATION_FAILED",
                           activation_error.empty() ? "无法启动基岩版：应用注册未生效，请重试或重新下载安装"
                                                    : ("无法启动基岩版：" + activation_error));
          }
        }
      }
    } else {
      const fs::path package_path = found_dir / package_name;
      if (package_name.empty() || !fs::is_regular_file(package_path, ec)) {
        return failure(kBedrockNotInstalled, "BEDROCK_NOT_INSTALLED", "基岩版文件不完整，请重新下载安装");
      }
      const std::string expected_version = metadata.value("gdkVersion", "");
      const std::string current_version = registered_bedrock_appx_version(family_name_raw, false);
      if (!bedrock_registered_version_matches(current_version, expected_version)) {
        std::string install_error;
        if (!install_bedrock_appx_package(package_path, family_name, install_error, expected_version)) {
          return failure(kBedrockNotInstalled, "BEDROCK_INSTALL_FAILED",
                         install_error.empty() ? "基岩版安装失败，请重试" : ("基岩版安装失败：" + install_error));
        }
      }
      const std::string installed_version = registered_bedrock_appx_version(family_name_raw, true);
      if (!bedrock_registered_version_matches(installed_version, expected_version)) {
        return failure(kBedrockNotInstalled, "BEDROCK_INSTALL_FAILED", "基岩版安装后版本不匹配，请重试");
      }
      std::string activation_error;
      if (!launch_bedrock_packaged_target(family_name + "!" + application_id,
                                          "shell:AppsFolder\\" + family_name + "!" + application_id, found_dir, pids_before,
                                          pid, activation_error)) {
        const bool preview_family = family_name.find("MinecraftWindowsBeta") != std::string::npos;
        return failure(kLaunchFailed, "BEDROCK_ACTIVATION_FAILED",
                       preview_family
                           ? "无法激活预览版：此版本需要 Microsoft Store 的 Minecraft Preview 许可，请先在 Microsoft Store 获取 Minecraft Preview，之后即可从启动器直接启动"
                           : "无法启动基岩版：系统未授予此版本的 Microsoft Store 许可，或应用激活被系统策略阻止");
      }
    }
  }
#else
  BedrockRuntimeInspection compatibility = inspect_bedrock_runtime(core);
  if (!compatibility.plan.compatible()) {
    return failure(kCompatibilityUnsupported, "COMPATIBILITY_UNSUPPORTED", bedrock_blocked_message(compatibility));
  }
  if (!compatibility.plan.native) {
    nlohmann::json update_payload;
    AclResult update_error{};
    if (!auto_update_bedrock_runtime_impl(core, false, update_payload, update_error)) {
      return update_error;
    }
    compatibility = inspect_bedrock_runtime(core);
  }
  compatibility_mode = compatibility.plan.mode;
  requires_compatibility_layer = !compatibility.plan.native;
  compatibility_layer = compatibility.plan.runtime.displayName;
  if (compatibility.plan.native) {
    const fs::path executable = found_dir / "Minecraft.Windows.exe";
    if (fs::exists(executable, ec)) {
      pid = spawn_detached(path_utf8(executable), {}, path_utf8(found_dir), message);
    } else {
      return failure(kBedrockNotInstalled, "BEDROCK_NOT_INSTALLED", "未安装基岩版");
    }
  } else {
    if (!compatibility.ready) {
      return failure(kCompatibilityLayerRequired, "COMPATIBILITY_LAYER_REQUIRED",
                     "需要先安装兼容层：" + compatibility.plan.runtime.displayName);
    }
    if (!compatibility.prepared) {
      std::string manager_error;
      const long long manager_pid = open_compatibility_manager(compatibility, manager_error);
      return failure(kCompatibilitySetupRequired, "COMPATIBILITY_SETUP_REQUIRED",
                     manager_pid >= 0
                         ? "首次使用兼容层需要先完成设置：已打开兼容层窗口，请登录微软账号并下载游戏，完成后返回启动器再次启动"
                         : "首次使用兼容层需要先完成设置：请打开兼容层，登录微软账号并下载游戏，完成后返回启动器再次启动");
    }
    pid = spawn_detached(path_utf8(compatibility.wrapper_path), compatibility.plan.launchArgs, path_utf8(found_dir), message);
  }
#endif
  if (pid < 0) {
    return failure(kLaunchFailed, "LAUNCH_FAILED", message);
  }
#ifdef _WIN32
  schedule_bedrock_process_optimization(pid, config.processPriority, config.useHighPerformanceGpu);
  enter_launcher_background_while_bedrock_runs();
#else
  optimize_windows_game_process(pid, config.processPriority, config.useHighPerformanceGpu);
  trim_current_process_working_set();
#endif
  emit_event(core, "launch.started", {{"edition", "bedrock"}, {"version", id}, {"pid", pid},
                                      {"compatibilityMode", compatibility_mode}});
  nlohmann::json launched = {
      {"edition", "bedrock"},
      {"version", id},
      {"pid", pid},
      {"compatibilityMode", compatibility_mode},
      {"requiresCompatibilityLayer", requires_compatibility_layer},
  };
  if (requires_compatibility_layer) {
    launched["compatibilityLayer"] = compatibility_layer;
#ifndef _WIN32
    launched["wrapperPath"] = path_utf8(compatibility.wrapper_path);
#endif
  }
  return success(launched);
}

#ifdef _WIN32
struct WindowSearchState {
  DWORD pid = 0;
  bool visible = false;
  std::wstring title;
};

BOOL CALLBACK find_launch_window_proc(HWND window, LPARAM param) {
  auto* state = reinterpret_cast<WindowSearchState*>(param);
  if (state == nullptr || !IsWindowVisible(window)) {
    return TRUE;
  }
  DWORD window_pid = 0;
  GetWindowThreadProcessId(window, &window_pid);
  if (window_pid != state->pid) {
    return TRUE;
  }
  wchar_t class_name[128];
  const int class_length = GetClassNameW(window, class_name, 128);
  const std::wstring window_class = class_length > 0 ? std::wstring(class_name, static_cast<std::size_t>(class_length)) : std::wstring();
  const bool glfw_window = window_class.find(L"GLFW") != std::wstring::npos;
  const int length = GetWindowTextLengthW(window);
  if (length <= 0 && !glfw_window) {
    return TRUE;
  }
  std::wstring title;
  if (length > 0) {
    title.assign(static_cast<std::size_t>(length) + 1, L'\0');
    const int copied = GetWindowTextW(window, title.data(), length + 1);
    if (copied > 0) {
      title.resize(static_cast<std::size_t>(copied));
    } else {
      title.clear();
    }
  }
  state->visible = true;
  state->title = title;
  return FALSE;
}

BOOL CALLBACK find_uwp_minecraft_window_proc(HWND window, LPARAM param) {
  auto* state = reinterpret_cast<WindowSearchState*>(param);
  if (state == nullptr || !IsWindowVisible(window)) {
    return TRUE;
  }
  wchar_t class_name[128];
  const int class_length = GetClassNameW(window, class_name, 128);
  if (class_length <= 0 || _wcsicmp(class_name, L"ApplicationFrameWindow") != 0) {
    return TRUE;
  }
  const int length = GetWindowTextLengthW(window);
  if (length <= 0) {
    return TRUE;
  }
  std::wstring title(static_cast<std::size_t>(length) + 1, L'\0');
  const int copied = GetWindowTextW(window, title.data(), length + 1);
  if (copied <= 0) {
    return TRUE;
  }
  title.resize(static_cast<std::size_t>(copied));
  std::wstring lowered = title;
  for (auto& ch : lowered) {
    ch = static_cast<wchar_t>(towlower(ch));
  }
  if (lowered.find(L"minecraft") == std::wstring::npos) {
    return TRUE;
  }
  state->visible = true;
  state->title = title;
  return FALSE;
}

bool win_process_alive(DWORD pid) {
  if (pid == 0) {
    return false;
  }
  HANDLE handle = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
  if (handle == nullptr) {
    return false;
  }
  DWORD exit_code = 0;
  const bool ok = GetExitCodeProcess(handle, &exit_code) != FALSE;
  CloseHandle(handle);
  return ok && exit_code == STILL_ACTIVE;
}

std::vector<DWORD> find_bedrock_process_ids() {
  std::vector<DWORD> ids;
  HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
  if (snapshot == INVALID_HANDLE_VALUE) {
    return ids;
  }
  PROCESSENTRY32W entry{};
  entry.dwSize = sizeof(entry);
  if (Process32FirstW(snapshot, &entry)) {
    do {
      if (_wcsicmp(entry.szExeFile, L"Minecraft.Windows.exe") == 0) {
        ids.push_back(entry.th32ProcessID);
      }
    } while (Process32NextW(snapshot, &entry));
  }
  CloseHandle(snapshot);
  return ids;
}
#endif

AclResult acl_launch_cancel(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error) || !reject_unknown_keys(request, {"pid"}, error)) {
    return error;
  }
  long long pid = -1;
  if (request.contains("pid")) {
    if (!request["pid"].is_number_integer()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "pid must be an integer");
    }
    pid = request["pid"].get<long long>();
  }
  if (pid <= 0) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "pid is invalid");
  }
  const bool stopped = stop_process_tree(pid);
  if (stopped) {
    emit_event(core, "launch.cancelled", {{"pid", pid}});
  }
  return success({{"cancelled", stopped}, {"pid", pid}});
}

#ifndef _WIN32
long long find_compat_game_process() {
#if defined(__linux__)
  DIR* directory = opendir("/proc");
  if (directory == nullptr) {
    return -1;
  }
  const pid_t self = getpid();
  long long found = -1;
  while (dirent* entry = readdir(directory)) {
    char* end = nullptr;
    const long value = std::strtol(entry->d_name, &end, 10);
    if (end == entry->d_name || *end != '\0' || value <= 0 || value == self) {
      continue;
    }
    std::ifstream input("/proc/" + std::to_string(value) + "/cmdline", std::ios::binary);
    if (!input.is_open()) {
      continue;
    }
    std::string command((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
    if (command.find("Minecraft.Windows.exe") != std::string::npos ||
        command.find("minecraft.windows.exe") != std::string::npos) {
      found = value;
      break;
    }
  }
  closedir(directory);
  return found;
#elif defined(__APPLE__)
  
  
  
  FILE* pipe = popen("ps -axww -o pid=,command= 2>/dev/null", "r");
  if (pipe == nullptr) {
    return -1;
  }
  char line[4096];
  long long found = -1;
  while (fgets(line, sizeof(line), pipe) != nullptr) {
    char* end = nullptr;
    const long value = std::strtol(line, &end, 10);
    if (end == line || value <= 0) {
      continue;
    }
    const std::string command = to_lower_ascii(std::string(end));
    if (command.find("minecraft.windows.exe") != std::string::npos) {
      found = value;
      break;
    }
  }
  pclose(pipe);
  return found;
#else
  return -1;
#endif
}
#endif

AclResult acl_launch_window_status(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error) || !reject_unknown_keys(request, {"pid", "edition"}, error)) {
    return error;
  }
  long long pid = -1;
  if (request.contains("pid")) {
    if (!request["pid"].is_number_integer()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "pid must be an integer");
    }
    pid = request["pid"].get<long long>();
  }
  std::string edition = "java";
  if (request.contains("edition")) {
    if (!request["edition"].is_string()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "edition must be a string");
    }
    edition = lowercase_ascii(request["edition"].get<std::string>());
  }
  if (edition != "java" && edition != "bedrock") {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "edition must be java or bedrock");
  }
#ifdef _WIN32
  std::vector<DWORD> pids;
  if (edition == "bedrock") {
    pids = find_bedrock_process_ids();
  } else if (pid > 0) {
    pids.push_back(static_cast<DWORD>(pid));
  }
  DWORD resolved_pid = 0;
  bool running = false;
  bool visible = false;
  std::string title;
  if (edition == "bedrock" && !pids.empty()) {
    running = true;
    resolved_pid = pids.front();
  }
  for (const DWORD candidate : pids) {
    if (edition != "bedrock" && !win_process_alive(candidate)) {
      continue;
    }
    if (!running) {
      running = true;
      resolved_pid = candidate;
    }
    WindowSearchState state;
    state.pid = candidate;
    EnumWindows(find_launch_window_proc, reinterpret_cast<LPARAM>(&state));
    if (state.visible) {
      resolved_pid = candidate;
      visible = true;
      const int utf8_size = WideCharToMultiByte(CP_UTF8, 0, state.title.data(), static_cast<int>(state.title.size()),
                                                nullptr, 0, nullptr, nullptr);
      if (utf8_size > 0) {
        title.assign(static_cast<std::size_t>(utf8_size), '\0');
        WideCharToMultiByte(CP_UTF8, 0, state.title.data(), static_cast<int>(state.title.size()), title.data(),
                            utf8_size, nullptr, nullptr);
      }
      running = true;
      break;
    }
  }
  if (!visible && running && edition == "bedrock") {
    WindowSearchState uwp_state;
    uwp_state.pid = 0;
    EnumWindows(find_uwp_minecraft_window_proc, reinterpret_cast<LPARAM>(&uwp_state));
    if (uwp_state.visible) {
      visible = true;
      const int utf8_size = WideCharToMultiByte(CP_UTF8, 0, uwp_state.title.data(), static_cast<int>(uwp_state.title.size()),
                                                nullptr, 0, nullptr, nullptr);
      if (utf8_size > 0) {
        title.assign(static_cast<std::size_t>(utf8_size), '\0');
        WideCharToMultiByte(CP_UTF8, 0, uwp_state.title.data(), static_cast<int>(uwp_state.title.size()), title.data(),
                            utf8_size, nullptr, nullptr);
      }
    }
  }
  return success({
      {"pid", resolved_pid > 0 ? static_cast<long long>(resolved_pid) : pid},
      {"edition", edition},
      {"running", running},
      {"visible", visible},
      {"exited", !running},
      {"title", title},
  });
#else
  if (edition == "bedrock") {
    const bool wrapper_alive = pid > 0 && kill(static_cast<pid_t>(pid), 0) == 0;
    const long long game_pid = find_compat_game_process();
    const bool game_alive = game_pid > 0;
    const bool running = wrapper_alive || game_alive;
    return success({
        {"pid", pid},
        {"edition", edition},
        {"running", running},
        {"visible", game_alive},
        {"exited", !running},
        {"title", game_alive ? "Minecraft" : ""},
        {"gamePid", game_pid},
    });
  }
  bool running = false;
  if (pid > 0) {
    running = kill(static_cast<pid_t>(pid), 0) == 0;
  }
  return success({
      {"pid", pid},
      {"edition", edition},
      {"running", running},
      {"visible", running},
      {"exited", !running},
      {"title", ""},
  });
#endif
}

AclResult acl_multiplayer_overview(AclCore* core, const char* request_json) {
  (void)core;
  (void)request_json;
  return failure(kNotImplemented, "NOT_OPEN_SOURCE", "联机服务未开源");
}

AclResult acl_multiplayer_room_save(AclCore* core, const char* request_json) {
  (void)core;
  (void)request_json;
  return failure(kNotImplemented, "NOT_OPEN_SOURCE", "联机服务未开源");
}

AclResult acl_multiplayer_room_remove(AclCore* core, const char* request_json) {
  (void)core;
  (void)request_json;
  return failure(kNotImplemented, "NOT_OPEN_SOURCE", "联机服务未开源");
}

AclResult acl_multiplayer_friend_save(AclCore* core, const char* request_json) {
  (void)core;
  (void)request_json;
  return failure(kNotImplemented, "NOT_OPEN_SOURCE", "联机服务未开源");
}

AclResult acl_multiplayer_friend_remove(AclCore* core, const char* request_json) {
  (void)core;
  (void)request_json;
  return failure(kNotImplemented, "NOT_OPEN_SOURCE", "联机服务未开源");
}

AclResult acl_lobby_overview(AclCore* core, const char* request_json) {
  (void)core;
  (void)request_json;
  return failure(kNotImplemented, "NOT_OPEN_SOURCE", "联机服务未开源");
}

AclResult acl_lobby_refresh(AclCore* core, const char* request_json) {
  (void)core;
  (void)request_json;
  return failure(kNotImplemented, "NOT_OPEN_SOURCE", "联机服务未开源");
}

AclResult acl_lobby_room_publish(AclCore* core, const char* request_json) {
  (void)core;
  (void)request_json;
  return failure(kNotImplemented, "NOT_OPEN_SOURCE", "联机服务未开源");
}

AclResult acl_lobby_room_remove(AclCore* core, const char* request_json) {
  (void)core;
  (void)request_json;
  return failure(kNotImplemented, "NOT_OPEN_SOURCE", "联机服务未开源");
}

AclResult acl_lobby_server_publish(AclCore* core, const char* request_json) {
  (void)core;
  (void)request_json;
  return failure(kNotImplemented, "NOT_OPEN_SOURCE", "联机服务未开源");
}

AclResult acl_lobby_server_remove(AclCore* core, const char* request_json) {
  (void)core;
  (void)request_json;
  return failure(kNotImplemented, "NOT_OPEN_SOURCE", "联机服务未开源");
}

AclResult acl_multiplayer_scan_lan(AclCore* core, const char* request_json) {
  (void)core;
  (void)request_json;
  return failure(kNotImplemented, "NOT_OPEN_SOURCE", "联机服务未开源");
}

AclResult acl_multiplayer_probe_stun(AclCore* core, const char* request_json) {
  (void)core;
  (void)request_json;
  return failure(kNotImplemented, "NOT_OPEN_SOURCE", "联机服务未开源");
}

AclResult acl_terracotta_status(AclCore* core, const char* request_json) {
  (void)core;
  (void)request_json;
  return failure(kNotImplemented, "NOT_OPEN_SOURCE", "联机服务未开源");
}

AclResult acl_terracotta_install(AclCore* core, const char* request_json) {
  (void)core;
  (void)request_json;
  return failure(kNotImplemented, "NOT_OPEN_SOURCE", "联机服务未开源");
}

AclResult acl_terracotta_cancel(AclCore* core, const char* request_json) {
  (void)core;
  (void)request_json;
  return failure(kNotImplemented, "NOT_OPEN_SOURCE", "联机服务未开源");
}

AclResult acl_terracotta_start(AclCore* core, const char* request_json) {
  (void)core;
  (void)request_json;
  return failure(kNotImplemented, "NOT_OPEN_SOURCE", "联机服务未开源");
}

AclResult acl_terracotta_join(AclCore* core, const char* request_json) {
  (void)core;
  (void)request_json;
  return failure(kNotImplemented, "NOT_OPEN_SOURCE", "联机服务未开源");
}

AclResult acl_terracotta_reset(AclCore* core, const char* request_json) {
  (void)core;
  (void)request_json;
  return failure(kNotImplemented, "NOT_OPEN_SOURCE", "联机服务未开源");
}

AclResult acl_terracotta_stop(AclCore* core, const char* request_json) {
  (void)core;
  (void)request_json;
  return failure(kNotImplemented, "NOT_OPEN_SOURCE", "联机服务未开源");
}

AclResult acl_server_cores(AclCore* core, const char* request_json) {
  (void)core;
  (void)request_json;
  return failure(kNotImplemented, "NOT_OPEN_SOURCE", "联机服务未开源");
}

AclResult acl_server_versions(AclCore* core, const char* request_json) {
  (void)core;
  (void)request_json;
  return failure(kNotImplemented, "NOT_OPEN_SOURCE", "联机服务未开源");
}

AclResult acl_server_inspect(AclCore* core, const char* request_json) {
  (void)core;
  (void)request_json;
  return failure(kNotImplemented, "NOT_OPEN_SOURCE", "联机服务未开源");
}

AclResult acl_server_install(AclCore* core, const char* request_json) {
  (void)core;
  (void)request_json;
  return failure(kNotImplemented, "NOT_OPEN_SOURCE", "联机服务未开源");
}

AclResult acl_server_list(AclCore* core, const char* request_json) {
  (void)core;
  (void)request_json;
  return failure(kNotImplemented, "NOT_OPEN_SOURCE", "联机服务未开源");
}

AclResult acl_server_prepare(AclCore* core, const char* request_json) {
  (void)core;
  (void)request_json;
  return failure(kNotImplemented, "NOT_OPEN_SOURCE", "联机服务未开源");
}

AclResult acl_server_configure(AclCore* core, const char* request_json) {
  (void)core;
  (void)request_json;
  return failure(kNotImplemented, "NOT_OPEN_SOURCE", "联机服务未开源");
}

AclResult acl_server_status(AclCore* core, const char* request_json) {
  (void)core;
  (void)request_json;
  return failure(kNotImplemented, "NOT_OPEN_SOURCE", "联机服务未开源");
}

AclResult acl_server_start(AclCore* core, const char* request_json) {
  (void)core;
  (void)request_json;
  return failure(kNotImplemented, "NOT_OPEN_SOURCE", "联机服务未开源");
}

AclResult acl_server_stop(AclCore* core, const char* request_json) {
  (void)core;
  (void)request_json;
  return failure(kNotImplemented, "NOT_OPEN_SOURCE", "联机服务未开源");
}

AclResult acl_server_backup(AclCore* core, const char* request_json) {
  (void)core;
  (void)request_json;
  return failure(kNotImplemented, "NOT_OPEN_SOURCE", "联机服务未开源");
}

AclResult acl_java_verify(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error)) {
    return error;
  }
  if (!reject_unknown_keys(request, {"id"}, error)) {
    return error;
  }
  if (!request.contains("id") || !request["id"].is_string()) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "id must be a string");
  }
  const std::string id = request["id"].get<std::string>();
  if (!safe_relative_path(id) || id.find('/') != std::string::npos || id.find('\\') != std::string::npos) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "id is invalid");
  }
  bool healthy = false;
  std::string error_message;
  const nlohmann::json issues = verify_java_installation(core, id, healthy, error_message);
  if (!error_message.empty()) {
    return failure(kVersionMetadataInvalid, "VERSION_METADATA_INVALID", error_message);
  }
  int missing = 0;
  int corrupt = 0;
  for (const auto& issue : issues) {
    if (issue.value("kind", "") == "missing") {
      ++missing;
    } else if (issue.value("kind", "") == "corrupt") {
      ++corrupt;
    }
  }
  return success({
      {"id", id},
      {"healthy", healthy},
      {"checked", true},
      {"missing", missing},
      {"corrupt", corrupt},
      {"issues", issues},
  });
}

AclResult acl_version_repair(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error)) {
    return error;
  }
  if (!reject_unknown_keys(request, {"id"}, error)) {
    return error;
  }
  if (!request.contains("id") || !request["id"].is_string()) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "id must be a string");
  }
  const std::string id = request["id"].get<std::string>();
  if (!safe_relative_path(id) || id.find('/') != std::string::npos || id.find('\\') != std::string::npos) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "id is invalid");
  }
  const fs::path version_dir = java_dir(core) / "versions" / id;
  const fs::path metadata_path = version_dir / (id + ".json");
  std::error_code ec;
  bool metadata_usable = false;
  nlohmann::json metadata;
  if (fs::exists(metadata_path, ec)) {
    std::ifstream metadata_input(metadata_path, std::ios::binary);
    metadata = nlohmann::json::parse(metadata_input, nullptr, false);
    metadata_usable = metadata.is_object() && metadata.contains("mainClass") && metadata["mainClass"].is_string() &&
                      !metadata["mainClass"].get<std::string>().empty();
  }
  bool healthy_before = false;
  std::string verify_error;
  nlohmann::json issues_before = nlohmann::json::array();
  if (metadata_usable) {
    issues_before = verify_java_installation(core, id, healthy_before, verify_error);
  }
  if (metadata_usable && healthy_before) {
    nlohmann::json summary = {
        {"id", id},
        {"version", id},
        {"edition", "java"},
        {"verified", true},
        {"method", "already-healthy"},
    };
    return success({
        {"id", id},
        {"repaired", false},
        {"healthy", true},
        {"checked", 0},
        {"repairedFiles", 0},
        {"issues", nlohmann::json::array()},
        {"summary", summary},
    });
  }
  nlohmann::json summary;
  int repaired_files = 0;
  std::string repair_error;
  if (metadata_usable) {
    if (!repair_java_files_from_metadata(core, id, metadata, repaired_files, repair_error)) {
      return failure(kDownloadFailed, "DOWNLOAD_FAILED", repair_error.empty() ? "修复版本文件失败" : repair_error);
    }
    summary = {
        {"id", id},
        {"version", id},
        {"edition", "java"},
        {"verified", true},
        {"method", "local-metadata"},
        {"repairedFiles", repaired_files},
    };
  } else {
    int32_t error_code = kInternalError;
    std::string error_key = "INTERNAL_ERROR";
    std::string error_message;
    if (!install_java_version(core, id, summary, error_code, error_key, error_message)) {
      return failure(error_code, error_key, error_message);
    }
    repaired_files = 1;
    summary["method"] = "official-catalog";
  }
  bool healthy_after = false;
  std::string after_error;
  const nlohmann::json issues_after = verify_java_installation(core, id, healthy_after, after_error);
  return success({
      {"id", id},
      {"repaired", healthy_after},
      {"healthy", healthy_after},
      {"checked", static_cast<int>(issues_before.size())},
      {"repairedFiles", repaired_files},
      {"issues", issues_after},
      {"summary", summary},
  });
}

AclResult acl_java_diagnose(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error)) {
    return error;
  }
  if (!reject_unknown_keys(request, {"id", "exitCode"}, error)) {
    return error;
  }
  AppConfig config;
  if (!load_config(core, config, error)) {
    return error;
  }
  std::string version_id = config.selectedJavaVersion;
  if (request.contains("id")) {
    if (!request["id"].is_string()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "id must be a string");
    }
    version_id = request["id"].get<std::string>();
  }
  int crash_exit_code = 0;
  if (request.contains("exitCode")) {
    if (!request["exitCode"].is_number_integer()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "exitCode must be an integer");
    }
    crash_exit_code = request["exitCode"].get<int>();
  }
  if (version_id.empty()) {
    return failure(kVersionNotSelected, "VERSION_NOT_SELECTED", "请先选择 Java 版本");
  }
  if (!safe_relative_path(version_id) || version_id.find('/') != std::string::npos ||
      version_id.find('\\') != std::string::npos) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "id is invalid");
  }
  return success(build_java_diagnosis(core, config, version_id, crash_exit_code));
}

AclResult acl_java_repair(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error)) {
    return error;
  }
  if (!reject_unknown_keys(request, {"id", "exitCode"}, error)) {
    return error;
  }
  AppConfig config;
  if (!load_config(core, config, error)) {
    return error;
  }
  std::string version_id = config.selectedJavaVersion;
  if (request.contains("id")) {
    if (!request["id"].is_string()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "id must be a string");
    }
    version_id = request["id"].get<std::string>();
  }
  int crash_exit_code = 0;
  if (request.contains("exitCode")) {
    if (!request["exitCode"].is_number_integer()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "exitCode must be an integer");
    }
    crash_exit_code = request["exitCode"].get<int>();
  }
  if (version_id.empty()) {
    return failure(kVersionNotSelected, "VERSION_NOT_SELECTED", "请先选择 Java 版本");
  }
  if (!safe_relative_path(version_id) || version_id.find('/') != std::string::npos ||
      version_id.find('\\') != std::string::npos) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "id is invalid");
  }
  const nlohmann::json before = build_java_diagnosis(core, config, version_id, crash_exit_code);
  nlohmann::json actions = nlohmann::json::array();
  nlohmann::json failed_actions = nlohmann::json::array();
  bool need_file_repair = false;
  bool need_java_runtime = false;
  bool need_auto_memory = false;
  bool need_strip_memory_args = false;
  bool need_mod_repair = false;
  for (const auto& issue : before["issues"]) {
    const std::string action = issue.value("action", "");
    if (action == "repair_files") {
      need_file_repair = true;
    } else if (action == "install_java" || action == "clear_java_path") {
      need_java_runtime = true;
    } else if (action == "auto_memory") {
      need_auto_memory = true;
    } else if (action == "strip_memory_args") {
      need_strip_memory_args = true;
    } else if (action == "repair_mods") {
      need_mod_repair = true;
    }
  }
  std::error_code ec;
  const fs::path version_dir = java_dir(core) / "versions" / version_id;
  const fs::path metadata_path = version_dir / (version_id + ".json");
  auto read_metadata = [&]() {
    nlohmann::json metadata;
    if (!fs::exists(metadata_path, ec)) {
      return metadata;
    }
    std::ifstream metadata_input(metadata_path, std::ios::binary);
    metadata = nlohmann::json::parse(metadata_input, nullptr, false);
    if (metadata.is_discarded() || !metadata.is_object() || !metadata.contains("mainClass") ||
        !metadata["mainClass"].is_string() || metadata["mainClass"].get<std::string>().empty()) {
      return nlohmann::json();
    }
    return metadata;
  };
  nlohmann::json metadata = read_metadata();
  bool config_changed = false;
  if (need_file_repair) {
    if (!metadata.is_object()) {
      nlohmann::json summary;
      int32_t error_code = kInternalError;
      std::string error_key = "INTERNAL_ERROR";
      std::string error_message;
      if (install_java_version(core, version_id, summary, error_code, error_key, error_message)) {
        actions.push_back("已重新下载游戏文件");
        metadata = read_metadata();
      } else {
        failed_actions.push_back("版本文件修复失败：" + error_message);
      }
    } else {
      int repaired_files = 0;
      std::string repair_error;
      if (repair_java_files_from_metadata(core, version_id, metadata, repaired_files, repair_error)) {
        if (repaired_files > 0) {
          actions.push_back("已修复 " + std::to_string(repaired_files) + " 个游戏文件");
        }
      } else {
        failed_actions.push_back("版本文件修复失败：" + (repair_error.empty() ? "未知错误" : repair_error));
      }
    }
  }
  if (metadata.is_object() && (need_file_repair || need_java_runtime || !config.javaPath.empty())) {
    int32_t java_error_code = kOk;
    std::string java_error_key;
    std::string java_error_message;
    const ResolvedJavaRuntime runtime = resolve_java_runtime_for_version(
        core, config, metadata, version_id, need_file_repair || need_java_runtime,
        java_error_code, java_error_key, java_error_message);
    if (!runtime.ok) {
      if (need_file_repair || need_java_runtime) {
        failed_actions.push_back("Java 运行时安装失败：" + (java_error_message.empty() ? "未知错误" : java_error_message));
      }
    } else {
      if (runtime.downloaded) {
        actions.push_back("已安装 Java " + std::to_string(runtime.major));
      }
      if (!config.javaPath.empty() && runtime.source != "configured") {
        config.javaPath.clear();
        config_changed = true;
        actions.push_back("已清除自定义 Java 路径");
      }
    }
  }
  if (need_mod_repair) {
    AclResult mods_result = acl_mods_scan(core, "{}");
    if (mods_result.code == kOk && mods_result.json != nullptr) {
      const nlohmann::json mods_envelope = nlohmann::json::parse(mods_result.json, nullptr, false);
      std::free(mods_result.json);
      if (!mods_envelope.is_discarded() && mods_envelope.value("ok", false) && mods_envelope.contains("data") &&
          mods_envelope["data"].is_object()) {
        const auto& mods_data = mods_envelope["data"];
        const std::string mods_dir_text = mods_data.value("directory", "");
        const fs::path mods_dir = mods_dir_text.empty() ? (current_version_game_dir(core, config) / "mods")
                                                        : path_from_utf8(mods_dir_text);
        std::vector<std::string> disable_names;
        std::set<std::string> seen_disable;
        auto queue_disable = [&](const std::string& name) {
          if (name.empty() || name.find('/') != std::string::npos || name.find('\\') != std::string::npos ||
              name.find("..") != std::string::npos) {
            return;
          }
          const std::string lower = to_lower_ascii(name);
          if (lower.size() >= 13 && lower.compare(lower.size() - 13, 13, ".jar.disabled") == 0) {
            return;
          }
          if (seen_disable.insert(name).second) {
            disable_names.push_back(name);
          }
        };
        if (mods_data.contains("conflicts") && mods_data["conflicts"].is_array()) {
          for (const auto& conflict : mods_data["conflicts"]) {
            if (!conflict.is_object() || !conflict.contains("files") || !conflict["files"].is_array()) {
              continue;
            }
            const std::string type = conflict.value("type", "");
            std::vector<std::string> names;
            for (const auto& item : conflict["files"]) {
              if (item.is_string()) {
                names.push_back(item.get<std::string>());
              }
            }
            if (names.size() < 2) {
              continue;
            }
            if (type == "renderer") {
              bool disabled_optifine = false;
              for (const auto& name : names) {
                if (to_lower_ascii(name).find("optifine") != std::string::npos) {
                  queue_disable(name);
                  disabled_optifine = true;
                }
              }
              if (!disabled_optifine) {
                for (std::size_t index = 1; index < names.size(); ++index) {
                  queue_disable(names[index]);
                }
              }
            } else {
              for (std::size_t index = 1; index < names.size(); ++index) {
                queue_disable(names[index]);
              }
            }
          }
        }
        for (const auto& issue : before["issues"]) {
          if (!issue.is_object() || issue.value("action", "") != "repair_mods") continue;
          if (!issue.contains("mods") || !issue["mods"].is_array()) continue;
          for (const auto& item : issue["mods"]) {
            if (item.is_string()) queue_disable(item.get<std::string>());
          }
        }
        if (!disable_names.empty()) {
          std::vector<std::string> disabled_ok;
          for (const auto& name : disable_names) {
            std::error_code rename_ec;
            const fs::path source = mods_dir / path_from_utf8(name);
            const fs::path target = mods_dir / path_from_utf8(name + ".disabled");
            if (!fs::exists(source, rename_ec)) {
              continue;
            }
            fs::rename(source, target, rename_ec);
            if (!rename_ec) {
              disabled_ok.push_back(name);
            } else {
              failed_actions.push_back("无法停用模组 " + name + "：" + rename_ec.message());
            }
          }
          if (!disabled_ok.empty()) {
            std::string joined;
            for (const auto& name : disabled_ok) {
              if (!joined.empty()) {
                joined += "、";
              }
              joined += name;
            }
            actions.push_back("已停用冲突模组：" + joined);
          }
        }
      } else {
        failed_actions.push_back("模组扫描失败");
      }
    } else {
      if (mods_result.json != nullptr) {
        std::free(mods_result.json);
      }
      failed_actions.push_back("模组扫描失败");
    }
  }
  if (need_auto_memory && !config.memoryAuto) {
    config.memoryAuto = true;
    config_changed = true;
    actions.push_back("已启用自动内存分配");
  }
  if (need_strip_memory_args && jvm_args_override_memory(config.jvmArgs)) {
    const std::string cleaned = strip_memory_jvm_args(config.jvmArgs);
    if (cleaned != config.jvmArgs) {
      config.jvmArgs = cleaned;
      config_changed = true;
      actions.push_back("已移除 JVM 内存参数");
    }
  }
  if (config_changed) {
    std::string save_error;
    if (!save_config(core, config, save_error)) {
      failed_actions.push_back("保存设置失败：" + save_error);
    }
  }
  AppConfig refreshed;
  AclResult reload_error{};
  if (!load_config(core, refreshed, reload_error)) {
    refreshed = config;
  }
  const nlohmann::json after = build_java_diagnosis(core, refreshed, version_id, crash_exit_code);
  return success({
      {"id", version_id},
      {"repaired", !actions.empty()},
      {"healthy", after.value("healthy", false)},
      {"actions", actions},
      {"failedActions", failed_actions},
      {"before", before},
      {"after", after},
      {"issues", after["issues"]},
      {"summary", after["summary"]},
  });
}

AclResult acl_mods_scan(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error)) {
    return error;
  }
  if (!reject_unknown_keys(request, {}, error)) {
    return error;
  }
  AppConfig mods_config;
  if (!load_config(core, mods_config, error)) {
    return error;
  }
  const fs::path mods_dir = current_version_game_dir(core, mods_config) / "mods";
  std::error_code ec;
  nlohmann::json mods = nlohmann::json::array();
  std::map<std::string, std::vector<std::string>> by_key;
  std::vector<std::string> enabled_names;
  if (fs::is_directory(mods_dir, ec)) {
    std::vector<fs::path> files;
    for (const auto& entry : fs::directory_iterator(mods_dir, ec)) {
      if (!entry.is_regular_file(ec)) {
        continue;
      }
      const std::string name = path_utf8(entry.path().filename());
      const std::string lower = to_lower_ascii(name);
      const bool jar_file = lower.size() >= 4 && lower.compare(lower.size() - 4, 4, ".jar") == 0;
      const bool disabled_file = lower.size() >= 13 && lower.compare(lower.size() - 13, 13, ".jar.disabled") == 0;
      if (!jar_file && !disabled_file) {
        continue;
      }
      files.push_back(entry.path());
    }
    std::sort(files.begin(), files.end(), [](const fs::path& left, const fs::path& right) {
      return path_utf8(left.filename()) < path_utf8(right.filename());
    });
    for (const auto& file : files) {
      const std::string name = path_utf8(file.filename());
      const bool enabled = !(name.size() >= 13 && to_lower_ascii(name).compare(name.size() - 13, 13, ".jar.disabled") == 0);
      const std::string key = normalize_mod_stem(name);
      mods.push_back({
          {"file", name},
          {"key", key},
          {"enabled", enabled},
          {"bytes", static_cast<std::uint64_t>(fs::file_size(file, ec))},
      });
      if (enabled) {
        by_key[key].push_back(name);
        enabled_names.push_back(to_lower_ascii(name));
      }
    }
  }
  nlohmann::json conflicts = nlohmann::json::array();
  const auto join_names = [](const auto& names) {
    std::string joined;
    for (const auto& item : names) {
      const std::string name = std::string(item);
      if (!joined.empty()) {
        joined += "、";
      }
      joined += name;
    }
    return joined;
  };
  for (const auto& group : by_key) {
    if (group.second.size() > 1) {
      conflicts.push_back({
          {"type", "duplicate"},
          {"severity", "warning"},
          {"files", group.second},
          {"message", "重复模组：" + join_names(group.second) + "（同名 " + std::to_string(group.second.size()) + " 个）"},
      });
    }
  }
  const auto any_name = [&](std::initializer_list<const char*> needles) {
    for (const auto& name : enabled_names) {
      for (const char* needle : needles) {
        if (name.find(needle) != std::string::npos) {
          return true;
        }
      }
    }
    return false;
  };
  const auto collect_names = [&](std::initializer_list<const char*> needles) {
    nlohmann::json matched = nlohmann::json::array();
    for (const auto& file : mods) {
      if (!file.value("enabled", true)) {
        continue;
      }
      const std::string lower = to_lower_ascii(file.value("file", ""));
      for (const char* needle : needles) {
        if (lower.find(needle) != std::string::npos) {
          matched.push_back(file.value("file", ""));
          break;
        }
      }
    }
    return matched;
  };
  if (any_name({"optifine"}) && any_name({"sodium", "embeddium", "rubidium"})) {
    auto files = collect_names({"optifine", "sodium", "embeddium", "rubidium"});
    conflicts.push_back({
        {"type", "renderer"},
        {"severity", "error"},
        {"files", files},
        {"message", "渲染冲突：" + join_names(files) + " 不能同时启用"},
    });
  }
  if (any_name({"iris"}) && any_name({"optifine"})) {
    auto files = collect_names({"iris", "optifine"});
    conflicts.push_back({
        {"type", "renderer"},
        {"severity", "error"},
        {"files", files},
        {"message", "渲染冲突：" + join_names(files) + " 不兼容"},
    });
  }
  if (any_name({"lithium"}) && any_name({"radium"})) {
    auto files = collect_names({"lithium", "radium"});
    conflicts.push_back({
        {"type", "overlap"},
        {"severity", "warning"},
        {"files", files},
        {"message", "功能重叠：" + join_names(files) + " 同时启用，只保留一个"},
    });
  }
  return success({
      {"directory", path_utf8(mods_dir)},
      {"exists", fs::is_directory(mods_dir, ec)},
      {"mods", mods},
      {"conflicts", conflicts},
      {"healthy", conflicts.empty()},
  });
}

AclResult acl_world_backups(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error)) {
    return error;
  }
  if (!reject_unknown_keys(request, {}, error)) {
    return error;
  }
  AppConfig config;
  if (!load_config(core, config, error)) {
    return error;
  }
  const fs::path saves_dir = current_version_game_dir(core, config) / "saves";
  const fs::path backups_root = world_backup_root(core, config);
  std::error_code ec;
  nlohmann::json worlds = nlohmann::json::array();
  if (fs::is_directory(saves_dir, ec)) {
    std::vector<fs::path> dirs;
    for (const auto& entry : fs::directory_iterator(saves_dir, ec)) {
      if (entry.is_directory(ec) && valid_world_name(path_utf8(entry.path().filename()))) {
        dirs.push_back(entry.path());
      }
    }
    std::sort(dirs.begin(), dirs.end(), [](const fs::path& left, const fs::path& right) {
      return path_utf8(left.filename()) < path_utf8(right.filename());
    });
    for (const auto& dir : dirs) {
      const std::string name = path_utf8(dir.filename());
      worlds.push_back({
          {"name", name},
          {"backups", world_backups_json_for(backups_root / path_from_utf8(name))},
      });
    }
  }
  return success({
      {"directory", path_utf8(saves_dir)},
      {"exists", fs::is_directory(saves_dir, ec)},
      {"worlds", worlds},
      {"backupRetention", config.backupRetention},
  });
}

AclResult acl_world_backup(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error)) {
    return error;
  }
  if (!reject_unknown_keys(request, {"world"}, error)) {
    return error;
  }
  AppConfig config;
  if (!load_config(core, config, error)) {
    return error;
  }
  if (!request.contains("world") || !request["world"].is_string()) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "world must be a string");
  }
  const std::string world = request["world"].get<std::string>();
  if (!valid_world_name(world)) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "world name is invalid");
  }
  const fs::path saves_dir = current_version_game_dir(core, config) / "saves";
  std::error_code ec;
  if (!fs::is_directory(saves_dir / path_from_utf8(world), ec)) {
    return failure(kWorldNotFound, "WORLD_NOT_FOUND", "存档不存在");
  }
  const fs::path backups_dir = world_backup_root(core, config) / path_from_utf8(world);
  nlohmann::json backup = nullptr;
  std::string message;
  if (!create_world_backup_archive(saves_dir, world, backups_dir, backup, message, config.backupRetention)) {
    return failure(kWorldBackupFailed, "WORLD_BACKUP_FAILED", message);
  }
  return success({
      {"world", world},
      {"created", backup.is_object()},
      {"backup", backup},
      {"backups", world_backups_json_for(backups_dir)},
  });
}

AclResult acl_world_restore(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error)) {
    return error;
  }
  if (!reject_unknown_keys(request, {"world", "backup"}, error)) {
    return error;
  }
  if (!request.contains("world") || !request["world"].is_string() || !request.contains("backup") ||
      !request["backup"].is_string()) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "world and backup must be strings");
  }
  const std::string world = request["world"].get<std::string>();
  const std::string backup = request["backup"].get<std::string>();
  if (!valid_world_name(world)) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "world name is invalid");
  }
  if (backup.rfind("backup-", 0) != 0 || backup.find('/') != std::string::npos || backup.find('\\') != std::string::npos ||
      backup.find("..") != std::string::npos) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "backup name is invalid");
  }
  AppConfig config;
  if (!load_config(core, config, error)) {
    return error;
  }
  const fs::path archive_path = world_backup_root(core, config) / path_from_utf8(world) / path_from_utf8(backup);
  const fs::path saves_dir = current_version_game_dir(core, config) / "saves";
  std::error_code ec;
  fs::create_directories(saves_dir, ec);
  std::string message;
  if (!restore_world_backup_archive(saves_dir, world, archive_path, message)) {
    return failure(kWorldRestoreFailed, "WORLD_RESTORE_FAILED", message);
  }
  return success({
      {"world", world},
      {"backup", backup},
      {"restored", true},
  });
}

AclResult acl_friend_account_send_code(AclCore* core, const char* request_json) {
  (void)core;
  (void)request_json;
  return failure(kNotImplemented, "NOT_OPEN_SOURCE", "联机服务未开源");
}

AclResult acl_friend_account_register(AclCore* core, const char* request_json) {
  (void)core;
  (void)request_json;
  return failure(kNotImplemented, "NOT_OPEN_SOURCE", "联机服务未开源");
}

AclResult acl_friend_account_verify_email(AclCore* core, const char* request_json) {
  (void)core;
  (void)request_json;
  return failure(kNotImplemented, "NOT_OPEN_SOURCE", "联机服务未开源");
}

AclResult acl_friend_account_login(AclCore* core, const char* request_json) {
  (void)core;
  (void)request_json;
  return failure(kNotImplemented, "NOT_OPEN_SOURCE", "联机服务未开源");
}

AclResult acl_friend_account_refresh_session(AclCore* core, const char* request_json) {
  (void)core;
  (void)request_json;
  return failure(kNotImplemented, "NOT_OPEN_SOURCE", "联机服务未开源");
}

AclResult acl_friend_account_login_2fa(AclCore* core, const char* request_json) {
  (void)core;
  (void)request_json;
  return failure(kNotImplemented, "NOT_OPEN_SOURCE", "联机服务未开源");
}

AclResult acl_friend_account_login_2fa_resend(AclCore* core, const char* request_json) {
  (void)core;
  (void)request_json;
  return failure(kNotImplemented, "NOT_OPEN_SOURCE", "联机服务未开源");
}

AclResult acl_friend_account_link_microsoft(AclCore* core, const char* request_json) {
  (void)core;
  (void)request_json;
  return failure(kNotImplemented, "NOT_OPEN_SOURCE", "联机服务未开源");
}

AclResult acl_friend_account_unlink_microsoft(AclCore* core, const char* request_json) {
  (void)core;
  (void)request_json;
  return failure(kNotImplemented, "NOT_OPEN_SOURCE", "联机服务未开源");
}

AclResult acl_friend_account_logout(AclCore* core, const char* request_json) {
  (void)core;
  (void)request_json;
  return failure(kNotImplemented, "NOT_OPEN_SOURCE", "联机服务未开源");
}

AclResult acl_friend_account_rename(AclCore* core, const char* request_json) {
  (void)core;
  (void)request_json;
  return failure(kNotImplemented, "NOT_OPEN_SOURCE", "联机服务未开源");
}

AclResult acl_friend_account_set_avatar(AclCore* core, const char* request_json) {
  (void)core;
  (void)request_json;
  return failure(kNotImplemented, "NOT_OPEN_SOURCE", "联机服务未开源");
}

AclResult acl_friend_account_2fa_code(AclCore* core, const char* request_json) {
  (void)core;
  (void)request_json;
  return failure(kNotImplemented, "NOT_OPEN_SOURCE", "联机服务未开源");
}

AclResult acl_friend_account_2fa_enable(AclCore* core, const char* request_json) {
  (void)core;
  (void)request_json;
  return failure(kNotImplemented, "NOT_OPEN_SOURCE", "联机服务未开源");
}

AclResult acl_friend_account_2fa_disable(AclCore* core, const char* request_json) {
  (void)core;
  (void)request_json;
  return failure(kNotImplemented, "NOT_OPEN_SOURCE", "联机服务未开源");
}

AclResult acl_friend_account_sessions(AclCore* core, const char* request_json) {
  (void)core;
  (void)request_json;
  return failure(kNotImplemented, "NOT_OPEN_SOURCE", "联机服务未开源");
}

AclResult acl_friend_account_session_revoke(AclCore* core, const char* request_json) {
  (void)core;
  (void)request_json;
  return failure(kNotImplemented, "NOT_OPEN_SOURCE", "联机服务未开源");
}

AclResult acl_friend_account_password_change(AclCore* core, const char* request_json) {
  (void)core;
  (void)request_json;
  return failure(kNotImplemented, "NOT_OPEN_SOURCE", "联机服务未开源");
}

AclResult acl_friend_account_password_reset(AclCore* core, const char* request_json) {
  (void)core;
  (void)request_json;
  return failure(kNotImplemented, "NOT_OPEN_SOURCE", "联机服务未开源");
}

AclResult acl_friend_overview(AclCore* core, const char* request_json) {
  (void)core;
  (void)request_json;
  return failure(kNotImplemented, "NOT_OPEN_SOURCE", "联机服务未开源");
}

AclResult acl_friend_add(AclCore* core, const char* request_json) {
  (void)core;
  (void)request_json;
  return failure(kNotImplemented, "NOT_OPEN_SOURCE", "联机服务未开源");
}

AclResult acl_friend_request_respond(AclCore* core, const char* request_json) {
  (void)core;
  (void)request_json;
  return failure(kNotImplemented, "NOT_OPEN_SOURCE", "联机服务未开源");
}

AclResult acl_friend_request_cancel(AclCore* core, const char* request_json) {
  (void)core;
  (void)request_json;
  return failure(kNotImplemented, "NOT_OPEN_SOURCE", "联机服务未开源");
}

AclResult acl_friend_remove(AclCore* core, const char* request_json) {
  (void)core;
  (void)request_json;
  return failure(kNotImplemented, "NOT_OPEN_SOURCE", "联机服务未开源");
}

AclResult acl_friend_update(AclCore* core, const char* request_json) {
  (void)core;
  (void)request_json;
  return failure(kNotImplemented, "NOT_OPEN_SOURCE", "联机服务未开源");
}

AclResult acl_friend_invite_create(AclCore* core, const char* request_json) {
  (void)core;
  (void)request_json;
  return failure(kNotImplemented, "NOT_OPEN_SOURCE", "联机服务未开源");
}

AclResult acl_friend_invite_respond(AclCore* core, const char* request_json) {
  (void)core;
  (void)request_json;
  return failure(kNotImplemented, "NOT_OPEN_SOURCE", "联机服务未开源");
}

AclResult acl_friend_invite_cancel(AclCore* core, const char* request_json) {
  (void)core;
  (void)request_json;
  return failure(kNotImplemented, "NOT_OPEN_SOURCE", "联机服务未开源");
}

AclResult acl_friend_join_request_create(AclCore* core, const char* request_json) {
  (void)core;
  (void)request_json;
  return failure(kNotImplemented, "NOT_OPEN_SOURCE", "联机服务未开源");
}

AclResult acl_friend_join_request_respond(AclCore* core, const char* request_json) {
  (void)core;
  (void)request_json;
  return failure(kNotImplemented, "NOT_OPEN_SOURCE", "联机服务未开源");
}

AclResult acl_friend_join_request_cancel(AclCore* core, const char* request_json) {
  (void)core;
  (void)request_json;
  return failure(kNotImplemented, "NOT_OPEN_SOURCE", "联机服务未开源");
}

AclResult acl_resource_search(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error) ||
      !reject_unknown_keys(request, {"kind", "query", "gameVersion", "loader", "sort", "limit", "offset", "refresh"}, error)) {
    return error;
  }
  if (!request.contains("kind") || !request["kind"].is_string() ||
      !valid_resource_kind(request["kind"].get<std::string>())) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "kind must be mod, shader, resourcepack or modpack");
  }
  const std::string kind = request["kind"].get<std::string>();
  std::string query;
  if (request.contains("query")) {
    if (!request["query"].is_string()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "query must be a string");
    }
    query = trim_ascii(request["query"].get<std::string>());
    if (query.size() > 128) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "query is too long");
    }
  }
  std::string game_version;
  if (request.contains("gameVersion")) {
    if (!request["gameVersion"].is_string()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "gameVersion must be a string");
    }
    game_version = request["gameVersion"].get<std::string>();
    if (!game_version.empty() && !valid_resource_token(game_version, 40)) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "游戏版本无效");
    }
  }
  std::string loader;
  if (request.contains("loader")) {
    if (!request["loader"].is_string()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "loader must be a string");
    }
    loader = to_lower_ascii(request["loader"].get<std::string>());
    if (!loader.empty() && loader != "vanilla" && loader != "fabric" && loader != "quilt" && loader != "forge" &&
        loader != "neoforge") {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "loader is invalid");
    }
  }
  std::string sort = "downloads";
  if (request.contains("sort")) {
    if (!request["sort"].is_string()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "sort must be a string");
    }
    sort = to_lower_ascii(request["sort"].get<std::string>());
    if (sort.empty()) {
      sort = "downloads";
    }
    if (sort != "relevance" && sort != "downloads" && sort != "follows" && sort != "updated" &&
        sort != "newest") {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "sort is invalid");
    }
  }
  int limit = 20;
  int offset = 0;
  if (request.contains("limit")) {
    if (!request["limit"].is_number_integer()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "limit must be an integer");
    }
    limit = request["limit"].get<int>();
    if (limit < 1 || limit > 50) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "limit must be between 1 and 50");
    }
  }
  if (request.contains("offset")) {
    if (!request["offset"].is_number_integer()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "offset must be an integer");
    }
    offset = request["offset"].get<int>();
    if (offset < 0 || offset > 5000) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "offset is out of range");
    }
  }
  nlohmann::json facets = nlohmann::json::array();
  facets.push_back(nlohmann::json::array({"project_type:" + kind}));
  if (!game_version.empty()) {
    facets.push_back(nlohmann::json::array({"versions:" + game_version}));
  }
  if ((kind == "mod" || kind == "modpack") && !loader.empty() && loader != "vanilla") {
    facets.push_back(nlohmann::json::array({"categories:" + loader}));
  }
  std::string path = "/search?query=" + url_encode(query) + "&facets=" + url_encode(facets.dump()) +
                     "&index=" + sort + "&limit=" + std::to_string(limit) + "&offset=" + std::to_string(offset);
  nlohmann::json parsed;
  std::string error_message;
  if (!modrinth_get(path, parsed, error_message)) {
    return failure(kNetworkError, "NETWORK_ERROR", error_message);
  }
  if (!parsed.is_object() || !parsed.contains("hits") || !parsed["hits"].is_array()) {
    return failure(kNetworkError, "NETWORK_ERROR", "资源站返回数据结构异常");
  }
  std::vector<nlohmann::json> items;
  for (const auto& hit : parsed["hits"]) {
    if (!hit.is_object()) continue;
    const std::string project_id = json_string_or_empty(hit, "project_id");
    if (project_id.empty()) continue;
    const std::uint64_t follows = json_u64_or_zero(hit, "follows");
    std::string cover;
    if (hit.contains("featured_gallery") && hit["featured_gallery"].is_string()) {
      cover = hit["featured_gallery"].get<std::string>();
    }
    if (cover.empty() && hit.contains("gallery") && hit["gallery"].is_array()) {
      for (const auto& raw_image : hit["gallery"]) {
        if (raw_image.is_string() && !raw_image.get<std::string>().empty()) {
          cover = raw_image.get<std::string>();
          break;
        }
      }
    }
    const std::string icon = json_string_or_empty(hit, "icon_url");
    items.push_back({
        {"id", project_id},
        {"slug", json_string_or_empty(hit, "slug")},
        {"title", json_string_or_empty(hit, "title")},
        {"description", json_string_or_empty(hit, "description")},
        {"icon", icon},
        {"cover", cover},
        {"author", json_string_or_empty(hit, "author")},
        {"downloads", json_u64_or_zero(hit, "downloads")},
        {"follows", follows},
        {"rating", follows},
        {"categories", json_string_array_or_empty(hit, "categories")},
        {"versions", json_string_array_or_empty(hit, "versions")},
        {"projectType", json_string_or_empty(hit, "project_type")},
        {"dateCreated", json_string_or_empty(hit, "date_created")},
        {"dateModified", json_string_or_empty(hit, "date_modified")},
    });
  }
  return success({
      {"kind", kind},
      {"query", query},
      {"sort", sort},
      {"total", json_u64_or_zero(parsed, "total_hits")},
      {"limit", limit},
      {"offset", offset},
      {"source", "modrinth"},
      {"items", items},
  });
}

AclResult acl_resource_versions(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error) ||
      !reject_unknown_keys(request, {"projectId", "kind", "gameVersion", "loader"}, error)) {
    return error;
  }
  if (!request.contains("projectId") || !request["projectId"].is_string() ||
      !valid_modrinth_identifier(request["projectId"].get<std::string>())) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "资源标识无效");
  }
  if (!request.contains("kind") || !request["kind"].is_string() ||
      !valid_resource_kind(request["kind"].get<std::string>())) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "资源类型无效");
  }
  const std::string project_id = request["projectId"].get<std::string>();
  const std::string kind = request["kind"].get<std::string>();
  std::string game_version;
  if (request.contains("gameVersion") && request["gameVersion"].is_string()) {
    game_version = request["gameVersion"].get<std::string>();
  }
  if (!game_version.empty() && !valid_resource_token(game_version, 40)) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "游戏版本无效");
  }
  std::string loader;
  if (request.contains("loader") && request["loader"].is_string()) {
    loader = to_lower_ascii(request["loader"].get<std::string>());
  }
  if ((kind == "mod" || kind == "modpack") && (loader == "vanilla")) {
    return success({
        {"projectId", project_id},
        {"kind", kind},
        {"gameVersion", game_version},
        {"loader", loader},
        {"versions", nlohmann::json::array()},
        {"source", "modrinth"},
    });
  }
  std::string path = "/project/" + project_id + "/version";
  std::vector<std::string> query_parts;
  if (!game_version.empty() && (kind == "mod" || kind == "modpack")) {
    query_parts.push_back("game_versions=" + url_encode(nlohmann::json::array({game_version}).dump()));
  }
  if ((kind == "mod" || kind == "modpack") && !loader.empty()) {
    query_parts.push_back("loaders=" + url_encode(nlohmann::json::array({loader}).dump()));
  }
  for (std::size_t index = 0; index < query_parts.size(); ++index) {
    path += (index == 0 ? "?" : "&") + query_parts[index];
  }
  nlohmann::json parsed;
  std::string error_message;
  if (!modrinth_get(path, parsed, error_message)) {
    return failure(kNetworkError, "NETWORK_ERROR", error_message);
  }
  if (!parsed.is_array()) {
    return failure(kNetworkError, "NETWORK_ERROR", "资源版本数据异常");
  }
  nlohmann::json versions = nlohmann::json::array();
  for (const auto& version : parsed) {
    if (!version.is_object()) continue;
    const std::string version_id = json_string_or_empty(version, "id");
    if (version_id.empty()) continue;
    const nlohmann::json file = pick_primary_file(version.contains("files") ? version["files"] : nlohmann::json());
    if (!file.is_object()) continue;
    const std::string filename = json_string_or_empty(file, "filename");
    const std::string file_url = json_string_or_empty(file, "url");
    if (!valid_resource_file_name(filename) || !valid_url(file_url)) continue;
    std::string sha1;
    if (file.contains("hashes") && file["hashes"].is_object()) {
      sha1 = json_string_or_empty(file["hashes"], "sha1");
    }
    versions.push_back({
        {"id", version_id},
        {"projectId", json_string_or_empty(version, "project_id").empty() ? project_id
                                                                         : json_string_or_empty(version, "project_id")},
        {"name", json_string_or_empty(version, "name")},
        {"versionNumber", json_string_or_empty(version, "version_number")},
        {"versionType", json_string_or_empty(version, "version_type")},
        {"datePublished", json_string_or_empty(version, "date_published")},
        {"downloads", json_u64_or_zero(version, "downloads")},
        {"gameVersions", json_string_array_or_empty(version, "game_versions")},
        {"loaders", json_string_array_or_empty(version, "loaders")},
        {"file", {{"filename", filename},
                  {"url", file_url},
                  {"size", json_u64_or_zero(file, "size")},
                  {"sha1", to_lower_ascii(sha1)}}},
    });
  }
  std::stable_sort(versions.begin(), versions.end(), [](const nlohmann::json& left, const nlohmann::json& right) {
    return json_string_or_empty(left, "datePublished") > json_string_or_empty(right, "datePublished");
  });
  return success({
      {"projectId", project_id},
      {"kind", kind},
      {"gameVersion", game_version},
      {"loader", loader},
      {"source", "modrinth"},
      {"versions", versions},
  });
}

AclResult acl_resource_install(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error) ||
      !reject_unknown_keys(request, {"projectId", "versionId", "kind", "gameVersion", "targetVersion", "projectTitle",
                                     "projectIcon", "versionName"},
                           error)) {
    return error;
  }
  if (!request.contains("projectId") || !request["projectId"].is_string() ||
      !valid_modrinth_identifier(request["projectId"].get<std::string>())) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "资源标识无效");
  }
  if (!request.contains("versionId") || !request["versionId"].is_string() ||
      !valid_modrinth_identifier(request["versionId"].get<std::string>())) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "资源版本无效");
  }
  if (!request.contains("kind") || !request["kind"].is_string() ||
      !valid_resource_kind(request["kind"].get<std::string>())) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "资源类型无效");
  }
  const std::string project_id = request["projectId"].get<std::string>();
  const std::string version_id = request["versionId"].get<std::string>();
  const std::string kind = request["kind"].get<std::string>();
  std::string game_version;
  if (request.contains("gameVersion") && request["gameVersion"].is_string()) {
    game_version = request["gameVersion"].get<std::string>();
  }
  std::string target_version;
  if (request.contains("targetVersion") && request["targetVersion"].is_string()) {
    target_version = request["targetVersion"].get<std::string>();
  }
  if (!game_version.empty() && !valid_resource_token(game_version, 40)) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "游戏版本无效");
  }
  if (!target_version.empty() &&
      (!valid_version_directory_name(target_version) || !safe_relative_path(target_version))) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "目标版本无效");
  }
  nlohmann::json version;
  std::string error_message;
  if (!modrinth_get("/version/" + version_id, version, error_message)) {
    return failure(kNetworkError, "NETWORK_ERROR", error_message);
  }
  if (!version.is_object() || !version.contains("files") || !version["files"].is_array()) {
    return failure(kDownloadFailed, "DOWNLOAD_FAILED", "资源版本数据异常");
  }
  const std::string version_project = json_string_or_empty(version, "project_id");
  if (!version_project.empty() && version_project != project_id) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "版本与资源不匹配");
  }
  const nlohmann::json file = pick_primary_file(version["files"]);
  if (!file.is_object()) {
    return failure(kDownloadFailed, "DOWNLOAD_FAILED", "该版本没有可下载文件");
  }
  const std::string filename = json_string_or_empty(file, "filename");
  const std::string file_url = json_string_or_empty(file, "url");
  if (!begin_global_download_task()) {
    return failure(kInstallBusy, "INSTALL_BUSY", "当前已有下载任务进行中，请等待完成或取消后再试");
  }
  GlobalDownloadTaskGuard global_download_guard;
  std::string project_icon = json_string_or_empty(request, "projectIcon");
  if (project_icon.empty() && valid_modrinth_identifier(project_id)) {
    nlohmann::json project_info;
    std::string icon_error;
    if (modrinth_get("/project/" + project_id, project_info, icon_error, 4, 8) && project_info.is_object()) {
      const std::string fetched_icon = json_string_or_empty(project_info, "icon_url");
      if (valid_url(fetched_icon)) {
        project_icon = fetched_icon;
      }
    }
  }
  if (!valid_resource_file_name(filename)) {
    return failure(kDownloadFailed, "DOWNLOAD_FAILED", "资源文件名不合法");
  }
  bool allowed_url = valid_url(file_url) && (file_url.rfind("https://cdn.modrinth.com/", 0) == 0 ||
                                             file_url.rfind("https://cdn-raw.modrinth.com/", 0) == 0);
  const char* override_base = std::getenv("ACL_MODRINTH_API_BASE");
  if (!allowed_url && override_base != nullptr && override_base[0] != '\0') {
    const std::string base = modrinth_api_base();
    allowed_url = valid_url(file_url) && file_url.rfind(base + "/", 0) == 0;
  }
  if (!allowed_url) {
    return failure(kDownloadFailed, "DOWNLOAD_FAILED", "资源下载地址不在允许的来源内");
  }
  std::string expected_sha1;
  if (file.contains("hashes") && file["hashes"].is_object()) {
    expected_sha1 = to_lower_ascii(json_string_or_empty(file["hashes"], "sha1"));
  }
  AppConfig resource_config;
  if (!load_config(core, resource_config, error)) {
    return error;
  }
  std::error_code ec;
  const fs::path install_root = target_version.empty()
                                    ? current_version_game_dir(core, resource_config)
                                    : version_game_dir(core, resource_config, target_version);
  const fs::path directory = install_root / resource_directory_name(kind);
  fs::create_directories(directory, ec);
  if (ec) {
    return failure(kDirCreateFailed, "DIRECTORY_CREATE_FAILED", "无法创建资源目录");
  }
  if (g_resource_install_busy.exchange(true)) {
    return failure(kInstallBusy, "INSTALL_BUSY", "当前已有下载任务进行中，请等待完成或取消后再试");
  }
  g_resource_install_cancel.store(false);
  struct ResourceBusyReset {
    ~ResourceBusyReset() {
      g_resource_install_busy.store(false);
      g_resource_install_cancel.store(false);
    }
  } resource_busy_reset;
  const fs::path target = directory / filename;
  const fs::path temp = path_utf8(target) + ".part";
  std::uint64_t expected_size = json_u64_or_zero(file, "size");
  emit_event(core, "resource.install.progress",
             {{"projectId", project_id}, {"versionId", version_id}, {"kind", kind}, {"phase", "downloading"},
              {"percent", 0.0}, {"downloadedBytes", 0}, {"totalBytes", expected_size},
              {"speedBytesPerSecond", 0.0}, {"label", "正在下载资源"}});
  if (!run_resource_curl_download(core, file_url, temp, error_message, effective_download_speed_limit(core), project_id,
                                  version_id, kind, expected_size, 0.0)) {
    fs::remove(temp, ec);
    if (g_resource_install_cancel.load() || error_message == "CANCELLED") {
      emit_event(core, "resource.install.progress",
                 {{"projectId", project_id}, {"versionId", version_id}, {"kind", kind}, {"phase", "cancelled"},
                  {"percent", 0.0}, {"label", "已取消下载"}});
      return failure(kCancelledError, "CANCELLED", "download cancelled");
    }
    return failure(kDownloadFailed, "DOWNLOAD_FAILED", error_message);
  }
  if (!expected_sha1.empty()) {
    std::string actual_sha1;
    if (!sha1_file(temp, actual_sha1) || actual_sha1 != expected_sha1) {
      fs::remove(temp, ec);
      return failure(kHashMismatch, "HASH_MISMATCH", "资源文件校验失败");
    }
  }
  fs::remove(target, ec);
  ec.clear();
  fs::rename(temp, target, ec);
  if (ec) {
    fs::remove(temp, ec);
    return failure(kDownloadFailed, "DOWNLOAD_FAILED", "无法保存资源文件");
  }
  const std::string project_title = json_string_or_empty(request, "projectTitle");
  const std::string version_name = json_string_or_empty(request, "versionName").empty()
                                       ? json_string_or_empty(version, "version_number")
                                       : json_string_or_empty(request, "versionName");
  std::uint64_t file_size = json_u64_or_zero(file, "size");
  if (file_size == 0) {
    const auto size = fs::file_size(target, ec);
    file_size = ec ? 0 : static_cast<std::uint64_t>(size);
  }
  const std::string stored_title = project_title.empty() ? filename : project_title;
  nlohmann::json metadata = load_resource_metadata(core);
  nlohmann::json kept = nlohmann::json::array();
  for (const auto& item : metadata["items"]) {
    if (!item.is_object() || item.value("kind", "") != kind) {
      kept.push_back(item);
      continue;
    }
    const std::string item_file = item.value("fileName", "");
    const std::string item_target = item.value("targetVersion", "");
    const std::string item_project = item.value("projectId", "");
    const std::string item_title = item.value("title", "");
    const bool same_project = !item_project.empty() && item_project == project_id;
    const bool same_title = item_project.empty() && !project_title.empty() && item_title == project_title;
    if (!same_project && !same_title) {
      kept.push_back(item);
      continue;
    }
    if (valid_resource_file_name(item_file) && !(item_file == filename && item_target == target_version)) {
      std::error_code remove_ec;
      const fs::path old_root = item_target.empty() ? current_version_game_dir(core, resource_config)
                                                     : version_game_dir(core, resource_config, item_target);
      fs::remove(old_root / resource_directory_name(kind) / item_file, remove_ec);
    }
  }
  const nlohmann::json entry = {
      {"projectId", project_id},
      {"versionId", version_id},
      {"title", stored_title},
      {"versionName", version_name},
      {"fileName", filename},
      {"kind", kind},
      {"gameVersion", game_version},
      {"targetVersion", target_version},
      {"iconUrl", project_icon},
      {"installedAt", epoch_seconds_now()},
      {"size", file_size},
      {"sha1", expected_sha1},
  };
  kept.push_back(entry);
  metadata["items"] = kept;
  if (!save_resource_metadata(core, metadata, error_message)) {
    return failure(kFriendStorageFailed, "RESOURCE_STORAGE_FAILED", error_message);
  }
  emit_event(core, "resource.install.progress",
             {{"projectId", project_id}, {"versionId", version_id}, {"kind", kind}, {"phase", "done"},
              {"percent", 100.0}, {"label", "资源安装完成"}});
  nlohmann::json result = entry;
  result["path"] = path_utf8(target);
  return success({{"item", result}, {"path", path_utf8(target)}});
}

AclResult acl_resource_install_cancel(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (request_json != nullptr) {
    if (!parse_object(request_json, request, error)) {
      return error;
    }
    if (!reject_unknown_keys(request, {}, error)) {
      return error;
    }
  }
  const bool active = g_resource_install_busy.load();
  if (active) {
    g_resource_install_cancel.store(true);
  }
  for (int attempt = 0; attempt < 1500 && g_resource_install_busy.load(); ++attempt) {
    std::this_thread::sleep_for(std::chrono::milliseconds(40));
  }
  return success({{"cancelled", active}, {"finished", !g_resource_install_busy.load()}});
}

bool modrinth_post(const std::string& path, const std::string& body, nlohmann::json& parsed,
                   std::string& error_message, int connect_timeout_seconds = 2, int max_time_seconds = 8) {
  HttpResponse response;
  if (!http_send("POST", modrinth_api_base() + path, body,
                 {"Accept: application/json", "Content-Type: application/json",
                  "User-Agent: CRS-Studio/AllCraftLauncher/" ACL_CORE_VERSION},
                 response, error_message, connect_timeout_seconds, max_time_seconds)) {
    return false;
  }
  if (response.status != 200) {
    error_message = "资源站返回错误状态 " + std::to_string(response.status);
    return false;
  }
  parsed = nlohmann::json::parse(response.body, nullptr, false);
  if (parsed.is_discarded()) {
    error_message = "资源站返回了无效数据";
    return false;
  }
  return true;
}

struct ResourceLookupJob {
  std::string kind;
  std::string fileName;
  std::string projectId;
  fs::path path;
};

struct ResourceLookupResult {
  std::string kind;
  std::string fileName;
  std::string projectId;
  std::string iconUrl;
  std::string title;
  std::string versionName;
  bool found = false;
};

std::string split_leading_slug(const std::string& text) {
  std::string lowered = to_lower_ascii(text);
  std::string slug;
  for (const char ch : lowered) {
    if (std::isalnum(static_cast<unsigned char>(ch)) != 0 || ch == '-') {
      slug.push_back(ch);
      continue;
    }
    if (ch == '_' || ch == ' ') {
      slug.push_back('-');
      continue;
    }
    break;
  }
  return slug;
}

void resolve_resource_lookups(const std::vector<ResourceLookupJob>& jobs, std::vector<ResourceLookupResult>& results) {
  results.clear();
  results.resize(jobs.size());
  std::vector<std::string> hashes(jobs.size());
  for (std::size_t i = 0; i < jobs.size(); ++i) {
    results[i].kind = jobs[i].kind;
    results[i].fileName = jobs[i].fileName;
    if (!jobs[i].projectId.empty() && valid_modrinth_identifier(jobs[i].projectId)) {
      results[i].projectId = jobs[i].projectId;
    } else {
      sha1_file(jobs[i].path, hashes[i]);
    }
  }
  std::vector<std::string> ordered_hashes;
  for (const auto& hash : hashes) {
    if (hash.empty()) continue;
    if (std::find(ordered_hashes.begin(), ordered_hashes.end(), hash) == ordered_hashes.end()) {
      ordered_hashes.push_back(hash);
    }
  }
  if (!ordered_hashes.empty()) {
    nlohmann::json request = {{"hashes", ordered_hashes}, {"algorithm", "sha1"}};
    nlohmann::json versions;
    std::string version_error;
    if (modrinth_post("/version_files", request.dump(), versions, version_error, 2, 8) && versions.is_object()) {
      for (std::size_t i = 0; i < jobs.size(); ++i) {
        if (hashes[i].empty()) continue;
        const auto found = versions.find(hashes[i]);
        if (found == versions.end() || !found->is_object()) continue;
        const std::string found_project = json_string_or_empty(*found, "project_id");
        if (valid_modrinth_identifier(found_project)) {
          results[i].projectId = found_project;
          results[i].versionName = json_string_or_empty(*found, "version_number");
        }
      }
    }
  }
  int hash_attempts = 0;
  for (std::size_t i = 0; i < jobs.size(); ++i) {
    if (hashes[i].empty() || !results[i].projectId.empty()) continue;
    if (hash_attempts >= 6) break;
    ++hash_attempts;
    nlohmann::json version;
    std::string hash_error;
    if (!modrinth_get("/version_file/" + hashes[i] + "?algorithm=sha1", version, hash_error, 2, 5) ||
        !version.is_object()) {
      continue;
    }
    const std::string found_project = json_string_or_empty(version, "project_id");
    if (!valid_modrinth_identifier(found_project)) continue;
    results[i].projectId = found_project;
    if (results[i].versionName.empty()) results[i].versionName = json_string_or_empty(version, "version_number");
  }
  std::vector<std::string> project_ids;
  for (const auto& result : results) {
    if (result.projectId.empty()) continue;
    if (std::find(project_ids.begin(), project_ids.end(), result.projectId) == project_ids.end()) {
      project_ids.push_back(result.projectId);
    }
  }
  if (!project_ids.empty()) {
    nlohmann::json ids = nlohmann::json::array();
    for (const auto& id : project_ids) ids.push_back(id);
    nlohmann::json projects;
    std::string project_error;
    if (modrinth_get("/projects?ids=" + url_encode(ids.dump()), projects, project_error, 2, 6) &&
        projects.is_array()) {
      for (auto& result : results) {
        if (result.projectId.empty()) continue;
        for (const auto& project : projects) {
          if (!project.is_object() || project.value("id", "") != result.projectId) continue;
          result.title = json_string_or_empty(project, "title");
          const std::string icon = json_string_or_empty(project, "icon_url");
          if (valid_url(icon)) result.iconUrl = icon;
          break;
        }
      }
    }
    int project_attempts = 0;
    for (auto& result : results) {
      if (result.projectId.empty() || !result.iconUrl.empty()) continue;
      if (project_attempts >= 6) break;
      ++project_attempts;
      nlohmann::json project;
      std::string single_error;
      if (!modrinth_get("/project/" + result.projectId, project, single_error, 2, 5) || !project.is_object()) {
        continue;
      }
      if (result.title.empty()) result.title = json_string_or_empty(project, "title");
      const std::string icon = json_string_or_empty(project, "icon_url");
      if (valid_url(icon)) result.iconUrl = icon;
    }
  }
  int fallback_attempts = 0;
  for (std::size_t i = 0; i < jobs.size(); ++i) {
    if (results[i].found || (!results[i].projectId.empty() && !results[i].iconUrl.empty())) continue;
    if (fallback_attempts >= 4) break;
    const std::string file_name = path_utf8(jobs[i].path.filename());
    const std::string candidate = split_leading_slug(file_name);
    if (candidate.empty()) continue;
    std::vector<std::string> terms;
    std::string current;
    for (const char ch : candidate) {
      if (ch == '-') {
        if (!current.empty()) {
          terms.push_back(current);
          current.clear();
        }
        continue;
      }
      current.push_back(ch);
    }
    if (!current.empty()) terms.push_back(current);
    while (terms.size() > 1) {
      bool all_digits = !terms.back().empty();
      for (const char ch : terms.back()) {
        if (ch < '0' || ch > '9') {
          all_digits = false;
          break;
        }
      }
      if (!all_digits) break;
      terms.pop_back();
    }
    while (terms.size() > 1 && (terms.back() == "fabric" || terms.back() == "forge" ||
                                terms.back() == "neoforge" || terms.back() == "quilt")) {
      terms.pop_back();
    }
    std::string query;
    for (const auto& term : terms) {
      if (!query.empty()) query.push_back('-');
      query += term;
    }
    if (query.empty()) query = candidate;
    ++fallback_attempts;
    nlohmann::json search;
    std::string search_error;
    if (!modrinth_get("/search?query=" + url_encode(query) + "&limit=8", search, search_error, 2, 5) ||
        !search.is_object() || !search.contains("hits") || !search["hits"].is_array()) {
      continue;
    }
    for (const auto& hit : search["hits"]) {
      if (!hit.is_object()) continue;
      const std::string slug = to_lower_ascii(hit.value("slug", ""));
      const std::string hit_title = to_lower_ascii(hit.value("title", ""));
      const bool slug_match = slug == query || query.rfind(slug + "-", 0) == 0 ||
                              slug.rfind(query + "-", 0) == 0 || slug == candidate ||
                              candidate.rfind(slug + "-", 0) == 0 || slug.rfind(candidate + "-", 0) == 0 ||
                              hit_title.rfind(query, 0) == 0 || query.rfind(hit_title, 0) == 0 ||
                              hit_title.rfind(candidate, 0) == 0;
      if (!slug_match) continue;
      const std::string found_project = hit.value("project_id", "");
      if (!valid_modrinth_identifier(found_project)) continue;
      results[i].projectId = found_project;
      results[i].title = hit.value("title", "");
      const std::string icon = hit.value("icon_url", "");
      if (valid_url(icon)) results[i].iconUrl = icon;
      break;
    }
  }
  for (auto& result : results) {
    result.found = !result.projectId.empty() || !result.iconUrl.empty();
  }
}

std::string extract_local_resource_icon(const fs::path& archive, const std::string& kind) {
  if (kind != "mod" && kind != "shader" && kind != "resourcepack") {
    return "";
  }
  std::error_code ec;
  if (!fs::is_regular_file(archive, ec)) {
    return "";
  }
  const auto size = fs::file_size(archive, ec);
  if (ec || size < 64 || size > 220ull * 1024ull * 1024ull) {
    return "";
  }
  std::vector<std::uint8_t> bytes;
  if (!acl_zip::read_zip_image(archive, kind != "mod", bytes, 160 * 1024) || !acl_zip::png_data(bytes)) {
    return "";
  }
  return "data:image/png;base64," + base64_encode_std(bytes.data(), bytes.size());
}

AclResult acl_resource_library(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error) || !reject_unknown_keys(request, {"quick"}, error)) {
    return error;
  }
  const bool quick_scan = request.contains("quick") && request["quick"].is_boolean() && request["quick"].get<bool>();
  AppConfig resource_config;
  if (!load_config(core, resource_config, error)) {
    return error;
  }
  const fs::path current_root = current_version_game_dir(core, resource_config);
  nlohmann::json metadata = load_resource_metadata(core);
  nlohmann::json items = nlohmann::json::array();
  std::set<std::string> seen;
  std::error_code ec;
  auto root_for_target = [&](const std::string& target_version) {
    if (target_version.empty()) {
      return current_root;
    }
    return version_game_dir(core, resource_config, target_version);
  };
  std::vector<ResourceLookupJob> lookup_jobs;
  bool metadata_changed = false;
  nlohmann::json metadata_items = nlohmann::json::array();
  for (auto entry : metadata["items"]) {
    if (!entry.is_object()) continue;
    const std::string kind = entry.value("kind", "");
    const std::string file_name = entry.value("fileName", "");
    const std::string target_version = entry.value("targetVersion", "");
    if (!valid_resource_kind(kind) || !valid_resource_file_name(file_name)) {
      metadata_items.push_back(entry);
      continue;
    }
    const fs::path root = root_for_target(target_version);
    const fs::path path = root / resource_directory_name(kind) / file_name;
    if (!fs::exists(path, ec) || !fs::is_regular_file(path, ec)) {
      metadata_items.push_back(entry);
      continue;
    }
    const std::string key = kind + ":" + file_name + ":" + path_utf8(path);
    if (!seen.insert(key).second) {
      metadata_items.push_back(entry);
      continue;
    }
    if (entry.value("iconUrl", "").empty()) {
      lookup_jobs.push_back({kind, file_name, entry.value("projectId", ""), path});
    }
    const std::string effective_target = target_version.empty() ? resource_config.selectedJavaVersion : target_version;
    if (entry.value("targetVersion", "").empty() && !effective_target.empty()) {
      entry["targetVersion"] = effective_target;
      metadata_changed = true;
    }
    metadata_items.push_back(entry);
    nlohmann::json item = entry;
    const auto size = fs::file_size(path, ec);
    item["size"] = ec ? 0 : static_cast<std::uint64_t>(size);
    item["path"] = path_utf8(path);
    item["targetVersion"] = effective_target;
    items.push_back(item);
  }
  for (const char* kind_value : {"mod", "shader", "resourcepack", "modpack"}) {
    const std::string kind = kind_value;
    const fs::path directory = current_root / resource_directory_name(kind);
    if (!fs::exists(directory, ec) || !fs::is_directory(directory, ec)) continue;
    for (const auto& entry : fs::directory_iterator(directory, ec)) {
      if (ec) break;
      if (!entry.is_regular_file(ec)) continue;
      const std::string name = path_utf8(entry.path().filename());
      if (!valid_resource_file_name(name) || name.front() == '.' ||
          (name.size() >= 5 && name.compare(name.size() - 5, 5, ".part") == 0)) {
        continue;
      }
      const fs::path absolute = entry.path();
      bool already_tracked = false;
      for (const auto& existing : items) {
        if (existing.value("kind", "") == kind && existing.value("path", "") == path_utf8(absolute)) {
          already_tracked = true;
          break;
        }
      }
      if (already_tracked) continue;
      const auto size = entry.file_size(ec);
      lookup_jobs.push_back({kind, name, "", absolute});
      nlohmann::json scanned_entry = {
          {"projectId", ""},
          {"versionId", ""},
          {"title", name},
          {"versionName", ""},
          {"fileName", name},
          {"kind", kind},
          {"gameVersion", ""},
          {"targetVersion", resource_config.selectedJavaVersion},
          {"iconUrl", ""},
          {"installedAt", epoch_seconds_now()},
          {"size", ec ? 0 : static_cast<std::uint64_t>(size)},
          {"sha1", ""},
      };
      metadata_items.push_back(scanned_entry);
      metadata_changed = true;
      nlohmann::json scanned_item = scanned_entry;
      scanned_item["path"] = path_utf8(absolute);
      items.push_back(scanned_item);
    }
  }
  if (!quick_scan && !lookup_jobs.empty()) {
    std::vector<ResourceLookupResult> results;
    resolve_resource_lookups(lookup_jobs, results);
    for (const auto& result : results) {
      if (!result.found) continue;
      auto apply_one = [&](nlohmann::json& entries) {
        for (auto& entry : entries) {
          if (!entry.is_object()) continue;
          if (entry.value("kind", "") != result.kind || entry.value("fileName", "") != result.fileName) continue;
          if (!entry.value("iconUrl", "").empty()) continue;
          bool changed = false;
          if (!result.projectId.empty() && entry.value("projectId", "").empty()) {
            entry["projectId"] = result.projectId;
            changed = true;
          }
          if (!result.iconUrl.empty()) {
            entry["iconUrl"] = result.iconUrl;
            changed = true;
          }
          if (!result.title.empty() && (entry.value("title", "") == result.fileName ||
                                        entry.value("title", "").empty())) {
            entry["title"] = result.title;
            changed = true;
          }
          if (!result.versionName.empty() && entry.value("versionName", "").empty()) {
            entry["versionName"] = result.versionName;
            changed = true;
          }
          if (changed) metadata_changed = true;
        }
      };
      apply_one(items);
      apply_one(metadata_items);
    }
  }
  if (metadata_changed) {
    metadata["items"] = metadata_items;
    std::string metadata_error;
    save_resource_metadata(core, metadata, metadata_error);
  }
  for (auto& item : items) {
    if (!item.is_object()) continue;
    const std::string item_path = item.value("path", "");
    const std::string item_kind = item.value("kind", "");
    if (!item_path.empty()) {
      item["localIcon"] = extract_local_resource_icon(fs::path(item_path), item_kind);
    }
  }
  std::stable_sort(items.begin(), items.end(), [](const nlohmann::json& left, const nlohmann::json& right) {
    const long long left_time = left.value("installedAt", static_cast<long long>(0));
    const long long right_time = right.value("installedAt", static_cast<long long>(0));
    if (left_time != right_time) return left_time > right_time;
    return json_string_or_empty(left, "title") < json_string_or_empty(right, "title");
  });
  nlohmann::json counts = {{"mod", 0}, {"shader", 0}, {"resourcepack", 0}, {"modpack", 0}};
  for (const auto& item : items) {
    const std::string kind = item.value("kind", "");
    if (counts.contains(kind)) counts[kind] = counts[kind].get<int>() + 1;
  }
  return success({{"items", items}, {"counts", counts}});
}

AclResult acl_resource_remove(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error) || !reject_unknown_keys(request, {"kind", "fileName"}, error)) {
    return error;
  }
  if (!request.contains("kind") || !request["kind"].is_string() ||
      !valid_resource_kind(request["kind"].get<std::string>())) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "资源类型无效");
  }
  if (!request.contains("fileName") || !request["fileName"].is_string() ||
      !valid_resource_file_name(request["fileName"].get<std::string>())) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "fileName is invalid");
  }
  const std::string kind = request["kind"].get<std::string>();
  const std::string file_name = request["fileName"].get<std::string>();
  AppConfig resource_config;
  if (!load_config(core, resource_config, error)) {
    return error;
  }
  std::error_code ec;
  nlohmann::json metadata = load_resource_metadata(core);
  std::string target_version;
  for (const auto& entry : metadata["items"]) {
    if (entry.is_object() && entry.value("kind", "") == kind && entry.value("fileName", "") == file_name &&
        entry.contains("targetVersion") && entry["targetVersion"].is_string()) {
      target_version = entry["targetVersion"].get<std::string>();
      break;
    }
  }
  const fs::path root = target_version.empty() ? current_version_game_dir(core, resource_config)
                                               : version_game_dir(core, resource_config, target_version);
  const fs::path target = root / resource_directory_name(kind) / file_name;
  const bool file_existed = fs::exists(target, ec);
  if (file_existed) {
    fs::remove(target, ec);
    if (ec) {
      return failure(kDownloadFailed, "DOWNLOAD_FAILED", "无法删除资源文件");
    }
  }
  nlohmann::json kept = nlohmann::json::array();
  bool metadata_removed = false;
  for (const auto& item : metadata["items"]) {
    if (item.is_object() && item.value("kind", "") == kind && item.value("fileName", "") == file_name) {
      metadata_removed = true;
      continue;
    }
    kept.push_back(item);
  }
  if (!file_existed && !metadata_removed) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "资源不存在");
  }
  if (metadata_removed) {
    metadata["items"] = kept;
    std::string error_message;
    if (!save_resource_metadata(core, metadata, error_message)) {
      return failure(kFriendStorageFailed, "RESOURCE_STORAGE_FAILED", error_message);
    }
  }
  return success({{"removed", file_existed || metadata_removed}, {"kind", kind}, {"fileName", file_name}});
}

AclResult acl_resource_import_files(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error) || !reject_unknown_keys(request, {"paths", "kind"}, error)) {
    return error;
  }
  if (!request.contains("paths") || !request["paths"].is_array() || request["paths"].empty() || request["paths"].size() > 64) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "请选择要导入的资源文件");
  }
  std::string requested_kind = "auto";
  if (request.contains("kind") && request["kind"].is_string()) {
    requested_kind = trim_ascii(request["kind"].get<std::string>());
  }
  if (requested_kind != "auto" && !valid_resource_kind(requested_kind)) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "资源类型无效");
  }
  AppConfig resource_config;
  if (!load_config(core, resource_config, error)) {
    return error;
  }
  if (resource_config.selectedJavaVersion.empty()) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "请先安装并选择一个 Java 版本");
  }
  const fs::path root = current_version_game_dir(core, resource_config);
  std::error_code ec;
  nlohmann::json imported_items = nlohmann::json::array();
  int imported = 0;
  std::string last_skipped;
  for (const auto& raw_path : request["paths"]) {
    if (!raw_path.is_string()) continue;
    const fs::path source = path_from_utf8(trim_ascii(raw_path.get<std::string>()));
    if (!fs::is_regular_file(source, ec)) {
      last_skipped = "文件不存在";
      continue;
    }
    const std::string original_name = path_utf8(source.filename());
    if (source.filename().empty() || !valid_resource_file_name(original_name)) {
      last_skipped = "文件名包含不支持的字符";
      continue;
    }
    const std::uintmax_t size = fs::file_size(source, ec);
    if (ec || size == 0 || size > 1024ull * 1024ull * 1024ull) {
      last_skipped = "资源文件过大或为空";
      continue;
    }
    const std::string lower_name = to_lower_ascii(original_name);
    std::string kind = requested_kind;
    if (kind == "auto") {
      if (lower_name.size() >= 4 && lower_name.compare(lower_name.size() - 4, 4, ".jar") == 0) {
        kind = "mod";
      } else if (lower_name.size() >= 6 && lower_name.compare(lower_name.size() - 6, 6, ".mrpack") == 0) {
        kind = "modpack";
      } else if (lower_name.size() >= 4 && lower_name.compare(lower_name.size() - 4, 4, ".zip") == 0) {
        if (acl_zip::zip_contains_prefix(source, {"shaders/"})) {
          kind = "shader";
        } else {
          kind = "resourcepack";
        }
      } else {
        last_skipped = "仅支持 .jar、.zip 或 .mrpack 文件";
        continue;
      }
    }
    const fs::path directory = root / resource_directory_name(kind);
    fs::create_directories(directory, ec);
    if (ec) {
      return failure(kInternalError, "INTERNAL_ERROR", "无法创建资源目录");
    }
    fs::path target = directory / original_name;
    int suffix = 2;
    while (fs::exists(target, ec) && suffix < 1000) {
      const fs::path stem = source.stem();
      const fs::path ext = source.extension();
      target = directory / path_utf8(path_from_utf8(path_utf8(stem) + " (" + std::to_string(suffix) + ")" + path_utf8(ext)));
      ++suffix;
    }
    fs::copy_file(source, target, fs::copy_options::overwrite_existing, ec);
    if (ec) {
      last_skipped = "无法写入资源目录";
      continue;
    }
    ++imported;
    imported_items.push_back({{"kind", kind}, {"fileName", path_utf8(target.filename())}, {"title", path_utf8(target.filename())}});
  }
  if (imported == 0) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", last_skipped.empty() ? "没有可导入的文件" : last_skipped);
  }
  return success({{"imported", imported}, {"items", imported_items}});
}

std::string littleskin_api_base() {
  const char* configured = std::getenv("ACL_LITTLESKIN_API_BASE");
  std::string base = configured != nullptr ? trim_ascii(configured) : "https://littleskin.cn";
  while (!base.empty() && base.back() == '/') {
    base.pop_back();
  }
  if (!valid_url(base)) {
    return "https://littleskin.cn";
  }
  return base;
}

bool valid_littleskin_texture_url(const std::string& url) {
  if (url.size() > 320) {
    return false;
  }
  const std::string base = littleskin_api_base();
  std::string rest;
  if (url.rfind(base + "/raw/", 0) == 0) {
    rest = url.substr(base.size() + 5);
  } else if (url.rfind(base + "/preview/", 0) == 0) {
    rest = url.substr(base.size() + 9);
  } else {
    return false;
  }
  if (rest.empty() || rest.size() > 16) {
    return false;
  }
  for (const char ch : rest) {
    if (ch < '0' || ch > '9') {
      return false;
    }
  }
  return true;
}

bool valid_mojang_texture_url(const std::string& url) {
  static const std::string kPrefix = "https://textures.minecraft.net/texture/";
  if (url.size() > 200 || url.rfind(kPrefix, 0) != 0) {
    return false;
  }
  const std::string rest = url.substr(kPrefix.size());
  if (rest.empty() || rest.size() > 128) {
    return false;
  }
  for (const char ch : rest) {
    const bool ok = (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f') || (ch >= 'A' && ch <= 'F');
    if (!ok) {
      return false;
    }
  }
  return true;
}

bool valid_modbay_image_url(const std::string& url) {
  const std::string prefix = modbay_base_url() + "/uploads/";
  if (url.size() > 360 || url.rfind(prefix, 0) != 0) {
    return false;
  }
  const std::string rest = url.substr(prefix.size());
  if (rest.empty() || rest.find("..") != std::string::npos || rest.find('?') != std::string::npos ||
      rest.find('#') != std::string::npos) {
    return false;
  }
  for (const char ch : rest) {
    const bool ok = (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
                    ch == '-' || ch == '_' || ch == '.' || ch == '/' || ch == '%';
    if (!ok) {
      return false;
    }
  }
  return true;
}

bool valid_littleskin_page_url(const std::string& url) {
  if (url.size() > 320) {
    return false;
  }
  const std::string base = littleskin_api_base();
  std::string rest;
  if (url.rfind(base + "/skinlib/show/", 0) == 0) {
    rest = url.substr(base.size() + 15);
  } else {
    return false;
  }
  if (rest.empty() || rest.size() > 16) {
    return false;
  }
  for (const char ch : rest) {
    if (ch < '0' || ch > '9') {
      return false;
    }
  }
  return true;
}

std::string json_string_value(const nlohmann::json& object, const char* key) {
  if (!object.is_object() || !object.contains(key) || !object[key].is_string()) {
    return "";
  }
  return object[key].get<std::string>();
}

bool json_bool_value(const nlohmann::json& object, const char* key) {
  return object.is_object() && object.contains(key) && object[key].is_boolean() && object[key].get<bool>();
}

std::uint64_t json_unsigned_value(const nlohmann::json& object, const char* key) {
  if (!object.is_object() || !object.contains(key)) {
    return 0;
  }
  const auto& value = object[key];
  if (value.is_number_unsigned()) {
    return value.get<std::uint64_t>();
  }
  if (value.is_number_integer()) {
    const auto number = value.get<std::int64_t>();
    return number > 0 ? static_cast<std::uint64_t>(number) : 0;
  }
  if (value.is_number_float()) {
    const double number = value.get<double>();
    return number > 0.0 ? static_cast<std::uint64_t>(number) : 0;
  }
  return 0;
}

bool valid_skin_library_png(const std::string& bytes, int& width_out, int& height_out) {
  if (bytes.size() < 33 || bytes.size() > 12 * 1024 * 1024) {
    return false;
  }
  static const unsigned char kSignature[] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
  for (std::size_t index = 0; index < sizeof(kSignature); ++index) {
    if (static_cast<unsigned char>(bytes[index]) != kSignature[index]) {
      return false;
    }
  }
  if (bytes.compare(12, 4, "IHDR") != 0) {
    return false;
  }
  auto read_u32 = [&](std::size_t offset) {
    const auto* data = reinterpret_cast<const unsigned char*>(bytes.data() + offset);
    return (static_cast<std::uint32_t>(data[0]) << 24) | (static_cast<std::uint32_t>(data[1]) << 16) |
           (static_cast<std::uint32_t>(data[2]) << 8) | static_cast<std::uint32_t>(data[3]);
  };
  const std::uint32_t width = read_u32(16);
  const std::uint32_t height = read_u32(20);
  if (width < 64 || width > 4096 || width % 64 != 0 || height == 0 || height > 4096) {
    return false;
  }
  const bool square = height == width;
  const bool legacy = height * 2 == width && height % 32 == 0;
  if (!square && !legacy) {
    return false;
  }
  width_out = static_cast<int>(width);
  height_out = static_cast<int>(height);
  return true;
}

bool valid_skin_library_webp(const std::string& bytes) {
  if (bytes.size() < 20 || bytes.size() > 12 * 1024 * 1024) {
    return false;
  }
  return bytes.compare(0, 4, "RIFF") == 0 && bytes.compare(8, 4, "WEBP") == 0;
}

std::string base64_data_url_png(const std::string& bytes) {
  return "data:image/png;base64," +
         base64_encode_std(reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size());
}

bool network_probe_reachable(const std::string& url, int connect_timeout, int max_time) {
  if (!valid_url(url)) {
    return false;
  }
  HttpResponse response;
  std::string error_message;
  const bool reachable = http_send("GET", url, "",
                                   {"Accept: */*", "User-Agent: AllCraftLauncher/0.1"}, response, error_message,
                                   connect_timeout, max_time);
  return reachable && response.status >= 200 && response.status < 400;
}

AclResult acl_network_probe(const char* request_json) {
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error) || !reject_unknown_keys(request, {}, error)) {
    return error;
  }
  std::string configured_url;
  const char* configured = std::getenv("ACL_NETWORK_PROBE_URL");
  if (configured != nullptr) {
    configured_url = trim_ascii(configured);
  }
  bool online = false;
  if (!configured_url.empty()) {
    if (!valid_url(configured_url)) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "probe URL is not allowed");
    }
    online = network_probe_reachable(configured_url, 2, 3);
  } else {
    const std::vector<std::string> candidates = {
        "https://launchercontent.mojang.com/v2/javaPatchNotes.json",
        "https://launchermeta.mojang.com/mc/game/version_manifest_v2.json",
        "https://www.microsoft.com/",
        "https://www.baidu.com/",
    };
    std::vector<bool> results(candidates.size(), false);
    std::vector<std::thread> workers;
    workers.reserve(candidates.size());
    for (std::size_t index = 0; index < candidates.size(); ++index) {
      workers.emplace_back([&candidates, &results, index]() {
        results[index] = network_probe_reachable(candidates[index], 3, 5);
      });
    }
    for (auto& worker : workers) {
      worker.join();
    }
    for (const bool result : results) {
      if (result) {
        online = true;
        break;
      }
    }
  }
  return success({{"online", online}});
}

AclResult acl_network_status(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  return acl_network_probe(request_json);
}

bool littleskin_list_request(const std::string& base, const std::string& kind, const std::string& query,
                             const std::string& api_sort, int page, nlohmann::json& raw, int& code,
                             std::string& message) {
  std::string url = base + "/skinlib/list?page=" + std::to_string(page) + "&filter=" + kind;
  if (!api_sort.empty()) {
    url += "&sort=" + api_sort;
  }
  if (!query.empty()) {
    url += "&keyword=" + url_encode(query);
  }
  HttpResponse response;
  std::string error_message;
  bool received = false;
  for (int attempt = 0; attempt < 4; ++attempt) {
    received = http_send("GET", url, "", {"Accept: application/json", "X-Requested-With: XMLHttpRequest",
                                         "User-Agent: AllCraftLauncher/0.1"},
                         response, error_message, 8, 15);
    if (!received) {
      continue;
    }
    if (response.status == 200) {
      break;
    }
    if (response.status == 429 || response.status >= 500) {
      std::this_thread::sleep_for(std::chrono::milliseconds(350 * (attempt + 1)));
      continue;
    }
    break;
  }
  if (!received) {
    code = kNetworkError;
    message = "当前无网络";
    return false;
  }
  if (response.status != 200) {
    code = kDownloadFailed;
    message = "皮肤站请求失败（HTTP " + std::to_string(response.status) + "）";
    return false;
  }
  raw = nlohmann::json::parse(response.body, nullptr, false);
  if (raw.is_discarded() || !raw.is_object() || !raw.contains("data") || !raw["data"].is_array()) {
    code = kDownloadFailed;
    message = "皮肤站返回了无法解析的数据";
    return false;
  }
  return true;
}

int littleskin_total_pages(const std::string& base, const std::string& kind, const std::string& query,
                           int cap_pages, int& code, std::string& message) {
  static std::mutex cache_mutex;
  static std::map<std::string, int> cache;
  const std::string key = base + "|" + kind + "|" + query;
  {
    std::lock_guard<std::mutex> lock(cache_mutex);
    const auto found = cache.find(key);
    if (found != cache.end()) {
      return found->second;
    }
  }
  auto remember = [&](int value) {
    std::lock_guard<std::mutex> lock(cache_mutex);
    cache[key] = value;
    return value;
  };
  auto page_nonempty = [&](int page, bool& nonempty) -> bool {
    nlohmann::json raw;
    if (!littleskin_list_request(base, kind, query, "likes", page, raw, code, message)) {
      return false;
    }
    nonempty = raw.contains("data") && raw["data"].is_array() && !raw["data"].empty();
    return true;
  };
  const int limit = std::max(1, cap_pages);
  bool at_limit = false;
  if (!page_nonempty(limit, at_limit)) {
    return 0;
  }
  if (at_limit) {
    return remember(limit);
  }
  int lo = 1;
  int hi = limit - 1;
  int last = 1;
  while (lo <= hi) {
    const int mid = lo + (hi - lo) / 2;
    bool nonempty = false;
    if (!page_nonempty(mid, nonempty)) {
      return 0;
    }
    if (nonempty) {
      last = mid;
      lo = mid + 1;
    } else {
      hi = mid - 1;
    }
  }
  return remember(last);
}

AclResult acl_skin_library_search(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error) || !reject_unknown_keys(request, {"page", "sort", "q", "kind", "seed"}, error)) {
    return error;
  }
  int page = 1;
  if (request.contains("page")) {
    if (!request["page"].is_number_integer()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "page must be an integer");
    }
    page = request["page"].get<int>();
    if (page < 1 || page > 200000) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "page must be between 1 and 200000");
    }
  }
  std::string sort = "time";
  if (request.contains("sort") && request["sort"].is_string()) {
    sort = request["sort"].get<std::string>();
    if (sort.empty()) {
      sort = "time";
    }
  }
  if (sort != "likes" && sort != "likes_asc" && sort != "time" && sort != "time_asc" && sort != "random") {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "sort must be likes, likes_asc, time, time_asc or random");
  }
  std::string kind = "skin";
  if (request.contains("kind")) {
    if (!request["kind"].is_string()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "kind must be a string");
    }
    kind = request["kind"].get<std::string>();
    if (kind != "skin" && kind != "cape") {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "kind must be skin or cape");
    }
  }
  std::string query;
  if (request.contains("q")) {
    if (!request["q"].is_string()) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "q must be a string");
    }
    query = trim_ascii(request["q"].get<std::string>());
    if (query.size() > 80) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "q is too long");
    }
    for (const unsigned char ch : query) {
      if (ch < 0x20 || ch == 0x7F) {
        return failure(kInvalidArgument, "INVALID_ARGUMENT", "q contains control characters");
      }
    }
  }
  std::uint32_t seed = 7919;
  if (request.contains("seed") && request["seed"].is_number_integer()) {
    const auto raw_seed = request["seed"].get<long long>();
    seed = static_cast<std::uint32_t>(raw_seed < 0 ? -raw_seed : raw_seed);
  }
  const std::string base = littleskin_api_base();
  const bool ascending = sort == "likes_asc" || sort == "time_asc";
  const bool random_sort = sort == "random";
  const std::string api_sort = (sort == "likes" || sort == "likes_asc" || random_sort) ? "likes" : "time";
  constexpr int kPageSize = 20;
  const int max_pages = 250;
  if (page > max_pages) {
    page = max_pages;
  }
  int code = 0;
  std::string message;
  int corpus_pages = 0;
  if (!query.empty()) {
    corpus_pages = littleskin_total_pages(base, kind, query, max_pages, code, message);
    if (corpus_pages <= 0) {
      return failure(code == kNetworkError ? kNetworkError : kDownloadFailed, code == kNetworkError ? "NETWORK_ERROR" : "SKIN_LIBRARY_HTTP_ERROR", message);
    }
  }
  int pool_pages = corpus_pages > 0 ? std::min(corpus_pages, max_pages) : max_pages;
  pool_pages = std::max(1, pool_pages);
  if (page > pool_pages) {
    page = pool_pages;
  }
  int api_page = page;
  if (ascending) {
    api_page = pool_pages - page + 1;
  } else if (random_sort) {
    const std::uint32_t offset = seed % static_cast<std::uint32_t>(pool_pages);
    std::uint32_t step = (seed * 2u + 1u) % static_cast<std::uint32_t>(pool_pages);
    if (step == 0) step = 1;
    while (std::gcd(step, static_cast<std::uint32_t>(pool_pages)) != 1u) {
      step = (step + 1u) % static_cast<std::uint32_t>(pool_pages);
      if (step == 0) step = 1;
    }
    api_page = static_cast<int>((static_cast<std::uint64_t>(step) * static_cast<std::uint64_t>(page - 1) + offset) %
                                static_cast<std::uint64_t>(pool_pages)) + 1;
  }
  nlohmann::json skins = nlohmann::json::array();
  bool has_next = page < pool_pages;
  if (api_page >= 1 && api_page <= pool_pages) {
    nlohmann::json raw;
    if (!littleskin_list_request(base, kind, query, api_sort, api_page, raw, code, message)) {
      return failure(code == kNetworkError ? kNetworkError : kDownloadFailed,
                     code == kNetworkError ? "NETWORK_ERROR" : "SKIN_LIBRARY_HTTP_ERROR", message);
    }
    for (const auto& raw_item : raw["data"]) {
      if (!raw_item.is_object() || !raw_item.contains("tid")) {
        continue;
      }
      const std::uint64_t tid = json_unsigned_value(raw_item, "tid");
      if (tid == 0 || tid > 999999999ULL) {
        continue;
      }
      const std::string id = std::to_string(tid);
      const std::string type = json_string_value(raw_item, "type");
      if (kind == "cape" && type != "cape") {
        continue;
      }
      if (kind == "skin" && type != "steve" && type != "alex") {
        continue;
      }
      nlohmann::json item = nlohmann::json::object();
      item["id"] = id;
      item["slug"] = id;
      item["name"] = clean_utf8_text(json_string_value(raw_item, "name"), 80);
      item["model"] = kind == "cape" ? "cape" : (type == "alex" ? "slim" : "classic");
      item["hd"] = json_bool_value(raw_item, "hd");
      item["likes"] = json_unsigned_value(raw_item, "likes");
      item["downloads"] = 0;
      item["skin_png_url"] = base + "/raw/" + id;
      item["render_url"] = base + "/preview/" + id;
      item["page_url"] = base + "/skinlib/show/" + id;
      nlohmann::json author = nlohmann::json::object();
      author["username"] = clean_utf8_text(json_string_value(raw_item, "nickname"), 80);
      item["author"] = author;
      item["palette"] = nlohmann::json::array();
      skins.push_back(item);
    }
    if (ascending) {
      std::reverse(skins.begin(), skins.end());
    } else if (random_sort) {
      std::mt19937 generator(seed ^ (static_cast<std::uint32_t>(api_page) * 2654435761u));
      std::shuffle(skins.begin(), skins.end(), generator);
    } else if (query.empty()) {
      const bool server_has_next = raw.contains("next_page_url") && raw["next_page_url"].is_string() &&
                                   !raw["next_page_url"].get<std::string>().empty();
      if (!server_has_next) {
        pool_pages = page;
        has_next = false;
      }
    }
  }
  return success({{"skins", skins},
                  {"total", static_cast<std::uint64_t>(pool_pages) * static_cast<std::uint64_t>(kPageSize)},
                  {"totalPages", pool_pages},
                  {"page", page},
                  {"pages", pool_pages},
                  {"hasMore", has_next},
                  {"source", "littleskin"}});
}

AclResult acl_skin_library_texture_direct(const char* request_json) {
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error) || !reject_unknown_keys(request, {"url"}, error)) {
    return error;
  }
  if (!request.contains("url") || !request["url"].is_string()) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "url must be a string");
  }
  const std::string url = request["url"].get<std::string>();
  const bool littleskin = valid_littleskin_texture_url(url);
  const bool mojang = valid_mojang_texture_url(url);
  const bool modbay = valid_modbay_image_url(url);
  if (!littleskin && !mojang && !modbay) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "url is not an allowed image");
  }
  HttpResponse response;
  std::string error_message;
  bool image_received = false;
  const std::vector<std::string> headers =
      modbay ? std::vector<std::string>{"Accept: image/webp,image/png,image/jpeg,image/*;q=0.8,*/*;q=0.5",
                                        "User-Agent: Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 "
                                        "(KHTML, like Gecko) Chrome/131.0.0.0 Safari/537.36",
                                        "Referer: " + modbay_base_url() + "/"}
             : mojang ? std::vector<std::string>{"Accept: image/png", "User-Agent: AllCraftLauncher/0.1"}
                      : std::vector<std::string>{"Accept: image/png,image/webp", "User-Agent: AllCraftLauncher/0.1"};
  for (int attempt = 0; attempt < 4; ++attempt) {
    image_received = http_send("GET", url, "", headers, response, error_message, 6, 18);
    if (!image_received) {
      continue;
    }
    if (response.status == 200) {
      break;
    }
    if (response.status == 429 || response.status >= 500) {
      std::this_thread::sleep_for(std::chrono::milliseconds(350 * (attempt + 1)));
      continue;
    }
    break;
  }
  if (!image_received) {
    return failure(kNetworkError, "NETWORK_ERROR", "当前无网络");
  }
  if (response.status != 200) {
    return failure(kDownloadFailed, "SKIN_LIBRARY_HTTP_ERROR", "图片下载失败（HTTP " + std::to_string(response.status) + "）");
  }
  if (response.body.size() >= 12 && response.body.compare(0, 4, "RIFF") == 0 && response.body.compare(8, 4, "WEBP") == 0) {
    if (!valid_skin_library_webp(response.body)) {
      return failure(kInvalidArgument, "INVALID_ARGUMENT", "图片格式无效");
    }
    return success({{"dataUrl", "data:image/webp;base64," +
                                   base64_encode_std(reinterpret_cast<const std::uint8_t*>(response.body.data()),
                                                     response.body.size())},
                    {"width", 0},
                    {"height", 0}});
  }
  if (modbay) {
    if (response.body.size() >= 33 && response.body.compare(0, 4, "\x89PNG") == 0) {
      return success({{"dataUrl", base64_data_url_png(response.body)}, {"width", 0}, {"height", 0}});
    }
    if (response.body.size() >= 3 && static_cast<unsigned char>(response.body[0]) == 0xFF &&
        static_cast<unsigned char>(response.body[1]) == 0xD8 && static_cast<unsigned char>(response.body[2]) == 0xFF &&
        response.body.size() <= 12 * 1024 * 1024) {
      return success({{"dataUrl", "data:image/jpeg;base64," +
                                     base64_encode_std(reinterpret_cast<const std::uint8_t*>(response.body.data()),
                                                       response.body.size())},
                      {"width", 0},
                      {"height", 0}});
    }
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "图片格式无效");
  }
  int width = 0;
  int height = 0;
  if (!valid_skin_library_png(response.body, width, height)) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "贴图格式无效");
  }
  return success({{"dataUrl", base64_data_url_png(response.body)}, {"width", width}, {"height", height}});
}

AclResult acl_skin_library_texture(AclCore* core, const char* request_json) {
  if (core == nullptr) {
    return failure(kNotInitialized, "NOT_INITIALIZED", "core is not initialized");
  }
  return acl_skin_library_texture_direct(request_json);
}


bool web_fetch_host_allowed(const std::string& url, std::string& host_out) {
  const std::string lower = to_lower_ascii(url);
  if (lower.rfind("https://", 0) != 0) {
    return false;
  }
  const std::size_t start = 8;
  std::size_t end = lower.find_first_of("/?#", start);
  if (end == std::string::npos) {
    end = lower.size();
  }
  std::string host = lower.substr(start, end - start);
  const std::size_t at = host.rfind('@');
  if (at != std::string::npos) {
    return false;
  }
  const std::size_t port = host.rfind(':');
  if (port != std::string::npos) {
    host = host.substr(0, port);
  }
  if (host.empty()) {
    return false;
  }
  static const char* const allowed[] = {
      "launchercontent.mojang.com", "www.minecraft.net", "minecraft.net", "www.gamersky.com", "www.3dmgame.com",
      "fabricmc.net", "www.mcmod.cn", "search.mcmod.cn", "wiki.biligame.com", "zh.minecraft.wiki",
      "minecraft.wiki", "www.bing.com", "cn.bing.com",
  };
  for (const char* domain : allowed) {
    const std::string item(domain);
    if (host == item || (host.size() > item.size() && host.compare(host.size() - item.size(), item.size(), "." + item) == 0)) {
      host_out = host;
      return true;
    }
  }
  return false;
}

AclResult acl_web_fetch(AclCore* core, const char* request_json) {
  (void)core;
  nlohmann::json request;
  AclResult error{};
  if (!parse_object(request_json, request, error) || !reject_unknown_keys(request, {"url"}, error)) {
    return error;
  }
  if (!request.contains("url") || !request["url"].is_string()) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "地址无效");
  }
  const std::string url = request["url"].get<std::string>();
  std::string host;
  if (url.empty() || url.size() > 2048 || !web_fetch_host_allowed(url, host)) {
    return failure(kInvalidArgument, "INVALID_ARGUMENT", "地址不在允许的来源内");
  }
  HttpResponse response;
  std::string error_message;
  const std::vector<std::string> headers = {
      "Accept: text/html,application/json,application/xml;q=0.9,*/*;q=0.8",
      "Accept-Language: zh-CN,zh;q=0.9,en;q=0.7",
      "User-Agent: Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/124.0 Safari/537.36",
      "Referer: https://" + host + "/",
      "Origin: https://" + host};
  if (!http_send("GET", url, "", headers, response, error_message, 8, 20)) {
    return failure(kNetworkError, "NETWORK_ERROR", "网络请求失败");
  }
  if (response.status != 200) {
    return failure(kNetworkError, "WEB_FETCH_HTTP_" + std::to_string(response.status), "来源返回状态 " + std::to_string(response.status));
  }
  if (response.body.size() > 4000000) {
    response.body.resize(4000000);
  }
  return success({{"url", url}, {"host", host}, {"status", response.status}, {"body", response.body}});
}

void acl_free_string(char* value) {
  std::free(value);
}

}
