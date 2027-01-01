#include "bedrock_plan.hpp"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <sstream>

#if !defined(_WIN32)
#include <sys/utsname.h>
#endif

namespace acl::bedrock {

namespace {

constexpr std::uint64_t kGiB = 1024ULL * 1024ULL * 1024ULL;

std::string linux_os_version() {
  std::ifstream input("/etc/os-release");
  std::string line;
  while (std::getline(input, line)) {
    if (line.rfind("PRETTY_NAME=", 0) == 0) {
      std::string value = line.substr(12);
      if (value.size() >= 2 && value.front() == '"' && value.back() == '"') {
        value = value.substr(1, value.size() - 2);
      }
      return value;
    }
  }
  return "Linux";
}

std::string linux_arch() {
#if defined(__linux__)
  struct utsname info {};
  if (uname(&info) == 0) {
    return info.machine;
  }
#endif
  return "x86_64";
}

bool linux_has_vulkan_icd_file(const std::string& path) {
  std::error_code ec;
  if (!std::filesystem::is_regular_file(path, ec)) {
    return false;
  }
  // A driver file can be present while its loader library is gone (removed
  // driver packages). Reading the JSON catches that before launching a game
  // that would stop in DXVK's first call.
  std::ifstream input(path);
  std::stringstream buffer;
  buffer << input.rdbuf();
  const std::string content = buffer.str();
  const std::size_t key = content.find("\"library_path\"");
  if (key == std::string::npos) {
    return false;
  }
  const std::size_t begin = content.find('"', key + 14);
  if (begin == std::string::npos) {
    return false;
  }
  const std::size_t end = content.find('"', begin + 1);
  if (end == std::string::npos || end <= begin + 1) {
    return false;
  }
  const std::string library = content.substr(begin + 1, end - begin - 1);
  if (library.empty()) {
    return false;
  }
  std::filesystem::path resolved(library);
  if (resolved.is_relative()) {
    if (library.find('/') == std::string::npos) {
      // A bare soname such as libGLX_nvidia.so.0 is resolved by the dynamic
      // linker's search path (typical for the NVIDIA ICD); the JSON being
      // installed is the useful signal here.
      return true;
    }
    resolved = std::filesystem::path(path).parent_path() / resolved;
  }
  for (const auto& candidate : {resolved, std::filesystem::path(library)}) {
    ec.clear();
    if (std::filesystem::exists(candidate, ec)) {
      return true;
    }
  }
  return false;
}

bool linux_has_vulkan() {
#if defined(__linux__)
  std::error_code ec;
  auto scan_env = [](const char* name) {
    const char* value = std::getenv(name);
    if (value == nullptr || *value == '\0') {
      return false;
    }
    std::stringstream list(value);
    std::string item;
    while (std::getline(list, item, ':')) {
      if (!item.empty() && linux_has_vulkan_icd_file(item)) {
        return true;
      }
    }
    return false;
  };
  if (scan_env("VK_DRIVER_FILES") || scan_env("VK_ICD_FILENAMES")) {
    return true;
  }
  for (const char* directory : {"/usr/share/vulkan/icd.d", "/usr/local/share/vulkan/icd.d", "/etc/vulkan/icd.d"}) {
    if (!std::filesystem::is_directory(directory, ec)) {
      continue;
    }
    for (const auto& entry : std::filesystem::directory_iterator(directory, ec)) {
      if (!ec && entry.path().extension() == ".json" && linux_has_vulkan_icd_file(entry.path().string())) {
        return true;
      }
    }
  }
  // Having libvulkan.so.1 alone does not mean a driver is installed: the
  // loader is pulled in by many packages, and pretending that is a working
  // Vulkan makes the compatibility layer download and then fail on launch.
  return false;
#else
  return false;
#endif
}

}

HostEnvironment detect_linux_environment(const std::filesystem::path& root) {
  HostEnvironment environment;
  environment.arch = linux_arch();
  environment.osVersion = linux_os_version();
  environment.hasVulkan = linux_has_vulkan();
  std::error_code ec;
  std::filesystem::create_directories(root, ec);
  ec.clear();
  const auto space = std::filesystem::space(root, ec);
  if (!ec) {
    environment.freeDiskBytes = static_cast<std::uint64_t>(space.available);
  }
  return environment;
}

PlatformPlan build_linux_plan(const HostEnvironment& environment) {
  PlatformPlan plan;
  plan.platform = "linux";
  plan.arch = environment.arch.empty() ? "x86_64" : environment.arch;
  plan.native = false;
  plan.mode = "wine-gdk";
  plan.installSubdir = "linux-" + plan.arch + "/bedrock-on-linux-3.0.5";
  plan.wrapperFileName = "acl-bedrock-launch.sh";
  plan.launchArgs = {"play"};
  plan.dataDirName = "data";
  plan.notice = "";
  plan.runtime = {
      "bedrock-on-linux",
      "BedrockOnLinux",
      "BedrockOnLinux",
      "WineGDK",
      "3.0.5",
      "https://github.com/Wyze3306/BedrockOnLinux",
      "MIT",
      "https://github.com/Wyze3306/BedrockOnLinux/blob/main/LICENSE",
      "https://github.com/Wyze3306/BedrockOnLinux/releases/download/v3.0.5/BedrockOnLinux-3.0.5-x86_64.AppImage",
      "584f894411e3b6e37476db342f5568ba0d9c03966fb66028fbe50da20fefb9fc",
      178776568ULL,
      480000000ULL,
      8ULL * kGiB,
      "file",
      "BedrockOnLinux-3.0.5-x86_64.AppImage",
      "BedrockOnLinux-3.0.5-x86_64.AppImage",
      "",
      "",
  };
  const bool arch_ok = plan.arch == "x86_64";
  const bool disk_ok = environment.freeDiskBytes >= 8ULL * kGiB;
  plan.requirements = {
      {"arch", "架构",
       arch_ok ? "x86_64" : "仅支持 x86_64",
       arch_ok, true},
      {"vulkan", "Vulkan",
       environment.hasVulkan ? "已检测到" : "未检测到",
       environment.hasVulkan, true},
      {"disk", "磁盘空间",
       "可用 " + format_bytes(environment.freeDiskBytes) + " / 需要 8 GB",
       disk_ok, true},
  };
  return plan;
}

}