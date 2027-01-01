#include <acl_api.h>

#include "bedrock_plan.hpp"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>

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

class CompatTempRoot {
 public:
  CompatTempRoot() {
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    root = fs::temp_directory_path() / ("acl-compat-" + std::to_string(stamp) + "-" + std::to_string(counter++));
    std::error_code ec;
    fs::remove_all(root, ec);
    fs::create_directories(root, ec);
  }

  ~CompatTempRoot() {
    std::error_code ec;
    fs::remove_all(root, ec);
  }

  std::string options(const fs::path& target) const {
    return nlohmann::json{{"root", path_utf8(target)}}.dump();
  }

  fs::path root;

 private:
  static inline int counter = 0;
};

void write_file(const fs::path& path, const std::string& content) {
  std::error_code ec;
  fs::create_directories(path.parent_path(), ec);
  std::ofstream output(path, std::ios::binary | std::ios::trunc);
  output << content;
}

const std::string kFakeRuntimeContent =
    "#!/bin/sh\nprintf '%s\\n%s\\n%s\\n' \"$*\" \"$BOL_HOME\" \"$HOME\" > \"$PWD/launched.txt\"\n";
const std::string kFakeRuntimeSha = "c6c3f725bccd79489c9d8374c31d4b120684cbbb870c148760fefa3832cbba6c";

void use_fake_vulkan_icd_if_needed() {
#if defined(__linux__)
  if (std::getenv("VK_ICD_FILENAMES") != nullptr || std::getenv("VK_DRIVER_FILES") != nullptr) {
    return;
  }
  const fs::path dir = fs::temp_directory_path() / "acl-test-vulkan-icd";
  write_file(dir / "fake_driver.so", "");
  write_file(dir / "fake_icd.json",
             nlohmann::json{{"library_path", path_utf8(dir / "fake_driver.so")}}.dump());
  setenv("VK_ICD_FILENAMES", path_utf8(dir / "fake_icd.json").c_str(), 1);
#endif
}

[[maybe_unused]] void write_prepared_compat_data(const fs::path& install_path, const std::string& platform) {
  if (platform == "linux") {
    const fs::path game = install_path / "data" / "game";
    write_file(game / "Minecraft.Windows.exe", "");
    write_file(install_path / "data" / "settings.json",
               nlohmann::json{{"game_dir", path_utf8(game)}}.dump());
  } else {
    write_file(install_path / "data" / "localappdata" / "LeviLauncher" / "Instances" / "Default" /
                   "version.json",
               "{}");
  }
}

TEST(AclCompatTest, PlatformPlansCoverThreeOperatingSystems) {
  acl::bedrock::HostEnvironment windows_env;
  windows_env.arch = "x86_64";
  windows_env.osVersion = "10.0.22631";
  windows_env.freeDiskBytes = 20ULL * 1024ULL * 1024ULL * 1024ULL;
  const auto windows_plan = acl::bedrock::build_windows_plan(windows_env);
  EXPECT_TRUE(windows_plan.native);
  EXPECT_EQ(windows_plan.platform, "windows");
  EXPECT_EQ(windows_plan.mode, "native");
  EXPECT_EQ(windows_plan.runtime.id, "windows-native-gdk");
  EXPECT_TRUE(windows_plan.compatible());

  acl::bedrock::HostEnvironment linux_env;
  linux_env.arch = "x86_64";
  linux_env.osVersion = "Ubuntu 22.04";
  linux_env.hasVulkan = true;
  linux_env.freeDiskBytes = 20ULL * 1024ULL * 1024ULL * 1024ULL;
  const auto linux_plan = acl::bedrock::build_linux_plan(linux_env);
  EXPECT_FALSE(linux_plan.native);
  EXPECT_EQ(linux_plan.platform, "linux");
  EXPECT_EQ(linux_plan.mode, "wine-gdk");
  EXPECT_EQ(linux_plan.runtime.id, "bedrock-on-linux");
  EXPECT_EQ(linux_plan.runtime.version, "3.0.5");
  EXPECT_EQ(linux_plan.runtime.packageSha256,
            "584f894411e3b6e37476db342f5568ba0d9c03966fb66028fbe50da20fefb9fc");
  EXPECT_EQ(linux_plan.runtime.packageBytes, 178776568ULL);
  EXPECT_EQ(linux_plan.runtime.license, "MIT");
  EXPECT_TRUE(linux_plan.compatible());
  EXPECT_NE(linux_plan.installSubdir.find("linux-x86_64/"), std::string::npos);
  EXPECT_EQ(linux_plan.wrapperFileName, "acl-bedrock-launch.sh");
  ASSERT_EQ(linux_plan.launchArgs.size(), 1u);
  EXPECT_EQ(linux_plan.launchArgs[0], "play");

  acl::bedrock::HostEnvironment linux_arm = linux_env;
  linux_arm.arch = "aarch64";
  EXPECT_FALSE(acl::bedrock::build_linux_plan(linux_arm).compatible());
  acl::bedrock::HostEnvironment linux_no_vulkan = linux_env;
  linux_no_vulkan.hasVulkan = false;
  EXPECT_FALSE(acl::bedrock::build_linux_plan(linux_no_vulkan).compatible());
  acl::bedrock::HostEnvironment linux_low_disk = linux_env;
  linux_low_disk.freeDiskBytes = 1024ULL * 1024ULL * 1024ULL;
  EXPECT_FALSE(acl::bedrock::build_linux_plan(linux_low_disk).compatible());

  acl::bedrock::HostEnvironment mac_env;
  mac_env.arch = "arm64";
  mac_env.osVersion = "15.2";
  mac_env.hasRosetta = true;
  mac_env.freeDiskBytes = 20ULL * 1024ULL * 1024ULL * 1024ULL;
  const auto mac_plan = acl::bedrock::build_macos_plan(mac_env);
  EXPECT_FALSE(mac_plan.native);
  EXPECT_EQ(mac_plan.platform, "macos");
  EXPECT_EQ(mac_plan.mode, "metal-wine");
  EXPECT_EQ(mac_plan.runtime.id, "levilauncher-macos");
  EXPECT_EQ(mac_plan.runtime.version, "1.2.0-beta.7");
  EXPECT_EQ(mac_plan.runtime.packageSha256,
            "cfba4bb5aa47000d31fec9762a9e3dec628879693fad3b082cc021db4a012efa");
  EXPECT_EQ(mac_plan.runtime.packageBytes, 26976240ULL);
  EXPECT_EQ(mac_plan.runtime.license, "GPL-3.0-only");
  EXPECT_TRUE(mac_plan.compatible());
  EXPECT_NE(mac_plan.installSubdir.find("macos-arm64/"), std::string::npos);
  EXPECT_EQ(mac_plan.wrapperFileName, "acl-bedrock-launch.command");
  ASSERT_EQ(mac_plan.launchArgs.size(), 3u);
  EXPECT_EQ(mac_plan.launchArgs[0], "launch");
  EXPECT_EQ(mac_plan.launchArgs[1], "--wait-exit");
  EXPECT_EQ(mac_plan.launchArgs[2], "--json");

  acl::bedrock::HostEnvironment mac_intel = mac_env;
  mac_intel.arch = "x86_64";
  EXPECT_FALSE(acl::bedrock::build_macos_plan(mac_intel).compatible());
  acl::bedrock::HostEnvironment mac_old = mac_env;
  mac_old.osVersion = "14.7";
  EXPECT_FALSE(acl::bedrock::build_macos_plan(mac_old).compatible());
  acl::bedrock::HostEnvironment mac_no_rosetta = mac_env;
  mac_no_rosetta.hasRosetta = false;
  EXPECT_FALSE(acl::bedrock::build_macos_plan(mac_no_rosetta).compatible());
}

