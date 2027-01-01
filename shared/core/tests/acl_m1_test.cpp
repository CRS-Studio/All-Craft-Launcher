#include <acl_api.h>

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif
namespace {

namespace fs = std::filesystem;

std::string path_utf8(const fs::path& path) {
#ifdef _WIN32
  const auto value = path.u8string();
  return std::string(value.begin(), value.end());
#else
  return path.string();
#endif
}

fs::path path_from_utf8(const std::string& value) {
#ifdef _WIN32
  return fs::path(std::u8string(value.begin(), value.end()));
#else
  return fs::path(value);
#endif
}

#ifdef _WIN32
fs::path windows_fake_java() {
  wchar_t module_path[MAX_PATH] = {};
  const DWORD length = GetModuleFileNameW(nullptr, module_path, MAX_PATH);
  if (length == 0 || length >= MAX_PATH) {
    return {};
  }
  return fs::path(std::wstring(module_path, length)).parent_path() / L"acl_fake_java.exe";
}
#endif

nlohmann::json parse_result(AclResult result, int32_t expected_code = 0) {
  EXPECT_EQ(result.code, expected_code);
  EXPECT_NE(result.json, nullptr);
  nlohmann::json parsed = nlohmann::json::parse(result.json == nullptr ? "{}" : result.json);
  acl_free_string(result.json);
  return parsed;
}

std::string text(const nlohmann::json& value) {
  return value.get<std::string>();
}

bool flag(const nlohmann::json& value) {
  return value.get<bool>();
}

std::string unique_test_stamp() {
  return std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
}

bool cloud_test_ready(AclCore* core, const std::string&) {
  const char* run_cloud = std::getenv("ACL_TEST_CLOUD");
  if (run_cloud == nullptr || std::string(run_cloud) != "1") {
    return false;
  }
  AclResult probe = acl_friend_account_login(core, R"({"identifier":"000000000","password":"probe123"})");
  const bool offline = probe.code == 8120;
  if (probe.json != nullptr) {
    acl_free_string(probe.json);
  }
  return !offline;
}

nlohmann::json register_cloud_account_for_test(AclCore* core, const std::string& email, const std::string& username,
                                               const std::string& password) {
  auto registered = parse_result(acl_friend_account_register(
      core, nlohmann::json{{"email", email}, {"username", username}, {"password", password}}.dump().c_str()));
  const std::string code = registered["data"].value("devCode", "");
  if (registered["data"].value("verificationRequired", false) && !code.empty()) {
    return parse_result(acl_friend_account_verify_email(
        core, nlohmann::json{{"email", email}, {"code", code}}.dump().c_str()));
  }
  return registered;
}

nlohmann::json login_cloud_account_for_test(AclCore* core, const std::string& identifier, const std::string& password) {
  return parse_result(acl_friend_account_login(
      core, nlohmann::json{{"identifier", identifier}, {"password", password}}.dump().c_str()));
}

class AclTempRoot {
 public:
  AclTempRoot() {
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    root = fs::temp_directory_path() / ("acl-m1-" + std::to_string(stamp) + "-" + std::to_string(counter++));
    std::error_code ec;
    fs::remove_all(root, ec);
    fs::create_directories(root, ec);
  }

  ~AclTempRoot() {
    std::error_code ec;
    fs::remove_all(root, ec);
  }

  std::string options() const {
    return nlohmann::json{{"root", path_utf8(root)}}.dump();
  }

  fs::path root;

