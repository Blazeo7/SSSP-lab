#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>

#include "api/ApiServer.hpp"

namespace {

void printUsage(const char* program) {
  std::cout << "Usage: " << program << " [--host HOST] [--port PORT]\n"
            << "  defaults: --host 127.0.0.1 --port 8080 (or $SP_HOST / $SP_PORT)\n";
}

}  // namespace

int main(int argc, char** argv) {
  std::string host = std::getenv("SP_HOST") != nullptr ? std::getenv("SP_HOST") : "127.0.0.1";
  int port = std::getenv("SP_PORT") != nullptr ? std::atoi(std::getenv("SP_PORT")) : 8080;

  for (int i = 1; i < argc; ++i) {
    const std::string_view arg = argv[i];
    if (arg == "--host" && i + 1 < argc) {
      host = argv[++i];
    } else if (arg == "--port" && i + 1 < argc) {
      port = std::atoi(argv[++i]);
    } else {
      printUsage(argv[0]);
      return arg == "--help" || arg == "-h" ? EXIT_SUCCESS : EXIT_FAILURE;
    }
  }

  sp::api::ApiServer server;
  std::cout << "SSSP lab API listening on http://" << host << ":" << port << "/api" << std::endl;
  if (!server.listen(host, port)) {
    std::cerr << "Failed to listen on " << host << ":" << port << "\n";
    return EXIT_FAILURE;
  }
  return EXIT_SUCCESS;
}