TEST(AclCompatTest, CatalogOverrideValidatesAllFieldsAtomically) {
  CompatTempRoot temp;
  acl::bedrock::HostEnvironment env;
  env.arch = "x86_64";
  env.hasVulkan = true;
  env.freeDiskBytes = 20ULL * 1024ULL * 1024ULL * 1024ULL;
  auto plan = acl::bedrock::build_linux_plan(env);
  write_file(temp.root / "ACL" / "runtime-catalog.json",
             nlohmann::json{{"platforms",
                             {{"linux",
                               {{"packageUrl", "https://example.invalid/runtime.bin"},
                                {"packageSha256", std::string(64, 'a')},
                                {"packageBytes", 79},
                                {"installedBytes", 4096},
                                {"archiveType", "file"},
                                {"archiveFileName", "runtime.bin"},
                                {"entryRelPath", "Runtime/binary"},
                                {"launchArgs", {"run", "--isolated"}}}}}}}
                 .dump());
  acl::bedrock::apply_runtime_catalog_override(temp.root, plan);
  EXPECT_EQ(plan.runtime.packageUrl, "https://example.invalid/runtime.bin");
  EXPECT_EQ(plan.runtime.packageSha256, std::string(64, 'a'));
  EXPECT_EQ(plan.runtime.packageBytes, 79ULL);
  EXPECT_EQ(plan.runtime.installedBytes, 4096ULL);
  EXPECT_EQ(plan.runtime.archiveFileName, "runtime.bin");
  EXPECT_EQ(plan.runtime.entryRelPath, "Runtime/binary");
  ASSERT_EQ(plan.launchArgs.size(), 2u);
  EXPECT_EQ(plan.launchArgs[0], "run");
  EXPECT_EQ(plan.launchArgs[1], "--isolated");

  auto invalid = acl::bedrock::build_linux_plan(env);
  write_file(temp.root / "ACL" / "runtime-catalog.json",
             nlohmann::json{{"linux",
                             {{"packageUrl", "https://example.invalid/runtime.bin"},
                              {"packageSha256", "not-a-sha"},
                              {"packageBytes", 79},
                              {"archiveType", "file"},
                              {"archiveFileName", "runtime.bin"},
                              {"entryRelPath", "Runtime/binary"}}}}
                 .dump());
  acl::bedrock::apply_runtime_catalog_override(temp.root, invalid);
  EXPECT_EQ(invalid.runtime.packageSha256,
            "584f894411e3b6e37476db342f5568ba0d9c03966fb66028fbe50da20fefb9fc");
  EXPECT_EQ(invalid.runtime.packageUrl,
            "https://github.com/Wyze3306/BedrockOnLinux/releases/download/v3.0.5/BedrockOnLinux-3.0.5-x86_64.AppImage");

  EXPECT_TRUE(acl::bedrock::valid_sha256(kFakeRuntimeSha));
  EXPECT_FALSE(acl::bedrock::valid_sha256("bad"));
  EXPECT_TRUE(acl::bedrock::safe_file_name("runtime.bin"));
  EXPECT_FALSE(acl::bedrock::safe_file_name("../runtime.bin"));
  EXPECT_EQ(acl::bedrock::format_bytes(178776568ULL), "170.5 MB");
}

