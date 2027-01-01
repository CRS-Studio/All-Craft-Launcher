#include "platform_info.hpp"

namespace acl {

PlatformInfo current_platform() {
  PlatformInfo info;
#if defined(__APPLE__)
  info.platform = "macos";
#else
  info.platform = "linux";
#endif
#if defined(__x86_64__) || defined(_M_X64)
  info.arch = "x86_64";
#elif defined(__aarch64__) || defined(_M_ARM64)
  info.arch = "arm64";
#else
  info.arch = "unknown";
#endif
  return info;
}

}