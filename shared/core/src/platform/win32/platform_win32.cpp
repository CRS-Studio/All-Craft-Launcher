#include "platform_info.hpp"

namespace acl {

PlatformInfo current_platform() {
  PlatformInfo info;
  info.platform = "windows";
#if defined(_M_X64) || defined(__x86_64__)
  info.arch = "x86_64";
#elif defined(_M_ARM64)
  info.arch = "arm64";
#else
  info.arch = "unknown";
#endif
  return info;
}

}