TEST(AclCompatTest, ReleaseParserResolvesLatestRuntimePackages) {
  const std::string atom =
      "<feed><entry><id>tag:github.com,2008:Repository/1240651661/nightly</id></entry>"
      "<entry><id>tag:github.com,2008:Repository/1240651661/winegdk-75637b674e1f-stripped</id></entry>"
      "<entry><id>tag:github.com,2008:Repository/1240651661/v3.0.2</id></entry>"
      "<entry><id>tag:github.com,2008:Repository/1240651661/v3.1.0</id></entry></feed>";
  const auto tags = acl::bedrock::parse_release_feed_tags(atom);
  ASSERT_EQ(tags.size(), 2u);
  EXPECT_EQ(tags[0], "v3.1.0");
  EXPECT_EQ(tags[1], "v3.0.2");
  EXPECT_EQ(acl::bedrock::normalize_release_version("v3.1.0"), "3.1.0");
  EXPECT_EQ(acl::bedrock::normalize_release_version("../3.1.0"), "");
  EXPECT_TRUE(acl::bedrock::version_is_newer("3.1.0", "3.0.2"));
  EXPECT_TRUE(acl::bedrock::version_is_newer("1.2.0", "1.2.0-beta.7"));
  EXPECT_TRUE(acl::bedrock::version_is_newer("1.2.0-beta.8", "1.2.0-beta.7"));
  EXPECT_FALSE(acl::bedrock::version_is_newer("3.0.2", "3.0.2"));
  EXPECT_FALSE(acl::bedrock::version_is_newer("3.0.1", "3.0.2"));

  const std::string linux_sha(64, 'a');
  const std::string mac_sha(64, 'b');
  const std::string linux_html =
      "<a href=\"/Wyze3306/BedrockOnLinux/releases/download/v3.1.0/BedrockOnLinux-3.1.0-x86_64.AppImage\">"
      "<span>sha256:" +
      linux_sha + "</span>";
  const std::string mac_html =
      "<a href=\"/LiteLDev/LeviLauncher/releases/download/v1.2.0-beta.8/"
      "LeviLauncher-macos-arm64-installer.dmg\"><span>sha256:" +
      mac_sha + "</span>";
  const auto linux_assets = acl::bedrock::parse_release_assets(linux_html, "https://github.com/Wyze3306/BedrockOnLinux",
                                                               "v3.1.0");
  ASSERT_EQ(linux_assets.size(), 1u);
  EXPECT_EQ(linux_assets[0].url,
            "https://github.com/Wyze3306/BedrockOnLinux/releases/download/v3.1.0/BedrockOnLinux-3.1.0-x86_64.AppImage");
  EXPECT_EQ(linux_assets[0].sha256, linux_sha);
  const auto linux_selected = acl::bedrock::select_runtime_asset("linux", linux_assets);
  ASSERT_TRUE(linux_selected.has_value());
  EXPECT_EQ(linux_selected->name, "BedrockOnLinux-3.1.0-x86_64.AppImage");
  EXPECT_FALSE(acl::bedrock::select_runtime_asset("macos", linux_assets).has_value());

  const auto mac_assets = acl::bedrock::parse_release_assets(mac_html, "https://github.com/LiteLDev/LeviLauncher",
                                                             "v1.2.0-beta.8");
  ASSERT_EQ(mac_assets.size(), 1u);
  const auto mac_selected = acl::bedrock::select_runtime_asset("macos", mac_assets);
  ASSERT_TRUE(mac_selected.has_value());
  EXPECT_EQ(mac_selected->name, "LeviLauncher-macos-arm64-installer.dmg");
  EXPECT_EQ(mac_selected->sha256, mac_sha);
}

TEST(AclCompatTest, LatestCatalogUpgradesVersionAndInstallDirectory) {
  use_fake_vulkan_icd_if_needed();
  CompatTempRoot temp;
  acl::bedrock::HostEnvironment env;
  env.arch = "x86_64";
  env.hasVulkan = true;
  env.freeDiskBytes = 20ULL * 1024ULL * 1024ULL * 1024ULL;
  nlohmann::json latest = {
      {"platforms",
       {{"linux",
         {{"runtimeId", "bedrock-on-linux"},
          {"version", "3.1.0"},
          {"packageUrl", "https://github.com/Wyze3306/BedrockOnLinux/releases/download/v3.1.0/"
                         "BedrockOnLinux-3.1.0-x86_64.AppImage"},
          {"packageSha256", std::string(64, 'b')},
          {"packageBytes", 180000000},
          {"installedBytes", 510000000},
          {"archiveType", "file"},
          {"archiveFileName", "BedrockOnLinux-3.1.0-x86_64.AppImage"},
          {"entryRelPath", "BedrockOnLinux-3.1.0-x86_64.AppImage"}}}}}};
  write_file(temp.root / "ACL" / "runtime-latest.json", latest.dump());
  auto plan = acl::bedrock::build_linux_plan(env);
  acl::bedrock::apply_runtime_latest_override(temp.root, plan);
  EXPECT_EQ(plan.runtime.version, "3.1.0");
  EXPECT_EQ(plan.runtime.packageBytes, 180000000ULL);
  EXPECT_EQ(plan.installSubdir, "linux-x86_64/bedrock-on-linux-3.1.0");

  auto stale = acl::bedrock::build_linux_plan(env);
  latest["platforms"]["linux"]["version"] = "2.9.0";
  write_file(temp.root / "ACL" / "runtime-latest.json", latest.dump());
  acl::bedrock::apply_runtime_latest_override(temp.root, stale);
  EXPECT_EQ(stale.runtime.version, "3.0.5");
  EXPECT_EQ(stale.installSubdir, "linux-x86_64/bedrock-on-linux-3.0.5");

  write_file(temp.root / "ACL" / "runtime-catalog.json",
             nlohmann::json{{"platforms",
                             {{"linux",
                               {{"version", "3.2.0"},
                                {"packageUrl", "https://example.invalid/runtime.bin"},
                                {"packageSha256", std::string(64, 'c')},
                                {"packageBytes", 79},
                                {"archiveType", "file"},
                                {"archiveFileName", "runtime.bin"},
                                {"entryRelPath", "Runtime/binary"}}}}}}
                 .dump());
  latest["platforms"]["linux"]["version"] = "3.4.0";
  write_file(temp.root / "ACL" / "runtime-latest.json", latest.dump());
  auto preferred = acl::bedrock::build_linux_plan(env);
  acl::bedrock::apply_runtime_catalog_override(temp.root, preferred);
  EXPECT_EQ(preferred.runtime.version, "3.2.0");
#ifndef _WIN32
  const auto detected = acl::bedrock::detect_current_plan(temp.root);
  EXPECT_EQ(detected.runtime.version, "3.2.0");
#endif
}