 private:
  static inline int counter = 0;
};

void write_file(const fs::path& path, const std::string& content) {
  fs::create_directories(path.parent_path());
  std::ofstream output(path, std::ios::binary);
  output << content;
}


#ifndef _WIN32
std::string sha1_of_file(const fs::path& path) {
  const fs::path out = path_utf8(path) + ".sha1";
  if (std::system(("sha1sum '" + path_utf8(path) + "' > '" + path_utf8(out) + "'").c_str()) != 0) {
    return {};
  }
  std::ifstream input(out);
  std::string hash;
  input >> hash;
  std::error_code ec;
  fs::remove(out, ec);
  return hash;
}
#endif

AclCore* create_core(const AclTempRoot& temp) {
  return acl_core_create(temp.options().c_str());
}

TEST(AclM1Test, BootstrapCreatesDirectoriesAndDefaultConfigFile) {
  AclTempRoot temp;
  AclCore* core = create_core(temp);
  ASSERT_NE(core, nullptr);
  auto response = parse_result(acl_bootstrap(core, "{}"));
  EXPECT_TRUE(flag(response["ok"]));
  EXPECT_EQ(text(response["data"]["config"]["edition"]), "java");
  EXPECT_EQ(text(response["data"]["config"]["skinId"]), "steve");
  EXPECT_EQ(text(response["data"]["config"]["selectedJavaVersion"]), "");
  EXPECT_EQ(text(response["data"]["config"]["selectedBedrockVersion"]), "");
  EXPECT_EQ(text(response["data"]["config"]["downloadSource"]), "auto");
  EXPECT_TRUE(fs::exists(temp.root / "ACL" / "config.json"));
  EXPECT_TRUE(fs::is_directory(temp.root / ".minecraft-Java" / "versions"));
  EXPECT_TRUE(fs::is_directory(temp.root / ".minecraft-Java" / "libraries"));
  EXPECT_TRUE(fs::is_directory(temp.root / ".minecraft-Bedrock" / "versions"));
  EXPECT_TRUE(fs::is_directory(temp.root / ".minecraft-Bedrock" / "com.mojang"));
  EXPECT_GE(response["data"]["dirs"].size(), 6u);
  acl_core_destroy(core);
}

TEST(AclM1Test, ConfigurationPersistsAcrossCoreRestartsAndRejectsInvalidValues) {
  AclTempRoot temp;
  AclCore* first = create_core(temp);
  ASSERT_NE(first, nullptr);
  parse_result(acl_bootstrap(first, "{}"));
  auto updated = parse_result(acl_config_update(
      first, "{\"edition\":\"bedrock\",\"memoryMb\":4096,\"showSnapshots\":true,\"jvmArgs\":\"-XX:+UseG1GC\","
             "\"minimizeOnLaunch\":true,\"downloadSource\":\"bmclapi\"}"));
  EXPECT_EQ(text(updated["data"]["config"]["edition"]), "bedrock");
  EXPECT_EQ(updated["data"]["config"]["memoryMb"].get<int>(), 4096);
  EXPECT_TRUE(flag(updated["data"]["config"]["showSnapshots"]));
  EXPECT_EQ(text(updated["data"]["config"]["jvmArgs"]), "-XX:+UseG1GC");
  EXPECT_TRUE(flag(updated["data"]["config"]["minimizeOnLaunch"]));
  EXPECT_EQ(text(updated["data"]["config"]["downloadSource"]), "bmclapi");
  const fs::path custom_java = temp.root / "custom-java";
  const fs::path custom_bedrock = temp.root / "custom-bedrock";
  const fs::path custom_runtime = temp.root / "custom-runtime";
  auto relocated = parse_result(acl_config_update(
      first, nlohmann::json{{"javaDir", path_utf8(custom_java)},
                            {"bedrockDir", path_utf8(custom_bedrock)},
                            {"runtimeDir", path_utf8(custom_runtime)}}.dump().c_str()));
  EXPECT_EQ(text(relocated["data"]["config"]["javaDir"]), path_utf8(custom_java));
  auto relocated_boot = parse_result(acl_bootstrap(first, "{}"));
  bool found_java_dir = false;
  bool found_bedrock_dir = false;
  bool found_runtime_dir = false;
  for (const auto& entry : relocated_boot["data"]["dirs"]) {
    const std::string id = text(entry["id"]);
    if (id == "javaHome") {
      found_java_dir = text(entry["path"]) == path_utf8(custom_java);
    } else if (id == "bedrockHome") {
      found_bedrock_dir = text(entry["path"]) == path_utf8(custom_bedrock);
    } else if (id == "runtimeHome") {
      found_runtime_dir = text(entry["path"]) == path_utf8(custom_runtime);
    }
  }
  EXPECT_TRUE(found_java_dir);
  EXPECT_TRUE(found_bedrock_dir);
  EXPECT_TRUE(found_runtime_dir);
  EXPECT_TRUE(fs::is_directory(custom_java / "versions"));
  EXPECT_TRUE(fs::is_directory(custom_bedrock / "versions"));
  EXPECT_TRUE(fs::is_directory(custom_runtime));
  auto bad_relative = parse_result(acl_config_update(first, "{\"javaDir\":\"relative/path\"}"), 1001);
  EXPECT_EQ(text(bad_relative["error"]["code"]), "INVALID_ARGUMENT");
  acl_core_destroy(first);

  AclCore* second = create_core(temp);
  ASSERT_NE(second, nullptr);
  auto loaded = parse_result(acl_config_get(second, "{}"));
  EXPECT_EQ(text(loaded["data"]["config"]["edition"]), "bedrock");
  EXPECT_EQ(loaded["data"]["config"]["memoryMb"].get<int>(), 4096);
  EXPECT_TRUE(flag(loaded["data"]["config"]["showSnapshots"]));
  EXPECT_EQ(text(loaded["data"]["config"]["jvmArgs"]), "-XX:+UseG1GC");
  EXPECT_TRUE(flag(loaded["data"]["config"]["minimizeOnLaunch"]));
  EXPECT_EQ(text(loaded["data"]["config"]["downloadSource"]), "bmclapi");
  EXPECT_EQ(text(loaded["data"]["config"]["javaDir"]), path_utf8(temp.root / "custom-java"));
  EXPECT_EQ(text(loaded["data"]["config"]["bedrockDir"]), path_utf8(temp.root / "custom-bedrock"));
  EXPECT_EQ(text(loaded["data"]["config"]["runtimeDir"]), path_utf8(temp.root / "custom-runtime"));

  auto bad_edition = parse_result(acl_config_update(second, "{\"edition\":\"console\"}"), 1001);
  EXPECT_EQ(text(bad_edition["error"]["code"]), "INVALID_ARGUMENT");
  auto bad_memory = parse_result(acl_config_update(second, "{\"memoryMb\":128}"), 1001);
  EXPECT_EQ(text(bad_memory["error"]["code"]), "INVALID_ARGUMENT");
  auto bad_quotes = parse_result(acl_config_update(second, "{\"jvmArgs\":\"-Dacl.test=\\\"open\"}"), 1001);
  EXPECT_EQ(text(bad_quotes["error"]["code"]), "INVALID_ARGUMENT");
  auto bad_newline = parse_result(acl_config_update(second, "{\"jvmArgs\":\"-XX:+UseG1GC\\n-Xmx2g\"}"), 1001);
  EXPECT_EQ(text(bad_newline["error"]["code"]), "INVALID_ARGUMENT");
  auto bad_switch = parse_result(acl_config_update(second, "{\"minimizeOnLaunch\":\"yes\"}"), 1001);
  EXPECT_EQ(text(bad_switch["error"]["code"]), "INVALID_ARGUMENT");
  auto bad_source = parse_result(acl_config_update(second, "{\"downloadSource\":\"mirror\"}"), 1001);
  EXPECT_EQ(text(bad_source["error"]["code"]), "INVALID_ARGUMENT");
  auto unknown = parse_result(acl_config_update(second, "{\"extra\":true}"), 1001);
  EXPECT_EQ(text(unknown["error"]["code"]), "INVALID_ARGUMENT");
  acl_core_destroy(second);
}

TEST(AclM1Test, StorageChangesReconcileSelectionsAndPreserveCompatChannel) {
  AclTempRoot temp;
  AclCore* core = create_core(temp);
  ASSERT_NE(core, nullptr);
  parse_result(acl_bootstrap(core, "{}"));
  const fs::path default_java = temp.root / ".minecraft-Java" / "versions";
  const fs::path default_bedrock = temp.root / ".minecraft-Bedrock" / "versions";
  write_file(default_java / "1.21.4" / "1.21.4.json",
             "{\"id\":\"1.21.4\",\"type\":\"release\",\"releaseTime\":\"2024-12-03T10:00:00+00:00\"}");
  write_file(default_java / "1.20.1" / "1.20.1.json",
             "{\"id\":\"1.20.1\",\"type\":\"release\",\"releaseTime\":\"2023-06-12T10:00:00+00:00\"}");
  write_file(default_bedrock / "1.21.50" / "version.json", "{\"id\":\"1.21.50\",\"type\":\"release\"}");
  write_file(default_bedrock / "release" / "version.json",
             "{\"id\":\"release\",\"type\":\"compat\",\"releaseTime\":\"\",\"runtimeManaged\":true}");
  parse_result(acl_version_select(core, "{\"edition\":\"java\",\"id\":\"1.21.4\"}"));
  parse_result(acl_version_select(core, "{\"edition\":\"bedrock\",\"id\":\"release\"}"));

  const fs::path custom_java = temp.root / "custom-java";
  const fs::path custom_bedrock = temp.root / "custom-bedrock";
  write_file(custom_java / "versions" / "26.4.1" / "26.4.1.json",
             "{\"id\":\"26.4.1\",\"type\":\"release\",\"releaseTime\":\"2026-05-01T10:00:00+00:00\"}");
  write_file(custom_bedrock / "versions" / "1.22.0" / "version.json", "{\"id\":\"1.22.0\",\"type\":\"release\"}");
  auto relocated = parse_result(acl_config_update(
      core, nlohmann::json{{"javaDir", path_utf8(custom_java)}, {"bedrockDir", path_utf8(custom_bedrock)}}.dump().c_str()));
  EXPECT_EQ(text(relocated["data"]["config"]["selectedJavaVersion"]), "26.4.1");
  EXPECT_EQ(text(relocated["data"]["config"]["selectedBedrockVersion"]), "release");
  EXPECT_TRUE(fs::is_regular_file(custom_bedrock / "versions" / "release" / "version.json"));

  parse_result(acl_version_select(core, "{\"edition\":\"bedrock\",\"id\":\"1.22.0\"}"));
  const fs::path empty_bedrock = temp.root / "empty-bedrock";
  auto cleared_bedrock = parse_result(
      acl_config_update(core, nlohmann::json{{"bedrockDir", path_utf8(empty_bedrock)}}.dump().c_str()));
  EXPECT_EQ(text(cleared_bedrock["data"]["config"]["selectedBedrockVersion"]), "");
  const fs::path empty_java = temp.root / "empty-java";
  auto cleared_java = parse_result(
      acl_config_update(core, nlohmann::json{{"javaDir", path_utf8(empty_java)}}.dump().c_str()));
  EXPECT_EQ(text(cleared_java["data"]["config"]["selectedJavaVersion"]), "");

  parse_result(acl_config_update(core, "{\"javaDir\":\"\"}"));
  parse_result(acl_version_select(core, "{\"edition\":\"java\",\"id\":\"1.21.4\"}"));
  std::error_code ec;
  fs::remove_all(default_java / "1.21.4", ec);
  auto healed = parse_result(acl_versions_list(core, "{\"edition\":\"java\"}"));
  EXPECT_EQ(healed["data"]["versions"].size(), 1u);
  EXPECT_EQ(text(healed["data"]["selected"]), "1.20.1");
  auto persisted = parse_result(acl_config_get(core, "{}"));
  EXPECT_EQ(text(persisted["data"]["config"]["selectedJavaVersion"]), "1.20.1");

  const fs::path blocker = temp.root / "not-a-directory";
  write_file(blocker, "occupied");
  auto unwritable = parse_result(
      acl_config_update(core, nlohmann::json{{"javaDir", path_utf8(blocker / "child")}}.dump().c_str()), 2002);
  EXPECT_EQ(text(unwritable["error"]["code"]), "DIR_CREATE_FAILED");
  auto unchanged = parse_result(acl_config_get(core, "{}"));
  EXPECT_EQ(text(unchanged["data"]["config"]["javaDir"]), "");
  acl_core_destroy(core);
}

TEST(AclM1Test, SkinCatalogSelectsOfficialDefaultSkinAndPersists) {
  AclTempRoot temp;
  AclCore* core = create_core(temp);
  ASSERT_NE(core, nullptr);
  parse_result(acl_bootstrap(core, "{}"));
  auto listed = parse_result(acl_skins_list(core, "{}"));
  EXPECT_EQ(listed["data"]["skins"].size(), 9u);
  EXPECT_EQ(text(listed["data"]["selected"]), "steve");
  EXPECT_EQ(text(listed["data"]["skins"][0]["id"]), "steve");
  EXPECT_EQ(text(listed["data"]["skins"][0]["face"]), "/skins/steve-face.png");
  auto selected = parse_result(acl_skin_select(core, "{\"id\":\"alex\"}"));
  EXPECT_EQ(text(selected["data"]["config"]["skinId"]), "alex");
  EXPECT_EQ(text(selected["data"]["skin"]["name"]), "艾莉克斯");
  auto rejected = parse_result(acl_skin_select(core, "{\"id\":\"unknown\"}"), 3003);
  EXPECT_EQ(text(rejected["error"]["code"]), "SKIN_NOT_FOUND");
  acl_core_destroy(core);

  AclCore* reopened = create_core(temp);
  ASSERT_NE(reopened, nullptr);
  auto config = parse_result(acl_config_get(reopened, "{}"));
  EXPECT_EQ(text(config["data"]["config"]["skinId"]), "alex");
  acl_core_destroy(reopened);
}

TEST(AclM1Test, SkinLibraryMetadataPersistsAndRejectsUntrustedSources) {
  AclTempRoot temp;
  AclCore* core = create_core(temp);
  ASSERT_NE(core, nullptr);
  parse_result(acl_bootstrap(core, "{}"));
  const std::string skin_png =
      "iVBORw0KGgoAAAANSUhEUgAAAEAAAABACAYAAACqaXHeAAAAeUlEQVR42u3QMRHAMAwEQSNJbRACGzgBYS5yWHyhLa6/2fW8X0erbAsAAAAAAAAAAAAAAAAAAAAYCbA7WmUDAAAAAAAAAAAAAAAAAAAAJgKcfyJaZQMAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAGAFwO4aIO3AibpwAAAABJRU5ErkJggg==";
  const nlohmann::json request = {
      {"name", "Knight Skin"},
      {"model", "slim"},
      {"dataUrl", "data:image/png;base64," + skin_png},
      {"source", "library"},
      {"sourceLabel", "Photo2Skin 皮肤站"},
      {"sourceUrl", "https://app.photo2skin.com/skin/knight-abc123"},
      {"author", "PixelSmith"},
      {"remoteId", "abc123"},
  };
  auto imported = parse_result(acl_skin_import(core, request.dump().c_str()));
  const std::string id = text(imported["data"]["skin"]["id"]);
  EXPECT_EQ(text(imported["data"]["skin"]["source"]), "library");
  EXPECT_EQ(text(imported["data"]["skin"]["sourceLabel"]), "Photo2Skin 皮肤站");
  EXPECT_EQ(text(imported["data"]["skin"]["sourceUrl"]), "https://app.photo2skin.com/skin/knight-abc123");
  EXPECT_EQ(text(imported["data"]["skin"]["author"]), "PixelSmith");
  EXPECT_EQ(text(imported["data"]["skin"]["remoteId"]), "abc123");

  auto listed = parse_result(acl_skins_list(core, "{}"));
  const auto& skins = listed["data"]["skins"];
  const auto found = std::find_if(skins.begin(), skins.end(), [&](const nlohmann::json& item) {
    return item.value("id", "") == id;
  });
  ASSERT_NE(found, skins.end());
  EXPECT_EQ(text((*found)["source"]), "library");
  EXPECT_EQ(text((*found)["author"]), "PixelSmith");

  auto updated = parse_result(acl_skin_update(core, nlohmann::json{{"id", id}, {"name", "Crimson Knight"}, {"model", "wide"}}.dump().c_str()));
  EXPECT_EQ(text(updated["data"]["skin"]["name"]), "Crimson Knight");
  EXPECT_EQ(text(updated["data"]["skin"]["source"]), "library");
  EXPECT_EQ(text(updated["data"]["skin"]["remoteId"]), "abc123");

  auto bad_source = parse_result(
      acl_skin_import(core, nlohmann::json{{"name", "Bad"}, {"model", "wide"}, {"dataUrl", "data:image/png;base64," + skin_png}, {"source", "remote"}}.dump().c_str()),
      1001);
  EXPECT_EQ(text(bad_source["error"]["code"]), "INVALID_ARGUMENT");
  auto bad_url = parse_result(
      acl_skin_import(core, nlohmann::json{{"name", "Bad"}, {"model", "wide"}, {"dataUrl", "data:image/png;base64," + skin_png}, {"source", "library"}, {"sourceUrl", "http://example.com/skin"}}.dump().c_str()),
      1001);
  EXPECT_EQ(text(bad_url["error"]["code"]), "INVALID_ARGUMENT");
  acl_core_destroy(core);
}

TEST(AclM1Test, OfflineSkinImportsUpdatesAndRemoves) {
  AclTempRoot temp;
  AclCore* core = create_core(temp);
  ASSERT_NE(core, nullptr);
  parse_result(acl_bootstrap(core, "{}"));
  const std::string png =
      "iVBORw0KGgoAAAANSUhEUgAAAEAAAABACAYAAACqaXHeAAAAeUlEQVR42u3QMRHAMAwEQSNJbRACGzgBYS5yWHyhLa6/2fW8X0erbAsAAAAAAAAAAAAAAAAAAAAYCbA7WmUDAAAAAAAAAAAAAAAAAAAAJgKcfyJaZQMAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAGAFwO4aIO3AibpwAAAABJRU5ErkJggg==";
  const nlohmann::json import_request{{"name", "lumen"}, {"model", "wide"}, {"dataUrl", "data:image/png;base64," + png}};
  auto imported = parse_result(acl_skin_import(core, import_request.dump().c_str()));
  const std::string id = text(imported["data"]["skin"]["id"]);
  EXPECT_FALSE(id.empty());
  EXPECT_EQ(text(imported["data"]["skin"]["name"]), "lumen");
  EXPECT_EQ(text(imported["data"]["skin"]["model"]), "wide");
  EXPECT_EQ(text(imported["data"]["config"]["skinId"]), id);
  auto listed = parse_result(acl_skins_list(core, "{}"));
  EXPECT_EQ(listed["data"]["skins"].size(), 10u);
  auto updated = parse_result(acl_skin_update(core, nlohmann::json{{"id", id}, {"name", "夜行者"}, {"model", "slim"}}.dump().c_str()));
  EXPECT_EQ(text(updated["data"]["skin"]["name"]), "夜行者");
  EXPECT_EQ(text(updated["data"]["skin"]["model"]), "slim");
  EXPECT_EQ(text(updated["data"]["config"]["skinId"]), id);
  auto official = parse_result(acl_skin_update(core, "{\"id\":\"steve\",\"model\":\"slim\"}"), 3003);
  EXPECT_EQ(text(official["error"]["code"]), "SKIN_NOT_FOUND");
  auto empty_name = parse_result(acl_skin_update(core, nlohmann::json{{"id", id}, {"model", "wide"}, {"name", "  "}}.dump().c_str()), 1001);
  EXPECT_EQ(text(empty_name["error"]["code"]), "INVALID_ARGUMENT");
  auto bad_model = parse_result(acl_skin_update(core, nlohmann::json{{"id", id}, {"model", "tall"}}.dump().c_str()), 1001);
  EXPECT_EQ(text(bad_model["error"]["code"]), "INVALID_ARGUMENT");
  auto removed = parse_result(acl_skin_remove(core, nlohmann::json{{"id", id}}.dump().c_str()));
  EXPECT_EQ(text(removed["data"]["selected"]), "steve");
  auto reloaded = parse_result(acl_skins_list(core, "{}"));
  EXPECT_EQ(reloaded["data"]["skins"].size(), 9u);
  acl_core_destroy(core);
}

TEST(AclM1Test, VersionListsStaySeparatedByEditionAndSelectionPersists) {
  AclTempRoot temp;
  AclCore* core = create_core(temp);
  ASSERT_NE(core, nullptr);
  parse_result(acl_bootstrap(core, "{}"));
  write_file(temp.root / ".minecraft-Java" / "versions" / "1.21.4" / "1.21.4.json",
             "{\"id\":\"1.21.4\",\"type\":\"release\",\"releaseTime\":\"2024-12-03T10:00:00+00:00\"}");
  write_file(temp.root / ".minecraft-Java" / "versions" / "broken" / "broken.json", "{bad");
  write_file(temp.root / ".minecraft-Bedrock" / "versions" / "1.21.50" / "version.json",
             "{\"id\":\"1.21.50\",\"type\":\"release\"}");

  auto java_list = parse_result(acl_versions_list(core, "{\"edition\":\"java\"}"));
  EXPECT_EQ(java_list["data"]["versions"].size(), 1u);
  EXPECT_EQ(text(java_list["data"]["versions"][0]["id"]), "1.21.4");
  auto bedrock_list = parse_result(acl_versions_list(core, "{\"edition\":\"bedrock\"}"));
  EXPECT_EQ(bedrock_list["data"]["versions"].size(), 1u);
  EXPECT_EQ(text(bedrock_list["data"]["versions"][0]["id"]), "1.21.50");

  auto wrong_edition = parse_result(acl_version_select(core, "{\"edition\":\"java\",\"id\":\"1.21.50\"}"), 3001);
  EXPECT_EQ(text(wrong_edition["error"]["code"]), "VERSION_NOT_FOUND");
  auto selected = parse_result(acl_version_select(core, "{\"edition\":\"java\",\"id\":\"1.21.4\"}"));
  EXPECT_EQ(text(selected["data"]["config"]["selectedJavaVersion"]), "1.21.4");
  auto selected_bedrock = parse_result(acl_version_select(core, "{\"edition\":\"bedrock\",\"id\":\"1.21.50\"}"));
  EXPECT_EQ(text(selected_bedrock["data"]["config"]["selectedBedrockVersion"]), "1.21.50");
  acl_core_destroy(core);

  AclCore* reopened = create_core(temp);
  ASSERT_NE(reopened, nullptr);
  auto reloaded = parse_result(acl_versions_list(reopened, "{\"edition\":\"java\"}"));
  EXPECT_EQ(text(reloaded["data"]["selected"]), "1.21.4");
  acl_core_destroy(reopened);
}

TEST(AclM1Test, LaunchGuardRequiresVersionAndMicrosoftAccountForBedrock) {
  AclTempRoot temp;
  AclCore* core = create_core(temp);
  ASSERT_NE(core, nullptr);
  parse_result(acl_bootstrap(core, "{}"));
  auto missing = parse_result(acl_launch_prepare(core, "{\"edition\":\"java\"}"), 3002);
  EXPECT_EQ(text(missing["error"]["code"]), "VERSION_NOT_SELECTED");

  write_file(temp.root / ".minecraft-Java" / "versions" / "1.21.4" / "1.21.4.json",
             "{\"id\":\"1.21.4\",\"type\":\"release\",\"mainClass\":\"net.minecraft.client.main.Main\",\"libraries\":[]}");
  write_file(temp.root / ".minecraft-Bedrock" / "versions" / "1.21.50" / "version.json",
             "{\"id\":\"1.21.50\",\"type\":\"release\"}");
  parse_result(acl_version_select(core, "{\"edition\":\"java\",\"id\":\"1.21.4\"}"));
  #ifdef _WIN32
  const fs::path guard_java = windows_fake_java();
#else
  const fs::path guard_java = temp.root / "guard-java";
  write_file(guard_java, "#!/bin/sh\nif [ \"$1\" = \"-version\" ]; then printf 'openjdk version \"21.0.8\" 2025-07-15\\n' >&2; exit 0; fi\n");
  fs::permissions(guard_java, fs::perms::owner_all, fs::perm_options::add);
#endif
  parse_result(acl_config_update(core, nlohmann::json{{"javaPath", path_utf8(guard_java)}, {"memoryAuto", false}, {"memoryMb", 2048}}.dump().c_str()));
  auto java_ready = parse_result(acl_launch_prepare(core, "{\"edition\":\"java\"}"));
  EXPECT_TRUE(flag(java_ready["data"]["ready"]));
  EXPECT_EQ(text(java_ready["data"]["javaSource"]), "configured");
  EXPECT_TRUE(flag(java_ready["data"]["launchable"]));
  EXPECT_EQ(text(java_ready["data"]["version"]), "1.21.4");

  parse_result(acl_version_select(core, "{\"edition\":\"bedrock\",\"id\":\"1.21.50\"}"));
  auto bedrock_blocked = parse_result(acl_launch_prepare(core, "{\"edition\":\"bedrock\"}"), 4001);
  EXPECT_EQ(text(bedrock_blocked["error"]["code"]), "MICROSOFT_ACCOUNT_REQUIRED");

  auto accounts = parse_result(acl_accounts_status(core, "{}"));
  EXPECT_FALSE(flag(accounts["data"]["microsoft"]["linked"]));
  EXPECT_TRUE(flag(accounts["data"]["microsoft"]["loginAvailable"]));
  EXPECT_TRUE(flag(accounts["data"]["microsoft"]["oauthConfigured"]));
  EXPECT_NE(text(accounts["data"]["microsoft"]["reason"]).find("浏览器"), std::string::npos);
  acl_core_destroy(core);
}

TEST(AclM1Test, JavaPrepareBuildsClasspathAndArgumentsWithoutLaunching) {
  AclTempRoot temp;
  AclCore* core = create_core(temp);
  ASSERT_NE(core, nullptr);
  parse_result(acl_bootstrap(core, "{}"));
  write_file(temp.root / ".minecraft-Java" / "versions" / "1.21.4" / "1.21.4.json",
             "{\"id\":\"1.21.4\",\"type\":\"release\",\"mainClass\":\"net.minecraft.client.main.Main\","
             "\"assetIndex\":{\"id\":\"17\"},\"libraries\":[{\"name\":\"com.example:demo:1.0\","
             "\"downloads\":{\"artifact\":{\"path\":\"com/example/demo/1.0/demo-1.0.jar\"}}}]}");
  parse_result(acl_version_select(core, "{\"edition\":\"java\",\"id\":\"1.21.4\"}"));
  #ifdef _WIN32
  const fs::path prepare_java = windows_fake_java();
#else
  const fs::path prepare_java = temp.root / "prepare-java";
  write_file(prepare_java, "#!/bin/sh\nprintf 'openjdk version \"21.0.8\" 2025-07-15\\n' >&2\n");
  fs::permissions(prepare_java, fs::perms::owner_all, fs::perm_options::add);
#endif
  parse_result(acl_config_update(core, nlohmann::json{{"memoryMb", 2048}, {"memoryAuto", false}, {"javaPath", path_utf8(prepare_java)}}.dump().c_str()));
  auto prepared = parse_result(acl_java_prepare(core, "{\"username\":\"Steve\"}"));
  EXPECT_EQ(text(prepared["data"]["executable"]), path_utf8(prepare_java));
  EXPECT_EQ(text(prepared["data"]["version"]), "1.21.4");
  std::string joined;
  for (const auto& part : prepared["data"]["args"]) {
    joined += part.get<std::string>() + "\n";
  }
  EXPECT_NE(joined.find("-Xmx2048m"), std::string::npos);
  EXPECT_NE(joined.find("net.minecraft.client.main.Main"), std::string::npos);
  EXPECT_NE(joined.find("com/example/demo/1.0/demo-1.0.jar"), std::string::npos);
  EXPECT_NE(joined.find("1.21.4.jar"), std::string::npos);
  EXPECT_NE(joined.find("--username\nSteve"), std::string::npos);
  EXPECT_NE(joined.find("--assetIndex\n17"), std::string::npos);
#ifdef _WIN32
  EXPECT_NE(joined.find(";"), std::string::npos);
#else
  EXPECT_NE(joined.find(":"), std::string::npos);
#endif
  acl_core_destroy(core);
}

TEST(AclM1Test, JavaCatalogReadsCachedOfficialManifestWithoutNetwork) {
  AclTempRoot temp;
  AclCore* core = create_core(temp);
  ASSERT_NE(core, nullptr);
  parse_result(acl_bootstrap(core, "{}"));
  write_file(temp.root / "ACL" / "cache" / "version_manifest_v2.json",
             "{\"latest\":{\"release\":\"26.4.1\",\"snapshot\":\"26.4.1\"},\"versions\":["
             "{\"id\":\"26.4.1\",\"type\":\"release\",\"releaseTime\":\"2026-12-17T14:36:40+00:00\","
             "\"url\":\"https://piston-meta.mojang.com/v1/packages/26.4.1.json\",\"sha1\":\"0000000000000000000000000000000000000001\"},"
             "{\"id\":\"26.4-snapshot-8\",\"type\":\"snapshot\",\"releaseTime\":\"2026-12-10T10:00:00+00:00\","
             "\"url\":\"https://piston-meta.mojang.com/v1/packages/26.4-snapshot-8.json\",\"sha1\":\"0000000000000000000000000000000000000002\"},"
             "{\"id\":\"1.21.11\",\"type\":\"release\",\"releaseTime\":\"2026-09-01T10:00:00+00:00\","
             "\"url\":\"https://piston-meta.mojang.com/v1/packages/1.21.11.json\",\"sha1\":\"0000000000000000000000000000000000000003\"}]}");
  auto catalog = parse_result(acl_catalog_java(core, "{\"refresh\":false,\"limit\":2}"));
  EXPECT_EQ(text(catalog["data"]["latest"]["release"]), "26.4.1");
  EXPECT_EQ(catalog["data"]["versions"].size(), 2u);
  EXPECT_EQ(text(catalog["data"]["versions"][0]["id"]), "26.4.1");
  auto all = parse_result(acl_catalog_java(core, "{\"limit\":0,\"refresh\":false}"));
  EXPECT_EQ(all["data"]["versions"].size(), 3u);
  auto invalid = parse_result(acl_catalog_java(core, "{\"limit\":-1,\"refresh\":false}"), 1001);
  EXPECT_EQ(text(invalid["error"]["code"]), "INVALID_ARGUMENT");
  acl_core_destroy(core);
}

#ifndef _WIN32
TEST(AclM2Test, JavaInstallDownloadsVerifiesExtractsAndSupportsVersionTools) {
  AclTempRoot temp;
  AclCore* core = create_core(temp);
  ASSERT_NE(core, nullptr);
  parse_result(acl_bootstrap(core, "{}"));
  const fs::path fixture = temp.root / "fixture";
  const fs::path asset_base = fixture / "objects";
  const std::string asset_hash = "9f7bf4f94fb4daebbe12feb94a1e60ccf1a9d492";
  const fs::path client_src = fixture / "client.jar";
  const fs::path library_src = fixture / "fixture-1.0.jar";
  const fs::path asset_index_file = fixture / "fixture-index.json";
  const fs::path meta_path = fixture / "1.0.0-fixture.json";
  const fs::path log_src = fixture / "fixture-log.xml";
  write_file(log_src, "<log4j-configuration/>");
  write_file(client_src, "fixture-client-jar");
  write_file(library_src, "fixture-library-jar");
  write_file(asset_base / "9f" / asset_hash, "fixture-asset");
  write_file(asset_index_file,
             "{\"objects\":{\"test.txt\":{\"hash\":\"9f7bf4f94fb4daebbe12feb94a1e60ccf1a9d492\",\"size\":13}}}");
  std::string meta =
      "{\"id\":\"1.0.0-fixture\",\"type\":\"release\",\"mainClass\":\"net.minecraft.client.main.Main\","
      "\"assetIndex\":{\"id\":\"fixture-index\",\"url\":\"__ASSET_INDEX_URL__\","
      "\"sha1\":\"09035abcada12213de66237adbb250a6bfbe4a2e\",\"size\":86},"
      "\"downloads\":{\"client\":{\"url\":\"__CLIENT_URL__\","
      "\"sha1\":\"9438ae4c74a2f0ba19737d3c101868bf94d4fdce\",\"size\":18}},"
      "\"logging\":{\"client\":{\"argument\":\"-Dlog4j.configurationFile=${path}\","
      "\"file\":{\"id\":\"fixture-log.xml\",\"url\":\"__LOG_URL__\","
      "\"sha1\":\"ca083723a7e45a96a0e44dea268b712b548b372a\",\"size\":22}}},"
      "\"libraries\":[{\"name\":\"com.example:fixture:1.0\",\"downloads\":{\"artifact\":{"
      "\"path\":\"com/example/fixture/1.0/fixture-1.0.jar\",\"url\":\"__LIB_URL__\","
      "\"sha1\":\"9d3c41a82ca40f7978b0c52683920758e9419acf\",\"size\":19}}}],"
      "\"arguments\":{\"jvm\":[\"-Djava.library.path=${natives_directory}\",\"-cp\",\"${classpath}\"],"
      "\"game\":[\"--username\",\"${auth_player_name}\",\"--version\",\"${version_name}\","
      "\"--gameDir\",\"${game_directory}\",\"--assetsDir\",\"${assets_root}\","
      "\"--assetIndex\",\"${assets_index_name}\",\"--uuid\",\"${auth_uuid}\","
      "\"--accessToken\",\"${auth_access_token}\",\"--userType\",\"${user_type}\"]}}";
  const std::string client_url = "file://" + client_src.generic_string();
  const std::string library_url = "file://" + library_src.generic_string();
  const std::string asset_index_url = "file://" + asset_index_file.generic_string();
  const std::string log_url = "file://" + log_src.generic_string();
  meta.replace(meta.find("__LOG_URL__"), std::string("__LOG_URL__").size(), log_url);
  meta.replace(meta.find("__ASSET_INDEX_URL__"), std::string("__ASSET_INDEX_URL__").size(), asset_index_url);
  meta.replace(meta.find("__CLIENT_URL__"), std::string("__CLIENT_URL__").size(), client_url);
  meta.replace(meta.find("__LIB_URL__"), std::string("__LIB_URL__").size(), library_url);
  write_file(meta_path, meta);
  const std::string manifest = nlohmann::json{
      {"latest", {{"release", "1.0.0-fixture"}, {"snapshot", "1.0.0-fixture"}}},
      {"versions", nlohmann::json::array({nlohmann::json{
                      {"id", "1.0.0-fixture"},
                      {"type", "release"},
                      {"url", "file://" + meta_path.generic_string()}, {"sha1", sha1_of_file(meta_path)},
                  }})},
  }.dump();
  write_file(temp.root / "ACL" / "cache" / "version_manifest_v2.json", manifest);
  const std::string asset_base_url = "file://" + asset_base.generic_string();
  setenv("ACL_ASSET_BASE_URL", asset_base_url.c_str(), 1);

  auto installed = parse_result(acl_java_install(core, "{\"id\":\"1.0.0-fixture\"}"));
  EXPECT_TRUE(flag(installed["data"]["verified"]));
  EXPECT_EQ(installed["data"]["libraries"].get<int>(), 1);
  EXPECT_EQ(installed["data"]["assets"].get<int>(), 1);
  const fs::path version_dir = temp.root / ".minecraft-Java" / "versions" / "1.0.0-fixture";
  EXPECT_TRUE(fs::exists(version_dir / "1.0.0-fixture.json"));
  EXPECT_TRUE(fs::exists(version_dir / "1.0.0-fixture.jar"));
  EXPECT_TRUE(fs::exists(temp.root / ".minecraft-Java" / "libraries" / "com" / "example" / "fixture" / "1.0" /
                         "fixture-1.0.jar"));
  EXPECT_TRUE(fs::exists(temp.root / ".minecraft-Java" / "assets" / "indexes" / "fixture-index.json"));
  EXPECT_TRUE(fs::exists(temp.root / ".minecraft-Java" / "assets" / "objects" / "9f" / asset_hash));
  EXPECT_TRUE(fs::exists(temp.root / ".minecraft-Java" / "assets" / "log_configs" / "fixture-log.xml"));
  EXPECT_TRUE(fs::is_directory(version_dir / "natives" / "java"));
  {
    std::ifstream options_input(temp.root / ".minecraft-Java" / "options.txt");
    std::string options_text((std::istreambuf_iterator<char>(options_input)), std::istreambuf_iterator<char>());
    EXPECT_NE(options_text.find("lang:zh_cn"), std::string::npos);
  }

  auto hashed = parse_result(acl_version_hash(core, "{\"edition\":\"java\",\"id\":\"1.0.0-fixture\"}"));
  EXPECT_EQ(text(hashed["data"]["sha1"]), "9438ae4c74a2f0ba19737d3c101868bf94d4fdce");
  EXPECT_EQ(hashed["data"]["bytes"].get<std::uint64_t>(), 18u);
  EXPECT_EQ(hashed["data"]["coreBytes"].get<std::uint64_t>(), 18u);
  EXPECT_GE(hashed["data"]["versionBytes"].get<std::uint64_t>(), 18u);
  EXPECT_GT(hashed["data"]["librariesBytes"].get<std::uint64_t>(), 0u);
  EXPECT_GT(hashed["data"]["assetsBytes"].get<std::uint64_t>(), 0u);
  EXPECT_EQ(hashed["data"]["totalBytes"].get<std::uint64_t>(),
            hashed["data"]["versionBytes"].get<std::uint64_t>() +
                hashed["data"]["librariesBytes"].get<std::uint64_t>() +
                hashed["data"]["assetsBytes"].get<std::uint64_t>());
  EXPECT_FALSE(flag(hashed["data"]["runtimeManaged"]));

  parse_result(acl_version_select(core, "{\"edition\":\"java\",\"id\":\"1.0.0-fixture\"}"));
  auto prepared = parse_result(acl_java_prepare(core, "{}"));
  std::string joined;
  for (const auto& part : prepared["data"]["args"]) {
    joined += part.get<std::string>() + "\n";
  }
  EXPECT_NE(joined.find("--username\nPlayer"), std::string::npos);
  auto bad_offline = parse_result(acl_config_update(core, "{\"offlineUsername\":\"阿默\"}"), 1001);
  EXPECT_EQ(text(bad_offline["error"]["code"]), "INVALID_ARGUMENT");
  auto short_offline = parse_result(acl_config_update(core, "{\"offlineUsername\":\"ab\"}"), 1001);
  EXPECT_EQ(text(short_offline["error"]["code"]), "INVALID_ARGUMENT");
  auto saved_offline = parse_result(acl_config_update(core, "{\"offlineUsername\":\"Offline_1\"}"));
  EXPECT_EQ(text(saved_offline["data"]["config"]["offlineUsername"]), "Offline_1");
  auto prepared_offline = parse_result(acl_java_prepare(core, "{}"));
  std::string offline_joined;
  for (const auto& part : prepared_offline["data"]["args"]) {
    offline_joined += part.get<std::string>() + "\n";
  }
  EXPECT_NE(offline_joined.find("--username\nOffline_1\n"), std::string::npos);
  EXPECT_NE(joined.find("--version\n1.0.0-fixture"), std::string::npos);
  EXPECT_NE(joined.find("--assetIndex\nfixture-index"), std::string::npos);
  EXPECT_NE(joined.find("--accessToken\n0"), std::string::npos);
  EXPECT_NE(joined.find("-Djava.library.path="), std::string::npos);
  EXPECT_NE(joined.find("-Dlog4j.configurationFile=" + path_utf8((temp.root / ".minecraft-Java" / "assets" / "log_configs" /
                                                         "fixture-log.xml"))),
            std::string::npos);

  auto removed = parse_result(acl_version_remove(core, "{\"edition\":\"java\",\"id\":\"1.0.0-fixture\"}"));
  EXPECT_TRUE(flag(removed["data"]["removed"]));
  EXPECT_FALSE(fs::exists(version_dir));
  EXPECT_EQ(text(removed["data"]["config"]["selectedJavaVersion"]), "");
  auto after_remove = parse_result(acl_java_prepare(core, "{}"), 3002);
  EXPECT_EQ(text(after_remove["error"]["code"]), "VERSION_NOT_SELECTED");
  unsetenv("ACL_ASSET_BASE_URL");
  acl_core_destroy(core);
}

TEST(AclM2Test, JavaInstallReusesExistingLocalFiles) {
  AclTempRoot temp;
  const fs::path core_root = temp.root / "game" / "ACL";
  const std::string core_options = nlohmann::json{{"root", path_utf8(core_root)}}.dump();
  AclCore* core = acl_core_create(core_options.c_str());
  ASSERT_NE(core, nullptr);
  parse_result(acl_bootstrap(core, "{}"));
  unsetenv("ACL_RESOURCE_REUSE_ROOTS");
  const fs::path reuse_root = core_root / ".minecraft-Java";
  const std::string asset_hash = "9f7bf4f94fb4daebbe12feb94a1e60ccf1a9d492";
  const std::string index_content =
      "{\"objects\":{\"test.txt\":{\"hash\":\"9f7bf4f94fb4daebbe12feb94a1e60ccf1a9d492\",\"size\":13}}}";
  write_file(reuse_root / "versions" / "_marker" / "version.json", "{}");
  write_file(reuse_root / "versions" / "1.0.0-fixture" / "1.0.0-fixture.jar", "fixture-client-jar");
  write_file(reuse_root / "libraries" / "com" / "example" / "fixture" / "1.0" / "fixture-1.0.jar", "fixture-library-jar");
  write_file(reuse_root / "assets" / "indexes" / "fixture-index.json", index_content);
  write_file(reuse_root / "assets" / "log_configs" / "fixture-log.xml", "<log4j-configuration/>");
  write_file(reuse_root / "assets" / "objects" / "9f" / asset_hash, "fixture-asset");
  const fs::path meta_path = temp.root / "fixture" / "1.0.0-fixture.json";
  const std::string meta =
      "{\"id\":\"1.0.0-fixture\",\"type\":\"release\",\"mainClass\":\"net.minecraft.client.main.Main\","
      "\"assetIndex\":{\"id\":\"fixture-index\",\"url\":\"file:///acl-reuse-missing/index.json\","
      "\"sha1\":\"09035abcada12213de66237adbb250a6bfbe4a2e\",\"size\":86},"
      "\"downloads\":{\"client\":{\"url\":\"file:///acl-reuse-missing/client.jar\","
      "\"sha1\":\"9438ae4c74a2f0ba19737d3c101868bf94d4fdce\",\"size\":18}},"
      "\"logging\":{\"client\":{\"argument\":\"-Dlog4j.configurationFile=${path}\","
      "\"file\":{\"id\":\"fixture-log.xml\",\"url\":\"file:///acl-reuse-missing/fixture-log.xml\","
      "\"sha1\":\"ca083723a7e45a96a0e44dea268b712b548b372a\",\"size\":22}}},"
      "\"libraries\":[{\"name\":\"com.example:fixture:1.0\",\"downloads\":{\"artifact\":{"
      "\"path\":\"com/example/fixture/1.0/fixture-1.0.jar\",\"url\":\"file:///acl-reuse-missing/fixture-1.0.jar\","
      "\"sha1\":\"9d3c41a82ca40f7978b0c52683920758e9419acf\",\"size\":19}}}],"
      "\"arguments\":{\"jvm\":[\"-cp\",\"${classpath}\"],\"game\":[]}}";
  write_file(meta_path, meta);
  const std::string manifest = nlohmann::json{
      {"latest", {{"release", "1.0.0-fixture"}, {"snapshot", "1.0.0-fixture"}}},
      {"versions", nlohmann::json::array({nlohmann::json{{"id", "1.0.0-fixture"},
                                                           {"type", "release"},
                                                           {"url", "file://" + meta_path.generic_string()},
                                                           {"sha1", sha1_of_file(meta_path)}}})},
  }.dump();
  write_file(core_root / "ACL" / "cache" / "version_manifest_v2.json", manifest);
  setenv("ACL_ASSET_BASE_URL", "file:///acl-reuse-missing/objects", 1);
  auto installed = parse_result(acl_java_install(core, "{\"id\":\"1.0.0-fixture\"}"));
  EXPECT_TRUE(flag(installed["data"]["verified"]));
  EXPECT_EQ(installed["data"]["downloadedBytes"].get<std::uint64_t>(), 0u);
  const fs::path version_dir = reuse_root / "versions" / "1.0.0-fixture";
  EXPECT_TRUE(fs::exists(version_dir / "1.0.0-fixture.jar"));
  EXPECT_TRUE(fs::exists(reuse_root / "libraries" / "com" / "example" / "fixture" / "1.0" / "fixture-1.0.jar"));
  EXPECT_TRUE(fs::exists(reuse_root / "assets" / "indexes" / "fixture-index.json"));
  EXPECT_TRUE(fs::exists(reuse_root / "assets" / "log_configs" / "fixture-log.xml"));
  EXPECT_TRUE(fs::exists(reuse_root / "assets" / "objects" / "9f" / asset_hash));
  unsetenv("ACL_ASSET_BASE_URL");
  acl_core_destroy(core);
}

TEST(AclM2Test, JavaInstallDownloadsLargeClientWithParallelRanges) {
  AclTempRoot temp;
  AclCore* core = create_core(temp);
  ASSERT_NE(core, nullptr);
  parse_result(acl_bootstrap(core, "{}"));
  unsetenv("ACL_RESOURCE_REUSE_ROOTS");
  const fs::path fixture = temp.root / "fixture";
  const fs::path asset_base = fixture / "objects";
  const std::string asset_hash = "9f7bf4f94fb4daebbe12feb94a1e60ccf1a9d492";
  const fs::path client_src = fixture / "client.jar";
  const fs::path library_src = fixture / "fixture-1.0.jar";
  const fs::path asset_index_file = fixture / "fixture-index.json";
  const fs::path meta_path = fixture / "1.0.0-fixture.json";
  const fs::path log_src = fixture / "fixture-log.xml";
  std::string large_client(9u * 1024u * 1024u + 123u, 'c');
  large_client[0] = 'x';
  write_file(client_src, large_client);
  const std::string client_sha1 = sha1_of_file(client_src);
  ASSERT_EQ(client_sha1.size(), 40u);
  write_file(log_src, "<log4j-configuration/>");
  write_file(library_src, "fixture-library-jar");
  write_file(asset_base / "9f" / asset_hash, "fixture-asset");
  write_file(asset_index_file,
             "{\"objects\":{\"test.txt\":{\"hash\":\"9f7bf4f94fb4daebbe12feb94a1e60ccf1a9d492\",\"size\":13}}}");
  const int port = 21200 + static_cast<int>(std::chrono::steady_clock::now().time_since_epoch().count() % 800);
  const fs::path server_file = temp.root / "range_server.py";
  write_file(server_file,
             "import os,re,sys\n"
             "from http.server import BaseHTTPRequestHandler,ThreadingHTTPServer\n"
             "root=sys.argv[1]; port=int(sys.argv[2])\n"
             "data=open(os.path.join(root,'client.jar'),'rb').read()\n"
             "class H(BaseHTTPRequestHandler):\n"
             "  protocol_version='HTTP/1.1'\n"
             "  def log_message(self,*a): pass\n"
             "  def do_GET(self):\n"
             "    m=re.match(r'bytes=(\\d+)-(\\d+)',self.headers.get('Range') or '')\n"
             "    if m:\n"
             "      a,b=int(m.group(1)),int(m.group(2)); chunk=data[a:b+1]\n"
             "      self.send_response(206)\n"
             "      self.send_header('Content-Range',f'bytes {a}-{b}/{len(data)}')\n"
             "      self.send_header('Content-Length',str(len(chunk)))\n"
             "      self.end_headers()\n"
             "      self.wfile.write(chunk)\n"
             "    else:\n"
             "      self.send_response(200)\n"
             "      self.send_header('Content-Length',str(len(data)))\n"
             "      self.end_headers()\n"
             "      self.wfile.write(data)\n"
             "ThreadingHTTPServer(('127.0.0.1',port),H).serve_forever()\n");
  const fs::path pid_file = temp.root / "range.pid";
  ASSERT_EQ(std::system(("python3 '" + path_utf8(server_file) + "' '" + path_utf8(fixture) + "' " + std::to_string(port) +
                         " >/dev/null 2>&1 & echo $! > '" + path_utf8(pid_file) + "'").c_str()), 0);
  const std::string client_url = "http://127.0.0.1:" + std::to_string(port) + "/client.jar";
  bool server_ready = false;
  for (int attempt = 0; attempt < 60 && !server_ready; ++attempt) {
    server_ready = std::system(("curl -sS -L --max-time 1 --range 0-0 -D - -o /dev/null '" + client_url +
                                "' 2>/dev/null | grep -qi 'content-range:'").c_str()) == 0;
    if (!server_ready) std::this_thread::sleep_for(std::chrono::milliseconds(100));
  }
  ASSERT_TRUE(server_ready);
  const std::string library_url = "file://" + library_src.generic_string();
  const std::string asset_index_url = "file://" + asset_index_file.generic_string();
  const std::string log_url = "file://" + log_src.generic_string();
  std::string meta =
      "{\"id\":\"1.0.0-fixture\",\"type\":\"release\",\"mainClass\":\"net.minecraft.client.main.Main\","
      "\"assetIndex\":{\"id\":\"fixture-index\",\"url\":\"__ASSET_INDEX_URL__\","
      "\"sha1\":\"09035abcada12213de66237adbb250a6bfbe4a2e\",\"size\":86},"
      "\"downloads\":{\"client\":{\"url\":\"" + client_url + "\","
      "\"sha1\":\"" + client_sha1 + "\",\"size\":" + std::to_string(large_client.size()) + "}},"
      "\"logging\":{\"client\":{\"argument\":\"-Dlog4j.configurationFile=${path}\","
      "\"file\":{\"id\":\"fixture-log.xml\",\"url\":\"__LOG_URL__\","
      "\"sha1\":\"ca083723a7e45a96a0e44dea268b712b548b372a\",\"size\":22}}},"
      "\"libraries\":[{\"name\":\"com.example:fixture:1.0\",\"downloads\":{\"artifact\":{"
      "\"path\":\"com/example/fixture/1.0/fixture-1.0.jar\",\"url\":\"__LIB_URL__\","
      "\"sha1\":\"9d3c41a82ca40f7978b0c52683920758e9419acf\",\"size\":19}}}],"
      "\"arguments\":{\"jvm\":[\"-cp\",\"${classpath}\"],\"game\":[]}}";
  meta.replace(meta.find("__LOG_URL__"), std::string("__LOG_URL__").size(), log_url);
  meta.replace(meta.find("__ASSET_INDEX_URL__"), std::string("__ASSET_INDEX_URL__").size(), asset_index_url);
  meta.replace(meta.find("__LIB_URL__"), std::string("__LIB_URL__").size(), library_url);
  write_file(meta_path, meta);
  const std::string manifest = nlohmann::json{
      {"latest", {{"release", "1.0.0-fixture"}, {"snapshot", "1.0.0-fixture"}}},
      {"versions", nlohmann::json::array({nlohmann::json{{"id", "1.0.0-fixture"},
                                                           {"type", "release"},
                                                           {"url", "file://" + meta_path.generic_string()}, {"sha1", sha1_of_file(meta_path)}}})},
  }.dump();
  write_file(temp.root / "ACL" / "cache" / "version_manifest_v2.json", manifest);
  setenv("ACL_ASSET_BASE_URL", ("file://" + asset_base.generic_string()).c_str(), 1);
  auto installed = parse_result(acl_java_install(core, "{\"id\":\"1.0.0-fixture\"}"));
  EXPECT_TRUE(flag(installed["data"]["verified"]));
  EXPECT_GE(installed["data"]["downloadedBytes"].get<std::uint64_t>(), large_client.size());
  EXPECT_EQ(fs::file_size(temp.root / ".minecraft-Java" / "versions" / "1.0.0-fixture" / "1.0.0-fixture.jar"),
            large_client.size());
  if (fs::exists(pid_file)) {
    std::ifstream pid_in(pid_file);
    int pid = 0;
    pid_in >> pid;
    if (pid > 0) {
      const int kill_status = std::system(("kill " + std::to_string(pid) + " >/dev/null 2>&1").c_str());
      (void)kill_status;
    }
  }
  unsetenv("ACL_ASSET_BASE_URL");
  acl_core_destroy(core);
}

TEST(AclM2Test, JavaInstallCancelRemovesIncompleteVersionDirectory) {
  AclTempRoot temp;
  AclCore* core = create_core(temp);
  ASSERT_NE(core, nullptr);
  parse_result(acl_bootstrap(core, "{}"));
  const fs::path fixture = temp.root / "fixture";
  const fs::path asset_base = fixture / "objects";
  const std::string asset_hash = "9f7bf4f94fb4daebbe12feb94a1e60ccf1a9d492";
  const fs::path library_src = fixture / "fixture-1.0.jar";
  const fs::path asset_index_file = fixture / "fixture-index.json";
  const fs::path meta_path = fixture / "1.0.0-fixture.json";
  const fs::path log_src = fixture / "fixture-log.xml";
  write_file(log_src, "<log4j-configuration/>");
  write_file(fixture / "client.jar", "fixture-client-jar");
  write_file(library_src, "fixture-library-jar");
  write_file(asset_base / "9f" / asset_hash, "fixture-asset");
  write_file(asset_index_file,
             "{\"objects\":{\"test.txt\":{\"hash\":\"9f7bf4f94fb4daebbe12feb94a1e60ccf1a9d492\",\"size\":13}}}");
  const int port = 19600 + static_cast<int>(std::chrono::steady_clock::now().time_since_epoch().count() % 1500);
  const fs::path server_file = temp.root / "slow_server.py";
  write_file(server_file,
             "import os,sys,time\n"
             "from http.server import BaseHTTPRequestHandler,HTTPServer\n"
             "root=sys.argv[1]; port=int(sys.argv[2])\n"
             "data=open(os.path.join(root,'client.jar'),'rb').read()\n"
             "class H(BaseHTTPRequestHandler):\n"
             "  protocol_version='HTTP/1.1'\n"
             "  def log_message(self,*a): pass\n"
             "  def do_GET(self):\n"
             "    time.sleep(6)\n"
             "    self.send_response(200); self.send_header('Content-Length',str(len(data))); self.end_headers()\n"
             "    try: self.wfile.write(data)\n"
             "    except Exception: pass\n"
             "HTTPServer(('127.0.0.1',port),H).serve_forever()\n");
  const fs::path pid_file = temp.root / "slow.pid";
  ASSERT_EQ(std::system(("python3 '" + path_utf8(server_file) + "' '" + path_utf8(fixture) + "' " + std::to_string(port) +
                         " >/dev/null 2>&1 & echo $! > '" + path_utf8(pid_file) + "'").c_str()), 0);
  const std::string client_url = "http://127.0.0.1:" + std::to_string(port) + "/client.jar";
  bool server_ready = false;
  for (int attempt = 0; attempt < 50 && !server_ready; ++attempt) {
    server_ready = std::system(("curl -sS --max-time 1 -o /dev/null '" + client_url + "' >/dev/null 2>&1 || test $? -eq 28").c_str()) == 0;
    if (!server_ready) std::this_thread::sleep_for(std::chrono::milliseconds(100));
  }
  ASSERT_TRUE(server_ready);
  const std::string library_url = "file://" + library_src.generic_string();
  const std::string asset_index_url = "file://" + asset_index_file.generic_string();
  const std::string log_url = "file://" + log_src.generic_string();
  std::string meta =
      "{\"id\":\"1.0.0-fixture\",\"type\":\"release\",\"mainClass\":\"net.minecraft.client.main.Main\","
      "\"assetIndex\":{\"id\":\"fixture-index\",\"url\":\"__ASSET_INDEX_URL__\","
      "\"sha1\":\"09035abcada12213de66237adbb250a6bfbe4a2e\",\"size\":86},"
      "\"downloads\":{\"client\":{\"url\":\"" + client_url + "\","
      "\"sha1\":\"9438ae4c74a2f0ba19737d3c101868bf94d4fdce\",\"size\":18}},"
      "\"logging\":{\"client\":{\"argument\":\"-Dlog4j.configurationFile=${path}\","
      "\"file\":{\"id\":\"fixture-log.xml\",\"url\":\"__LOG_URL__\","
      "\"sha1\":\"ca083723a7e45a96a0e44dea268b712b548b372a\",\"size\":22}}},"
      "\"libraries\":[{\"name\":\"com.example:fixture:1.0\",\"downloads\":{\"artifact\":{"
      "\"path\":\"com/example/fixture/1.0/fixture-1.0.jar\",\"url\":\"__LIB_URL__\","
      "\"sha1\":\"9d3c41a82ca40f7978b0c52683920758e9419acf\",\"size\":19}}}],"
      "\"arguments\":{\"jvm\":[\"-cp\",\"${classpath}\"],\"game\":[]}}";
  meta.replace(meta.find("__LOG_URL__"), std::string("__LOG_URL__").size(), log_url);
  meta.replace(meta.find("__ASSET_INDEX_URL__"), std::string("__ASSET_INDEX_URL__").size(), asset_index_url);
  meta.replace(meta.find("__LIB_URL__"), std::string("__LIB_URL__").size(), library_url);
  write_file(meta_path, meta);
  const std::string manifest = nlohmann::json{
      {"latest", {{"release", "1.0.0-fixture"}, {"snapshot", "1.0.0-fixture"}}},
      {"versions", nlohmann::json::array({nlohmann::json{{"id", "1.0.0-fixture"},
                                                           {"type", "release"},
                                                           {"url", "file://" + meta_path.generic_string()}, {"sha1", sha1_of_file(meta_path)}}})},
  }.dump();
  write_file(temp.root / "ACL" / "cache" / "version_manifest_v2.json", manifest);
  setenv("ACL_ASSET_BASE_URL", ("file://" + asset_base.generic_string()).c_str(), 1);
  const fs::path version_dir = temp.root / ".minecraft-Java" / "versions" / "1.0.0-fixture";
  write_file(version_dir / "1.0.0-fixture.jar.part", "stale-partial");
  AclResult install_result{};
  std::thread installer([&]() { install_result = acl_java_install(core, "{\"id\":\"1.0.0-fixture\"}"); });
  bool waiting = false;
  for (int attempt = 0; attempt < 80 && !waiting; ++attempt) {
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    std::error_code wait_ec;
    waiting = fs::exists(version_dir / "1.0.0-fixture.json", wait_ec);
  }
  EXPECT_TRUE(waiting);
  auto cancelled = parse_result(acl_java_install_cancel(core, "{}"));
  EXPECT_TRUE(flag(cancelled["data"]["cancelled"]));
  installer.join();
  auto result = parse_result(install_result, 6004);
  EXPECT_FALSE(flag(result["ok"]));
  EXPECT_EQ(text(result["error"]["code"]), "CANCELLED");
  EXPECT_FALSE(fs::exists(version_dir));
  if (fs::exists(pid_file)) {
    std::ifstream pid_in(pid_file);
    int pid = 0;
    pid_in >> pid;
    if (pid > 0) { const int kill_status = std::system(("kill " + std::to_string(pid) + " >/dev/null 2>&1").c_str()); (void)kill_status; }
  }
  unsetenv("ACL_ASSET_BASE_URL");
  acl_core_destroy(core);
}

TEST(AclM2Test, JavaLaunchUsesLinkedAccountManifestArgumentsAndProcess) {
  AclTempRoot temp;
  AclCore* core = create_core(temp);
  ASSERT_NE(core, nullptr);
  parse_result(acl_bootstrap(core, "{}"));
  const fs::path version_dir = temp.root / ".minecraft-Java" / "versions" / "26.4.1-test";
  const std::string metadata = R"JSON({
    "id": "26.4.1-test",
    "type": "release",
    "mainClass": "net.minecraft.client.main.Main",
    "assetIndex": {"id": "demo-index"},
    "downloads": {"client": {}},
    "logging": {"client": {"argument": "-Dlog4j.configurationFile=${path}", "file": {"id": "client.xml"}}},
    "libraries": [
      {"name": "com.example:allowed:1.0", "downloads": {"artifact": {"path": "com/example/allowed/1.0/allowed-1.0.jar"}}},
      {"name": "com.example:macos-only:1.0", "rules": [{"action": "allow", "os": {"name": "osx"}}],
       "downloads": {"artifact": {"path": "com/example/macos-only/1.0/macos-only-1.0.jar"}}},
      {"name": "com.example:demo-only:1.0", "rules": [{"action": "allow", "features": {"is_demo_user": true}}],
       "downloads": {"artifact": {"path": "com/example/demo-only/1.0/demo-only-1.0.jar"}}}
    ],
    "arguments": {
      "jvm": ["-Djava.library.path=${natives_directory}/java", "-cp", "${classpath}"],
      "game": ["--username", "${auth_player_name}", "--version", "${version_name}", "--gameDir", "${game_directory}",
               "--assetsDir", "${assets_root}", "--assetIndex", "${assets_index_name}", "--uuid", "${auth_uuid}",
               "--accessToken", "${auth_access_token}", "--clientId", "${clientid}", "--xuid", "${auth_xuid}",
               "--userType", "${user_type}",
               {"rules": [{"action": "allow", "features": {"has_custom_resolution": true}}],
                "value": ["--width", "${resolution_width}", "--height", "${resolution_height}"]}]
    }
  })JSON";
  write_file(version_dir / "26.4.1-test.json", metadata);
  write_file(version_dir / "26.4.1-test.jar", "fixture-client");
  write_file(temp.root / ".minecraft-Java" / "assets" / "log_configs" / "client.xml", "<log4j/>");
  const fs::path fake_java = temp.root / "fake-java";
  write_file(fake_java, R"SH(#!/bin/sh
if [ "$1" = "-version" ]; then
  printf 'openjdk version "21.0.8" 2025-07-15\n' >&2
  exit 0
fi
{ printf 'cwd=%s\n' "$PWD"; for a in "$@"; do printf '%s\n' "$a"; done; } > launched-java.txt
)SH");
  fs::permissions(fake_java, fs::perms::owner_all, fs::perm_options::add);
  parse_result(acl_version_select(core, "{\"edition\":\"java\",\"id\":\"26.4.1-test\"}"));
  write_file(temp.root / "ACL" / "accounts.json",
             "{\"microsoft\":{\"id\":\"11223344556677889900aabbccddeeff\",\"name\":\"Alex\","
             "\"accessToken\":\"official-access-token\",\"refreshToken\":\"official-refresh-token\","
             "\"expiresAt\":9999999999,\"skinUrl\":\"\",\"xuid\":\"2535444412345678\"}}");
  parse_result(acl_config_update(core, nlohmann::json{{"javaPath", path_utf8(fake_java)}, {"memoryAuto", false}, {"memoryMb", 3072}}.dump().c_str()));
  parse_result(acl_config_update(
      core, nlohmann::json{{"jvmArgs", "-XX:+UseG1GC \"-Dacl.custom=hello world\""}}.dump().c_str()));
  parse_result(acl_config_update(
      core, nlohmann::json{{"gameArgs", "--aclGameArg \"hello world\""}, {"gameLanguage", "en_us"},
                           {"processPriority", "low"}, {"autoDownloadJava", false}, {"versionIsolation", true}}.dump().c_str()));

  auto prepared = parse_result(acl_java_prepare(core, "{}"));
  std::string joined;
  for (const auto& part : prepared["data"]["args"]) {
    joined += part.get<std::string>() + "\n";
  }
  EXPECT_NE(joined.find("--username\nAlex\n"), std::string::npos);
  EXPECT_NE(joined.find("--accessToken\nofficial-access-token\n"), std::string::npos);
  EXPECT_NE(joined.find("--uuid\n11223344556677889900aabbccddeeff\n"), std::string::npos);
  EXPECT_NE(joined.find("--xuid\n2535444412345678\n"), std::string::npos);
  EXPECT_NE(joined.find("--userType\nmsa\n"), std::string::npos);
  const int allocated_memory = prepared["data"]["memoryMb"].get<int>();
  EXPECT_GE(allocated_memory, 512);
  EXPECT_LE(allocated_memory, 3072);
  EXPECT_NE(joined.find("-Xmx" + std::to_string(allocated_memory) + "m\n"), std::string::npos);
  EXPECT_NE(joined.find("-XX:+UseG1GC\n"), std::string::npos);
  EXPECT_NE(joined.find("-Dacl.custom=hello world\n"), std::string::npos);
  EXPECT_NE(joined.find("--aclGameArg\nhello world\n"), std::string::npos);
  EXPECT_NE(joined.find("hello world\n"), std::string::npos);
  EXPECT_LT(joined.find("-XX:+UseG1GC\n"), joined.find("net.minecraft.client.main.Main\n"));
  EXPECT_LT(joined.find("-Dacl.custom=hello world\n"), joined.find("net.minecraft.client.main.Main\n"));
  EXPECT_NE(joined.find("-Djava.library.path=" + path_utf8((version_dir / "natives" / "java")) + "\n"), std::string::npos);
  EXPECT_EQ(joined.find("--width"), std::string::npos);
  EXPECT_EQ(joined.find("--demo"), std::string::npos);
  EXPECT_EQ(text(prepared["data"]["gameDirectory"]), path_utf8(version_dir));
  EXPECT_NE(joined.find(path_utf8(version_dir)), std::string::npos);
  {
    std::ifstream options_input(version_dir / "options.txt", std::ios::binary);
    const std::string options_text((std::istreambuf_iterator<char>(options_input)), std::istreambuf_iterator<char>());
    EXPECT_NE(options_text.find("lang:en_us"), std::string::npos);
  }
  EXPECT_NE(joined.find("allowed-1.0.jar"), std::string::npos);
  EXPECT_EQ(joined.find("macos-only-1.0.jar"), std::string::npos);
  EXPECT_EQ(joined.find("demo-only-1.0.jar"), std::string::npos);
  EXPECT_NE(joined.find("-Dlog4j.configurationFile=" + path_utf8((temp.root / ".minecraft-Java" / "assets" / "log_configs" /
                                                         "client.xml")) + "\n"),
            std::string::npos);

  auto launched = parse_result(acl_java_launch(core, "{}"));
  EXPECT_EQ(text(launched["data"]["edition"]), "java");
  EXPECT_EQ(text(launched["data"]["version"]), "26.4.1-test");
  EXPECT_GT(launched["data"]["pid"].get<long long>(), 0);
  const fs::path marker = version_dir / "launched-java.txt";
  bool marker_seen = false;
  for (int attempt = 0; attempt < 80 && !marker_seen; ++attempt) {
    std::this_thread::sleep_for(std::chrono::milliseconds(25));
    std::error_code ec;
    marker_seen = fs::exists(marker, ec);
  }
  ASSERT_TRUE(marker_seen);
  std::ifstream launched_input(marker, std::ios::binary);
  const std::string launched_output((std::istreambuf_iterator<char>(launched_input)), std::istreambuf_iterator<char>());
  EXPECT_NE(launched_output.find("--username\nAlex\n"), std::string::npos);
  EXPECT_NE(launched_output.find("--accessToken\nofficial-access-token\n"), std::string::npos);
  acl_core_destroy(core);
}

