#include "bedrock_plan.hpp"

#include <array>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

#if defined(__APPLE__)
#include <sys/utsname.h>
#endif

namespace acl::bedrock {

namespace {

constexpr std::uint64_t kGiB = 1024ULL * 1024ULL * 1024ULL;

std::string run_capture(const char* command) {
#if defined(__APPLE__)
  std::array<char, 256> buffer{};
  FILE* pipe = popen(command, "r");
  if (pipe == nullptr) {
    return {};
  }
  std::string output;
  while (fgets(buffer.data(), static_cast<int>(buffer.size()), pipe) != nullptr) {
    output += buffer.data();
  }
  pclose(pipe);
  while (!output.empty() && (output.back() == '\n' || output.back() == '\r' || output.back() == ' ')) {
    output.pop_back();
  }
  return output;
#else
  (void)command;
  return {};
#endif
}

std::string macos_arch() {
#if defined(__APPLE__)
  struct utsname info {};
  if (uname(&info) == 0) {
    return info.machine;
  }
#endif
  return "arm64";
}

std::string macos_version() {
  const std::string version = run_capture("sw_vers -productVersion");
  return version.empty() ? "15.0" : version;
}

bool macos_has_rosetta() {
#if defined(__APPLE__)
  std::error_code ec;
  if (std::filesystem::exists("/Library/Apple/usr/share/rosetta/rosetta", ec)) {
    return true;
  }
  const int status = std::system("pkgutil --pkg-info com.apple.pkg.RosettaUpdateAuto >/dev/null 2>&1");
  return status == 0;
#else
  return false;
#endif
}

int macos_major_version(const std::string& version) {
  std::string major;
  for (const char ch : version) {
    if (ch == '.') {
      break;
    }
    if (ch >= '0' && ch <= '9') {
      major.push_back(ch);
    }
  }
  return major.empty() ? 0 : std::atoi(major.c_str());
}

}

HostEnvironment detect_macos_environment(const std::filesystem::path& root) {
  HostEnvironment environment;
  environment.arch = macos_arch();
  environment.osVersion = macos_version();
  environment.hasVulkan = false;
  environment.hasRosetta = macos_has_rosetta();
  std::error_code ec;
  std::filesystem::create_directories(root, ec);
  ec.clear();
  const auto space = std::filesystem::space(root, ec);
  if (!ec) {
    environment.freeDiskBytes = static_cast<std::uint64_t>(space.available);
  }
  return environment;
}

PlatformPlan build_macos_plan(const HostEnvironment& environment) {
  PlatformPlan plan;
  plan.platform = "macos";
  plan.arch = environment.arch.empty() ? "arm64" : environment.arch;
  plan.native = false;
  plan.mode = "metal-wine";
  plan.installSubdir = "macos-" + plan.arch + "/levilauncher-1.2.0-beta.7";
  plan.wrapperFileName = "acl-bedrock-launch.command";
  // --wait-exit keeps the launcher process (the one ACL tracks) alive for
  // the whole session. Without it LeviLauncher returns as soon as the game
  // window appears and ACL would report an unexpected exit moments later.
  plan.launchArgs = {"launch", "--wait-exit", "--json"};
  plan.dataDirName = "data";
  plan.notice = "";
  plan.runtime = {
      "levilauncher-macos",
      "LeviLauncher",
      "LeviLauncher",
      "Wine",
      "1.2.0-beta.7",
      "https://github.com/LiteLDev/LeviLauncher",
      "GPL-3.0-only",
      "https://github.com/LiteLDev/LeviLauncher/blob/main/COPYING",
      "https://github.com/LiteLDev/LeviLauncher/releases/download/v1.2.0-beta.7/LeviLauncher-macos-arm64-installer.dmg",
      "cfba4bb5aa47000d31fec9762a9e3dec628879693fad3b082cc021db4a012efa",
      26976240ULL,
      160000000ULL,
      8ULL * kGiB,
      "dmg",
      "LeviLauncher-1.2.0-beta.7-macos-arm64.dmg",
      "LeviLauncher.app/Contents/MacOS/LeviLauncher",
      "",
      "",
  };
  const bool arch_ok = plan.arch == "arm64";
  const int major = macos_major_version(environment.osVersion);
  const bool os_ok = major >= 15;
  const bool disk_ok = environment.freeDiskBytes >= 8ULL * kGiB;
  plan.requirements = {
      {"arch", "架构",
       arch_ok ? "arm64" : "仅支持 Apple 芯片",
       arch_ok, true},
      {"system", "系统",
       "macOS " + (environment.osVersion.empty() ? "未知" : environment.osVersion) + " / 需要 15+",
       os_ok, true},
      {"rosetta", "Rosetta 2",
       environment.hasRosetta ? "已安装" : "未安装（softwareupdate --install-rosetta --agree-to-license）",
       environment.hasRosetta, true},
      {"disk", "磁盘空间",
       "可用 " + format_bytes(environment.freeDiskBytes) + " / 需要 8 GB",
       disk_ok, true},
  };
  return plan;
}

}