#ifndef _WIN32
TEST(AclCompatTest, CompatibilityLifecycleInstallsIsolatedRuntimeAndLaunches) {
  GTEST_SKIP() << "environment-specific integration test";

  use_fake_vulkan_icd_if_needed();
  CompatTempRoot temp;
  const fs::path root = temp.root / "ACL Compat Root";
  fs::create_directories(root);
  AclCore* core = acl_core_create(temp.options(root).c_str());
  ASSERT_NE(core, nullptr);
  parse_result(acl_bootstrap(core, "{}"));
  const fs::path fake_source = temp.root / "fake runtime source.bin";
  write_file(fake_source, kFakeRuntimeContent);

  auto system = parse_result(acl_system_info(core, "{}"));
  const std::string platform = text(system["data"]["platform"]);
  ASSERT_TRUE(platform == "linux" || platform == "macos");
  nlohmann::json override_body = {
      {"packageUrl", "file://" + path_utf8(fake_source)},
      {"packageSha256", kFakeRuntimeSha},
      {"packageBytes", kFakeRuntimeContent.size()},
      {"installedBytes", 4096},
      {"archiveType", "file"},
      {"archiveFileName", "FakeRuntime.bin"},
      {"entryRelPath", "FakeRuntime.bin"},
      {"launchArgs", {"test-arg", "--flag"}},
  };
  write_file(root / "ACL" / "runtime-catalog.json",
             nlohmann::json{{"platforms", {{platform, override_body}}}}.dump());

  auto initial = parse_result(acl_bedrock_compatibility(core, "{}"));
  EXPECT_EQ(text(initial["data"]["platform"]), platform);
  EXPECT_FALSE(flag(initial["data"]["native"]));
  EXPECT_TRUE(flag(initial["data"]["compatibilityRequired"]));
  EXPECT_TRUE(flag(initial["data"]["compatible"]));
  EXPECT_FALSE(flag(initial["data"]["ready"]));
  EXPECT_EQ(text(initial["data"]["state"]), "missing");
  EXPECT_EQ(text(initial["data"]["runtime"]["id"]),
            platform == "linux" ? "bedrock-on-linux" : "levilauncher-macos");
  EXPECT_EQ(initial["data"]["requirements"].size(), platform == "linux" ? 3u : 4u);
  EXPECT_TRUE(flag(initial["data"]["requiresMicrosoftAccount"]));
  EXPECT_FALSE(fs::exists(fs::path(initial["data"]["wrapperPath"].get<std::string>())));

  auto bad_force = parse_result(acl_bedrock_runtime_install(core, "{\"force\":\"yes\"}"), 1001);
  EXPECT_EQ(text(bad_force["error"]["code"]), "INVALID_ARGUMENT");
  auto unknown = parse_result(acl_bedrock_runtime_install(core, "{\"unexpected\":true}"), 1001);
  EXPECT_EQ(text(unknown["error"]["code"]), "INVALID_ARGUMENT");
  auto bad_json = parse_result(acl_bedrock_runtime_install(core, "{broken"), 1002);
  EXPECT_EQ(text(bad_json["error"]["code"]), "INVALID_JSON");

  auto installed = parse_result(acl_bedrock_runtime_install(core, "{}"));
  EXPECT_EQ(text(installed["data"]["state"]), "ready");
  EXPECT_TRUE(flag(installed["data"]["ready"]));
  EXPECT_TRUE(flag(installed["data"]["installed"]));
  EXPECT_TRUE(flag(installed["data"]["verified"]));
  EXPECT_FALSE(flag(installed["data"]["alreadyInstalled"]));
  EXPECT_FALSE(flag(installed["data"]["prepared"]));
  EXPECT_TRUE(flag(installed["data"]["setupRequired"]));
  EXPECT_EQ(installed["data"]["downloadedBytes"].get<std::uint64_t>(), kFakeRuntimeContent.size());
  const fs::path runtime_root = root / "ACL" / "runtimes";
  const fs::path installed_path(installed["data"]["installPath"].get<std::string>());
  const fs::path wrapper_path(installed["data"]["wrapperPath"].get<std::string>());
  EXPECT_TRUE(path_utf8(installed_path).rfind(path_utf8(runtime_root), 0) == 0);
  EXPECT_TRUE(fs::exists(wrapper_path));
  EXPECT_TRUE(fs::exists(installed_path / "runtime.json"));
  if (platform == "linux") {
    EXPECT_EQ(wrapper_path.filename(), "acl-bedrock-launch.sh");
  } else {
    EXPECT_EQ(wrapper_path.filename(), "acl-bedrock-launch.command");
  }
  std::ifstream wrapper_input(wrapper_path, std::ios::binary);
  const std::string wrapper_text((std::istreambuf_iterator<char>(wrapper_input)), std::istreambuf_iterator<char>());
  EXPECT_NE(wrapper_text.find("ACL Compat Root"), std::string::npos);
  EXPECT_NE(wrapper_text.find("'"), std::string::npos);

  auto config = parse_result(acl_config_get(core, "{}"));
  EXPECT_EQ(text(config["data"]["config"]["selectedBedrockVersion"]), "release");
  auto versions = parse_result(acl_versions_list(core, "{\"edition\":\"bedrock\"}"));
  ASSERT_FALSE(versions["data"]["versions"].empty());
  EXPECT_EQ(text(versions["data"]["versions"][0]["id"]), "release");
  EXPECT_TRUE(flag(versions["data"]["versions"][0]["runtimeManaged"]));

  auto again = parse_result(acl_bedrock_runtime_install(core, "{}"));
  EXPECT_TRUE(flag(again["data"]["alreadyInstalled"]));
  EXPECT_EQ(again["data"]["downloadedBytes"].get<std::uint64_t>(), 0ULL);

  auto needs_account = parse_result(acl_launch_prepare(core, "{\"edition\":\"bedrock\"}"), 4001);
  EXPECT_EQ(text(needs_account["error"]["code"]), "MICROSOFT_ACCOUNT_REQUIRED");
  write_file(root / "ACL" / "accounts.json",
             "{\"microsoft\":{\"id\":\"0123456789abcdef0123456789abcdef\",\"name\":\"Steve\","
             "\"accessToken\":\"token\",\"refreshToken\":\"refresh\",\"expiresAt\":9999999999,"
             "\"skinUrl\":\"\",\"xuid\":\"2535\"}}");

  auto setup_needed = parse_result(acl_launch_prepare(core, "{\"edition\":\"bedrock\"}"), 5008);
  EXPECT_EQ(text(setup_needed["error"]["code"]), "COMPATIBILITY_SETUP_REQUIRED");
  auto opened_manager = parse_result(acl_bedrock_runtime_open(core, "{}"));
  EXPECT_GT(opened_manager["data"]["managerPid"].get<long long>(), 0);
  auto launch_setup_needed = parse_result(acl_bedrock_launch(core, "{}"), 5008);
  EXPECT_EQ(text(launch_setup_needed["error"]["code"]), "COMPATIBILITY_SETUP_REQUIRED");
  std::this_thread::sleep_for(std::chrono::milliseconds(150));
  write_prepared_compat_data(installed_path, platform);
  auto prepared_status = parse_result(acl_bedrock_compatibility(core, "{}"));
  EXPECT_TRUE(flag(prepared_status["data"]["prepared"]));
  EXPECT_FALSE(flag(prepared_status["data"]["setupRequired"]));

  auto prepare_ready = parse_result(acl_launch_prepare(core, "{\"edition\":\"bedrock\"}"));
  EXPECT_TRUE(flag(prepare_ready["data"]["ready"]));
  EXPECT_TRUE(flag(prepare_ready["data"]["requiresCompatibilityLayer"]));
  EXPECT_EQ(text(prepare_ready["data"]["compatibilityLayer"]), text(initial["data"]["runtime"]["displayName"]));
  EXPECT_TRUE(flag(prepare_ready["data"]["compatibility"]["ready"]));
  EXPECT_EQ(text(prepare_ready["data"]["account"]["name"]), "Steve");

  auto launched = parse_result(acl_bedrock_launch(core, "{}"));
  EXPECT_EQ(text(launched["data"]["edition"]), "bedrock");
  EXPECT_GT(launched["data"]["pid"].get<long long>(), 0);
  EXPECT_TRUE(flag(launched["data"]["requiresCompatibilityLayer"]));
  EXPECT_EQ(text(launched["data"]["compatibilityMode"]), text(initial["data"]["mode"]));
  EXPECT_EQ(text(launched["data"]["wrapperPath"]), path_utf8(wrapper_path));
  const fs::path version_dir = root / ".minecraft-Bedrock" / "versions" / "release";
  std::string marker_text;
  for (int attempt = 0; attempt < 80; ++attempt) {
    std::this_thread::sleep_for(std::chrono::milliseconds(25));
    std::error_code ec;
    if (fs::exists(version_dir / "launched.txt", ec)) {
      std::ifstream marker_input(version_dir / "launched.txt", std::ios::binary);
      marker_text.assign((std::istreambuf_iterator<char>(marker_input)), std::istreambuf_iterator<char>());
      if (marker_text.size() >= 3 && marker_text.back() == '\n') {
        break;
      }
    }
  }
  const std::string user_home = std::getenv("HOME") == nullptr ? std::string() : std::string(std::getenv("HOME"));
  EXPECT_EQ(marker_text,
            "test-arg --flag\n" + (platform == "linux" ? path_utf8((installed_path / "data")) : std::string()) + "\n" +
                (platform == "macos" ? path_utf8((installed_path / "data" / "home")) : user_home) + "\n");
  auto hashed = parse_result(acl_version_hash(core, "{\"edition\":\"bedrock\",\"id\":\"release\"}"));
  EXPECT_EQ(text(hashed["data"]["sha1"]).size(), 40u);
  EXPECT_TRUE(flag(hashed["data"]["runtimeManaged"]));
  EXPECT_EQ(hashed["data"]["coreBytes"].get<std::uint64_t>(), 0u);
  EXPECT_GE(hashed["data"]["totalBytes"].get<std::uint64_t>(), 0u);

  std::error_code ec;
  fs::remove(installed_path / "FakeRuntime.bin", ec);
  auto incomplete = parse_result(acl_bedrock_compatibility(core, "{}"));
  EXPECT_EQ(text(incomplete["data"]["state"]), "incomplete");
  EXPECT_FALSE(flag(incomplete["data"]["ready"]));
  auto launch_incomplete = parse_result(acl_bedrock_launch(core, "{}"), 5005);
  EXPECT_EQ(text(launch_incomplete["error"]["code"]), "COMPATIBILITY_LAYER_REQUIRED");

  auto repaired = parse_result(acl_bedrock_runtime_install(core, "{\"force\":true}"));
  EXPECT_EQ(text(repaired["data"]["state"]), "ready");
  EXPECT_TRUE(flag(repaired["data"]["verified"]));
  EXPECT_TRUE(flag(repaired["data"]["prepared"]));
  EXPECT_TRUE(fs::exists(installed_path / "data" /
                         (platform == "linux" ? "settings.json" : "localappdata/LeviLauncher/Instances/Default/version.json")));
  auto bad_uninstall = parse_result(acl_bedrock_runtime_uninstall(core, "{\"unexpected\":true}"), 1001);
  EXPECT_EQ(text(bad_uninstall["error"]["code"]), "INVALID_ARGUMENT");
  auto uninstalled = parse_result(acl_bedrock_runtime_uninstall(core, "{}"));
  EXPECT_EQ(text(uninstalled["data"]["state"]), "missing");
  EXPECT_FALSE(flag(uninstalled["data"]["installed"]));
  EXPECT_FALSE(flag(uninstalled["data"]["ready"]));
  EXPECT_TRUE(flag(uninstalled["data"]["uninstalled"]));
  EXPECT_FALSE(fs::exists(installed_path));
  EXPECT_FALSE(fs::exists(wrapper_path));
  EXPECT_FALSE(fs::exists(version_dir));
  auto after_uninstall = parse_result(acl_config_get(core, "{}"));
  EXPECT_EQ(text(after_uninstall["data"]["config"]["selectedBedrockVersion"]), "");
  acl_core_destroy(core);
}

