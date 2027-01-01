#include "bedrock_plan.hpp"

#include <filesystem>

namespace acl::bedrock {

namespace {

constexpr std::uint64_t kGiB = 1024ULL * 1024ULL * 1024ULL;

bool is_64_bit_arch(const std::string& arch) {
  return arch == "x86_64" || arch == "amd64" || arch == "aarch64" || arch == "arm64";
}

}

HostEnvironment detect_windows_environment(const std::filesystem::path& root) {
  HostEnvironment environment;
#if defined(_M_ARM64) || defined(__aarch64__)
  environment.arch = "arm64";
#elif defined(_M_X64) || defined(__x86_64__)
  environment.arch = "x86_64";
#else
  environment.arch = sizeof(void*) >= 8 ? "x86_64" : "x86";
#endif
  environment.osVersion = "Windows 10/11";
  environment.hasVulkan = false;
  environment.hasRosetta = false;
  std::error_code ec;
  std::filesystem::create_directories(root, ec);
  ec.clear();
  const auto space = std::filesystem::space(root, ec);
  if (!ec) {
    environment.freeDiskBytes = static_cast<std::uint64_t>(space.available);
  }
  return environment;
}

PlatformPlan build_windows_plan(const HostEnvironment& environment) {
  PlatformPlan plan;
  plan.platform = "windows";
  plan.arch = environment.arch.empty() ? "x86_64" : environment.arch;
  plan.native = true;
  plan.mode = "native";
  plan.installSubdir = "";
  plan.wrapperFileName = "";
  plan.dataDirName = "";
  plan.notice = "";
  plan.runtime = {
      "windows-native-gdk",
      "Microsoft GDK",
      "Windows 原生",
      "原生",
      "系统内置",
      "https://www.minecraft.net/store/minecraft-java-bedrock-edition",
      "Microsoft 服务条款",
      "https://www.minecraft.net/terms",
      "",
      "",
      0ULL,
      0ULL,
      0ULL,
      "none",
      "",
      "Minecraft.Windows.exe",
      "",
      "",
  };
  const bool arch_ok = is_64_bit_arch(plan.arch);
  plan.requirements = {
      {"arch", "架构",
       arch_ok ? plan.arch : "需要 64 位 Windows",
       arch_ok, true},
      {"account", "微软账号",
       "需要登录",
       true, true},
  };
  return plan;
}

}