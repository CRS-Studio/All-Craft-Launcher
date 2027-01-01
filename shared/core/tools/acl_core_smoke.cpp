#include <acl_api.h>

#include <iostream>
#include <string>

namespace {

void print_event(void*, const char* event_json) {
  std::cout << "EVENT " << (event_json == nullptr ? "" : event_json) << '\n';
}

}

int main(int argc, char** argv) {
  std::string options = "{}";
  if (argc > 1) {
    std::string root = argv[1];
    std::string escaped;
    for (char ch : root) {
      if (ch == '\\' || ch == '"') {
        escaped.push_back('\\');
      }
      escaped.push_back(ch);
    }
    options = std::string("{\"root\":\"") + escaped + "\"}";
  }
  AclCore* core = acl_core_create(options.c_str());
  if (core == nullptr) {
    std::cerr << "CREATE_FAILED\n";
    return 1;
  }
  acl_core_set_event_sink(core, print_event, nullptr);

  AclResult info = acl_system_info(core, "{}");
  std::cout << "INFO " << (info.json == nullptr ? "" : info.json) << '\n';
  acl_free_string(info.json);

  AclResult ping = acl_system_ping(core, "{\"message\":\"wine-smoke\"}");
  std::cout << "PING " << (ping.json == nullptr ? "" : ping.json) << '\n';
  acl_free_string(ping.json);

  acl_core_destroy(core);
  return info.code == 0 && ping.code == 0 ? 0 : 2;
}