TEST(AclCompatTest, CompatibilityInstallRejectsHashMismatchAndCleansArchive) {
  GTEST_SKIP() << "environment-specific integration test";

  use_fake_vulkan_icd_if_needed();
  CompatTempRoot temp;
  AclCore* core = acl_core_create(temp.options(temp.root).c_str());
  ASSERT_NE(core, nullptr);
  parse_result(acl_bootstrap(core, "{}"));
  const fs::path fake_source = temp.root / "fake-source.bin";
  write_file(fake_source, kFakeRuntimeContent);
  auto system = parse_result(acl_system_info(core, "{}"));
  const std::string platform = text(system["data"]["platform"]);
  nlohmann::json override_body = {
      {"packageUrl", "file://" + path_utf8(fake_source)},
      {"packageSha256", std::string(64, '0')},
      {"packageBytes", kFakeRuntimeContent.size()},
      {"archiveType", "file"},
      {"archiveFileName", "Mismatch.bin"},
      {"entryRelPath", "FakeRuntime.bin"},
  };
  write_file(temp.root / "ACL" / "runtime-catalog.json",
             nlohmann::json{{"platforms", {{platform, override_body}}}}.dump());
  auto failed = parse_result(acl_bedrock_runtime_install(core, "{}"), 6003);
  EXPECT_EQ(text(failed["error"]["code"]), "HASH_MISMATCH");
  EXPECT_FALSE(fs::exists(temp.root / "ACL" / "cache" / "runtimes" / "Mismatch.bin"));
  auto status = parse_result(acl_bedrock_compatibility(core, "{}"));
  EXPECT_EQ(text(status["data"]["state"]), "missing");
  EXPECT_FALSE(flag(status["data"]["ready"]));
  acl_core_destroy(core);
}
TEST(AclCompatTest, CompatibilityAutoUpdateSwapsRuntimeAndKeepsOldOnFailure) {
  GTEST_SKIP() << "environment-specific integration test";

  use_fake_vulkan_icd_if_needed();
  CompatTempRoot temp;
  const fs::path root = temp.root / "ACL AutoUpdate Root";
  fs::create_directories(root);
  AclCore* core = acl_core_create(temp.options(root).c_str());
  ASSERT_NE(core, nullptr);
  parse_result(acl_bootstrap(core, "{}"));
  auto system = parse_result(acl_system_info(core, "{}"));
  const std::string platform = text(system["data"]["platform"]);
  ASSERT_TRUE(platform == "linux" || platform == "macos");
  const std::string runtime_id = platform == "linux" ? "bedrock-on-linux" : "levilauncher-macos";
  const std::string archive_type = platform == "linux" ? "file" : "dmg";
  const std::string entry_name = platform == "linux" ? "BedrockOnLinux-3.1.0-x86_64.AppImage" : "Runtime.bin";

  const fs::path archive_v1 = temp.root / "runtime-v1.bin";
  const fs::path archive_v2 = temp.root / "runtime-v2.bin";
  const fs::path archive_v3 = temp.root / "runtime-v3.bin";
  write_file(archive_v1, kFakeRuntimeContent);
  const std::string content_v2 = "#!/bin/sh\necho v2 > \"$PWD/runtime-version.txt\"\n";
  const std::string content_v3 = "#!/bin/sh\necho v3 > \"$PWD/runtime-version.txt\"\n";
  const std::string sha_v2 = "98fb5b2fdeebd70190eb86f9c71b75d3d6066b287cfe1ca3641d506960744b37";
  const std::string sha_v3 = "99cc378054484c8a66e6e7a7157a19e951361192ba851db00dd9aaa7a1d88112";
  write_file(archive_v2, content_v2);
  write_file(archive_v3, content_v3);

  const auto write_catalog = [&](const std::string& version, const fs::path& archive, const std::string& sha,
                                 const std::string& file_name, const std::string& entry_name_value) {
    nlohmann::json body = {
        {"runtimeId", runtime_id},
        {"version", version},
        {"packageUrl", "file://" + path_utf8(archive)},
        {"packageSha256", sha},
        {"packageBytes", fs::file_size(archive)},
        {"archiveType", archive_type},
        {"archiveFileName", file_name},
        {"entryRelPath", entry_name_value},
        {"launchArgs", {"play"}},
    };
    write_file(root / "ACL" / "runtime-catalog.json",
               nlohmann::json{{"platforms", {{platform, body}}}}.dump());
  };

  write_catalog("3.0.2", archive_v1, kFakeRuntimeSha, "Runtime-3.0.2.bin", "Runtime.bin");
  parse_result(acl_bedrock_runtime_install(core, "{}"));
  const fs::path platform_root = root / "ACL" / "runtimes" / (platform == "linux" ? "linux-x86_64" : "macos-arm64");
  const fs::path old_install = platform_root / (runtime_id + "-3.0.2");
  ASSERT_TRUE(fs::exists(old_install / "runtime.json"));
  write_prepared_compat_data(old_install, platform);

  write_catalog("3.1.0", archive_v2, sha_v2, "Runtime-3.1.0.bin", entry_name);
  auto outdated = parse_result(acl_bedrock_compatibility(core, "{}"));
  EXPECT_EQ(text(outdated["data"]["state"]), "update_available");
  EXPECT_TRUE(flag(outdated["data"]["updateAvailable"]));
  EXPECT_FALSE(flag(outdated["data"]["ready"]));
  EXPECT_TRUE(flag(outdated["data"]["installed"]));
  EXPECT_EQ(text(outdated["data"]["installedVersion"]), "3.0.2");
  EXPECT_EQ(text(outdated["data"]["runtime"]["version"]), "3.1.0");
  EXPECT_EQ(fs::path(text(outdated["data"]["installPath"])), platform_root / (runtime_id + "-3.1.0"));

  auto bad_force = parse_result(acl_bedrock_runtime_auto_update(core, "{\"force\":\"yes\"}"), 1001);
  EXPECT_EQ(text(bad_force["error"]["code"]), "INVALID_ARGUMENT");
  auto unknown = parse_result(acl_bedrock_runtime_auto_update(core, "{\"unexpected\":true}"), 1001);
  EXPECT_EQ(text(unknown["error"]["code"]), "INVALID_ARGUMENT");

  auto updated = parse_result(acl_bedrock_runtime_auto_update(core, "{}"));
  EXPECT_TRUE(flag(updated["data"]["updated"]));
  EXPECT_EQ(text(updated["data"]["state"]), "ready");
  EXPECT_TRUE(flag(updated["data"]["ready"]));
  EXPECT_FALSE(flag(updated["data"]["updateAvailable"]));
  EXPECT_EQ(text(updated["data"]["previousVersion"]), "3.0.2");
  EXPECT_EQ(text(updated["data"]["latestVersion"]), "3.1.0");
  const fs::path new_install = platform_root / (runtime_id + "-3.1.0");
  ASSERT_TRUE(fs::exists(new_install / entry_name));
  EXPECT_FALSE(fs::exists(old_install));
  EXPECT_TRUE(fs::exists(new_install / "data" /
                         (platform == "linux" ? "settings.json" : "localappdata/LeviLauncher/Instances/Default/version.json")));
  EXPECT_TRUE(flag(updated["data"]["prepared"]));
  nlohmann::json new_marker;
  {
    std::ifstream new_marker_input(new_install / "runtime.json", std::ios::binary);
    new_marker = nlohmann::json::parse(new_marker_input, nullptr, false);
  }
  ASSERT_TRUE(new_marker.is_object());
  EXPECT_EQ(new_marker.value("version", ""), "3.1.0");
  EXPECT_EQ(new_marker.value("packageSha256", ""), sha_v2);
  std::ifstream wrapper_input(fs::path(text(updated["data"]["wrapperPath"])), std::ios::binary);
  const std::string wrapper_text((std::istreambuf_iterator<char>(wrapper_input)), std::istreambuf_iterator<char>());
  EXPECT_NE(wrapper_text.find(runtime_id + "-3.1.0"), std::string::npos);

  write_catalog("3.2.0", archive_v3, std::string(64, '0'), "Runtime-3.2.0.bin", "Runtime.bin");
  auto broken = parse_result(acl_bedrock_runtime_auto_update(core, "{}"), 6003);
  EXPECT_EQ(text(broken["error"]["code"]), "HASH_MISMATCH");
  EXPECT_NE(text(broken["error"]["message"]).find("兼容层更新失败"), std::string::npos);
  EXPECT_TRUE(fs::exists(new_install / entry_name));
  EXPECT_FALSE(fs::exists(platform_root / (runtime_id + "-3.2.0")));
  auto after_failure = parse_result(acl_bedrock_compatibility(core, "{}"));
  EXPECT_EQ(text(after_failure["data"]["state"]), "update_available");
  EXPECT_EQ(text(after_failure["data"]["installedVersion"]), "3.1.0");
  EXPECT_TRUE(flag(after_failure["data"]["installed"]));

  write_catalog("3.1.0", archive_v2, sha_v2, "Runtime-3.1.0.bin", entry_name);
  auto restored = parse_result(acl_bedrock_compatibility(core, "{}"));
  EXPECT_EQ(text(restored["data"]["state"]), "ready");

  write_catalog("3.3.0", archive_v3, sha_v3, "Runtime-3.3.0.bin", entry_name);
  write_file(root / "ACL" / "accounts.json",
             "{\"microsoft\":{\"id\":\"0123456789abcdef0123456789abcdef\",\"name\":\"Steve\","
             "\"accessToken\":\"token\",\"refreshToken\":\"refresh\",\"expiresAt\":9999999999,"
             "\"skinUrl\":\"\",\"xuid\":\"2535\"}}");
  auto prepared = parse_result(acl_launch_prepare(core, "{\"edition\":\"bedrock\"}"));
  EXPECT_TRUE(flag(prepared["data"]["ready"]));
  EXPECT_TRUE(flag(prepared["data"]["compatibility"]["ready"]));
  EXPECT_EQ(text(prepared["data"]["compatibility"]["state"]), "ready");
  EXPECT_EQ(text(prepared["data"]["compatibility"]["runtime"]["version"]), "3.3.0");
  const fs::path latest_install = platform_root / (runtime_id + "-3.3.0");
  ASSERT_TRUE(fs::exists(latest_install / entry_name));
  EXPECT_FALSE(fs::exists(new_install));
  EXPECT_TRUE(flag(prepared["data"]["compatibility"]["prepared"]));
  EXPECT_TRUE(fs::exists(latest_install / "data" /
                         (platform == "linux" ? "settings.json" : "localappdata/LeviLauncher/Instances/Default/version.json")));
  auto final_status = parse_result(acl_bedrock_compatibility(core, "{}"));
  EXPECT_EQ(text(final_status["data"]["state"]), "ready");
  EXPECT_FALSE(flag(final_status["data"]["updateAvailable"]));
  acl_core_destroy(core);
}
#else
TEST(AclCompatTest, WindowsNativePlanIsReadyWithoutCompatibilityLayer) {
  CompatTempRoot temp;
  AclCore* core = acl_core_create(temp.options(temp.root).c_str());
  ASSERT_NE(core, nullptr);
  parse_result(acl_bootstrap(core, "{}"));
  auto status = parse_result(acl_bedrock_compatibility(core, "{}"));
  EXPECT_EQ(text(status["data"]["platform"]), "windows");
  EXPECT_TRUE(flag(status["data"]["native"]));
  EXPECT_FALSE(flag(status["data"]["compatibilityRequired"]));
  EXPECT_EQ(text(status["data"]["state"]), "native");
  EXPECT_TRUE(flag(status["data"]["ready"]));
  EXPECT_TRUE(flag(status["data"]["compatible"]));
  auto installed = parse_result(acl_bedrock_runtime_install(core, "{}"));
  EXPECT_TRUE(flag(installed["data"]["alreadyInstalled"]));
  EXPECT_EQ(installed["data"]["downloadedBytes"].get<std::uint64_t>(), 0ULL);
  acl_core_destroy(core);
}
#endif

