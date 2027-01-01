#ifndef ACL_PLATFORM_INFO_HPP
#define ACL_PLATFORM_INFO_HPP

#include <string>

namespace acl {

struct PlatformInfo {
  std::string platform;
  std::string arch;
};

PlatformInfo current_platform();

}

#endif