#include "lan_server.hpp"
#include "autotest.hpp"
#include <cassert>
#include <cstdio>
#include <iostream>
#include <string>

int main(int argc, char **argv) {
    if (argc != 3) {
        std::fprintf(stderr, "Usage: lan-server-host SD_ROOT RUNTIME_ROOT\n");
        return 2;
    }
    std::string sd_root = argv[1];
    std::string runtime_root = argv[2];

    sc::LanServer server;
    std::string err;
    if (!server.start(sd_root, runtime_root, "127.0.0.1", 0, &err)) {
        std::fprintf(stderr, "LanServer failed to start: %s\n", err.c_str());
        return 1;
    }
    assert(server.is_running());
    assert(server.bound_port() > 0);
    std::printf("PORT=%u\n", static_cast<unsigned>(server.bound_port()));
    std::fflush(stdout);

    // Block until parent Python test runner closes stdin to signal clean shutdown.
    std::string line;
    std::getline(std::cin, line);
    server.stop();
    assert(!server.is_running());
    return 0;
}