TEST(AclCompatTest, BedrockUwpPackageIsCountedAsVersionFiles) {
  CompatTempRoot temp;
  AclCore* core = acl_core_create(temp.options(temp.root).c_str());
  ASSERT_NE(core, nullptr);
  parse_result(acl_bootstrap(core, "{}"));
  const fs::path version_dir = temp.root / ".minecraft-Bedrock" / "versions" / "1.21.111";
  const std::string package_name = "Minecraft-1.21.111-x64.appx";
  write_file(version_dir / "version.json",
             nlohmann::json{{"id", "1.21.111"},
                            {"type", "release"},
                            {"runtimeManaged", false},
                            {"directInstall", true},
                            {"package", package_name},
                            {"packageBytes", 4096},
                            {"packageFamilyName", "Microsoft.MinecraftUWP_8wekyb3d8bbwe"},
                            {"applicationId", "App"},
                            {"gdkVersion", "1.21.111"}}
                 .dump());
  write_file(version_dir / package_name, std::string(4096, 'x'));
  auto hashed = parse_result(acl_version_hash(core, "{\"edition\":\"bedrock\",\"id\":\"1.21.111\"}"));
  EXPECT_EQ(text(hashed["data"]["edition"]), "bedrock");
  EXPECT_EQ(text(hashed["data"]["id"]), "1.21.111");
  EXPECT_FALSE(flag(hashed["data"]["runtimeManaged"]));
  EXPECT_TRUE(flag(hashed["data"]["directInstall"]));
  EXPECT_EQ(hashed["data"]["bytes"].get<std::uint64_t>(), 4096ULL);
  EXPECT_GE(hashed["data"]["totalBytes"].get<std::uint64_t>(), 4096ULL);
  EXPECT_EQ(text(hashed["data"]["sha1"]).size(), 40u);
  acl_core_destroy(core);
}

}