TEST(AclM2Test, JavaInstallRejectsHashMismatch) {
  AclTempRoot temp;
  AclCore* core = create_core(temp);
  ASSERT_NE(core, nullptr);
  parse_result(acl_bootstrap(core, "{}"));
  const fs::path fixture = temp.root / "fixture";
  const fs::path client_src = fixture / "client.jar";
  write_file(client_src, "tampered-client");
  const fs::path meta_path = fixture / "bad-fixture.json";
  const std::string meta = nlohmann::json{
      {"id", "bad-fixture"},
      {"type", "release"},
      {"mainClass", "net.minecraft.client.main.Main"},
      {"downloads", {{"client", {{"url", "file://" + client_src.generic_string()},
                                  {"sha1", "0000000000000000000000000000000000000000"},
                                  {"size", 15}}}}},
      {"libraries", nlohmann::json::array()},
  }.dump();
  write_file(meta_path, meta);
  write_file(temp.root / "ACL" / "cache" / "version_manifest_v2.json",
             nlohmann::json{{"latest", {{"release", "bad-fixture"}, {"snapshot", "bad-fixture"}}},
                            {"versions", nlohmann::json::array({nlohmann::json{
                                            {"id", "bad-fixture"},
                                            {"type", "release"},
                                            {"url", "file://" + meta_path.generic_string()}, {"sha1", sha1_of_file(meta_path)},
                                        }})}}
                 .dump());
  setenv("ACL_ASSET_BASE_URL", ("file://" + fixture.generic_string()).c_str(), 1);
  AclResult hash_raw = acl_java_install(core, "{\"id\":\"bad-fixture\"}");
  ASSERT_NE(hash_raw.json, nullptr);
  const nlohmann::json failed = nlohmann::json::parse(hash_raw.json);
  acl_free_string(hash_raw.json);
  EXPECT_TRUE(hash_raw.code == 6002 || hash_raw.code == 6003);
  const std::string code = failed["error"].value("code", "");
  EXPECT_TRUE(code == "DOWNLOAD_FAILED" || code == "HASH_MISMATCH");
  EXPECT_FALSE(fs::exists(temp.root / ".minecraft-Java" / "versions" / "bad-fixture" / "bad-fixture.jar"));
  acl_core_destroy(core);
}

TEST(AclM2Test, JavaDetectParsesConfiguredRuntimeAndHandlesMissingRuntime) {
  AclTempRoot temp;
  AclCore* core = create_core(temp);
  ASSERT_NE(core, nullptr);
  parse_result(acl_bootstrap(core, "{}"));
  const fs::path fake_java = temp.root / "fake-java";
  write_file(fake_java, "#!/bin/sh\nprintf 'openjdk version \"21.0.8\" 2025-07-15\\n' >&2\n");
  fs::permissions(fake_java, fs::perms::owner_all, fs::perm_options::add);
  const std::string java_config = nlohmann::json{{"javaPath", path_utf8(fake_java)}}.dump();
  parse_result(acl_config_update(core, java_config.c_str()));
  auto detected = parse_result(acl_java_detect(core, "{}"));
  EXPECT_TRUE(flag(detected["data"]["available"]));
  EXPECT_EQ(text(detected["data"]["version"]), "21.0.8");
  EXPECT_EQ(detected["data"]["major"].get<int>(), 21);
  parse_result(acl_config_update(core, "{\"javaPath\":\"/nonexistent/java-bin\"}"));
  auto missing = parse_result(acl_java_detect(core, "{}"));
  EXPECT_FALSE(flag(missing["data"]["available"]));
  EXPECT_EQ(missing["data"]["major"].get<int>(), 0);
  acl_core_destroy(core);
}
#endif

TEST(AclM2Test, OAuthClientConfigurationAndDeviceCodeValidation) {
  AclTempRoot temp;
  AclCore* core = create_core(temp);
  ASSERT_NE(core, nullptr);
  parse_result(acl_bootstrap(core, "{}"));
  auto preset = parse_result(acl_accounts_status(core, "{}"));
  EXPECT_TRUE(flag(preset["data"]["microsoft"]["oauthConfigured"]));
  auto invalid = parse_result(acl_config_update(core, "{\"oauthClientId\":\"bad id!\"}"), 1001);
  EXPECT_EQ(text(invalid["error"]["code"]), "INVALID_ARGUMENT");
  auto valid = parse_result(acl_config_update(core, "{\"oauthClientId\":\"11111111-2222-3333-4444-555555555555\"}"));
  EXPECT_EQ(text(valid["data"]["config"]["oauthClientId"]), "11111111-2222-3333-4444-555555555555");
  auto reset = parse_result(acl_config_update(core, "{\"oauthClientId\":\"\"}"));
  EXPECT_EQ(text(reset["data"]["config"]["oauthClientId"]), "ff17b208-0c8f-4003-9070-5a2e102caf62");
  auto status = parse_result(acl_accounts_status(core, "{}"));
  EXPECT_TRUE(flag(status["data"]["microsoft"]["oauthConfigured"]));
  EXPECT_TRUE(flag(status["data"]["microsoft"]["loginAvailable"]));
  EXPECT_FALSE(flag(status["data"]["microsoft"]["linked"]));
  EXPECT_NE(text(status["data"]["microsoft"]["reason"]).find("浏览器"), std::string::npos);
  auto bad_poll = parse_result(acl_account_poll_microsoft(core, "{}"), 1001);
  EXPECT_EQ(text(bad_poll["error"]["code"]), "INVALID_ARGUMENT");
  auto signed_out = parse_result(acl_account_signout(core, "{}"));
  EXPECT_FALSE(flag(signed_out["data"]["microsoft"]["linked"]));
  acl_core_destroy(core);
}

TEST(AclM2Test, PkceAuthorizationBuildsLoopbackUrlAndValidatesState) {
  AclTempRoot temp;
  AclCore* core = create_core(temp);
  ASSERT_NE(core, nullptr);
  parse_result(acl_bootstrap(core, "{}"));
  auto builtin = parse_result(acl_account_begin_authorization(core, "{\"redirectUri\":\"http://localhost:53682\"}"));
  EXPECT_NE(text(builtin["data"]["authUrl"]).find("client_id=ff17b208-0c8f-4003-9070-5a2e102caf62"), std::string::npos);
  parse_result(acl_config_update(core, "{\"oauthClientId\":\"11111111-2222-3333-4444-555555555555\"}"));
  auto bad_redirect = parse_result(acl_account_begin_authorization(core, "{\"redirectUri\":\"https://evil.example/cb\"}"), 1001);
  EXPECT_EQ(text(bad_redirect["error"]["code"]), "INVALID_ARGUMENT");
  auto begun = parse_result(acl_account_begin_authorization(core, "{\"redirectUri\":\"http://localhost:53682\"}"));
  const std::string auth_url = text(begun["data"]["authUrl"]);
  EXPECT_EQ(auth_url.rfind("https://login.microsoftonline.com/consumers/oauth2/v2.0/authorize?", 0), 0u);
  EXPECT_NE(auth_url.find("response_type=code"), std::string::npos);
  EXPECT_NE(auth_url.find("code_challenge_method=S256"), std::string::npos);
  EXPECT_NE(auth_url.find("redirect_uri=http%3A%2F%2Flocalhost%3A53682"), std::string::npos);
  EXPECT_NE(auth_url.find("client_id=11111111-2222-3333-4444-555555555555"), std::string::npos);
  EXPECT_NE(auth_url.find("scope=XboxLive.signin%20offline_access"), std::string::npos);
  const std::string state_marker = "&state=";
  const std::size_t state_begin = auth_url.find(state_marker);
  ASSERT_NE(state_begin, std::string::npos);
  const std::string state = auth_url.substr(state_begin + state_marker.size(), 22);
  const std::string challenge_marker = "&code_challenge=";
  const std::size_t challenge_begin = auth_url.find(challenge_marker);
  ASSERT_NE(challenge_begin, std::string::npos);
  const std::string challenge = auth_url.substr(challenge_begin + challenge_marker.size(), 43);
  EXPECT_EQ(challenge.size(), 43u);
  EXPECT_EQ(challenge.find('='), std::string::npos);
  EXPECT_EQ(challenge.find('+'), std::string::npos);
  EXPECT_EQ(challenge.find('/'), std::string::npos);
  EXPECT_NE(state.size(), 0u);
  const std::string bad_state_request = nlohmann::json{{"code", "one-time-code"}, {"state", "wrong-state"}}.dump();
  auto bad_state = parse_result(acl_account_complete_authorization(core, bad_state_request.c_str()), 4003);
  EXPECT_EQ(text(bad_state["error"]["code"]), "MICROSOFT_AUTH_FAILED");
  EXPECT_NE(text(bad_state["error"]["message"]).find("状态校验"), std::string::npos);
  auto replay = parse_result(acl_account_complete_authorization(core, bad_state_request.c_str()), 4003);
  EXPECT_EQ(text(replay["error"]["code"]), "MICROSOFT_AUTH_FAILED");
  acl_core_destroy(core);
}

TEST(AclM2Test, BedrockLaunchRequiresMicrosoftAccountAndInstalledExecutable) {
  AclTempRoot temp;
  AclCore* core = create_core(temp);
  ASSERT_NE(core, nullptr);
  parse_result(acl_bootstrap(core, "{}"));
  const fs::path version_dir = temp.root / ".minecraft-Bedrock" / "versions" / "1.21.50";
  write_file(version_dir / "version.json", "{\"id\":\"1.21.50\",\"type\":\"release\"}");
  parse_result(acl_version_select(core, "{\"edition\":\"bedrock\",\"id\":\"1.21.50\"}"));
  auto blocked = parse_result(acl_launch_prepare(core, "{\"edition\":\"bedrock\"}"), 4001);
  EXPECT_EQ(text(blocked["error"]["code"]), "MICROSOFT_ACCOUNT_REQUIRED");
  write_file(temp.root / "ACL" / "accounts.json",
             "{\"microsoft\":{\"id\":\"0123456789abcdef0123456789abcdef\",\"name\":\"Steve\","
             "\"accessToken\":\"token\",\"refreshToken\":\"refresh\",\"expiresAt\":9999999999,"
             "\"skinUrl\":\"\",\"xuid\":\"2535\"}}");
  #ifdef _WIN32
  auto ready = parse_result(acl_launch_prepare(core, "{\"edition\":\"bedrock\"}"));
  EXPECT_TRUE(flag(ready["data"]["ready"]));
  EXPECT_TRUE(flag(ready["data"]["requiresMicrosoftAccount"]));
  EXPECT_EQ(text(ready["data"]["account"]["name"]), "Steve");
  auto missing_exe = parse_result(acl_bedrock_launch(core, "{}"), 5004);
  EXPECT_EQ(text(missing_exe["error"]["code"]), "BEDROCK_NOT_INSTALLED");
#else
  AclResult prepare_bedrock{};
  try {
    prepare_bedrock = acl_launch_prepare(core, "{\"edition\":\"bedrock\"}");
  } catch (...) {
    throw;
  }
  EXPECT_TRUE(prepare_bedrock.code == 5005 || prepare_bedrock.code == 5006);
  if (prepare_bedrock.json != nullptr) {
    const nlohmann::json parsed = nlohmann::json::parse(prepare_bedrock.json);
    const std::string code = parsed["error"].value("code", "");
    EXPECT_TRUE(code == "COMPATIBILITY_LAYER_REQUIRED" || code == "COMPATIBILITY_UNSUPPORTED");
    acl_free_string(prepare_bedrock.json);
  }
  AclResult launch_bedrock = acl_bedrock_launch(core, "{}");
  EXPECT_TRUE(launch_bedrock.code == 5005 || launch_bedrock.code == 5006);
  if (launch_bedrock.json != nullptr) {
    const nlohmann::json parsed = nlohmann::json::parse(launch_bedrock.json);
    const std::string code = parsed["error"].value("code", "");
    EXPECT_TRUE(code == "COMPATIBILITY_LAYER_REQUIRED" || code == "COMPATIBILITY_UNSUPPORTED");
    acl_free_string(launch_bedrock.json);
  }
#endif
  acl_core_destroy(core);
}

}
TEST(AclM3Test, PersonalizationConfigPersistsAndRejectsInvalidValues) {
  AclTempRoot temp;
  AclCore* first = create_core(temp);
  ASSERT_NE(first, nullptr);
  auto boot = parse_result(acl_bootstrap(first, "{}"));
  EXPECT_EQ(text(boot["data"]["config"]["theme"]), "white");
  EXPECT_EQ(text(boot["data"]["config"]["backgroundImage"]), "");
  EXPECT_EQ(text(boot["data"]["config"]["iconTheme"]), "fluent");
  const std::string wallpaper = "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAQAAAC1HAwCAAAAC0lEQVR42mP8/x8AAusB9Y9ZQmcAAAAASUVORK5CYII=";
  auto updated = parse_result(acl_config_update(
      first, nlohmann::json{{"theme", "ink"}, {"iconTheme", "color"}, {"backgroundImage", wallpaper}}.dump().c_str()));
  EXPECT_EQ(text(updated["data"]["config"]["theme"]), "ink");
  EXPECT_EQ(text(updated["data"]["config"]["iconTheme"]), "color");
  EXPECT_EQ(text(updated["data"]["config"]["backgroundImage"]), wallpaper);
  acl_core_destroy(first);

  AclCore* second = create_core(temp);
  ASSERT_NE(second, nullptr);
  auto loaded = parse_result(acl_config_get(second, "{}"));
  EXPECT_EQ(text(loaded["data"]["config"]["theme"]), "ink");
  EXPECT_EQ(text(loaded["data"]["config"]["iconTheme"]), "color");
  EXPECT_EQ(text(loaded["data"]["config"]["backgroundImage"]), wallpaper);
  auto cleared = parse_result(acl_config_update(second, "{\"backgroundImage\":\"\",\"theme\":\"sky\"}"));
  EXPECT_EQ(text(cleared["data"]["config"]["backgroundImage"]), "");
  EXPECT_EQ(text(cleared["data"]["config"]["theme"]), "sky");
  auto bad_theme = parse_result(acl_config_update(second, "{\"theme\":\"neon\"}"), 1001);
  EXPECT_EQ(text(bad_theme["error"]["code"]), "INVALID_ARGUMENT");
  auto bad_icon = parse_result(acl_config_update(second, "{\"iconTheme\":\"emoji\"}"), 1001);
  EXPECT_EQ(text(bad_icon["error"]["code"]), "INVALID_ARGUMENT");
  auto bad_image = parse_result(acl_config_update(second, "{\"backgroundImage\":\"javascript:alert(1)\"}"), 1001);
  EXPECT_EQ(text(bad_image["error"]["code"]), "INVALID_ARGUMENT");
  auto not_image = parse_result(acl_config_update(second, "{\"backgroundImage\":\"data:text/html;base64,AAAA\"}"), 1001);
  EXPECT_EQ(text(not_image["error"]["code"]), "INVALID_ARGUMENT");
  std::string huge = "data:image/png;base64,";
  huge.append(2 * 1024 * 1024, 'A');
  auto too_large = parse_result(acl_config_update(second, nlohmann::json{{"backgroundImage", huge}}.dump().c_str()), 1001);
  EXPECT_EQ(text(too_large["error"]["code"]), "INVALID_ARGUMENT");
  acl_core_destroy(second);
}

