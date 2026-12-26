// SPDX-License-Identifier: GPL-3.0-or-later
// The co-op test's link: one game's TCP connections to a server, carried between two homes over UDP.
//
// - Sealed: the parts every packet goes through. A shared key, known only to the two friends, proves who is there
//   (Hello) and gives each session its own AES-256-GCM key. Windows' own cryptography (CNG) does the work.
// - Channel: one game connection as numbered messages, sent again until the other end has them, handed on in order.
// - Link: the UDP socket, the session with the other program, the game connections, and one thread that runs them.
#pragma once

#include <winsock2.h>

#include <array>
#include <chrono>
#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace rtr_link {

using Clock = std::chrono::steady_clock;
using Time = Clock::time_point;
using Bytes = std::vector<uint8_t>;
using Key = std::array<uint8_t, 32>;
using Nonce = std::array<uint8_t, 16>;

struct Address {
    uint32_t ip = 0; // both in the host's byte order
    uint16_t port = 0;
    bool operator==(const Address&) const = default;
};
std::string text(const Address& address);
std::optional<Address> parse_address(const std::string& text, uint16_t default_port, bool look_up);

Nonce random_nonce();
Key hash(const uint8_t* data, size_t size);
Key keyed_hash(const Key& key, const uint8_t* data, size_t size);
Key text_key(const std::string& words);

// One direction's packets are numbered from the session's start, so no number is used twice with a key.
class Seal {
  public:
    Seal(const Key& key, bool host);
    ~Seal();
    Seal(const Seal&) = delete;
    Seal& operator=(const Seal&) = delete;
    Bytes close(const Bytes& plain);
    // Nothing for a packet that is not the other side's, was changed on the way, or came before.
    std::optional<Bytes> open(const uint8_t* packet, size_t size);
    uint64_t newest() const { return newest_; }

  private:
    void* algorithm_ = nullptr;
    void* key_ = nullptr;
    bool host_;
    uint64_t sent_ = 0;
    uint64_t newest_ = 0; // the highest number opened
    std::array<uint64_t, 16> seen_{};
};

// What a friend pastes into chat: a random half of the key and the addresses to try. No spaces, under 80 characters.
struct Line {
    bool host = false;
    Nonce half{};
    std::vector<Address> addresses;
};
constexpr size_t most_addresses = 4;
std::string write_line(const Line& line);
std::optional<Line> read_line(const std::string& text);

enum class Kind : uint8_t { open, data, close };

struct Ack {
    uint32_t next = 0;  // everything before it has arrived
    uint64_t after = 0; // bit n: next + 1 + n has arrived too
};

class Channel {
  public:
    static constexpr size_t window = 64;            // messages on their way
    static constexpr size_t most_bytes = 1100;      // a message, so that a packet is never split on the way
    static constexpr size_t most_waiting = 1 << 20; // bytes the game has not taken yet

    explicit Channel(SOCKET socket) : socket(socket) {}
    ~Channel();
    Channel(const Channel&) = delete;
    Channel& operator=(const Channel&) = delete;

    struct Message {
        Kind kind = Kind::data;
        Bytes bytes;
        Time sent{};
        int times = 0;
        bool arrived = false;
        int passed = 0; // later messages that arrived first
    };

    SOCKET socket;
    bool connecting = false;   // the host's connect to the server is not answered yet
    bool closing = false;      // our Kind::close is sent or waits to be
    bool other_closed = false; // theirs came: the socket closes once it took the bytes before it
    Bytes waiting;             // for the game's socket
    uint64_t bytes_in = 0, bytes_out = 0;

    bool room() const { return !closing && sending.size() < window; }
    void send(Kind kind, Bytes bytes);
    bool all_arrived() const { return sending.empty(); }
    void take_ack(const Ack& ack);
    // The message, in order, that can be handed on now; and what to tell the other end.
    void take(uint32_t number, Message message);
    std::optional<Message> next_ready();
    Ack ack() const;

    std::deque<Message> sending;
    uint32_t first_sending = 0;

  private:
    std::map<uint32_t, Message> early_;
    std::deque<Message> ready_;
    uint32_t next_ = 0;
};

struct Options {
    bool host = false;
    Address tcp;                 // the host's game server, or where the friend's game connects
    Address udp;                 // where the link's own socket is; port 0 is any
    std::string key;             // the same words on both sides, in place of the pasted lines
    std::optional<Address> peer; // the host's address, with --key
    std::vector<std::string> address_services;
    int delay_ms = 0; // added to every packet sent, for tests
    double loss = 0;  // percent of the packets sent that are dropped, for tests
};

// Runs until Ctrl+C. 0, or 1 when it could not start.
int run(const Options& options);
void ask_to_stop();

} // namespace rtr_link
