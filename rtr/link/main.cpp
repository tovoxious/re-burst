// SPDX-License-Identifier: GPL-3.0-or-later
// rtr-link: links a friend's game to the server on the host's PC, for the co-op test (link.hpp).
#include "link.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {

int usage() {
    std::fputs("rtr-link: links two homes for a co-op game.\n\n"
               "  rtr-link host [--server 127.0.0.1:9103]\n"
               "  rtr-link join [--listen 127.0.0.1:9103]\n\n"
               "Each shows one line of text. Send yours to your friend by chat and paste theirs.\n\n"
               "  --stun <host:port>    ask this address service for our outside address (more than one can be given)\n"
               "  --key <words>         the same words on both sides, in place of the lines; join then needs --peer\n"
               "  --peer <host:port>    with --key: the host's address, at home or on Tailscale\n"
               "  --udp <address:port>  the link's own socket (any port; with --key the host's is 9104)\n"
               "  --delay-ms <n>        for tests: hold each packet back this long\n"
               "  --loss <percent>      for tests: drop this many of the packets\n",
               stderr);
    return 2;
}

BOOL WINAPI on_close(DWORD) {
    rtr_link::ask_to_stop();
    Sleep(1000); // Windows ends the program when this returns: time to tell the other side
    return TRUE;
}

} // namespace

int main(int argc, char** argv) {
    using namespace rtr_link;
    WSADATA started;
    if (WSAStartup(MAKEWORD(2, 2), &started) != 0)
        return 1;
    if (argc < 2 || (std::strcmp(argv[1], "host") != 0 && std::strcmp(argv[1], "join") != 0))
        return usage();
    Options options;
    options.host = std::strcmp(argv[1], "host") == 0;
    options.tcp = {0x7F000001, 9103};
    std::optional<Address> udp;
    for (int i = 2; i < argc; i += 2) {
        const std::string name = argv[i];
        if (i + 1 == argc)
            return usage();
        const std::string value = argv[i + 1];
        const auto address = [&](Address& out, uint16_t port) {
            const auto read = parse_address(value, port, true);
            if (read)
                out = *read;
            return read.has_value();
        };
        char* end = nullptr;
        bool good = true;
        if ((name == "--server" && options.host) || (name == "--listen" && !options.host)) {
            good = address(options.tcp, 9103);
        } else if (name == "--udp") {
            good = address(udp.emplace(), 0);
        } else if (name == "--peer" && !options.host) {
            good = address(options.peer.emplace(), 9104);
        } else if (name == "--key") {
            options.key = value;
            good = !value.empty();
        } else if (name == "--stun") {
            options.address_services.push_back(value);
        } else if (name == "--delay-ms") {
            options.delay_ms = static_cast<int>(std::strtol(value.c_str(), &end, 10));
            good = *end == 0 && options.delay_ms >= 0 && options.delay_ms <= 5000;
        } else if (name == "--loss") {
            options.loss = std::strtod(value.c_str(), &end);
            good = *end == 0 && options.loss >= 0 && options.loss < 100;
        } else {
            return usage();
        }
        if (!good) {
            std::fprintf(stderr, "rtr-link: %s cannot be %s\n", name.c_str(), value.c_str());
            return 2;
        }
    }
    if ((options.key.empty() && options.peer) || (!options.key.empty() && !options.host && !options.peer))
        return usage();
    options.udp = udp.value_or(Address{0, static_cast<uint16_t>(options.host && !options.key.empty() ? 9104 : 0)});
    if (options.address_services.empty())
        options.address_services = {"stun.cloudflare.com:3478", "stun.l.google.com:19302"};
    SetConsoleCtrlHandler(on_close, TRUE);
    return run(options);
}
