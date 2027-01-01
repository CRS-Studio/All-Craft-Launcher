#include <chrono>
#include <cstdio>
#include <cstring>
#include <thread>

int main(int argc, char** argv) {
  for (int index = 1; index < argc; ++index) {
    if (std::strcmp(argv[index], "-version") == 0) {
      std::fprintf(stderr, "openjdk version \"21.0.8\" 2025-07-15\n");
      return 0;
    }
  }
  std::this_thread::sleep_for(std::chrono::seconds(2));
  return 0;
}