#include <atomic>
#include <array>
#include <cstring>
#include <set>
#ifndef _WIN32
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace {

const std::string kFixtureServerContent = "fixture-server-jar-content";
const std::string kFixtureServerSha1 = "3b0c4b21f1c62add04f6c35f651a4c9c3cfdf2b2";

void write_server_fixture(const AclTempRoot& temp, const std::string& id, const std::string& content,
                          const std::string& sha1, bool include_downloads = true) {
  const fs::path version_dir = temp.root / ".minecraft-Java" / "versions" / id;
  write_file(version_dir / (id + ".jar"), "client-placeholder");
  nlohmann::json metadata = {
      {"id", id},
      {"type", "release"},
      {"javaVersion", {{"major", 21}}},
  };
  if (include_downloads) {
    const fs::path server_fixture = temp.root / "fixtures" / (id + "-server.jar");
    write_file(server_fixture, content);
    metadata["downloads"] = {
        {"server",
         {{"url", "file://" + server_fixture.generic_string()},
          {"sha1", sha1},
          {"size", content.size()}}},
    };
  }
  write_file(version_dir / (id + ".json"), metadata.dump(2));
}

#ifndef _WIN32
int reserve_udp_port() {
  const int handle = socket(AF_INET, SOCK_DGRAM, 0);
  if (handle < 0) {
    return 0;
  }
  sockaddr_in address{};
  address.sin_family = AF_INET;
  address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  address.sin_port = 0;
  if (bind(handle, reinterpret_cast<sockaddr*>(&address), sizeof(address)) != 0) {
    ::close(handle);
    return 0;
  }
  socklen_t length = sizeof(address);
  if (getsockname(handle, reinterpret_cast<sockaddr*>(&address), &length) != 0) {
    ::close(handle);
    return 0;
  }
  const int port = static_cast<int>(ntohs(address.sin_port));
  ::close(handle);
  return port;
}

int reserve_tcp_port() {
  const int handle = socket(AF_INET, SOCK_STREAM, 0);
  if (handle < 0) {
    return 0;
  }
  int reuse = 1;
  setsockopt(handle, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
  sockaddr_in address{};
  address.sin_family = AF_INET;
  address.sin_addr.s_addr = htonl(INADDR_ANY);
  address.sin_port = 0;
  if (bind(handle, reinterpret_cast<sockaddr*>(&address), sizeof(address)) != 0) {
    ::close(handle);
    return 0;
  }
  socklen_t length = sizeof(address);
  if (getsockname(handle, reinterpret_cast<sockaddr*>(&address), &length) != 0) {
    ::close(handle);
    return 0;
  }
  const int port = static_cast<int>(ntohs(address.sin_port));
  ::close(handle);
  return port;
}
#endif

}

TEST(AclM3bTest, MultiplayerRoomsAndFriendsPersistAndValidate) {
  AclTempRoot temp;
  AclCore* first = create_core(temp);
  ASSERT_NE(first, nullptr);
  parse_result(acl_bootstrap(first, "{}"));
  auto overview = parse_result(acl_multiplayer_overview(first, "{}"));
  EXPECT_TRUE(overview["data"]["rooms"].empty());
  EXPECT_TRUE(overview["data"]["friends"].empty());
  EXPECT_TRUE(flag(overview["data"]["capabilities"]["lanDiscovery"]["available"]));
  EXPECT_TRUE(flag(overview["data"]["capabilities"]["stun"]["available"]));
  EXPECT_TRUE(flag(overview["data"]["capabilities"]["ceramic"]["available"]));
  EXPECT_FALSE(flag(overview["data"]["capabilities"]["turnRelay"]["available"]));
  EXPECT_FALSE(flag(overview["data"]["capabilities"]["protocolBridge"]["available"]));
  EXPECT_EQ(overview["data"]["lanPort"].get<int>(), 4445);
  EXPECT_FALSE(text(overview["data"]["localAddress"]).empty());

  auto empty_name = parse_result(acl_multiplayer_room_save(first, "{\"name\":\"   \",\"edition\":\"java\"}"), 1001);
  EXPECT_EQ(text(empty_name["error"]["code"]), "INVALID_ARGUMENT");
  auto bad_port = parse_result(acl_multiplayer_room_save(first, "{\"name\":\"x\",\"edition\":\"java\",\"port\":70000}"), 1001);
  EXPECT_EQ(text(bad_port["error"]["code"]), "INVALID_ARGUMENT");
  auto bad_visibility =
      parse_result(acl_multiplayer_room_save(first, "{\"name\":\"x\",\"edition\":\"java\",\"visibility\":\"secret\"}"), 1001);
  EXPECT_EQ(text(bad_visibility["error"]["code"]), "INVALID_ARGUMENT");
  auto bad_address =
      parse_result(acl_multiplayer_room_save(first, "{\"name\":\"x\",\"edition\":\"java\",\"address\":\"bad host\"}"), 1001);
  EXPECT_EQ(text(bad_address["error"]["code"]), "INVALID_ARGUMENT");

  auto saved = parse_result(acl_multiplayer_room_save(
      first, nlohmann::json{{"name", "周末生存"}, {"edition", "java"}, {"host", "Steve"}, {"address", "192.168.1.20"},
                            {"port", 25565}, {"visibility", "friends"}, {"note", "晚上八点开"}}.dump().c_str()));
  const std::string room_id = text(saved["data"]["room"]["id"]);
  EXPECT_FALSE(room_id.empty());
  EXPECT_EQ(text(saved["data"]["room"]["source"]), "local");
  EXPECT_EQ(saved["data"]["rooms"].size(), 1u);

  auto friend_one = parse_result(acl_multiplayer_friend_save(first, "{\"name\":\"小满\",\"note\":\"同桌\"}"));
  EXPECT_EQ(friend_one["data"]["friends"].size(), 1u);
  auto friend_dup = parse_result(acl_multiplayer_friend_save(first, "{\"name\":\"小满\",\"note\":\"周末一起玩\"}"));
  EXPECT_EQ(friend_dup["data"]["friends"].size(), 1u);
  EXPECT_EQ(text(friend_dup["data"]["friends"][0]["note"]), "周末一起玩");
  auto bad_friend = parse_result(acl_multiplayer_friend_save(first, "{\"name\":\"\"}"), 1001);
  EXPECT_EQ(text(bad_friend["error"]["code"]), "INVALID_ARGUMENT");
  acl_core_destroy(first);

  AclCore* second = create_core(temp);
  ASSERT_NE(second, nullptr);
  parse_result(acl_bootstrap(second, "{}"));
  auto reloaded = parse_result(acl_multiplayer_overview(second, "{}"));
  EXPECT_EQ(reloaded["data"]["rooms"].size(), 1u);
  EXPECT_EQ(text(reloaded["data"]["rooms"][0]["name"]), "周末生存");
  EXPECT_EQ(reloaded["data"]["rooms"][0]["port"].get<int>(), 25565);
  EXPECT_EQ(text(reloaded["data"]["friends"][0]["name"]), "小满");

  auto updated = parse_result(acl_multiplayer_room_save(
      second, nlohmann::json{{"id", room_id}, {"name", "周末基岩生存"}, {"edition", "bedrock"}, {"port", 19132}}.dump().c_str()));
  EXPECT_EQ(text(updated["data"]["room"]["id"]), room_id);
  EXPECT_EQ(text(updated["data"]["room"]["name"]), "周末基岩生存");
  EXPECT_EQ(text(updated["data"]["room"]["host"]), "Steve");
  EXPECT_EQ(text(updated["data"]["room"]["address"]), "192.168.1.20");
  EXPECT_EQ(updated["data"]["rooms"].size(), 1u);

  auto missing_room = parse_result(acl_multiplayer_room_remove(second, "{\"id\":\"room-missing\"}"), 8001);
  EXPECT_EQ(text(missing_room["error"]["code"]), "ROOM_NOT_FOUND");
  auto removed_room = parse_result(acl_multiplayer_room_remove(second, nlohmann::json{{"id", room_id}}.dump().c_str()));
  EXPECT_TRUE(flag(removed_room["data"]["removed"]));
  EXPECT_TRUE(removed_room["data"]["rooms"].empty());

  auto missing_friend = parse_result(acl_multiplayer_friend_remove(second, "{\"name\":\"不存在\"}"), 8002);
  EXPECT_EQ(text(missing_friend["error"]["code"]), "FRIEND_NOT_FOUND");
  auto removed_friend = parse_result(acl_multiplayer_friend_remove(second, "{\"name\":\"小满\"}"));
  EXPECT_TRUE(flag(removed_friend["data"]["removed"]));
  EXPECT_TRUE(removed_friend["data"]["friends"].empty());
  acl_core_destroy(second);
}

#ifndef _WIN32
TEST(AclM3bTest, MultiplayerLanScanDiscoversJavaMulticastWorlds) {
  AclTempRoot temp;
  AclCore* core = create_core(temp);
  ASSERT_NE(core, nullptr);
  parse_result(acl_bootstrap(core, "{}"));
  const int port = reserve_udp_port();
  ASSERT_GT(port, 0);
  std::atomic<bool> sender_ready{false};
  std::thread sender([port, &sender_ready]() {
    sender_ready.store(true);
    std::this_thread::sleep_for(std::chrono::milliseconds(180));
    const int handle = socket(AF_INET, SOCK_DGRAM, 0);
    if (handle < 0) {
      return;
    }
    sockaddr_in target{};
    target.sin_family = AF_INET;
    target.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    target.sin_port = htons(static_cast<std::uint16_t>(port));
    const std::string first = "[MOTD]小满的生存世界[/MOTD][AD]54321[/AD]";
    const std::string second = "[MOTD]Creative Test[/MOTD][AD]54322[/AD]";
    const std::string invalid = "not-a-lan-payload";
    sendto(handle, invalid.data(), invalid.size(), 0, reinterpret_cast<sockaddr*>(&target), sizeof(target));
    for (int repeat = 0; repeat < 2; ++repeat) {
      sendto(handle, first.data(), first.size(), 0, reinterpret_cast<sockaddr*>(&target), sizeof(target));
      sendto(handle, second.data(), second.size(), 0, reinterpret_cast<sockaddr*>(&target), sizeof(target));
      std::this_thread::sleep_for(std::chrono::milliseconds(40));
    }
    ::close(handle);
  });
  const std::string request = nlohmann::json{{"timeoutMs", 800}, {"port", port}}.dump();
  auto scanned = parse_result(acl_multiplayer_scan_lan(core, request.c_str()));
  sender.join();
  EXPECT_EQ(scanned["data"]["rooms"].size(), 2u);
  EXPECT_EQ(scanned["data"]["port"].get<int>(), port);
  EXPECT_FALSE(text(scanned["data"]["localAddress"]).empty());
  std::set<int> ports;
  for (const auto& room : scanned["data"]["rooms"]) {
    ports.insert(room["port"].get<int>());
    EXPECT_EQ(text(room["edition"]), "java");
    EXPECT_EQ(text(room["source"]), "lan");
    EXPECT_EQ(text(room["address"]), "127.0.0.1");
  }
  EXPECT_TRUE(ports.count(54321) == 1);
  EXPECT_TRUE(ports.count(54322) == 1);
  auto bad_timeout = parse_result(acl_multiplayer_scan_lan(core, "{\"timeoutMs\":20}"), 1001);
  EXPECT_EQ(text(bad_timeout["error"]["code"]), "INVALID_ARGUMENT");
  acl_core_destroy(core);
}

TEST(AclM3bTest, MultiplayerStunProbeParsesXorMappedAddressAndTimesOut) {
  AclTempRoot temp;
  AclCore* core = create_core(temp);
  ASSERT_NE(core, nullptr);
  parse_result(acl_bootstrap(core, "{}"));
  const int server_socket = socket(AF_INET, SOCK_DGRAM, 0);
  ASSERT_GE(server_socket, 0);
  sockaddr_in server_address{};
  server_address.sin_family = AF_INET;
  server_address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  server_address.sin_port = 0;
  ASSERT_EQ(bind(server_socket, reinterpret_cast<sockaddr*>(&server_address), sizeof(server_address)), 0);
  socklen_t server_length = sizeof(server_address);
  ASSERT_EQ(getsockname(server_socket, reinterpret_cast<sockaddr*>(&server_address), &server_length), 0);
  const int server_port = static_cast<int>(ntohs(server_address.sin_port));
  std::thread responder([server_socket]() {
    unsigned char request[128] = {};
    sockaddr_in client{};
    socklen_t client_length = sizeof(client);
    const ssize_t received = recvfrom(server_socket, request, sizeof(request), 0, reinterpret_cast<sockaddr*>(&client), &client_length);
    if (received < 20 || request[0] != 0x00 || request[1] != 0x01) {
      return;
    }
    std::array<unsigned char, 32> response{};
    response[0] = 0x01;
    response[1] = 0x01;
    response[2] = 0x00;
    response[3] = 0x0C;
    response[4] = 0x21;
    response[5] = 0x12;
    response[6] = 0xA4;
    response[7] = 0x42;
    std::memcpy(response.data() + 8, request + 8, 12);
    response[20] = 0x00;
    response[21] = 0x20;
    response[22] = 0x00;
    response[23] = 0x08;
    response[24] = 0x00;
    response[25] = 0x01;
    const std::uint16_t xor_port = static_cast<std::uint16_t>(41283 ^ 0x2112);
    response[26] = static_cast<unsigned char>((xor_port >> 8) & 0xff);
    response[27] = static_cast<unsigned char>(xor_port & 0xff);
    response[28] = static_cast<unsigned char>(203 ^ 0x21);
    response[29] = static_cast<unsigned char>(0 ^ 0x12);
    response[30] = static_cast<unsigned char>(113 ^ 0xA4);
    response[31] = static_cast<unsigned char>(24 ^ 0x42);
    sendto(server_socket, response.data(), response.size(), 0, reinterpret_cast<sockaddr*>(&client), client_length);
  });
  const std::string request = nlohmann::json{{"server", "127.0.0.1:" + std::to_string(server_port)}, {"timeoutMs", 1500}}.dump();
  auto probed = parse_result(acl_multiplayer_probe_stun(core, request.c_str()));
  responder.join();
  EXPECT_EQ(text(probed["data"]["mappedAddress"]), "203.0.113.24");
  EXPECT_EQ(probed["data"]["mappedPort"].get<int>(), 41283);
  EXPECT_EQ(text(probed["data"]["localAddress"]), "127.0.0.1");
  EXPECT_GT(probed["data"]["localPort"].get<int>(), 0);
  EXPECT_GE(probed["data"]["latencyMs"].get<long long>(), 0);
  auto bad_server = parse_result(acl_multiplayer_probe_stun(core, "{\"server\":\"bad server!\"}"), 1001);
  EXPECT_EQ(text(bad_server["error"]["code"]), "INVALID_ARGUMENT");
  const std::string silent_request = nlohmann::json{{"server", "127.0.0.1:" + std::to_string(server_port)}, {"timeoutMs", 250}}.dump();
  auto timed_out = parse_result(acl_multiplayer_probe_stun(core, silent_request.c_str()), 8003);
  EXPECT_EQ(text(timed_out["error"]["code"]), "STUN_FAILED");
  EXPECT_NE(text(timed_out["error"]["message"]).find("超时"), std::string::npos);
  ::close(server_socket);
  acl_core_destroy(core);
}
#endif

TEST(AclM3bTest, ServerPrepareDownloadsVerifiedJarAndRejectsLoaders) {
  AclTempRoot temp;
  AclCore* core = create_core(temp);
  ASSERT_NE(core, nullptr);
  parse_result(acl_bootstrap(core, "{}"));
  write_server_fixture(temp, "1.21.4", kFixtureServerContent, kFixtureServerSha1);
  auto prepared = parse_result(acl_server_prepare(core, "{\"id\":\"1.21.4\"}"));
  EXPECT_TRUE(flag(prepared["data"]["jarInstalled"]));
  EXPECT_TRUE(flag(prepared["data"]["downloaded"]));
  EXPECT_TRUE(flag(prepared["data"]["supported"]));
  EXPECT_EQ(text(prepared["data"]["kind"]), "vanilla");
  EXPECT_FALSE(flag(prepared["data"]["eulaAccepted"]));
  EXPECT_EQ(prepared["data"]["jarBytes"].get<std::uint64_t>(), kFixtureServerContent.size());
  const fs::path server_dir = temp.root / ".minecraft-Java" / "servers" / "1.21.4";
  std::ifstream jar(server_dir / "server.jar", std::ios::binary);
  const std::string jar_content((std::istreambuf_iterator<char>(jar)), std::istreambuf_iterator<char>());
  EXPECT_EQ(jar_content, kFixtureServerContent);
  EXPECT_TRUE(fs::exists(server_dir / "server.properties"));
  auto prepared_again = parse_result(acl_server_prepare(core, "{\"id\":\"1.21.4\"}"));
  EXPECT_FALSE(flag(prepared_again["data"]["downloaded"]));

  write_server_fixture(temp, "fabric-loader-1.21.4", kFixtureServerContent, kFixtureServerSha1);
  auto loader = parse_result(acl_server_prepare(core, "{\"id\":\"fabric-loader-1.21.4\"}"), 9009);
  EXPECT_EQ(text(loader["error"]["code"]), "SERVER_LOADER_UNSUPPORTED");

  write_server_fixture(temp, "26.4.1", "", "", false);
  auto missing_server = parse_result(acl_server_prepare(core, "{\"id\":\"26.4.1\"}"), 9001);
  EXPECT_EQ(text(missing_server["error"]["code"]), "SERVER_NOT_AVAILABLE");

  write_server_fixture(temp, "bad-hash", "tampered-server", kFixtureServerSha1);
  auto hash_failed = parse_result(acl_server_prepare(core, "{\"id\":\"bad-hash\"}"), 6003);
  EXPECT_EQ(text(hash_failed["error"]["code"]), "HASH_MISMATCH");

  auto unknown = parse_result(acl_server_prepare(core, "{\"id\":\"missing\"}"), 3001);
  EXPECT_EQ(text(unknown["error"]["code"]), "VERSION_NOT_FOUND");
  auto path_escape = parse_result(acl_server_prepare(core, "{\"id\":\"../escape\"}"), 1001);
  EXPECT_EQ(text(path_escape["error"]["code"]), "INVALID_ARGUMENT");
  acl_core_destroy(core);
}

TEST(AclM3bTest, ServerConfigureWritesPropertiesAutoPortAndEula) {
  AclTempRoot temp;
  AclCore* core = create_core(temp);
  ASSERT_NE(core, nullptr);
  parse_result(acl_bootstrap(core, "{}"));
  write_server_fixture(temp, "1.21.4", kFixtureServerContent, kFixtureServerSha1);
  parse_result(acl_server_prepare(core, "{\"id\":\"1.21.4\"}"));
  auto configured = parse_result(acl_server_configure(
      core, nlohmann::json{{"id", "1.21.4"}, {"acceptEula", true}, {"autoPort", true}, {"motd", "ACL 测试服"},
                           {"maxPlayers", 8}, {"viewDistance", 12}, {"simulationDistance", 8}, {"difficulty", "normal"},
                           {"gamemode", "creative"}, {"onlineMode", false}, {"pvp", false}, {"allowNether", false},
                           {"whiteList", true}, {"levelName", "world_acl"}}.dump().c_str()));
  EXPECT_TRUE(flag(configured["data"]["eulaAccepted"]));
  const int chosen_port = configured["data"]["port"].get<int>();
  EXPECT_GE(chosen_port, 25565);
  EXPECT_EQ(text(configured["data"]["properties"]["motd"]), "ACL 测试服");
  EXPECT_EQ(configured["data"]["properties"]["maxPlayers"].get<int>(), 8);
  EXPECT_EQ(configured["data"]["properties"]["viewDistance"].get<int>(), 12);
  EXPECT_EQ(text(configured["data"]["properties"]["difficulty"]), "normal");
  EXPECT_EQ(text(configured["data"]["properties"]["gamemode"]), "creative");
  EXPECT_FALSE(flag(configured["data"]["properties"]["onlineMode"]));
  EXPECT_FALSE(flag(configured["data"]["properties"]["pvp"]));
  EXPECT_FALSE(flag(configured["data"]["properties"]["allowNether"]));
  EXPECT_TRUE(flag(configured["data"]["properties"]["whiteList"]));
  EXPECT_EQ(text(configured["data"]["properties"]["levelName"]), "world_acl");
  EXPECT_TRUE(text(configured["data"]["address"]).find(":" + std::to_string(chosen_port)) != std::string::npos);

  const fs::path server_dir = temp.root / ".minecraft-Java" / "servers" / "1.21.4";
  std::ifstream properties_file(server_dir / "server.properties");
  const std::string properties_text((std::istreambuf_iterator<char>(properties_file)), std::istreambuf_iterator<char>());
  EXPECT_NE(properties_text.find("motd=ACL 测试服"), std::string::npos);
  EXPECT_NE(properties_text.find("online-mode=false"), std::string::npos);
  std::ifstream eula_file(server_dir / "eula.txt");
  const std::string eula_text((std::istreambuf_iterator<char>(eula_file)), std::istreambuf_iterator<char>());
  EXPECT_NE(eula_text.find("eula=true"), std::string::npos);

  auto bad_difficulty = parse_result(acl_server_configure(core, "{\"id\":\"1.21.4\",\"difficulty\":\"nightmare\"}"), 1001);
  EXPECT_EQ(text(bad_difficulty["error"]["code"]), "INVALID_ARGUMENT");
  auto bad_players = parse_result(acl_server_configure(core, "{\"id\":\"1.21.4\",\"maxPlayers\":0}"), 1001);
  EXPECT_EQ(text(bad_players["error"]["code"]), "INVALID_ARGUMENT");
  auto bad_level = parse_result(acl_server_configure(core, "{\"id\":\"1.21.4\",\"levelName\":\"../evil\"}"), 1001);
  EXPECT_EQ(text(bad_level["error"]["code"]), "INVALID_ARGUMENT");
  auto bad_port = parse_result(acl_server_configure(core, "{\"id\":\"1.21.4\",\"port\":80}"), 1001);
  EXPECT_EQ(text(bad_port["error"]["code"]), "INVALID_ARGUMENT");
#ifndef _WIN32
  const int occupied_port = reserve_tcp_port();
  ASSERT_GT(occupied_port, 0);
  const int listener = socket(AF_INET, SOCK_STREAM, 0);
  ASSERT_GE(listener, 0);
  sockaddr_in bind_address{};
  bind_address.sin_family = AF_INET;
  bind_address.sin_addr.s_addr = htonl(INADDR_ANY);
  bind_address.sin_port = htons(static_cast<std::uint16_t>(occupied_port));
  ASSERT_EQ(bind(listener, reinterpret_cast<sockaddr*>(&bind_address), sizeof(bind_address)), 0);
  const std::string occupied_request = nlohmann::json{{"id", "1.21.4"}, {"port", occupied_port}}.dump();
  auto occupied = parse_result(acl_server_configure(core, occupied_request.c_str()), 9008);
  EXPECT_EQ(text(occupied["error"]["code"]), "PORT_UNAVAILABLE");
  ::close(listener);
#endif
  auto status = parse_result(acl_server_status(core, "{\"id\":\"1.21.4\"}"));
  EXPECT_FALSE(flag(status["data"]["running"]));
  EXPECT_TRUE(flag(status["data"]["jarInstalled"]));
  EXPECT_EQ(text(status["data"]["properties"]["levelName"]), "world_acl");
  acl_core_destroy(core);
}

TEST(AclM3bTest, ServerBackupCreatesTarAndRotates) {
  AclTempRoot temp;
  AclCore* core = create_core(temp);
  ASSERT_NE(core, nullptr);
  parse_result(acl_bootstrap(core, "{}"));
  write_server_fixture(temp, "1.21.4", kFixtureServerContent, kFixtureServerSha1);
  parse_result(acl_server_prepare(core, "{\"id\":\"1.21.4\"}"));
  auto empty_backup = parse_result(acl_server_backup(core, "{\"id\":\"1.21.4\"}"));
  EXPECT_FALSE(flag(empty_backup["data"]["created"]));
  EXPECT_TRUE(empty_backup["data"]["backup"].is_null());
  EXPECT_NE(text(empty_backup["data"]["reason"]).find("world"), std::string::npos);

  const fs::path server_dir = temp.root / ".minecraft-Java" / "servers" / "1.21.4";
  write_file(server_dir / "world" / "level.dat", "level-data");
  write_file(server_dir / "world" / "region" / "r.0.0.mca", std::string(900, 'r'));
  auto created = parse_result(acl_server_backup(core, "{\"id\":\"1.21.4\"}"));
  EXPECT_TRUE(flag(created["data"]["created"]));
  EXPECT_EQ(created["data"]["backup"]["files"].get<int>(), 2);
  EXPECT_EQ(text(created["data"]["backup"]["name"]).rfind("backup-", 0), 0u);
  const fs::path archive = server_dir / "backups" / text(created["data"]["backup"]["name"]);
  ASSERT_TRUE(fs::exists(archive));
  EXPECT_GE(fs::file_size(archive), 2048u);
  {
    std::ifstream archive_input(archive, std::ios::binary);
    std::array<char, 512> header{};
    archive_input.read(header.data(), static_cast<std::streamsize>(header.size()));
    const std::string header_name(header.data(), strnlen(header.data(), 100));
    EXPECT_EQ(header_name, "world/level.dat");
    EXPECT_EQ(std::string(header.data() + 257, 5), "ustar");
  }
  EXPECT_EQ(created["data"]["backups"].size(), 1u);

  for (int index = 0; index < 6; ++index) {
    parse_result(acl_server_backup(core, "{\"id\":\"1.21.4\"}"));
  }
  auto status = parse_result(acl_server_status(core, "{\"id\":\"1.21.4\"}"));
  EXPECT_EQ(status["data"]["backups"].size(), 5u);
  EXPECT_EQ(status["data"]["backupRetention"].get<int>(), 5);
  acl_core_destroy(core);
}

#ifndef _WIN32
TEST(AclM3bTest, ServerStartStopManagesProcessAndWritesLogs) {
  AclTempRoot temp;
  AclCore* core = create_core(temp);
  ASSERT_NE(core, nullptr);
  parse_result(acl_bootstrap(core, "{}"));
  write_server_fixture(temp, "1.21.4", kFixtureServerContent, kFixtureServerSha1);
  const fs::path server_dir = temp.root / ".minecraft-Java" / "servers" / "1.21.4";
  const fs::path fake_java = temp.root / "fake-java";
  write_file(fake_java, R"SH(#!/bin/sh
if [ "$1" = "-version" ]; then
  printf 'openjdk version "25.0.1" 2025-10-21\n' >&2
  exit 0
fi
{ printf 'cwd=%s\n' "$PWD"; for a in "$@"; do printf '%s\n' "$a"; done; } > server-args.txt
printf 'Starting minecraft server version 1.21.4\n'
printf 'Done (1.234s)! For help, type "help"\n'
while true; do sleep 1; done
)SH");
  fs::permissions(fake_java, fs::perms::owner_all, fs::perm_options::add);
  const std::string java_config = nlohmann::json{{"javaPath", path_utf8(fake_java)}, {"memoryMb", 1536}}.dump();
  parse_result(acl_config_update(core, java_config.c_str()));
  parse_result(acl_server_prepare(core, "{\"id\":\"1.21.4\"}"));
  auto needs_eula = parse_result(acl_server_start(core, "{\"id\":\"1.21.4\"}"), 9003);
  EXPECT_EQ(text(needs_eula["error"]["code"]), "EULA_NOT_ACCEPTED");

  parse_result(acl_config_update(core, "{\"javaPath\":\"/nonexistent/acl-java\"}"));
  auto missing_java = parse_result(acl_server_start(core, "{\"id\":\"1.21.4\",\"acceptEula\":true}"), 5001);
  EXPECT_EQ(text(missing_java["error"]["code"]), "JAVA_NOT_FOUND");
  parse_result(acl_config_update(core, java_config.c_str()));

  auto configured = parse_result(acl_server_configure(core, "{\"id\":\"1.21.4\",\"autoPort\":true,\"levelName\":\"world\"}"));
  EXPECT_TRUE(flag(configured["data"]["eulaAccepted"]));
  write_file(server_dir / "world" / "level.dat", "pre-start-world");
  auto started = parse_result(acl_server_start(core, "{\"id\":\"1.21.4\"}"));
  const long long pid = started["data"]["pid"].get<long long>();
  EXPECT_GT(pid, 0);
  EXPECT_TRUE(flag(started["data"]["running"]));
  EXPECT_FALSE(started["data"]["backup"].is_null());
  EXPECT_EQ(started["data"]["backup"]["files"].get<int>(), 1);

  auto already = parse_result(acl_server_start(core, "{\"id\":\"1.21.4\"}"), 9004);
  EXPECT_EQ(text(already["error"]["code"]), "SERVER_ALREADY_RUNNING");

  std::string log_tail;
  std::string args_text;
  for (int attempt = 0; attempt < 80; ++attempt) {
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    std::error_code ec;
    if (fs::exists(server_dir / "server-args.txt", ec) && fs::exists(server_dir / "logs" / "acl-console.log", ec)) {
      std::ifstream args_input(server_dir / "server-args.txt", std::ios::binary);
      args_text.assign((std::istreambuf_iterator<char>(args_input)), std::istreambuf_iterator<char>());
      auto status = parse_result(acl_server_status(core, "{\"id\":\"1.21.4\"}"));
      log_tail = text(status["data"]["logTail"]);
      if (!args_text.empty() && log_tail.find("Done") != std::string::npos) {
        break;
      }
    }
  }
  EXPECT_NE(args_text.find("-Xmx1536M\n"), std::string::npos);
  EXPECT_NE(args_text.find("-jar\nserver.jar\nnogui\n"), std::string::npos);
  EXPECT_NE(args_text.find("cwd=" + path_utf8(server_dir) + "\n"), std::string::npos);
  EXPECT_NE(log_tail.find("Done (1.234s)"), std::string::npos);
  auto status = parse_result(acl_server_status(core, "{\"id\":\"1.21.4\"}"));
  EXPECT_TRUE(flag(status["data"]["running"]));
  EXPECT_EQ(status["data"]["pid"].get<long long>(), pid);
  EXPECT_TRUE(text(status["data"]["address"]).find(":" + std::to_string(status["data"]["port"].get<int>())) != std::string::npos);

  auto stopped = parse_result(acl_server_stop(core, "{\"id\":\"1.21.4\"}"));
  EXPECT_TRUE(flag(stopped["data"]["stopped"]));
  auto after_stop = parse_result(acl_server_status(core, "{\"id\":\"1.21.4\"}"));
  EXPECT_FALSE(flag(after_stop["data"]["running"]));
  auto stop_again = parse_result(acl_server_stop(core, "{\"id\":\"1.21.4\"}"), 9005);
  EXPECT_EQ(text(stop_again["error"]["code"]), "SERVER_NOT_RUNNING");
  acl_core_destroy(core);
}

TEST(AclM1Test, BedrockDirectInstallRequiresAccountResolvesCatalogAndDownloadsFromCdn) {
  AclTempRoot temp;
  AclCore* core = create_core(temp);
  ASSERT_NE(core, nullptr);
  parse_result(acl_bootstrap(core, "{}"));
  write_file(temp.root / "ACL" / "cache" / "bedrockPatchNotes.json",
             "{\"version\":1,\"entries\":[{\"version\":\"26.70\",\"title\":\"26.70 - The Deep Freeze\",\"date\":\"2026-12-08\",\"image\":{\"url\":\"/v2/images/deepfreezebedrock540x540.jpg\"}},{\"version\":\"1.21.114\",\"title\":\"1.21.114\",\"date\":\"2025-10-16\",\"image\":{\"url\":\"/v2/images/1.21.114.jpg\"}}]}");
  const fs::path fixture = temp.root / "fixture";
  const std::string payload(9000, 'A');
  write_file(fixture / "Microsoft.MinecraftUWP_1.26.7003.0_x64__8wekyb3d8bbwe.msixvc", payload);
  write_file(fixture / "Microsoft.MinecraftUWP_1.21.11401.0_x64__8wekyb3d8bbwe.Appx", payload);
  const int port = 19000 + static_cast<int>(std::chrono::steady_clock::now().time_since_epoch().count() % 2000);
  const fs::path pid_file = temp.root / "http.pid";
  const std::string server_cmd = "(cd '" + path_utf8(fixture) + "' && exec python3 -m http.server " + std::to_string(port) +
                                 " --bind 127.0.0.1 >/dev/null 2>&1) & echo $! > '" + path_utf8(pid_file) + "'";
  ASSERT_EQ(std::system(server_cmd.c_str()), 0);
  const std::string package_url = "http://127.0.0.1:" + std::to_string(port) + "/Microsoft.MinecraftUWP_1.26.7003.0_x64__8wekyb3d8bbwe.msixvc";
  const std::string uwp_url = "http://127.0.0.1:" + std::to_string(port) + "/Microsoft.MinecraftUWP_1.21.11401.0_x64__8wekyb3d8bbwe.Appx";
  bool server_ready = false;
  for (int attempt = 0; attempt < 40 && !server_ready; ++attempt) {
    server_ready = std::system(("curl -fsS --max-time 1 --range 0-0 -o /dev/null '" + package_url + "' >/dev/null 2>&1").c_str()) == 0;
    if (!server_ready) {
      std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
  }
  ASSERT_TRUE(server_ready);
  write_file(temp.root / "ACL" / "cache" / "bedrock_gdk_links.json",
             nlohmann::json{{"release", {{"1.26.70.3", {package_url}}, {"1.21.114.0", {uwp_url}}}}, {"preview", nlohmann::json::object()}}.dump());
  write_file(temp.root / "ACL" / "cache" / "bedrock_mcappx.json", "{\"From_mcappx.com\":{}}");
  auto catalog = parse_result(acl_catalog_bedrock(core, "{}"));
  const auto& catalog_rows = catalog["data"]["versions"];
  ASSERT_FALSE(catalog_rows.empty());
  bool found_downloadable_114 = false;
  bool has_unavailable = false;
  for (const auto& row : catalog_rows) {
    if (text(row["id"]) == "1.21.114") {
      found_downloadable_114 = true;
      EXPECT_TRUE(flag(row["directInstall"]));
      EXPECT_EQ(text(row["packageName"]), "Microsoft.MinecraftUWP_1.21.11401.0_x64__8wekyb3d8bbwe.Appx");
      EXPECT_EQ(text(row["packageFamilyName"]), "Microsoft.MinecraftUWP_8wekyb3d8bbwe");
    }
    if (!row.value("directInstall", false)) {
      has_unavailable = true;
    }
  }
  EXPECT_TRUE(found_downloadable_114);
  EXPECT_FALSE(has_unavailable);

  auto blocked = parse_result(acl_bedrock_game_install(core, "{\"id\":\"26.70\"}"), 4001);
  EXPECT_EQ(text(blocked["error"]["code"]), "MICROSOFT_ACCOUNT_REQUIRED");
  write_file(temp.root / "ACL" / "accounts.json",
             "{\"microsoft\":{\"id\":\"0123456789abcdef0123456789abcdef\",\"name\":\"Steve\","
             "\"accessToken\":\"token\",\"refreshToken\":\"refresh\",\"expiresAt\":9999999999,"
             "\"skinUrl\":\"\",\"xuid\":\"2535\"}}");
  auto missing = parse_result(acl_bedrock_game_install(core, "{\"id\":\"1.21.90\"}"), 5004);
  EXPECT_EQ(text(missing["error"]["code"]), "BEDROCK_PACKAGE_NOT_FOUND");

  auto installed = parse_result(acl_bedrock_game_install(core, "{\"id\":\"1.21.114\"}"));
  EXPECT_TRUE(flag(installed["data"]["installed"]));
  EXPECT_EQ(text(installed["data"]["gdkVersion"]), "1.21.114.0");
  EXPECT_EQ(installed["data"]["downloadedBytes"].get<int>(), 9000);
  const fs::path version_dir = temp.root / ".minecraft-Bedrock" / "versions" / "1.21.114";
  EXPECT_TRUE(fs::is_regular_file(version_dir / "Microsoft.MinecraftUWP_1.21.11401.0_x64__8wekyb3d8bbwe.Appx"));
  EXPECT_TRUE(fs::is_regular_file(version_dir / "version.json"));
  auto versions = parse_result(acl_versions_list(core, "{\"edition\":\"bedrock\"}"));
  ASSERT_EQ(versions["data"]["versions"].size(), 1u);
  EXPECT_EQ(text(versions["data"]["versions"][0]["id"]), "1.21.114");
  EXPECT_TRUE(flag(versions["data"]["versions"][0]["directInstall"]));
  EXPECT_TRUE(flag(versions["data"]["versions"][0]["hasExecutable"]));
  parse_result(acl_version_select(core, "{\"edition\":\"bedrock\",\"id\":\"1.21.114\"}"));
  auto selected = parse_result(acl_config_get(core, "{}"));
  EXPECT_EQ(text(selected["data"]["config"]["selectedBedrockVersion"]), "1.21.114");

  const std::string kill_cmd = "kill $(cat '" + path_utf8(pid_file) + "') >/dev/null 2>&1 || true";
  const int kill_rc = std::system(kill_cmd.c_str());
  (void)kill_rc;
  acl_core_destroy(core);
}
#endif

TEST(AclM1Test, OfflineCapesSupportBuiltinsImportSelectRemoveAndPersist) {
  AclTempRoot temp;
  AclCore* core = create_core(temp);
  ASSERT_NE(core, nullptr);
  parse_result(acl_bootstrap(core, "{}"));
  auto listed = parse_result(acl_capes_list(core, "{}"));
  const std::size_t initial_cape_count = listed["data"]["capes"].size();
  ASSERT_GE(initial_cape_count, 6u);
  EXPECT_EQ(text(listed["data"]["selected"]), "");
  EXPECT_EQ(text(listed["data"]["capes"][0]["id"]), "builtin-redstone");
  EXPECT_TRUE(text(listed["data"]["capes"][0]["url"]).rfind("data:image/png;base64,", 0) == 0 ||
              text(listed["data"]["capes"][0]["url"]) == "/capes/builtin-redstone.png");
  auto selected = parse_result(acl_cape_select(core, "{\"id\":\"builtin-diamond\"}"));
  EXPECT_EQ(text(selected["data"]["selected"]), "builtin-diamond");
  EXPECT_EQ(text(selected["data"]["config"]["capeId"]), "builtin-diamond");
  const std::string cape_png = "iVBORw0KGgoAAAANSUhEUgAAAEAAAAAgCAYAAACinX6EAAAJmElEQVR4nBXQkbIqCgAAwAMPgiAIgiAIgiAIgiAIgiAIgiAIgiAIgiAIgiAIgiAIgiAIgiAIgiAIgiAIgiAIgmbu22B/YP/+/tb//iNAkBBhIkSJESdBkhRpMmTJkadAkRJlKlSpUadBkxZtOnTp0WfAkBFjJkyZMWfBkhVrNmzZsefAkRNnLly5cefBkxdvPnz5+wsIIECQEGEiRIkRJ0GSFGkyZMmRp0CREmUqVKlRp0GTFm06dOnRZ8CQEWMmTJkxZ8GSFWs2bNmx58CRE2cuXLlx58GTF28+fAO/gJAAAgQJESZClBhxEiRJkSZDlhx5ChQpUaZClRp1GjRp0aZDlx59BgwZMWbClBlzFixZsWbDlh17Dhw5cebClRt3Hjx58ebDN/QLiAggQJAQYSJEiREnQZIUaTJkyZGnQJESZSpUqVGnQZMWbTp06dFnwJARYyZMmTFnwZIVazZs2bHnwJETZy5cuXHnwZMXbz58I7+AmAACBAkRJkKUGHESJEmRJkOWHHkKFClRpkKVGnUaNGnRpkOXHn0GDBkxZsKUGXMWLFmxZsOWHXsOHDlx5sKVG3cePHnx5sM39gtICCBAkBBhIkSJESdBkhRpMmTJkadAkRJlKlSpUadBkxZtOnTp0WfAkBFjJkyZMWfBkhVrNmzZsefAkRNnLly5cefBkxdvPnwTv4CUAAIECREmQpQYcRIkSZEmQ5YceQoUKVGmQpUadRo0adGmQ5cefQYMGTFmwpQZcxYsWbFmw5Ydew4cOXHmwpUbdx48efHmwzf1C8gIIECQEGEiRIkRJ0GSFGkyZMmRp0CREmUqVKlRp0GTFm06dOnRZ8CQEWMmTJkxZ8GSFWs2bNmx58CRE2cuXLlx58GTF28+fDO/gJwAAgQJESZClBhxEiRJkSZDlhx5ChQpUaZClRp1GjRp0aZDlx59BgwZMWbClBlzFixZsWbDlh17Dhw5cebClRt3Hjx58ebDN/cLKAggQJAQYSJEiREnQZIUaTJkyZGnQJESZSpUqVGnQZMWbTp06dFnwJARYyZMmTFnwZIVazZs2bHnwJETZy5cuXHnwZMXbz58C7+AkgACBAkRJkKUGHESJEmRJkOWHHkKFClRpkKVGnUaNGnRpkOXHn0GDBkxZsKUGXMWLFmxZsOWHXsOHDlx5sKVG3cePHnx5sO39AuoCCBAkBBhIkSJESdBkhRpMmTJkadAkRJlKlSpUadBkxZtOnTp0WfAkBFjJkyZMWfBkhVrNmzZsefAkRNnLly5cefBkxdvPnwrv4CaAAIECREmQpQYcRIkSZEmQ5YceQoUKVGmQpUadRo0adGmQ5cefQYMGTFmwpQZcxYsWbFmw5Ydew4cOXHmwpUbdx48efHmw7f2C2gIIECQEGEiRIkRJ0GSFGkyZMmRp0CREmUqVKlRp0GTFm06dOnRZ8CQEWMmTJkxZ8GSFWs2bNmx58CRE2cuXLlx58GTF28+fBu/gJYAAgQJESZClBhxEiRJkSZDlhx5ChQpUaZClRp1GjRp0aZDlx59BgwZMWbClBlzFixZsWbDlh17Dhw5cebClRt3Hjx58ebDt/UL6AggQJAQYSJEiREnQZIUaTJkyZGnQJESZSpUqVGnQZMWbTp06dFnwJARYyZMmTFnwZIVazZs2bHnwJETZy5cuXHnwZMXbz58O7+AngACBAkRJkKUGHESJEmRJkOWHHkKFClRpkKVGnUaNGnRpkOXHn0GDBkxZsKUGXMWLFmxZsOWHXsOHDlx5sKVG3cePHnx5sO39wsYCCBAkBBhIkSJESdBkhRpMmTJkadAkRJlKlSpUadBkxZtOnTp0WfAkBFjJkyZMWfBkhVrNmzZsefAkRNnLly5cefBkxdvPnwHv4CRAAIECREmQpQYcRIkSZEmQ5YceQoUKVGmQpUadRo0adGmQ5cefQYMGTFmwpQZcxYsWbFmw5Ydew4cOXHmwpUbdx48efHmw3f0C5gIIECQEGEiRIkRJ0GSFGkyZMmRp0CREmUqVKlRp0GTFm06dOnRZ8CQEWMmTJkxZ8GSFWs2bNmx58CRE2cuXLlx58GTF28+fCe/gJkAAgQJESZClBhxEiRJkSZDlhx5ChQpUaZClRp1GjRp0aZDlx59BgwZMWbClBlzFixZsWbDlh17Dhw5cebClRt3Hjx58ebDd/YLWAggQJAQYSJEiREnQZIUaTJkyZGnQJESZSpUqVGnQZMWbTp06dFnwJARYyZMmTFnwZIVazZs2bHnwJETZy5cuXHnwZMXbz58F7+AlQACBAkRJkKUGHESJEmRJkOWHHkKFClRpkKVGnUaNGnRpkOXHn0GDBkxZsKUGXMWLFmxZsOWHXsOHDlx5sKVG3cePHnx5sN39QvYCCBAkBBhIkSJESdBkhRpMmTJkadAkRJlKlSpUadBkxZtOnTp0WfAkBFjJkyZMWfBkhVrNmzZsefAkRNnLly5cefBkxdvPnw3v4CdAAIECREmQpQYcRIkSZEmQ5YceQoUKVGmQpUadRo0adGmQ5cefQYMGTFmwpQZcxYsWbFmw5Ydew4cOXHmwpUbdx48efHmw3f3CzgIIECQEGEiRIkRJ0GSFGkyZMmRp0CREmUqVKlRp0GTFm06dOnRZ8CQEWMmTJkxZ8GSFWs2bNmx58CRE2cuXLlx58GTF28+fA+/gJMAAgQJESZClBhxEiRJkSZDlhx5ChQpUaZClRp1GjRp0aZDlx59BgwZMWbClBlzFixZsWbDlh17Dhw5cebClRt3Hjx58ebD9/QLuAggQJAQYSJEiREnQZIUaTJkyZGnQJESZSpUqVGnQZMWbTp06dFnwJARYyZMmTFnwZIVazZs2bHnwJETZy5cuXHnwZMXbz58L7+AmwACBAkRJkKUGHESJEmRJkOWHHkKFClRpkKVGnUaNGnRpkOXHn0GDBkxZsKUGXMWLFmxZsOWHXsOHDlx5sKVG3cePHnx5sP39gt4CCBAkBBhIkSJESdBkhRpMmTJkadAkRJlKlSpUadBkxZtOnTp0WfAkBFjJkyZMWfBkhVrNmzZsefAkRNnLly5cefBkxdvPnwfv4CXAAIECREmQpQYcRIkSZEmQ5YceQoUKVGmQpUadRo0adGmQ5cefQYMGTFmwpQZcxYsWbFmw5Ydew4cOXHmwpUbdx48efHmw/f1C/gIIECQEGEiRIkRJ0GSFGkyZMmRp0CREmUqVKlRp0GTFm06dOnRZ8CQEWMmTJkxZ8GSFWs2bNmx58CRE2cuXLlx58GTF28+fPkfn25pPOn/pUUAAAAASUVORK5CYII=";
  auto imported = parse_result(acl_cape_import(
      core, nlohmann::json{{"name", "暮色披风"}, {"dataUrl", "data:image/png;base64," + cape_png}}.dump().c_str()));
  const std::string custom_id = text(imported["data"]["imported"]);
  EXPECT_EQ(custom_id.rfind("offline-", 0), 0u);
  EXPECT_EQ(text(imported["data"]["selected"]), custom_id);
  EXPECT_EQ(imported["data"]["capes"].size(), initial_cape_count + 1u);
  EXPECT_TRUE(fs::is_regular_file(temp.root / "ACL" / "capes" / (custom_id + ".png")));

  acl_core_destroy(core);
  AclCore* second = create_core(temp);
  ASSERT_NE(second, nullptr);
  parse_result(acl_bootstrap(second, "{}"));
  auto after_reload = parse_result(acl_config_get(second, "{}"));
  EXPECT_EQ(text(after_reload["data"]["config"]["capeId"]), custom_id);
  auto listed_again = parse_result(acl_capes_list(second, "{}"));
  EXPECT_EQ(text(listed_again["data"]["selected"]), custom_id);
  EXPECT_EQ(listed_again["data"]["capes"].size(), initial_cape_count + 1u);
  const std::string bad_cape =
      "iVBORw0KGgoAAAANSUhEUgAAAEAAAABACAYAAACqaXHeAAAAeUlEQVR42u3QMRHAMAwEQSNJbRACGzgBYS5yWHyhLa6/2fW8X0erbAsAAAAAAAAAAAAAAAAAAAAYCbA7WmUDAAAAAAAAAAAAAAAAAAAAJgKcfyJaZQMAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAGAFwO4aIO3AibpwAAAABJRU5ErkJggg==";
  auto invalid = parse_result(acl_cape_import(second, nlohmann::json{{"name", "Bad"}, {"dataUrl", "data:image/png;base64," + bad_cape}}.dump().c_str()), 1001);
  EXPECT_EQ(text(invalid["error"]["code"]), "INVALID_ARGUMENT");
  auto removed = parse_result(acl_cape_remove(second, nlohmann::json{{"id", custom_id}}.dump().c_str()));
  EXPECT_EQ(text(removed["data"]["selected"]), "");
  EXPECT_EQ(removed["data"]["capes"].size(), initial_cape_count);
  EXPECT_FALSE(fs::exists(temp.root / "ACL" / "capes" / (custom_id + ".png")));
  acl_core_destroy(second);
}

#ifndef _WIN32
TEST(AclM1Test, MicrosoftProfileSkinAndCapeSyncWithApiAndCachesSkin) {
  AclTempRoot temp;
  AclCore* core = create_core(temp);
  ASSERT_NE(core, nullptr);
  parse_result(acl_bootstrap(core, "{}"));
  auto unlinked = parse_result(acl_accounts_status(core, "{}"));
  EXPECT_FALSE(flag(unlinked["data"]["microsoft"]["linked"]));
  EXPECT_TRUE(unlinked["data"]["microsoft"]["profile"]["skin"].is_null());

  const std::string skin_png =
      "iVBORw0KGgoAAAANSUhEUgAAAEAAAABACAYAAACqaXHeAAAAeUlEQVR42u3QMRHAMAwEQSNJbRACGzgBYS5yWHyhLa6/2fW8X0erbAsAAAAAAAAAAAAAAAAAAAAYCbA7WmUDAAAAAAAAAAAAAAAAAAAAJgKcfyJaZQMAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAGAFwO4aIO3AibpwAAAABJRU5ErkJggg==";
  const int port = 19200 + static_cast<int>(std::chrono::steady_clock::now().time_since_epoch().count() % 2000);
  const fs::path server_file = temp.root / "msa_server.py";
  const std::string server_script =
      "import base64,json,os,sys\n"
      "from http.server import BaseHTTPRequestHandler,HTTPServer\n"
      "root=sys.argv[1]; port=int(sys.argv[2])\n"
      "initial=base64.b64decode('" + skin_png + "')\n"
      "uploaded=[initial]\n"
      "active=['cape-a']\n"
      "class H(BaseHTTPRequestHandler):\n"
      "  def log_message(self,*a): pass\n"
      "  def sendj(self,code,obj):\n"
      "    data=json.dumps(obj).encode(); self.send_response(code); self.send_header('Content-Type','application/json'); self.send_header('Content-Length',str(len(data))); self.end_headers(); self.wfile.write(data)\n"
      "  def do_GET(self):\n"
      "    if self.path=='/minecraft/profile':\n"
      "      self.sendj(200,{'id':'0123456789abcdef0123456789abcdef','name':'Steve','skins':[{'state':'ACTIVE','url':f'http://127.0.0.1:{port}/skin.png','variant':'SLIM'}],'capes':[{'id':'cape-a','alias':'Migrator','url':f'http://127.0.0.1:{port}/cape-a.png','state':'ACTIVE' if active[0]=='cape-a' else 'INACTIVE'},{'id':'cape-b','alias':'Vanilla','url':f'http://127.0.0.1:{port}/cape-b.png','state':'ACTIVE' if active[0]=='cape-b' else 'INACTIVE'}]})\n"
      "    elif self.path=='/skin.png':\n"
      "      data=uploaded[0]; self.send_response(200); self.send_header('Content-Type','image/png'); self.send_header('Content-Length',str(len(data))); self.end_headers(); self.wfile.write(data)\n"
      "    else: self.sendj(404,{})\n"
      "  def do_POST(self):\n"
      "    length=int(self.headers.get('Content-Length','0')); body=self.rfile.read(length)\n"
      "    if self.path=='/minecraft/profile/skins':\n"
      "      open(os.path.join(root,'skin_request.bin'),'wb').write(body)\n"
      "      start=body.find(b'\\x89PNG\\r\\n\\x1a\\n')\n"
      "      end=body.find(b'\\r\\n--',start)\n"
      "      uploaded[0]=body[start:end]\n"
      "      open(os.path.join(root,'skin_content_type.txt'),'w').write(self.headers.get('Content-Type',''))\n"
      "      self.sendj(200,{'ok':True})\n"
      "    else: self.sendj(404,{})\n"
      "  def do_PUT(self):\n"
      "    length=int(self.headers.get('Content-Length','0')); body=self.rfile.read(length)\n"
      "    if self.path=='/minecraft/profile/capes/active':\n"
      "      data=json.loads(body.decode()); active[0]=data.get('capeId','')\n"
      "      open(os.path.join(root,'cape_put.txt'),'w').write(body.decode())\n"
      "      self.sendj(200,{})\n"
      "    else: self.sendj(404,{})\n"
      "  def do_DELETE(self):\n"
      "    active[0]=''; open(os.path.join(root,'cape_delete.txt'),'w').write('deleted'); self.sendj(204,{})\n"
      "HTTPServer(('127.0.0.1',port),H).serve_forever()\n";
  write_file(server_file, server_script);
  const fs::path pid_file = temp.root / "msa.pid";
  const std::string server_cmd = "python3 '" + path_utf8(server_file) + "' '" + path_utf8(temp.root) + "' " + std::to_string(port) +
                                 " >/dev/null 2>&1 & echo $! > '" + path_utf8(pid_file) + "'";
  ASSERT_EQ(std::system(server_cmd.c_str()), 0);
  const std::string base_url = "http://127.0.0.1:" + std::to_string(port);
  bool server_ready = false;
  for (int attempt = 0; attempt < 40 && !server_ready; ++attempt) {
    server_ready = std::system(("curl -fsS --max-time 1 '" + base_url + "/minecraft/profile' -o /dev/null >/dev/null 2>&1").c_str()) == 0;
    if (!server_ready) {
      std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
  }
  ASSERT_TRUE(server_ready);
  setenv("ACL_MICROSOFT_API_BASE", base_url.c_str(), 1);
  write_file(temp.root / "ACL" / "accounts.json",
             "{\"microsoft\":{\"id\":\"0123456789abcdef0123456789abcdef\",\"name\":\"Steve\","
             "\"accessToken\":\"token\",\"refreshToken\":\"refresh\",\"expiresAt\":9999999999,"
             "\"skinUrl\":\"\",\"xuid\":\"2535\"}}");
  auto profile = parse_result(acl_microsoft_profile(core, "{\"refresh\":true}"));
  EXPECT_TRUE(flag(profile["data"]["profile"]["linked"]));
  EXPECT_EQ(text(profile["data"]["profile"]["skin"]["source"]), "microsoft");
  EXPECT_EQ(text(profile["data"]["profile"]["skin"]["model"]), "slim");
  EXPECT_EQ(text(profile["data"]["profile"]["activeCapeId"]), "cape-a");
  EXPECT_EQ(profile["data"]["profile"]["capes"].size(), 2u);
  EXPECT_NE(text(profile["data"]["profile"]["skin"]["face"]).find("data:image/png;base64,"), std::string::npos);
  EXPECT_TRUE(fs::is_regular_file(temp.root / "ACL" / "skins" / "microsoft.png"));

  auto cape_switched = parse_result(acl_microsoft_cape_apply(core, "{\"capeId\":\"cape-b\"}"));
  EXPECT_EQ(text(cape_switched["data"]["profile"]["activeCapeId"]), "cape-b");
  EXPECT_NE(fs::exists(temp.root / "cape_put.txt"), false);
  auto cape_hidden = parse_result(acl_microsoft_cape_apply(core, "{\"capeId\":\"\"}"));
  EXPECT_EQ(text(cape_hidden["data"]["profile"]["activeCapeId"]), "");
  EXPECT_TRUE(fs::exists(temp.root / "cape_delete.txt"));

  auto skin_result = parse_result(acl_microsoft_skin_apply(
      core, nlohmann::json{{"dataUrl", "data:image/png;base64," + skin_png}, {"model", "slim"}}.dump().c_str()));
  EXPECT_EQ(text(skin_result["data"]["profile"]["skin"]["source"]), "microsoft");
  EXPECT_NE(text(skin_result["data"]["message"]).find("已同步到微软账号"), std::string::npos);
  const std::string upload_body = [&]() {
    std::ifstream input(temp.root / "skin_request.bin", std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
  }();
  EXPECT_NE(upload_body.find("name=\"variant\""), std::string::npos);
  EXPECT_NE(upload_body.find("slim"), std::string::npos);
  EXPECT_NE(upload_body.find("filename=\"skin.png\""), std::string::npos);
  EXPECT_NE(upload_body.find(std::string("\x89PNG\r\n\x1a\n", 8)), std::string::npos);
  std::ifstream ct(temp.root / "skin_content_type.txt");
  std::string content_type((std::istreambuf_iterator<char>(ct)), std::istreambuf_iterator<char>());
  EXPECT_NE(content_type.find("multipart/form-data; boundary="), std::string::npos);

  auto signed_out = parse_result(acl_account_signout(core, "{}"));
  EXPECT_FALSE(flag(signed_out["data"]["microsoft"]["linked"]));
  EXPECT_TRUE(signed_out["data"]["microsoft"]["profile"]["skin"].is_null());
  auto denied = parse_result(acl_microsoft_skin_apply(
      core, nlohmann::json{{"dataUrl", "data:image/png;base64," + skin_png}, {"model", "wide"}}.dump().c_str()), 4001);
  EXPECT_EQ(text(denied["error"]["code"]), "MICROSOFT_ACCOUNT_REQUIRED");
  unsetenv("ACL_MICROSOFT_API_BASE");
  const std::string kill_cmd = "kill $(cat '" + path_utf8(pid_file) + "') >/dev/null 2>&1 || true";
  const int kill_rc = std::system(kill_cmd.c_str());
  (void)kill_rc;
  acl_core_destroy(core);
}
#endif

#ifndef _WIN32
TEST(AclM5Test, DownloadRepairsCorruptedVersionAndCleansStalePart) {
  AclTempRoot temp;
  AclCore* core = create_core(temp);
  ASSERT_NE(core, nullptr);
  parse_result(acl_bootstrap(core, "{}"));
  const fs::path fixture = temp.root / "fixture";
  const fs::path asset_base = fixture / "objects";
  const std::string asset_hash = "9f7bf4f94fb4daebbe12feb94a1e60ccf1a9d492";
  const fs::path client_src = fixture / "client.jar";
  const fs::path library_src = fixture / "fixture-1.0.jar";
  const fs::path asset_index_file = fixture / "fixture-index.json";
  const fs::path meta_path = fixture / "1.0.0-fixture.json";
  const fs::path log_src = fixture / "fixture-log.xml";
  write_file(log_src, "<log4j-configuration/>");
  write_file(client_src, "fixture-client-jar");
  write_file(library_src, "fixture-library-jar");
  write_file(asset_base / "9f" / asset_hash, "fixture-asset");
  write_file(asset_index_file,
             "{\"objects\":{\"test.txt\":{\"hash\":\"9f7bf4f94fb4daebbe12feb94a1e60ccf1a9d492\",\"size\":13}}}");
  const int port = 19400 + static_cast<int>(std::chrono::steady_clock::now().time_since_epoch().count() % 2000);
  const fs::path server_file = temp.root / "range_server.py";
  write_file(server_file,
             "import os,sys\n"
             "from http.server import BaseHTTPRequestHandler,HTTPServer\n"
             "root=sys.argv[1]; port=int(sys.argv[2])\n"
             "data=open(os.path.join(root,'client.jar'),'rb').read()\n"
             "class H(BaseHTTPRequestHandler):\n"
             "  protocol_version='HTTP/1.1'\n"
             "  def log_message(self,*a): pass\n"
             "  def do_GET(self):\n"
             "    r=self.headers.get('Range')\n"
             "    if r: open(os.path.join(root,'range.txt'),'a').write(r+'\\n')\n"
             "    start=int(r.split('=')[1].split('-')[0]) if r else 0\n"
             "    body=data[start:]\n"
             "    self.send_response(206 if r else 200)\n"
             "    if r: self.send_header('Content-Range',f'bytes {start}-{len(data)-1}/{len(data)}')\n"
             "    self.send_header('Content-Length',str(len(body))); self.send_header('Accept-Ranges','bytes'); self.end_headers(); self.wfile.write(body)\n"
             "HTTPServer(('127.0.0.1',port),H).serve_forever()\n");
  const fs::path pid_file = temp.root / "range.pid";
  ASSERT_EQ(std::system(("python3 '" + path_utf8(server_file) + "' '" + path_utf8(fixture) + "' " + std::to_string(port) +
                         " >/dev/null 2>&1 & echo $! > '" + path_utf8(pid_file) + "'").c_str()), 0);
  const std::string client_url = "http://127.0.0.1:" + std::to_string(port) + "/client.jar";
  bool server_ready = false;
  for (int attempt = 0; attempt < 40 && !server_ready; ++attempt) {
    server_ready = std::system(("curl -fsS --max-time 1 -r 0-0 '" + client_url + "' -o /dev/null >/dev/null 2>&1").c_str()) == 0;
    if (!server_ready) std::this_thread::sleep_for(std::chrono::milliseconds(100));
  }
  ASSERT_TRUE(server_ready);
  const std::string library_url = "file://" + library_src.generic_string();
  const std::string asset_index_url = "file://" + asset_index_file.generic_string();
  const std::string log_url = "file://" + log_src.generic_string();
  std::string meta =
      "{\"id\":\"1.0.0-fixture\",\"type\":\"release\",\"mainClass\":\"net.minecraft.client.main.Main\","
      "\"assetIndex\":{\"id\":\"fixture-index\",\"url\":\"__ASSET_INDEX_URL__\","
      "\"sha1\":\"09035abcada12213de66237adbb250a6bfbe4a2e\",\"size\":86},"
      "\"downloads\":{\"client\":{\"url\":\"" + client_url + "\","
      "\"sha1\":\"9438ae4c74a2f0ba19737d3c101868bf94d4fdce\",\"size\":18}},"
      "\"logging\":{\"client\":{\"argument\":\"-Dlog4j.configurationFile=${path}\","
      "\"file\":{\"id\":\"fixture-log.xml\",\"url\":\"__LOG_URL__\","
      "\"sha1\":\"ca083723a7e45a96a0e44dea268b712b548b372a\",\"size\":22}}},"
      "\"libraries\":[{\"name\":\"com.example:fixture:1.0\",\"downloads\":{\"artifact\":{"
      "\"path\":\"com/example/fixture/1.0/fixture-1.0.jar\",\"url\":\"__LIB_URL__\","
      "\"sha1\":\"9d3c41a82ca40f7978b0c52683920758e9419acf\",\"size\":19}}}],"
      "\"arguments\":{\"jvm\":[\"-cp\",\"${classpath}\"],\"game\":[]}}";
  meta.replace(meta.find("__LOG_URL__"), std::string("__LOG_URL__").size(), log_url);
  meta.replace(meta.find("__ASSET_INDEX_URL__"), std::string("__ASSET_INDEX_URL__").size(), asset_index_url);
  meta.replace(meta.find("__LIB_URL__"), std::string("__LIB_URL__").size(), library_url);
  write_file(meta_path, meta);
  const std::string manifest = nlohmann::json{
      {"latest", {{"release", "1.0.0-fixture"}, {"snapshot", "1.0.0-fixture"}}},
      {"versions", nlohmann::json::array({nlohmann::json{{"id", "1.0.0-fixture"},
                                                           {"type", "release"},
                                                           {"url", "file://" + meta_path.generic_string()}, {"sha1", sha1_of_file(meta_path)}}})},
  }.dump();
  write_file(temp.root / "ACL" / "cache" / "version_manifest_v2.json", manifest);
  setenv("ACL_ASSET_BASE_URL", ("file://" + asset_base.generic_string()).c_str(), 1);
  const fs::path version_dir = temp.root / ".minecraft-Java" / "versions" / "1.0.0-fixture";
  write_file(version_dir / "1.0.0-fixture.jar.part", "fixture-c");
  auto installed = parse_result(acl_java_install(core, "{\"id\":\"1.0.0-fixture\"}"));
  EXPECT_TRUE(flag(installed["data"]["verified"]));
  EXPECT_EQ(fs::file_size(version_dir / "1.0.0-fixture.jar"), 18u);
  EXPECT_FALSE(fs::exists(version_dir / "1.0.0-fixture.jar.part"));
  write_file(version_dir / "1.0.0-fixture.jar", "corrupted-jar");
  const fs::path library_target =
      temp.root / ".minecraft-Java" / "libraries" / "com" / "example" / "fixture" / "1.0" / "fixture-1.0.jar";
  write_file(library_target, "bad-library");
  fs::remove(temp.root / ".minecraft-Java" / "assets" / "objects" / "9f" / asset_hash);
  auto verified = parse_result(acl_java_verify(core, "{\"id\":\"1.0.0-fixture\"}"));
  EXPECT_FALSE(flag(verified["data"]["healthy"]));
  EXPECT_EQ(verified["data"]["corrupt"].get<int>(), 2);
  EXPECT_EQ(verified["data"]["missing"].get<int>(), 1);
  auto repaired = parse_result(acl_version_repair(core, "{\"id\":\"1.0.0-fixture\"}"));
  EXPECT_TRUE(flag(repaired["data"]["healthy"]));
  EXPECT_TRUE(flag(repaired["data"]["repaired"]));
  EXPECT_EQ(fs::file_size(version_dir / "1.0.0-fixture.jar"), 18u);
  auto after = parse_result(acl_java_verify(core, "{\"id\":\"1.0.0-fixture\"}"));
  EXPECT_TRUE(flag(after["data"]["healthy"]));
  EXPECT_EQ(after["data"]["issues"].size(), 0u);
  if (fs::exists(pid_file)) {
    std::ifstream pid_in(pid_file);
    int pid = 0;
    pid_in >> pid;
    if (pid > 0) { const int kill_status = std::system(("kill " + std::to_string(pid) + " >/dev/null 2>&1").c_str()); (void)kill_status; }
  }
  unsetenv("ACL_ASSET_BASE_URL");
  acl_core_destroy(core);
}
#endif

TEST(AclM5Test, ModsScanFindsDuplicateAndKnownConflicts) {
  AclTempRoot temp;
  AclCore* core = create_core(temp);
  ASSERT_NE(core, nullptr);
  parse_result(acl_bootstrap(core, "{}"));
  const fs::path mods_dir = temp.root / ".minecraft-Java" / "mods";
  write_file(mods_dir / "sodium-fabric-0.6.0+mc1.21.jar", "a");
  write_file(mods_dir / "sodium-fabric-mc1.20-0.5.jar", "b");
  write_file(mods_dir / "optifine-1.21-HD.jar", "c");
  write_file(mods_dir / "lithium-fabric-0.14.jar", "d");
  write_file(mods_dir / "radium-0.10.jar", "e");
  write_file(mods_dir / "disabled-optifine-1.21.jar.disabled", "f");
  auto scan = parse_result(acl_mods_scan(core, "{}"));
  EXPECT_TRUE(flag(scan["data"]["exists"]));
  EXPECT_EQ(scan["data"]["mods"].size(), 6u);
  EXPECT_FALSE(flag(scan["data"]["healthy"]));
  bool duplicate = false;
  bool renderer = false;
  bool overlap = false;
  for (const auto& conflict : scan["data"]["conflicts"]) {
    const std::string type = text(conflict["type"]);
    const std::string message = text(conflict["message"]);
    if (type == "duplicate") {
      duplicate = true;
      EXPECT_NE(message.find("sodium-fabric-0.6.0+mc1.21.jar"), std::string::npos);
      EXPECT_NE(message.find("sodium-fabric-mc1.20-0.5.jar"), std::string::npos);
    }
    if (type == "renderer") {
      renderer = true;
      EXPECT_NE(message.find("optifine-1.21-HD.jar"), std::string::npos);
      EXPECT_NE(message.find("sodium-fabric-0.6.0+mc1.21.jar"), std::string::npos);
    }
    if (type == "overlap") {
      overlap = true;
      EXPECT_NE(message.find("lithium-fabric-0.14.jar"), std::string::npos);
      EXPECT_NE(message.find("radium-0.10.jar"), std::string::npos);
    }
  }
  EXPECT_TRUE(duplicate);
  EXPECT_TRUE(renderer);
  EXPECT_TRUE(overlap);
  std::error_code ec;
  fs::remove(mods_dir / "sodium-fabric-mc1.20-0.5.jar", ec);
  fs::remove(mods_dir / "optifine-1.21-HD.jar", ec);
  fs::remove(mods_dir / "radium-0.10.jar", ec);
  auto clean = parse_result(acl_mods_scan(core, "{}"));
  EXPECT_TRUE(flag(clean["data"]["healthy"]));
  EXPECT_EQ(clean["data"]["conflicts"].size(), 0u);
  acl_core_destroy(core);
}

TEST(AclM5Test, WorldBackupsCreateListRestoreAndRetainFive) {
  AclTempRoot temp;
  AclCore* core = create_core(temp);
  ASSERT_NE(core, nullptr);
  parse_result(acl_bootstrap(core, "{}"));
  const fs::path saves = temp.root / ".minecraft-Java" / "saves";
  const fs::path world = saves / path_from_utf8("我的世界");
  write_file(world / "level.dat", "version-1");
  write_file(world / "region" / "r.0.0.mca", "region-old");
  fs::create_directories(saves / ".ignored-world");
  auto overview = parse_result(acl_world_backups(core, "{}"));
  EXPECT_TRUE(flag(overview["data"]["exists"]));
  ASSERT_EQ(overview["data"]["worlds"].size(), 1u);
  EXPECT_EQ(text(overview["data"]["worlds"][0]["name"]), "我的世界");
  EXPECT_EQ(overview["data"]["worlds"][0]["backups"].size(), 0u);
  auto created = parse_result(acl_world_backup(core, "{\"world\":\"我的世界\"}"));
  EXPECT_TRUE(flag(created["data"]["created"]));
  const std::string first_backup = text(created["data"]["backup"]["name"]);
  EXPECT_EQ(created["data"]["backup"]["files"].get<int>(), 2);
  write_file(world / "level.dat", "version-2");
  write_file(world / "extra.dat", "extra");
  auto second = parse_result(acl_world_backup(core, "{\"world\":\"我的世界\"}"));
  const std::string second_backup = text(second["data"]["backup"]["name"]);
  EXPECT_NE(first_backup, second_backup);
  EXPECT_EQ(second["data"]["backups"].size(), 2u);
  auto restored = parse_result(
      acl_world_restore(core, nlohmann::json{{"world", "我的世界"}, {"backup", first_backup}}.dump().c_str()));
  EXPECT_TRUE(flag(restored["data"]["restored"]));
  EXPECT_EQ([&]() { std::ifstream in(world / "level.dat"); return std::string((std::istreambuf_iterator<char>(in)), {}); }(), "version-1");
  EXPECT_FALSE(fs::exists(world / "extra.dat"));
  auto missing = parse_result(acl_world_backup(core, "{\"world\":\"不存在\"}"), 9006);
  EXPECT_EQ(text(missing["error"]["code"]), "WORLD_NOT_FOUND");
  for (int index = 0; index < 6; ++index) {
    auto extra = parse_result(acl_world_backup(core, "{\"world\":\"我的世界\"}"));
    EXPECT_TRUE(flag(extra["data"]["created"]));
  }
  auto after = parse_result(acl_world_backups(core, "{}"));
  EXPECT_EQ(after["data"]["worlds"][0]["backups"].size(), 5u);
  acl_core_destroy(core);
}

#ifndef _WIN32
TEST(AclM7Test, JavaEnsureDownloadsOfficialFixtureAndReusesAcrossVersions) {
  AclTempRoot temp;
  AclCore* core = create_core(temp);
  ASSERT_NE(core, nullptr);
  parse_result(acl_bootstrap(core, "{}"));
  auto detected = parse_result(acl_java_detect(core, "{}"));
  for (const auto& candidate : detected["data"]["candidates"]) {
    if (text(candidate["source"]) == "system" && candidate["major"].get<int>() >= 21) {
      GTEST_SKIP() << "compatible system Java is installed; managed download fixture requires no system Java 21+";
    }
  }
  const fs::path runtime_fixture = temp.root / "java-runtime-fixture";
  const fs::path java_src = runtime_fixture / "bin" / "java";
  write_file(java_src,
             "#!/bin/sh\n"
             "if [ \"$1\" = \"-version\" ]; then printf 'openjdk version \"21.0.8\" 2025-07-15\\n' >&2; exit 0; fi\n");
  const std::string java_sha1 = sha1_of_file(java_src);
  ASSERT_EQ(java_sha1, "08a3058902a114809b09558e95113178def0191e");
  nlohmann::json runtime_manifest = {
      {"files",
       {
           {"bin", {{"type", "directory"}}},
           {"bin/java",
            {{"type", "file"},
             {"executable", true},
             {"downloads",
              {{"raw",
                {{"url", "file://" + java_src.generic_string()},
                 {"sha1", java_sha1},
                 {"size", fs::file_size(java_src)}}}}}}},
       }},
  };
  const fs::path manifest_path = runtime_fixture / "manifest.json";
  write_file(manifest_path, runtime_manifest.dump(2));
  nlohmann::json index = {
      {"linux",
       {{"java-runtime-delta",
         nlohmann::json::array({nlohmann::json{
             {"manifest",
              {{"url", "file://" + manifest_path.generic_string()},
               {"sha1", sha1_of_file(manifest_path)},
               {"size", fs::file_size(manifest_path)}}},
             {"version", {{"name", "21.0.8-fixture"}}}}})}}},
  };
  const fs::path index_path = runtime_fixture / "index.json";
  write_file(index_path, index.dump(2));
  setenv("ACL_JAVA_RUNTIME_INDEX_URL", ("file://" + index_path.generic_string()).c_str(), 1);
  const fs::path versions = temp.root / ".minecraft-Java" / "versions";
  write_file(versions / "1.21.4" / "1.21.4.json",
             nlohmann::json{{"id", "1.21.4"},
                            {"type", "release"},
                            {"mainClass", "net.minecraft.client.main.Main"},
                            {"javaVersion", {{"majorVersion", 21}}},
                            {"arguments", {{"jvm", nlohmann::json::array()}, {"game", nlohmann::json::array()}}}}
                 .dump());
  write_file(versions / "1.20.1" / "1.20.1.json",
             nlohmann::json{{"id", "1.20.1"},
                            {"type", "release"},
                            {"mainClass", "net.minecraft.client.main.Main"},
                            {"javaVersion", {{"majorVersion", 17}}},
                            {"arguments", {{"jvm", nlohmann::json::array()}, {"game", nlohmann::json::array()}}}}
                 .dump());
  auto downloaded = parse_result(acl_java_ensure(core, "{\"id\":\"1.21.4\"}"));
  EXPECT_TRUE(flag(downloaded["data"]["downloaded"]));
  EXPECT_FALSE(flag(downloaded["data"]["reused"]));
  EXPECT_TRUE(flag(downloaded["data"]["managed"]));
  EXPECT_EQ(text(downloaded["data"]["source"]), "downloaded");
  EXPECT_EQ(downloaded["data"]["major"].get<int>(), 21);
  EXPECT_EQ(downloaded["data"]["requiredMajor"].get<int>(), 21);
  EXPECT_EQ(text(downloaded["data"]["component"]), "java-runtime-delta");
  const fs::path managed_dir = temp.root / "ACL" / "runtimes" / "java" / "java-21";
  EXPECT_TRUE(fs::exists(managed_dir / "bin" / "java"));
  EXPECT_TRUE(fs::exists(managed_dir / "runtime.json"));
  auto reused = parse_result(acl_java_ensure(core, "{\"id\":\"1.21.4\"}"));
  EXPECT_TRUE(flag(reused["data"]["reused"]));
  EXPECT_FALSE(flag(reused["data"]["downloaded"]));
  EXPECT_EQ(text(reused["data"]["source"]), "managed");
  auto higher = parse_result(acl_java_ensure(core, "{\"id\":\"1.20.1\"}"));
  EXPECT_TRUE(flag(higher["data"]["reused"]));
  EXPECT_FALSE(flag(higher["data"]["downloaded"]));
  EXPECT_EQ(higher["data"]["requiredMajor"].get<int>(), 17);
  EXPECT_EQ(higher["data"]["major"].get<int>(), 21);
  EXPECT_EQ(text(higher["data"]["source"]), "managed");
  std::error_code remove_ec;
  fs::remove_all(managed_dir, remove_ec);
  ASSERT_FALSE(fs::exists(managed_dir));
  parse_result(acl_version_select(core, "{\"edition\":\"java\",\"id\":\"1.21.4\"}"));
  auto prepared = parse_result(acl_launch_prepare(core, "{\"edition\":\"java\"}"));
  EXPECT_TRUE(flag(prepared["data"]["javaReady"]));
  EXPECT_TRUE(flag(prepared["data"]["javaDownloaded"]));
  EXPECT_EQ(text(prepared["data"]["javaSource"]), "downloaded");
  EXPECT_EQ(prepared["data"]["javaMajor"].get<int>(), 21);
  EXPECT_EQ(prepared["data"]["requiredJavaMajor"].get<int>(), 21);
  EXPECT_TRUE(flag(prepared["data"]["memoryAuto"]));
  EXPECT_GT(prepared["data"]["memoryMb"].get<int>(), 0);
  EXPECT_TRUE(fs::exists(managed_dir / "bin" / "java"));
  unsetenv("ACL_JAVA_RUNTIME_INDEX_URL");
  acl_core_destroy(core);
}

TEST(AclM7Test, JavaDiagnoseAndRepairHandleFilesJavaMemoryJvmModsAndLogs) {
  AclTempRoot temp;
  AclCore* core = create_core(temp);
  ASSERT_NE(core, nullptr);
  parse_result(acl_bootstrap(core, "{}"));
  auto detected = parse_result(acl_java_detect(core, "{}"));
  for (const auto& candidate : detected["data"]["candidates"]) {
    if (text(candidate["source"]) == "system" && candidate["major"].get<int>() >= 21) {
      GTEST_SKIP() << "compatible system Java is installed; managed download fixture requires no system Java 21+";
    }
  }
  const fs::path fixture = temp.root / "diagnose-fixture";
  const fs::path asset_base = fixture / "objects";
  const std::string asset_hash = "9f7bf4f94fb4daebbe12feb94a1e60ccf1a9d492";
  const fs::path client_src = fixture / "client.jar";
  const fs::path library_src = fixture / "fixture-1.0.jar";
  const fs::path asset_index_file = fixture / "fixture-index.json";
  const fs::path log_src = fixture / "fixture-log.xml";
  write_file(log_src, "<log4j-configuration/>");
  write_file(client_src, "fix-client");
  write_file(library_src, "fix-library");
  write_file(asset_base / "9f" / asset_hash, "fixture-asset");
  write_file(asset_index_file,
             "{\"objects\":{\"test.txt\":{\"hash\":\"9f7bf4f94fb4daebbe12feb94a1e60ccf1a9d492\",\"size\":13}}}");
  setenv("ACL_ASSET_BASE_URL", ("file://" + asset_base.generic_string()).c_str(), 1);
  const fs::path runtime_fixture = temp.root / "repair-runtime-fixture";
  const fs::path java_src = runtime_fixture / "bin" / "java";
  write_file(java_src,
             "#!/bin/sh\n"
             "if [ \"$1\" = \"-version\" ]; then printf 'openjdk version \"21.0.8\" 2025-07-15\\n' >&2; exit 0; fi\n");
  const std::string java_sha1 = sha1_of_file(java_src);
  nlohmann::json runtime_manifest = {
      {"files",
       {
           {"bin", {{"type", "directory"}}},
           {"bin/java",
            {{"type", "file"},
             {"executable", true},
             {"downloads",
              {{"raw",
                {{"url", "file://" + java_src.generic_string()},
                 {"sha1", java_sha1},
                 {"size", fs::file_size(java_src)}}}}}}},
       }},
  };
  const fs::path runtime_manifest_path = runtime_fixture / "manifest.json";
  write_file(runtime_manifest_path, runtime_manifest.dump(2));
  nlohmann::json index = {
      {"linux",
       {{"java-runtime-delta",
         nlohmann::json::array({nlohmann::json{
             {"manifest",
              {{"url", "file://" + runtime_manifest_path.generic_string()},
               {"sha1", sha1_of_file(runtime_manifest_path)},
               {"size", fs::file_size(runtime_manifest_path)}}},
             {"version", {{"name", "21.0.8-fixture"}}}}})}}},
  };
  const fs::path index_path = runtime_fixture / "index.json";
  write_file(index_path, index.dump(2));
  setenv("ACL_JAVA_RUNTIME_INDEX_URL", ("file://" + index_path.generic_string()).c_str(), 1);
  const std::string version_id = "1.21.4-fix";
  const fs::path versions = temp.root / ".minecraft-Java" / "versions" / version_id;
  nlohmann::json metadata = {
      {"id", version_id},
      {"type", "release"},
      {"mainClass", "net.minecraft.client.main.Main"},
      {"javaVersion", {{"majorVersion", 21}}},
      {"assetIndex",
       {{"id", "fixture-index"},
        {"url", "file://" + asset_index_file.generic_string()},
        {"sha1", "09035abcada12213de66237adbb250a6bfbe4a2e"},
        {"size", 86}}},
      {"downloads",
       {{"client",
         {{"url", "file://" + client_src.generic_string()},
          {"sha1", "37ab930356b7bf03f9fa969a9e0f4a2d730257ef"},
          {"size", 10}}}}},
      {"logging",
       {{"client",
         {{"argument", "-Dlog4j.configurationFile=${path}"},
          {"file",
           {{"id", "fixture-log.xml"},
            {"url", "file://" + log_src.generic_string()},
            {"sha1", "ca083723a7e45a96a0e44dea268b712b548b372a"},
            {"size", 22}}}}}}},
      {"libraries",
       nlohmann::json::array({nlohmann::json{
           {"name", "com.example:fixture:1.0"},
           {"downloads",
            {{"artifact",
              {{"path", "com/example/fixture/1.0/fixture-1.0.jar"},
               {"url", "file://" + library_src.generic_string()},
               {"sha1", "720c71f37e0569ca80e216de51fd4bad6f337c63"},
               {"size", 11}}}}}}})},
      {"arguments", {{"jvm", nlohmann::json::array({"-cp", "${classpath}"})}, {"game", nlohmann::json::array()}}},
  };
  write_file(versions / (version_id + ".json"), metadata.dump(2));
  auto updated = parse_result(acl_config_update(
      core, nlohmann::json{{"memoryAuto", false}, {"memoryMb", 65536}, {"jvmArgs", "-Xmx1G -Dkeep=1"}}.dump().c_str()));
  EXPECT_FALSE(flag(updated["data"]["config"]["memoryAuto"]));
  parse_result(acl_version_select(core, nlohmann::json{{"edition", "java"}, {"id", version_id}}.dump().c_str()));
  const fs::path logs_dir = versions / "logs";
  write_file(logs_dir / "latest.log",
             "Exception in thread main java.lang.UnsupportedClassVersionError: class file version 65.0\n");
  const fs::path mods_dir = versions / "mods";
  write_file(mods_dir / "sodium-fabric-0.6.0+mc1.21.jar", "a");
  write_file(mods_dir / "optifine-1.21-HD.jar", "b");
  auto diagnosed = parse_result(acl_java_diagnose(core, nlohmann::json{{"id", version_id}}.dump().c_str()));
  EXPECT_FALSE(flag(diagnosed["data"]["healthy"]));
  std::string codes;
  for (const auto& issue : diagnosed["data"]["issues"]) {
    codes += text(issue["code"]) + ",";
  }
  EXPECT_NE(codes.find("FILES_MISSING"), std::string::npos);
  EXPECT_NE(codes.find("JAVA_RUNTIME_MISSING"), std::string::npos);
  EXPECT_NE(codes.find("MEMORY_TOO_HIGH"), std::string::npos);
  EXPECT_NE(codes.find("JVM_MEMORY_OVERRIDE"), std::string::npos);
  EXPECT_NE(codes.find("MOD_CONFLICT"), std::string::npos);
  EXPECT_NE(codes.find("LOG_JAVA_TOO_OLD"), std::string::npos);
  bool mod_detail_named_files = false;
  bool log_evidence_has_line = false;
  for (const auto& issue : diagnosed["data"]["issues"]) {
    const std::string code = text(issue["code"]);
    if (code == "MOD_CONFLICT") {
      const std::string detail = text(issue["detail"]);
      mod_detail_named_files = detail.find("optifine-1.21-HD.jar") != std::string::npos &&
                               detail.find("sodium-fabric-0.6.0+mc1.21.jar") != std::string::npos;
    }
    if (code == "LOG_JAVA_TOO_OLD") {
      const std::string evidence = issue["evidence"].dump();
      log_evidence_has_line = evidence.find("UnsupportedClassVersionError") != std::string::npos;
    }
  }
  EXPECT_TRUE(mod_detail_named_files);
  EXPECT_TRUE(log_evidence_has_line);
  fs::remove(logs_dir / "latest.log");
  write_file(logs_dir / "latest.log", "Minecraft started normally\n");
  fs::remove(mods_dir / "sodium-fabric-0.6.0+mc1.21.jar");
  fs::remove(mods_dir / "optifine-1.21-HD.jar");
  auto repaired = parse_result(acl_java_repair(core, nlohmann::json{{"id", version_id}}.dump().c_str()));
  EXPECT_TRUE(flag(repaired["data"]["healthy"]));
  EXPECT_TRUE(flag(repaired["data"]["repaired"]));
  EXPECT_TRUE(flag(repaired["data"]["after"]["healthy"]));
  EXPECT_EQ(repaired["data"]["failedActions"].size(), 0u);
  EXPECT_GE(repaired["data"]["actions"].size(), 4u);
  std::string actions;
  for (const auto& action : repaired["data"]["actions"]) {
    actions += text(action) + "|";
  }
  EXPECT_NE(actions.find("游戏文件"), std::string::npos);
  EXPECT_NE(actions.find("Java"), std::string::npos);
  EXPECT_NE(actions.find("自动内存"), std::string::npos);
  EXPECT_NE(actions.find("JVM 内存参数"), std::string::npos);
  EXPECT_TRUE(fs::exists(versions / (version_id + ".jar")));
  EXPECT_EQ(fs::file_size(versions / (version_id + ".jar")), 10u);
  auto config_after = parse_result(acl_config_get(core, "{}"));
  EXPECT_TRUE(flag(config_after["data"]["config"]["memoryAuto"]));
  EXPECT_EQ(text(config_after["data"]["config"]["jvmArgs"]), "-Dkeep=1");
  auto after = parse_result(acl_java_diagnose(core, nlohmann::json{{"id", version_id}}.dump().c_str()));
  EXPECT_TRUE(flag(after["data"]["healthy"]));
  EXPECT_EQ(after["data"]["score"].get<int>(), 100);
  parse_result(acl_config_update(
      core, nlohmann::json{{"memoryAuto", false}, {"memoryMb", 65536}, {"jvmArgs", "-Dkeep=1"}}.dump().c_str()));
  auto config_only = parse_result(acl_java_repair(core, nlohmann::json{{"id", version_id}}.dump().c_str()));
  EXPECT_TRUE(flag(config_only["data"]["healthy"]));
  EXPECT_EQ(config_only["data"]["failedActions"].size(), 0u);
  std::string config_only_actions;
  for (const auto& action : config_only["data"]["actions"]) {
    config_only_actions += text(action) + "|";
  }
  EXPECT_NE(config_only_actions.find("自动内存"), std::string::npos);
  EXPECT_EQ(config_only_actions.find("游戏文件"), std::string::npos);
  unsetenv("ACL_JAVA_RUNTIME_INDEX_URL");
  unsetenv("ACL_ASSET_BASE_URL");
  acl_core_destroy(core);
}
#endif

TEST(AclSettingsExpansionTest, PersistsValidatesAndMigratesDefaults) {
  AclTempRoot temp;
  AclCore* core = create_core(temp);
  ASSERT_NE(core, nullptr);
  parse_result(acl_bootstrap(core, "{}"));
  auto defaults = parse_result(acl_config_get(core, "{}"));
  const auto& initial = defaults["data"]["config"];
  EXPECT_EQ(text(initial["windowMode"]), "default");
  EXPECT_EQ(initial["windowWidth"].get<int>(), 854);
  EXPECT_EQ(initial["windowHeight"].get<int>(), 480);
  EXPECT_FALSE(flag(initial["verifyBeforeLaunch"]));
  EXPECT_TRUE(flag(initial["showAprilFools"]));
  EXPECT_TRUE(flag(initial["showLegacyVersions"]));
  EXPECT_TRUE(flag(initial["autoSelectAfterInstall"]));
  EXPECT_EQ(initial["downloadConcurrency"].get<int>(), 64);
  EXPECT_TRUE(flag(initial["animationsEnabled"]));
  EXPECT_TRUE(flag(initial["transparencyEnabled"]));
  EXPECT_EQ(text(initial["updateChannel"]), "stable");
  EXPECT_TRUE(flag(initial["autoCheckUpdates"]));
  EXPECT_EQ(initial["backupRetention"].get<int>(), 5);
  EXPECT_EQ(text(initial["gameArgs"]), "");
  EXPECT_TRUE(flag(initial["autoDownloadJava"]));
  EXPECT_EQ(text(initial["gameLanguage"]), "zh_cn");
  EXPECT_TRUE(flag(initial["versionIsolation"]));
  EXPECT_EQ(text(initial["processPriority"]), "normal");
  EXPECT_EQ(initial["downloadSpeedLimitKbps"].get<int>(), 0);
  const nlohmann::json patch = {
      {"windowMode", "custom"},        {"windowWidth", 1280},          {"windowHeight", 720},
      {"verifyBeforeLaunch", true},    {"showAprilFools", false},      {"showLegacyVersions", false},
      {"autoSelectAfterInstall", false}, {"downloadConcurrency", 24},  {"animationsEnabled", false},
      {"transparencyEnabled", false},  {"updateChannel", "beta"},      {"autoCheckUpdates", false},
      {"backupRetention", 12},         {"gameArgs", "--aclGameArg \"hello world\""}, {"autoDownloadJava", false},
      {"gameLanguage", "en_us"},       {"versionIsolation", true},      {"processPriority", "high"},
      {"downloadSpeedLimitKbps", 5120},
  };
  auto updated = parse_result(acl_config_update(core, patch.dump().c_str()));
  EXPECT_EQ(text(updated["data"]["config"]["windowMode"]), "custom");
  EXPECT_EQ(updated["data"]["config"]["windowWidth"].get<int>(), 1280);
  EXPECT_EQ(updated["data"]["config"]["downloadConcurrency"].get<int>(), 24);
  EXPECT_EQ(text(updated["data"]["config"]["updateChannel"]), "beta");
  EXPECT_EQ(updated["data"]["config"]["backupRetention"].get<int>(), 12);
  EXPECT_EQ(text(updated["data"]["config"]["gameArgs"]), "--aclGameArg \"hello world\"");
  EXPECT_FALSE(flag(updated["data"]["config"]["autoDownloadJava"]));
  EXPECT_EQ(text(updated["data"]["config"]["gameLanguage"]), "en_us");
  EXPECT_TRUE(flag(updated["data"]["config"]["versionIsolation"]));
  EXPECT_EQ(text(updated["data"]["config"]["processPriority"]), "high");
  EXPECT_EQ(updated["data"]["config"]["downloadSpeedLimitKbps"].get<int>(), 5120);
  acl_core_destroy(core);

  AclCore* reloaded = create_core(temp);
  ASSERT_NE(reloaded, nullptr);
  auto loaded = parse_result(acl_config_get(reloaded, "{}"));
  const auto& saved = loaded["data"]["config"];
  EXPECT_EQ(text(saved["windowMode"]), "custom");
  EXPECT_EQ(saved["windowHeight"].get<int>(), 720);
  EXPECT_TRUE(flag(saved["verifyBeforeLaunch"]));
  EXPECT_FALSE(flag(saved["showAprilFools"]));
  EXPECT_FALSE(flag(saved["showLegacyVersions"]));
  EXPECT_FALSE(flag(saved["autoSelectAfterInstall"]));
  EXPECT_FALSE(flag(saved["animationsEnabled"]));
  EXPECT_FALSE(flag(saved["transparencyEnabled"]));
  EXPECT_FALSE(flag(saved["autoCheckUpdates"]));
  EXPECT_EQ(text(saved["updateChannel"]), "beta");
  EXPECT_EQ(saved["backupRetention"].get<int>(), 12);
  EXPECT_EQ(text(saved["gameArgs"]), "--aclGameArg \"hello world\"");
  EXPECT_FALSE(flag(saved["autoDownloadJava"]));
  EXPECT_EQ(text(saved["gameLanguage"]), "en_us");
  EXPECT_TRUE(flag(saved["versionIsolation"]));
  EXPECT_EQ(text(saved["processPriority"]), "high");
  EXPECT_EQ(saved["downloadSpeedLimitKbps"].get<int>(), 5120);
  EXPECT_EQ(parse_result(acl_config_update(reloaded, "{\"windowMode\":\"borderless\"}"), 1001)["error"]["code"], "INVALID_ARGUMENT");
  EXPECT_EQ(parse_result(acl_config_update(reloaded, "{\"gameArgs\":\"--flag \\\"open\"}"), 1001)["error"]["code"], "INVALID_ARGUMENT");
  EXPECT_EQ(parse_result(acl_config_update(reloaded, "{\"gameLanguage\":\"fr_fr\"}"), 1001)["error"]["code"], "INVALID_ARGUMENT");
  auto tw_updated = parse_result(acl_config_update(reloaded, "{\"gameLanguage\":\"zh_tw\"}"));
  EXPECT_EQ(text(tw_updated["data"]["config"]["gameLanguage"]), "zh_tw");
  EXPECT_EQ(parse_result(acl_config_update(reloaded, "{\"processPriority\":\"realtime\"}"), 1001)["error"]["code"], "INVALID_ARGUMENT");
  EXPECT_EQ(parse_result(acl_config_update(reloaded, "{\"downloadSpeedLimitKbps\":-1}"), 1001)["error"]["code"], "INVALID_ARGUMENT");
  EXPECT_EQ(parse_result(acl_config_update(reloaded, "{\"downloadSpeedLimitKbps\":200000}"), 1001)["error"]["code"], "INVALID_ARGUMENT");
  EXPECT_EQ(parse_result(acl_config_update(reloaded, "{\"autoDownloadJava\":\"no\"}"), 1001)["error"]["code"], "INVALID_ARGUMENT");
  EXPECT_EQ(parse_result(acl_config_update(reloaded, "{\"versionIsolation\":\"yes\"}"), 1001)["error"]["code"], "INVALID_ARGUMENT");
  EXPECT_EQ(parse_result(acl_config_update(reloaded, "{\"windowWidth\":100}"), 1001)["error"]["code"], "INVALID_ARGUMENT");
  EXPECT_EQ(parse_result(acl_config_update(reloaded, "{\"windowHeight\":5000}"), 1001)["error"]["code"], "INVALID_ARGUMENT");
  EXPECT_EQ(parse_result(acl_config_update(reloaded, "{\"downloadConcurrency\":0}"), 1001)["error"]["code"], "INVALID_ARGUMENT");
  EXPECT_EQ(parse_result(acl_config_update(reloaded, "{\"updateChannel\":\"nightly\"}"), 1001)["error"]["code"], "INVALID_ARGUMENT");
  EXPECT_EQ(parse_result(acl_config_update(reloaded, "{\"backupRetention\":50}"), 1001)["error"]["code"], "INVALID_ARGUMENT");
  EXPECT_EQ(parse_result(acl_config_update(reloaded, "{\"verifyBeforeLaunch\":\"yes\"}"), 1001)["error"]["code"], "INVALID_ARGUMENT");
  acl_core_destroy(reloaded);
}

TEST(AclSettingsExpansionTest, LaunchWindowModesAndVerifyBeforeLaunch) {
  AclTempRoot temp;
  AclCore* core = create_core(temp);
  ASSERT_NE(core, nullptr);
  parse_result(acl_bootstrap(core, "{}"));
  write_file(temp.root / ".minecraft-Java" / "versions" / "1.21.4" / "1.21.4.json",
             "{\"id\":\"1.21.4\",\"type\":\"release\",\"mainClass\":\"net.minecraft.client.main.Main\","
             "\"libraries\":[{\"name\":\"com.example:demo:1.0\","
             "\"downloads\":{\"artifact\":{\"path\":\"com/example/demo/1.0/demo-1.0.jar\",\"url\":\"https://example.com/demo-1.0.jar\",\"sha1\":\"04e2ebe8b7b182c63c2834f4984aae2901150df1\",\"size\":9}}}]}");
  parse_result(acl_version_select(core, "{\"edition\":\"java\",\"id\":\"1.21.4\"}"));
  #ifdef _WIN32
  const fs::path fake_java = windows_fake_java();
#else
  const fs::path fake_java = temp.root / "fake-java";
  write_file(fake_java, "#!/bin/sh\nprintf 'openjdk version \"21.0.8\" 2025-07-15\\n' >&2\n");
  fs::permissions(fake_java, fs::perms::owner_all, fs::perm_options::add);
#endif
  parse_result(acl_config_update(core, nlohmann::json{{"memoryAuto", false}, {"memoryMb", 2048}, {"javaPath", path_utf8(fake_java)}}.dump().c_str()));
  auto join_args = [](const nlohmann::json& prepared) {
    std::string joined;
    for (const auto& part : prepared["data"]["args"]) {
      joined += part.get<std::string>() + "\n";
    }
    return joined;
  };
  auto by_default = join_args(parse_result(acl_java_prepare(core, "{\"username\":\"Steve\"}")));
  EXPECT_EQ(by_default.find("--width"), std::string::npos);
  EXPECT_EQ(by_default.find("--fullscreen"), std::string::npos);
  parse_result(acl_config_update(core, "{\"windowMode\":\"custom\",\"windowWidth\":1280,\"windowHeight\":720}"));
  auto custom = parse_result(acl_java_prepare(core, "{\"username\":\"Steve\"}"));
  EXPECT_EQ(text(custom["data"]["windowMode"]), "custom");
  auto custom_args = join_args(custom);
  EXPECT_NE(custom_args.find("--width\n1280"), std::string::npos);
  EXPECT_NE(custom_args.find("--height\n720"), std::string::npos);
  parse_result(acl_config_update(core, "{\"windowMode\":\"fullscreen\"}"));
  auto fullscreen_args = join_args(parse_result(acl_java_prepare(core, "{\"username\":\"Steve\"}")));
  EXPECT_NE(fullscreen_args.find("--fullscreen"), std::string::npos);
  EXPECT_EQ(fullscreen_args.find("--width"), std::string::npos);
  parse_result(acl_config_update(core, "{\"windowMode\":\"default\",\"verifyBeforeLaunch\":true}"));
  auto incomplete = parse_result(acl_java_prepare(core, "{\"username\":\"Steve\"}"), 5011);
  EXPECT_EQ(text(incomplete["error"]["code"]), "FILES_INCOMPLETE");
  write_file(temp.root / ".minecraft-Java" / "libraries" / "com" / "example" / "demo" / "1.0" / "demo-1.0.jar", "jar-bytes");
  write_file(temp.root / ".minecraft-Java" / "versions" / "1.21.4" / "1.21.4.jar", "client-jar");
  auto verified = parse_result(acl_java_prepare(core, "{\"username\":\"Steve\"}"));
  EXPECT_TRUE(flag(verified["data"]["verifyBeforeLaunch"]));
  acl_core_destroy(core);
}

TEST(AclSettingsExpansionTest, OfflineLaunchCounterPersistsAndValidates) {
  AclTempRoot temp;
  AclCore* core = create_core(temp);
  ASSERT_NE(core, nullptr);
  parse_result(acl_bootstrap(core, "{}"));
  auto defaults = parse_result(acl_config_get(core, "{}"));
  EXPECT_EQ(defaults["data"]["config"]["offlineLaunchCount"].get<int>(), 0);
  EXPECT_FALSE(flag(defaults["data"]["config"]["offlineLaunchPromptMuted"]));
  auto updated = parse_result(acl_config_update(core, "{\"offlineLaunchCount\":20,\"offlineLaunchPromptMuted\":true}"));
  EXPECT_EQ(updated["data"]["config"]["offlineLaunchCount"].get<int>(), 20);
  EXPECT_TRUE(flag(updated["data"]["config"]["offlineLaunchPromptMuted"]));
  EXPECT_EQ(parse_result(acl_config_update(core, "{\"offlineLaunchCount\":-1}"), 1001)["error"]["code"], "INVALID_ARGUMENT");
  EXPECT_EQ(parse_result(acl_config_update(core, "{\"offlineLaunchCount\":\"5\"}"), 1001)["error"]["code"], "INVALID_ARGUMENT");
  EXPECT_EQ(parse_result(acl_config_update(core, "{\"offlineLaunchPromptMuted\":\"yes\"}"), 1001)["error"]["code"], "INVALID_ARGUMENT");
  acl_core_destroy(core);
  AclCore* reloaded = create_core(temp);
  ASSERT_NE(reloaded, nullptr);
  auto saved = parse_result(acl_config_get(reloaded, "{}"));
  EXPECT_EQ(saved["data"]["config"]["offlineLaunchCount"].get<int>(), 20);
  EXPECT_TRUE(flag(saved["data"]["config"]["offlineLaunchPromptMuted"]));
  acl_core_destroy(reloaded);
}

TEST(AclFriendsTest, AccountsRequestsInvitesPresenceAndLoaderProfile) {
  AclTempRoot temp;
  AclCore* core = create_core(temp);
  ASSERT_NE(core, nullptr);
  parse_result(acl_bootstrap(core, "{}"));
  const std::string stamp = unique_test_stamp();
  if (!cloud_test_ready(core, stamp)) {
    GTEST_SKIP() << "需要本地 aclmc-cloud（ACL_CLOUD_API_BASE + ALLOW_DEV_CODES=1）";
  }
  auto reg_a = register_cloud_account_for_test(core, "acl-a-" + stamp + "@example.com", "Xiaoman", "secret1");
  const std::string id_a = text(reg_a["data"]["account"]["aclId"]);
  EXPECT_GE(id_a.size(), 5u);
  EXPECT_EQ(id_a.find_first_not_of("0123456789"), std::string::npos);
  EXPECT_TRUE(flag(reg_a["data"]["account"]["online"]));
  EXPECT_EQ(reg_a["data"]["account"].count("passwordHash"), 0u);
  parse_result(acl_friend_account_logout(core, "{}"));
  auto bad_register = parse_result(
      acl_friend_account_register(core, "{\"email\":\"bad@example.com\",\"username\":\"A\",\"password\":\"123\"}"),
      1001);
  EXPECT_EQ(text(bad_register["error"]["code"]), "INVALID_ARGUMENT");
  auto short_password = parse_result(
      acl_friend_account_register(core, "{\"email\":\"bad@example.com\",\"username\":\"Amo\",\"password\":\"12345\"}"),
      1001);
  EXPECT_EQ(text(short_password["error"]["message"]), "密码长度需为 6 至 24 位");
  auto long_password = parse_result(
      acl_friend_account_register(
          core, "{\"email\":\"bad@example.com\",\"username\":\"Amo\",\"password\":\"1234567890123456789012345\"}"),
      1001);
  EXPECT_EQ(text(long_password["error"]["message"]), "密码长度需为 6 至 24 位");
  auto chinese_name = parse_result(
      acl_friend_account_register(core, "{\"email\":\"cn@example.com\",\"username\":\"阿默\",\"password\":\"secret2\"}"),
      1001);
  EXPECT_EQ(text(chinese_name["error"]["code"]), "INVALID_ARGUMENT");
  auto username_login = parse_result(
      acl_friend_account_login(core, "{\"identifier\":\"Xiaoman\",\"password\":\"secret1\"}"), 1001);
  EXPECT_EQ(text(username_login["error"]["message"]), "请输入注册邮箱或 ACL ID");
  auto reg_b = register_cloud_account_for_test(core, "acl-b-" + stamp + "@example.com", "Xiaoman", "secret2");
  const std::string id_b = text(reg_b["data"]["account"]["aclId"]);
  EXPECT_NE(id_a, id_b);
  auto wrong = parse_result(
      acl_friend_account_login(core, nlohmann::json{{"identifier", id_a}, {"password", "badpass"}}.dump().c_str()), 8102);
  EXPECT_EQ(text(wrong["error"]["code"]), "FRIEND_AUTH_FAILED");
  login_cloud_account_for_test(core, id_a, "secret1");
  auto renamed = parse_result(acl_friend_account_rename(core, "{\"username\":\"Amo\"}"));
  EXPECT_EQ(text(renamed["data"]["account"]["username"]), "Amo");
  auto self = parse_result(acl_friend_add(core, nlohmann::json{{"aclId", id_a}}.dump().c_str()), 8104);
  EXPECT_EQ(text(self["error"]["code"]), "FRIEND_SELF");
  auto missing = parse_result(acl_friend_add(core, "{\"aclId\":\"999999999\"}"), 8101);
  EXPECT_EQ(text(missing["error"]["code"]), "FRIEND_ACCOUNT_NOT_FOUND");
  auto added = parse_result(acl_friend_add(core, nlohmann::json{{"aclId", id_b}}.dump().c_str()));
  EXPECT_EQ(added["data"]["outgoingRequests"].size(), 1u);
  EXPECT_EQ(added["data"]["friends"].size(), 0u);
  const std::string pending_request_id = text(added["data"]["outgoingRequests"][0]["id"]);
  auto cancelled = parse_result(acl_friend_request_cancel(core, nlohmann::json{{"requestId", pending_request_id}}.dump().c_str()));
  EXPECT_EQ(cancelled["data"]["outgoingRequests"].size(), 0u);
  EXPECT_EQ(text(cancelled["data"]["message"]), "已取消好友申请");
  auto cancel_again = parse_result(acl_friend_request_cancel(core, nlohmann::json{{"requestId", pending_request_id}}.dump().c_str()), 8105);
  EXPECT_EQ(text(cancel_again["error"]["code"]), "FRIEND_REQUEST_NOT_FOUND");
  auto readded = parse_result(acl_friend_add(core, nlohmann::json{{"aclId", id_b}}.dump().c_str()));
  EXPECT_EQ(readded["data"]["outgoingRequests"].size(), 1u);
  login_cloud_account_for_test(core, id_b, "secret2");
  auto overview_b = parse_result(acl_friend_overview(core, "{}"));
  EXPECT_EQ(overview_b["data"]["incomingRequests"].size(), 1u);
  EXPECT_EQ(text(overview_b["data"]["incomingRequests"][0]["username"]), "Amo");
  const std::string request_id = text(overview_b["data"]["incomingRequests"][0]["id"]);
  auto accepted = parse_result(acl_friend_request_respond(core, nlohmann::json{{"requestId", request_id}, {"accept", true}}.dump().c_str()));
  EXPECT_EQ(accepted["data"]["friends"].size(), 1u);
  EXPECT_EQ(text(accepted["data"]["friends"][0]["username"]), "Amo");
  login_cloud_account_for_test(core, "acl-a-" + stamp + "@example.com", "secret1");
  auto metadata = R"({"id":"fabric-loader-0.16.10-1.21.4","aclLoader":"fabric","aclLoaderVersion":"0.16.10","aclBaseVersion":"1.21.4","type":"release","mainClass":"net.fabricmc.loader.impl.launch.knot.KnotClient","libraries":[]})";
  write_file(temp.root / ".minecraft-Java" / "versions" / "fabric-loader-0.16.10-1.21.4" / "fabric-loader-0.16.10-1.21.4.json", metadata);
  write_file(temp.root / ".minecraft-Java" / "versions" / "fabric-loader-0.16.10-1.21.4" / "fabric-loader-0.16.10-1.21.4.jar", "fixture-client");
  write_file(temp.root / ".minecraft-Java" / "versions" / "fabric-loader-0.16.10-1.21.4" / "mods" / "sodium-fabric.jar", "a");
  write_file(temp.root / ".minecraft-Java" / "versions" / "fabric-loader-0.16.10-1.21.4" / "mods" / "lithium-fabric.jar", "b");
  write_file(temp.root / ".minecraft-Java" / "versions" / "fabric-loader-0.16.10-1.21.4" / "mods" / "disabled.jar.disabled", "c");
  parse_result(acl_version_select(core, "{\"edition\":\"java\",\"id\":\"fabric-loader-0.16.10-1.21.4\"}"));
  #ifdef _WIN32
  const fs::path fake_java = windows_fake_java();
#else
  const fs::path fake_java = temp.root / "fake-java";
  write_file(fake_java, "#!/bin/sh\nif [ \"$1\" = \"-version\" ]; then\n  printf 'openjdk version \"21.0.8\" 2025-07-15\\n' >&2\n  exit 0\nfi\nsleep 4\n");
  fs::permissions(fake_java, fs::perms::owner_all, fs::perm_options::add);
#endif
  parse_result(acl_config_update(core, nlohmann::json{{"memoryAuto", false}, {"memoryMb", 2048}, {"javaPath", path_utf8(fake_java)}}.dump().c_str()));
  auto early_invite = parse_result(acl_friend_invite_create(core, nlohmann::json{{"aclId", id_b}, {"room", "ROOM-1"}}.dump().c_str()), 8107);
  EXPECT_EQ(text(early_invite["error"]["code"]), "FRIEND_GAME_NOT_RUNNING");
  auto listed = parse_result(acl_versions_list(core, "{\"edition\":\"java\"}"));
  EXPECT_EQ(text(listed["data"]["versions"][0]["loader"]), "fabric");
  EXPECT_EQ(text(listed["data"]["versions"][0]["mcVersion"]), "1.21.4");
  EXPECT_EQ(listed["data"]["versions"][0]["modCount"].get<int>(), 2);
  auto prepared_join = parse_result(acl_java_prepare(core, "{\"username\":\"Steve\",\"quickPlayMultiplayer\":\"127.0.0.1:38521\"}"));
  const std::string prepared_join_text = prepared_join.dump();
  EXPECT_NE(prepared_join_text.find("--quickPlayMultiplayer"), std::string::npos);
  EXPECT_NE(prepared_join_text.find("127.0.0.1:38521"), std::string::npos);
  auto bad_quick_play = parse_result(acl_java_prepare(core, "{\"username\":\"Steve\",\"quickPlayMultiplayer\":\"bad address\"}"), 1001);
  EXPECT_EQ(text(bad_quick_play["error"]["code"]), "INVALID_ARGUMENT");
  auto launched = parse_result(acl_java_launch(core, "{\"username\":\"Steve\",\"quickPlayMultiplayer\":\"127.0.0.1:38521\"}"));
  EXPECT_GT(launched["data"]["pid"].get<long long>(), 0);
  auto overview_a = parse_result(acl_friend_overview(core, "{}"));
  EXPECT_TRUE(flag(overview_a["data"]["activity"]["running"]));
  EXPECT_EQ(text(overview_a["data"]["activity"]["versionId"]), "fabric-loader-0.16.10-1.21.4");
  EXPECT_EQ(text(overview_a["data"]["activity"]["loader"]), "fabric");
  EXPECT_EQ(overview_a["data"]["activity"]["modCount"].get<int>(), 2);
  auto invited = parse_result(acl_friend_invite_create(core, nlohmann::json{{"aclId", id_b}, {"room", "ROOM-123"}}.dump().c_str()));
  EXPECT_EQ(invited["data"]["outgoingInvites"].size(), 1u);
  EXPECT_EQ(text(invited["data"]["invite"]["loader"]), "fabric");
  EXPECT_FALSE(flag(invited["data"]["invite"]["loaderFlexible"]));
  login_cloud_account_for_test(core, id_b, "secret2");
  auto overview_b2 = parse_result(acl_friend_overview(core, "{}"));
  EXPECT_EQ(overview_b2["data"]["incomingInvites"].size(), 1u);
  EXPECT_EQ(text(overview_b2["data"]["friends"][0]["status"]), "playing");
  const std::string invite_id = text(overview_b2["data"]["incomingInvites"][0]["id"]);
  auto joined = parse_result(acl_friend_invite_respond(core, nlohmann::json{{"inviteId", invite_id}, {"accept", true}}.dump().c_str()));
  EXPECT_EQ(text(joined["data"]["resolvedInvite"]["versionId"]), "fabric-loader-0.16.10-1.21.4");
  EXPECT_EQ(text(joined["data"]["resolvedInvite"]["mcVersion"]), "1.21.4");
  EXPECT_EQ(text(joined["data"]["resolvedInvite"]["loader"]), "fabric");
  EXPECT_EQ(text(joined["data"]["resolvedInvite"]["room"]), "ROOM-123");
  EXPECT_EQ(joined["data"]["incomingInvites"].size(), 0u);
  auto updated = parse_result(acl_friend_update(core, nlohmann::json{{"aclId", id_a}, {"favorite", true}, {"note", "主世界房主"}}.dump().c_str()));
  EXPECT_TRUE(flag(updated["data"]["friends"][0]["favorite"]));
  EXPECT_EQ(text(updated["data"]["friends"][0]["note"]), "主世界房主");
  auto removed = parse_result(acl_friend_remove(core, nlohmann::json{{"aclId", id_a}}.dump().c_str()));
  EXPECT_EQ(removed["data"]["friends"].size(), 0u);
  parse_result(acl_friend_account_logout(core, "{}"));
  auto logged_out = parse_result(acl_friend_overview(core, "{}"));
  EXPECT_TRUE(logged_out["data"]["account"].is_null());
  acl_core_destroy(core);
}

TEST(AclFriendsTest, AccountSecurityChangesPasswordAndRevokesUuidSessions) {
  AclTempRoot temp;
  AclCore* core = create_core(temp);
  ASSERT_NE(core, nullptr);
  parse_result(acl_bootstrap(core, "{}"));
  const std::string stamp = unique_test_stamp();
  if (!cloud_test_ready(core, stamp)) {
    GTEST_SKIP() << "需要本地 aclmc-cloud（ACL_CLOUD_API_BASE + ALLOW_DEV_CODES=1）";
  }
  const std::string email = "acl-sec-" + stamp + "@example.com";
  auto registered = register_cloud_account_for_test(core, email, "SecureUser", "secret1");
  EXPECT_EQ(text(registered["data"]["account"]["username"]), "SecureUser");
  EXPECT_TRUE(flag(registered["data"]["account"]["online"]));

  AclTempRoot temp2;
  AclCore* core2 = create_core(temp2);
  ASSERT_NE(core2, nullptr);
  parse_result(acl_bootstrap(core2, "{}"));
  auto second_login = login_cloud_account_for_test(core2, email, "secret1");
  EXPECT_NE(text(second_login["data"]["account"]["aclId"]), "");

  auto sessions = parse_result(acl_friend_account_sessions(core, "{}"));
  ASSERT_TRUE(sessions["data"].contains("items"));
  const auto& items = sessions["data"]["items"];
  ASSERT_GE(items.size(), 2u);
  std::string other_session_id;
  for (const auto& item : items) {
    const std::string id = text(item["id"]);
    if (!flag(item["current"])) {
      other_session_id = id;
      EXPECT_GT(id.size(), 8u);
      EXPECT_NE(id.find('-'), std::string::npos);
    }
  }
  ASSERT_FALSE(other_session_id.empty());

  auto invalid_session = parse_result(
      acl_friend_account_session_revoke(core, R"({"sessionId":"../escape"})"), 1001);
  EXPECT_EQ(text(invalid_session["error"]["message"]), "sessionId 无效");
  auto revoked = parse_result(acl_friend_account_session_revoke(
      core, nlohmann::json{{"sessionId", other_session_id}}.dump().c_str()));
  EXPECT_TRUE(flag(revoked["data"]["ok"]));
  auto after_revoke = parse_result(acl_friend_account_sessions(core, "{}"));
  EXPECT_EQ(after_revoke["data"]["items"].size(), 1u);

  auto wrong_current = parse_result(
      acl_friend_account_password_change(core, R"({"currentPassword":"wrong1","newPassword":"secret2"})"), 8102);
  EXPECT_NE(text(wrong_current["error"]["message"]), "");
  auto too_long_new = parse_result(
      acl_friend_account_password_change(core, R"({"currentPassword":"secret1","newPassword":"1234567890123456789012345"})"),
      1001);
  EXPECT_EQ(text(too_long_new["error"]["message"]), "新密码长度需为 6 至 24 位");
  auto same_password = parse_result(
      acl_friend_account_password_change(core, R"({"currentPassword":"secret1","newPassword":"secret1"})"), 1001);
  EXPECT_EQ(text(same_password["error"]["message"]), "新密码不能与当前密码相同");
  auto changed = parse_result(
      acl_friend_account_password_change(core, R"({"currentPassword":"secret1","newPassword":"secret2"})"));
  EXPECT_TRUE(flag(changed["data"]["ok"]));
  EXPECT_EQ(text(changed["data"]["message"]), "密码已修改，其他设备已退出");

  auto old_password = parse_result(
      acl_friend_account_login(core2, nlohmann::json{{"identifier", email}, {"password", "secret1"}}.dump().c_str()), 8102);
  EXPECT_EQ(text(old_password["error"]["code"]), "FRIEND_AUTH_FAILED");
  auto new_password = login_cloud_account_for_test(core2, email, "secret2");
  EXPECT_NE(text(new_password["data"]["account"]["aclId"]), "");
  acl_core_destroy(core2);
  acl_core_destroy(core);
}

TEST(AclFriendsTest, JoinRequestsSupportMultiSessionAndBedrockPremiumGate) {
  AclTempRoot temp;
  AclCore* core = create_core(temp);
  ASSERT_NE(core, nullptr);
  parse_result(acl_bootstrap(core, "{}"));
  const std::string stamp = unique_test_stamp();
  if (!cloud_test_ready(core, stamp)) {
    GTEST_SKIP() << "需要本地 aclmc-cloud（ACL_CLOUD_API_BASE + ALLOW_DEV_CODES=1）";
  }
  auto reg_a = register_cloud_account_for_test(core, "acl-c-" + stamp + "@example.com", "Alex", "secret1");
  const std::string id_a = text(reg_a["data"]["account"]["aclId"]);
  auto reg_b = register_cloud_account_for_test(core, "acl-d-" + stamp + "@example.com", "Steve", "secret2");
  const std::string id_b = text(reg_b["data"]["account"]["aclId"]);
  login_cloud_account_for_test(core, id_a, "secret1");
  auto added = parse_result(acl_friend_add(core, nlohmann::json{{"aclId", id_b}}.dump().c_str()));
  EXPECT_EQ(added["data"]["outgoingRequests"].size(), 1u);
  login_cloud_account_for_test(core, id_b, "secret2");
  auto overview_b = parse_result(acl_friend_overview(core, "{}"));
  const std::string request_id = text(overview_b["data"]["incomingRequests"][0]["id"]);
  parse_result(acl_friend_request_respond(core, nlohmann::json{{"requestId", request_id}, {"accept", true}}.dump().c_str()));
  login_cloud_account_for_test(core, id_a, "secret1");
  const std::string version_one = "fabric-loader-0.16.10-1.21.4";
  const std::string version_two = "fabric-loader-0.16.10-1.20.1";
  for (const auto& pair : {std::pair<std::string, std::string>{version_one, "1.21.4"},
                           std::pair<std::string, std::string>{version_two, "1.20.1"}}) {
    nlohmann::json metadata = {
        {"id", pair.first},
        {"aclLoader", "fabric"},
        {"aclLoaderVersion", "0.16.10"},
        {"aclBaseVersion", pair.second},
        {"type", "release"},
        {"mainClass", "net.fabricmc.loader.impl.launch.knot.KnotClient"},
        {"libraries", nlohmann::json::array()},
    };
    write_file(temp.root / ".minecraft-Java" / "versions" / pair.first / (pair.first + ".json"), metadata.dump());
    write_file(temp.root / ".minecraft-Java" / "versions" / pair.first / (pair.first + ".jar"), "fixture-client");
  }
  write_file(temp.root / ".minecraft-Java" / "mods" / "sodium-fabric.jar", "a");
  write_file(temp.root / ".minecraft-Java" / "mods" / "lithium-fabric.jar", "b");
#ifdef _WIN32
  const fs::path fake_java = windows_fake_java();
#else
  const fs::path fake_java = temp.root / "fake-java";
  write_file(fake_java,
             "#!/bin/sh\nif [ \"$1\" = \"-version\" ]; then\n  printf 'openjdk version \"21.0.8\" 2025-07-15\\n' >&2\n  exit 0\nfi\nsleep 8\n");
  fs::permissions(fake_java, fs::perms::owner_all, fs::perm_options::add);
#endif
  parse_result(acl_config_update(core,
                                 nlohmann::json{{"memoryAuto", false}, {"memoryMb", 2048}, {"javaPath", path_utf8(fake_java)}}
                                     .dump()
                                     .c_str()));
  parse_result(acl_version_select(core, nlohmann::json{{"edition", "java"}, {"id", version_one}}.dump().c_str()));
  auto launch_one = parse_result(acl_java_launch(core, "{\"username\":\"Alex\"}"));
  EXPECT_GT(launch_one["data"]["pid"].get<long long>(), 0);
  parse_result(acl_version_select(core, nlohmann::json{{"edition", "java"}, {"id", version_two}}.dump().c_str()));
  auto launch_two = parse_result(acl_java_launch(core, "{\"username\":\"Alex\"}"));
  EXPECT_GT(launch_two["data"]["pid"].get<long long>(), 0);
  auto overview_a = parse_result(acl_friend_overview(core, "{}"));
  EXPECT_TRUE(flag(overview_a["data"]["activity"]["running"]));
  EXPECT_EQ(overview_a["data"]["activity"]["sessions"].size(), 2u);
  login_cloud_account_for_test(core, id_b, "secret2");
  auto overview_b2 = parse_result(acl_friend_overview(core, "{}"));
  EXPECT_EQ(overview_b2["data"]["friends"].size(), 1u);
  EXPECT_EQ(text(overview_b2["data"]["friends"][0]["status"]), "playing");
  EXPECT_EQ(overview_b2["data"]["friends"][0]["activity"]["sessions"].size(), 2u);
  auto join_created = parse_result(acl_friend_join_request_create(
      core, nlohmann::json{{"aclId", id_a},
                           {"edition", "java"},
                           {"versionId", version_one},
                           {"mcVersion", "1.21.4"},
                           {"loader", "fabric"},
                           {"loaderVersion", "0.16.10"},
                           {"modCount", 2}}
                .dump()
                .c_str()));
  EXPECT_EQ(join_created["data"]["outgoingJoinRequests"].size(), 1u);
  EXPECT_EQ(text(join_created["data"]["outgoingJoinRequests"][0]["status"]), "pending");
  const std::string join_id = text(join_created["data"]["outgoingJoinRequests"][0]["id"]);
  login_cloud_account_for_test(core, id_a, "secret1");
  auto overview_a2 = parse_result(acl_friend_overview(core, "{}"));
  EXPECT_EQ(overview_a2["data"]["incomingJoinRequests"].size(), 1u);
  EXPECT_EQ(text(overview_a2["data"]["incomingJoinRequests"][0]["from"]["username"]), "Steve");
  auto join_approved = parse_result(acl_friend_join_request_respond(
      core, nlohmann::json{{"requestId", join_id}, {"accept", true}, {"room", "ACL-JOIN-ROOM"}}.dump().c_str()));
  EXPECT_EQ(text(join_approved["data"]["resolvedJoinRequest"]["status"]), "approved");
  login_cloud_account_for_test(core, id_b, "secret2");
  auto overview_b3 = parse_result(acl_friend_overview(core, "{}"));
  EXPECT_EQ(overview_b3["data"]["outgoingJoinRequests"].size(), 1u);
  EXPECT_EQ(text(overview_b3["data"]["outgoingJoinRequests"][0]["status"]), "approved");
  EXPECT_EQ(text(overview_b3["data"]["outgoingJoinRequests"][0]["room"]), "ACL-JOIN-ROOM");
  auto cancelled = parse_result(acl_friend_join_request_cancel(
      core, nlohmann::json{{"requestId", join_id}}.dump().c_str()));
  EXPECT_EQ(cancelled["data"]["outgoingJoinRequests"].size(), 0u);
  auto bedrock_denied = parse_result(acl_friend_join_request_create(
                                         core, nlohmann::json{{"aclId", id_a},
                                                              {"edition", "bedrock"},
                                                              {"versionId", "26.70"},
                                                              {"mcVersion", "26.70"}}
                                                   .dump()
                                                   .c_str()),
                                     4003);
  EXPECT_EQ(text(bedrock_denied["error"]["code"]), "MICROSOFT_AUTH_FAILED");
  acl_core_destroy(core);
}

TEST(AclFriendsTest, MicrosoftLinkRestoresOnLoginAndUnlinkRemovesBinding) {
  AclTempRoot temp;
  AclCore* core = create_core(temp);
  ASSERT_NE(core, nullptr);
  parse_result(acl_bootstrap(core, "{}"));
  const std::string stamp = unique_test_stamp();
  if (!cloud_test_ready(core, stamp)) {
    GTEST_SKIP() << "需要本地 aclmc-cloud（ACL_CLOUD_API_BASE + ALLOW_DEV_CODES=1）";
  }
  auto reg = register_cloud_account_for_test(core, "acl-e-" + stamp + "@example.com", "Alice", "secret1");
  const std::string acl_id = text(reg["data"]["account"]["aclId"]);
  auto missing_link = parse_result(acl_friend_account_link_microsoft(core, "{}"), 4003);
  EXPECT_EQ(text(missing_link["error"]["code"]), "MICROSOFT_AUTH_FAILED");
  write_file(temp.root / "ACL" / "accounts.json",
             "{\"microsoft\":{\"id\":\"11223344556677889900aabbccddeeff\",\"name\":\"Alex\","
             "\"accessToken\":\"official-access-token\",\"refreshToken\":\"official-refresh-token\","
             "\"expiresAt\":9999999999,\"skinUrl\":\"\",\"xuid\":\"2535444412345678\"}}");
  auto linked = parse_result(acl_friend_account_link_microsoft(core, "{}"));
  EXPECT_TRUE(flag(linked["data"]["account"]["microsoftLinked"]));
  EXPECT_TRUE(flag(linked["data"]["account"]["microsoftActive"]));
  EXPECT_EQ(text(linked["data"]["account"]["microsoftName"]), "Alex");

  parse_result(acl_friend_account_logout(core, "{}"));
  fs::remove(temp.root / "ACL" / "accounts.json");
  login_cloud_account_for_test(core, acl_id, "secret1");
  EXPECT_TRUE(fs::exists(temp.root / "ACL" / "accounts.json"));
  auto accounts = parse_result(acl_accounts_status(core, "{}"));
  EXPECT_TRUE(flag(accounts["data"]["microsoft"]["linked"]));
  EXPECT_EQ(text(accounts["data"]["microsoft"]["account"]["name"]), "Alex");
  auto overview = parse_result(acl_friend_overview(core, "{}"));
  EXPECT_TRUE(flag(overview["data"]["account"]["microsoftActive"]));

  auto unlinked = parse_result(acl_friend_account_unlink_microsoft(core, "{}"));
  EXPECT_FALSE(flag(unlinked["data"]["account"]["microsoftLinked"]));
  EXPECT_FALSE(fs::exists(temp.root / "ACL" / "linked-accounts" / (acl_id + ".json")));
  parse_result(acl_friend_account_logout(core, "{}"));
  fs::remove(temp.root / "ACL" / "accounts.json");
  login_cloud_account_for_test(core, acl_id, "secret1");
  auto after = parse_result(acl_accounts_status(core, "{}"));
  EXPECT_FALSE(flag(after["data"]["microsoft"]["linked"]));
  acl_core_destroy(core);
}

TEST(AclResourcesTest, ValidatesArgumentsAndStartsWithEmptyLibrary) {
  AclTempRoot temp;
  AclCore* core = create_core(temp);
  ASSERT_NE(core, nullptr);
  parse_result(acl_bootstrap(core, "{}"));
  auto empty = parse_result(acl_resource_library(core, "{}"));
  EXPECT_EQ(empty["data"]["items"].size(), 0u);
  EXPECT_EQ(empty["data"]["counts"]["mod"].get<int>(), 0);
  auto bad_kind = parse_result(acl_resource_search(core, "{\"kind\":\"plugin\"}"), 1001);
  EXPECT_EQ(text(bad_kind["error"]["code"]), "INVALID_ARGUMENT");
  auto bad_limit = parse_result(acl_resource_search(core, "{\"kind\":\"mod\",\"limit\":0}"), 1001);
  EXPECT_EQ(text(bad_limit["error"]["code"]), "INVALID_ARGUMENT");
  auto bad_sort = parse_result(acl_resource_search(core, "{\"kind\":\"mod\",\"sort\":\"rating\"}"), 1001);
  EXPECT_EQ(text(bad_sort["error"]["code"]), "INVALID_ARGUMENT");
  auto bad_project = parse_result(acl_resource_versions(core, "{\"projectId\":\"../bad\",\"kind\":\"mod\"}"), 1001);
  EXPECT_EQ(text(bad_project["error"]["code"]), "INVALID_ARGUMENT");
  auto bad_install = parse_result(acl_resource_install(core, "{\"projectId\":\"abc\",\"versionId\":\"../bad\",\"kind\":\"mod\"}"), 1001);
  EXPECT_EQ(text(bad_install["error"]["code"]), "INVALID_ARGUMENT");
  auto missing_remove = parse_result(acl_resource_remove(core, "{\"kind\":\"mod\",\"fileName\":\"missing.jar\"}"), 1001);
  EXPECT_EQ(text(missing_remove["error"]["code"]), "INVALID_ARGUMENT");
  acl_core_destroy(core);
}

TEST(AclResourcesTest, NetworkProbeAndSkinLibraryValidateRequests) {
  AclTempRoot temp;
  AclCore* core = create_core(temp);
  ASSERT_NE(core, nullptr);
  parse_result(acl_bootstrap(core, "{}"));
  auto bad_network = parse_result(acl_network_status(core, "{\"unexpected\":true}"), 1001);
  EXPECT_EQ(text(bad_network["error"]["code"]), "INVALID_ARGUMENT");
#ifndef _WIN32
  setenv("ACL_NETWORK_PROBE_URL", "http://127.0.0.1:9/health", 1);
#endif
  auto offline_probe = parse_result(acl_network_status(core, "{}"));
  EXPECT_FALSE(flag(offline_probe["data"]["online"]));
  auto offline_standalone = parse_result(acl_network_probe("{}"));
  EXPECT_FALSE(flag(offline_standalone["data"]["online"]));
  auto bad_standalone = parse_result(acl_network_probe("{\"unexpected\":true}"), 1001);
  EXPECT_EQ(text(bad_standalone["error"]["code"]), "INVALID_ARGUMENT");
#ifndef _WIN32
  unsetenv("ACL_NETWORK_PROBE_URL");
#endif
  auto bad_page = parse_result(acl_skin_library_search(core, "{\"page\":0}"), 1001);
  EXPECT_EQ(text(bad_page["error"]["code"]), "INVALID_ARGUMENT");
  auto bad_sort = parse_result(acl_skin_library_search(core, "{\"sort\":\"likes;drop\"}"), 1001);
  EXPECT_EQ(text(bad_sort["error"]["code"]), "INVALID_ARGUMENT");
  auto bad_query = parse_result(acl_skin_library_search(core, "{\"q\":\"bad\\nquery\"}"), 1001);
  EXPECT_EQ(text(bad_query["error"]["code"]), "INVALID_ARGUMENT");
  auto evil_texture = parse_result(acl_skin_library_texture(core, "{\"url\":\"https://example.com/a.png\"}"), 1001);
  EXPECT_EQ(text(evil_texture["error"]["code"]), "INVALID_ARGUMENT");
  auto bad_texture = parse_result(acl_skin_library_texture(core, "{\"url\":\"https://app.photo2skin.com/api/library/skins/../secret.png\"}"), 1001);
  auto bad_direct_texture = parse_result(acl_skin_library_texture_direct("{\"url\":\"https://example.com/a.png\"}"), 1001);
  EXPECT_EQ(text(bad_texture["error"]["code"]), "INVALID_ARGUMENT");
  acl_core_destroy(core);
}

TEST(AclLobbyTest, PublishesPublicRoomsAndServersWithAuditAndAccountGate) {
  AclTempRoot temp;
#ifdef _WIN32
  _putenv_s("ACL_LOBBY_BROKER", "off");
#else
  setenv("ACL_LOBBY_BROKER", "off", 1);
#endif
  AclCore* core = create_core(temp);
  ASSERT_NE(core, nullptr);
  auto boot = parse_result(acl_bootstrap(core, "{}"));
  EXPECT_TRUE(flag(boot["data"]["config"]["minimizeOnClose"]));
  auto updated = parse_result(acl_config_update(core, "{\"minimizeOnClose\":false}"));
  EXPECT_FALSE(flag(updated["data"]["config"]["minimizeOnClose"]));
  auto seeded = parse_result(acl_lobby_overview(core, "{}"));
  EXPECT_EQ(seeded["data"]["servers"].size(), 3u);
  EXPECT_EQ(text(seeded["data"]["servers"][0]["versionId"]), "1.8 至 26.x");
  EXPECT_EQ(text(seeded["data"]["servers"][0]["edition"]), "java");
  EXPECT_FALSE(flag(seeded["data"]["loggedIn"]));
  const std::string room_body = nlohmann::json{
      {"name", "周末生存"},
      {"description", "一起建家"},
      {"roomCode", "ACL-ABC123"},
      {"versionId", "1.21.4"},
      {"mcVersion", "1.21.4"},
      {"edition", "java"},
      {"loader", "fabric"},
      {"modCount", 2},
      {"hasResourcePack", false},
      {"maxPlayers", 8},
      {"category", "modded"},
  }.dump();
  auto denied = parse_result(acl_lobby_room_publish(core, room_body.c_str()), 8100);
  EXPECT_EQ(text(denied["error"]["code"]), "FRIEND_NOT_LOGGED_IN");
  auto server_denied = parse_result(
      acl_lobby_server_publish(core, "{\"name\":\"生存服\",\"address\":\"mc.example.com\",\"port\":25565}"), 8100);
  EXPECT_EQ(text(server_denied["error"]["code"]), "FRIEND_NOT_LOGGED_IN");
  const std::string stamp = unique_test_stamp();
  if (!cloud_test_ready(core, stamp)) {
    GTEST_SKIP() << "需要本地 aclmc-cloud（ACL_CLOUD_API_BASE + ALLOW_DEV_CODES=1）";
  }
  auto reg = register_cloud_account_for_test(core, "acl-lobby-" + stamp + "@example.com", "Alice", "secret1");
  const std::string acl_id = text(reg["data"]["account"]["aclId"]);
  auto rejected = parse_result(
      acl_lobby_room_publish(core,
                            "{\"name\":\"赌博房间\",\"description\":\"\",\"roomCode\":\"ACL-BAD001\"}"),
      1001);
  EXPECT_EQ(text(rejected["error"]["code"]), "CONTENT_REJECTED");
  auto room = parse_result(acl_lobby_room_publish(core, room_body.c_str()));
  const std::string room_id = text(room["data"]["room"]["id"]);
  EXPECT_EQ(text(room["data"]["room"]["hostAclId"]), acl_id);
  EXPECT_EQ(text(room["data"]["room"]["category"]), "modded");
  EXPECT_EQ(text(room["data"]["room"]["edition"]), "java");
  EXPECT_EQ(room["data"]["rooms"].size(), 1u);
  auto server_bad = parse_result(
      acl_lobby_server_publish(core,
                               "{\"name\":\"黄片服\",\"description\":\"\",\"address\":\"mc.example.com\",\"port\":25565}"),
      1001);
  EXPECT_EQ(text(server_bad["error"]["code"]), "CONTENT_REJECTED");
  auto server = parse_result(
      acl_lobby_server_publish(core,
                               "{\"name\":\"生存服\",\"description\":\"纯净生存\",\"address\":\"mc.example.com\","
                               "\"port\":25566,\"versionId\":\"1.21.4\",\"edition\":\"bedrock\",\"maxPlayers\":20,"
                               "\"category\":\"vanilla\"}"));
  const std::string server_id = text(server["data"]["server"]["id"]);
  EXPECT_EQ(text(server["data"]["server"]["edition"]), "bedrock");
  auto overview = parse_result(acl_lobby_overview(core, "{}"));
  EXPECT_TRUE(flag(overview["data"]["loggedIn"]));
  EXPECT_EQ(overview["data"]["rooms"].size(), 1u);
  EXPECT_EQ(overview["data"]["servers"].size(), 4u);
  auto removed_room = parse_result(acl_lobby_room_remove(core, nlohmann::json{{"id", room_id}}.dump().c_str()));
  EXPECT_TRUE(flag(removed_room["data"]["removed"]));
  auto removed_server = parse_result(acl_lobby_server_remove(core, nlohmann::json{{"id", server_id}}.dump().c_str()));
  EXPECT_TRUE(flag(removed_server["data"]["removed"]));
  parse_result(acl_friend_account_logout(core, "{}"));
  auto final_overview = parse_result(acl_lobby_overview(core, "{}"));
  EXPECT_EQ(final_overview["data"]["rooms"].size(), 0u);
  EXPECT_EQ(final_overview["data"]["servers"].size(), 3u);
  acl_core_destroy(core);
}

TEST(AclLobbyTest, KeepsSinglePublicRoomAndRefreshesPublishedServers) {
  AclTempRoot temp;
#ifdef _WIN32
  _putenv_s("ACL_LOBBY_BROKER", "off");
#else
  setenv("ACL_LOBBY_BROKER", "off", 1);
#endif
  AclCore* core = create_core(temp);
  ASSERT_NE(core, nullptr);
  parse_result(acl_bootstrap(core, "{}"));
  const std::string stamp = unique_test_stamp();
  if (!cloud_test_ready(core, stamp)) {
    GTEST_SKIP() << "需要本地 aclmc-cloud（ACL_CLOUD_API_BASE + ALLOW_DEV_CODES=1）";
  }
  register_cloud_account_for_test(core, "acl-lobby2-" + stamp + "@example.com", "Alice", "secret1");
  auto status = parse_result(acl_terracotta_status(core, "{}"));
  EXPECT_TRUE(flag(status["data"]["natTraversal"]));
  EXPECT_EQ(text(status["data"]["transport"]), "terracotta-p2p");
  EXPECT_TRUE(status["data"]["publicNodes"].is_array());
  auto first = parse_result(acl_lobby_room_publish(
      core, "{\"name\":\"房间一\",\"description\":\"\",\"roomCode\":\"U/AAAA-BBBB-CCCC-DDDD\"}"));
  auto second = parse_result(acl_lobby_room_publish(
      core, "{\"name\":\"房间二\",\"description\":\"\",\"roomCode\":\"U/EEEE-FFFF-GGGG-HHHH\"}"));
  EXPECT_EQ(second["data"]["rooms"].size(), 1u);
  EXPECT_EQ(text(second["data"]["room"]["id"]), text(second["data"]["rooms"][0]["id"]));
  EXPECT_NE(text(first["data"]["room"]["id"]), text(second["data"]["room"]["id"]));
  EXPECT_EQ(text(second["data"]["rooms"][0]["name"]), "房间二");
  auto first_server =
      parse_result(acl_lobby_server_publish(core, "{\"name\":\"服一\",\"address\":\"mc.example.com\"}"));
  auto second_server =
      parse_result(acl_lobby_server_publish(core, "{\"name\":\"服二\",\"address\":\"play.example.com\"}"));
  EXPECT_EQ(second_server["data"]["servers"].size(), 5u);
  const std::string first_server_id = text(first_server["data"]["server"]["id"]);
  const std::string second_server_id = text(second_server["data"]["server"]["id"]);
  EXPECT_NE(first_server_id, second_server_id);
  auto refreshed = parse_result(acl_lobby_refresh(core, "{}"));
  EXPECT_EQ(refreshed["data"]["rooms"].size(), 0u);
  EXPECT_EQ(refreshed["data"]["servers"].size(), 5u);
  auto removed_second =
      parse_result(acl_lobby_server_remove(core, nlohmann::json{{"id", second_server_id}}.dump().c_str()));
  EXPECT_TRUE(flag(removed_second["data"]["removed"]));
  EXPECT_EQ(removed_second["data"]["servers"].size(), 4u);
  auto final_servers = parse_result(acl_lobby_overview(core, "{}"));
  EXPECT_EQ(final_servers["data"]["servers"].size(), 4u);
  EXPECT_EQ(text(final_servers["data"]["servers"].back()["id"]), first_server_id);
  acl_core_destroy(core);
}

TEST(AclM1Test, BedrockSkinSaveWritesBothSkinPackLibrariesAndCleansUp) {
  AclTempRoot temp;
  AclCore* core = create_core(temp);
  ASSERT_NE(core, nullptr);
  parse_result(acl_bootstrap(core, "{}"));
  const std::string skin_png =
      "iVBORw0KGgoAAAANSUhEUgAAAEAAAABACAYAAACqaXHeAAAAeUlEQVR42u3QMRHAMAwEQSNJbRACGzgBYS5yWHyhLa6/2fW8X0erbAsAAAAAAAAAAAAAAAAAAAAYCbA7WmUDAAAAAAAAAAAAAAAAAAAAJgKcfyJaZQMAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAGAFwO4aIO3AibpwAAAABJRU5ErkJggg==";
  auto saved = parse_result(acl_bedrock_skin_save(
      core, nlohmann::json{{"id", "steve"}, {"dataUrl", "data:image/png;base64," + skin_png}, {"model", "slim"}}.dump().c_str()));
  EXPECT_TRUE(flag(saved["data"]["saved"]));
  EXPECT_TRUE(flag(saved["data"]["synced"]));
  EXPECT_EQ(text(saved["data"]["config"]["bedrockSkinId"]), "steve");
  const fs::path com = temp.root / ".minecraft-Bedrock" / "com.mojang";
  for (const char* parent : {"skin_packs", "development_skin_packs"}) {
    const fs::path pack = com / parent / "ACL-Local";
    EXPECT_TRUE(fs::is_regular_file(pack / "manifest.json"));
    EXPECT_TRUE(fs::is_regular_file(pack / "skins.json"));
    EXPECT_TRUE(fs::is_regular_file(pack / "acl_skin.png"));
    EXPECT_TRUE(fs::is_regular_file(pack / "texts" / "en_US.lang"));
    std::ifstream skins_input(pack / "skins.json", std::ios::binary);
    const std::string skins_text((std::istreambuf_iterator<char>(skins_input)), std::istreambuf_iterator<char>());
    EXPECT_NE(skins_text.find("geometry.humanoid.customSlim"), std::string::npos);
  }
  EXPECT_TRUE(fs::is_regular_file(com / "custom_skins" / "ACL Local Skin.png"));
  auto cleared = parse_result(acl_bedrock_skin_save(core, "{}"));
  EXPECT_TRUE(flag(cleared["data"]["cleared"]));
  EXPECT_FALSE(fs::exists(com / "skin_packs" / "ACL-Local"));
  EXPECT_FALSE(fs::exists(com / "development_skin_packs" / "ACL-Local"));
  acl_core_destroy(core);
}
