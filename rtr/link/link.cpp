// SPDX-License-Identifier: GPL-3.0-or-later
// The link's messages, its session and its loop (link.hpp).
#include "link.hpp"

#include <mstcpip.h>
#include <timeapi.h>
#include <ws2tcpip.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <random>
#include <stdexcept>
#include <thread>

namespace rtr_link {
namespace {

using namespace std::chrono_literals;

constexpr auto hello_every = 200ms;
constexpr auto ping_every = 1s;
constexpr auto dead_after = 15s;         // nothing heard: the game connections close
constexpr auto address_every = 500ms;    // questions to the address services, until one answers
constexpr auto address_kept_every = 15s; // and after it, so that the router keeps the way open
constexpr auto address_given_up = 5s;
constexpr auto unknown_round_trip = 300ms; // until the first ping is answered
constexpr auto shortest_resend = 30ms;
constexpr auto longest_resend = 1000ms;
constexpr uint32_t stun_cookie = 0x2112A442;
constexpr uint32_t everything = 0xFFFFFFFF; // an Ack::next for a channel that is over

enum Frame : uint8_t { frame_message = 1, frame_ack, frame_ping, frame_pong, frame_bye };

std::atomic<bool> stopping;

template <typename T>
void put(Bytes& out, T value) {
    const auto* const bytes = reinterpret_cast<const uint8_t*>(&value);
    out.insert(out.end(), bytes, bytes + sizeof value);
}

// Reads the fields of a frame in turn; ok goes false when it is too short.
struct Reader {
    const Bytes& bytes;
    size_t at = 0;
    bool ok = true;
    template <typename T>
    T get() {
        T value{};
        ok = ok && bytes.size() - at >= sizeof value;
        if (ok) {
            std::memcpy(&value, &bytes[at], sizeof value);
            at += sizeof value;
        }
        return value;
    }
    Bytes rest() const { return Bytes(bytes.begin() + static_cast<ptrdiff_t>(at), bytes.end()); }
};

template <typename... Values>
void say(const char* format, Values... values) {
    if constexpr (sizeof...(values) == 0)
        std::fputs(format, stdout);
    else
        std::printf(format, values...);
    std::putchar('\n');
    std::fflush(stdout);
}

sockaddr_in native(const Address& address) {
    sockaddr_in out{};
    out.sin_family = AF_INET;
    out.sin_addr.s_addr = htonl(address.ip);
    out.sin_port = htons(address.port);
    return out;
}

Address from_native(const sockaddr_in& address) { return {ntohl(address.sin_addr.s_addr), ntohs(address.sin_port)}; }

SOCKET bound(int type, const Address& address) {
    const SOCKET out = socket(AF_INET, type, 0);
    const sockaddr_in at = native(address);
    u_long on = 1;
    if (out == INVALID_SOCKET || bind(out, reinterpret_cast<const sockaddr*>(&at), sizeof at) != 0 ||
        (type == SOCK_STREAM && listen(out, SOMAXCONN) != 0) || ioctlsocket(out, FIONBIO, &on) != 0)
        throw std::runtime_error("cannot use " + text(address) + ": is another copy of rtr-link running?");
    return out;
}

Address address_of(SOCKET socket) {
    sockaddr_in at{};
    int size = sizeof at;
    getsockname(socket, reinterpret_cast<sockaddr*>(&at), &size);
    return from_native(at);
}

void game_socket(SOCKET socket) {
    u_long on = 1;
    ioctlsocket(socket, FIONBIO, &on);
    const BOOL now = TRUE; // the game's small messages leave at once
    setsockopt(socket, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&now), sizeof now);
}

} // namespace

std::string text(const Address& address) {
    char out[24];
    std::snprintf(out, sizeof out, "%u.%u.%u.%u:%u", address.ip >> 24, address.ip >> 16 & 255, address.ip >> 8 & 255,
                  address.ip & 255, address.port);
    return out;
}

std::optional<Address> parse_address(const std::string& text, uint16_t default_port, bool look_up) {
    const size_t colon = text.rfind(':');
    const std::string name = text.substr(0, colon);
    Address out{0, default_port};
    if (colon != std::string::npos) {
        const std::string port = text.substr(colon + 1);
        if (port.empty() || port.size() > 5 || port.find_first_not_of("0123456789") != std::string::npos ||
            std::stoul(port) > 65535)
            return std::nullopt;
        out.port = static_cast<uint16_t>(std::stoul(port));
    }
    in_addr ip{};
    if (inet_pton(AF_INET, name.c_str(), &ip) == 1) {
        out.ip = ntohl(ip.s_addr);
        return out;
    }
    addrinfo hints{};
    hints.ai_family = AF_INET;
    addrinfo* found = nullptr;
    if (name.empty() || !look_up || getaddrinfo(name.c_str(), nullptr, &hints, &found) != 0 || found == nullptr)
        return std::nullopt;
    out.ip = ntohl(reinterpret_cast<const sockaddr_in*>(found->ai_addr)->sin_addr.s_addr);
    freeaddrinfo(found);
    return out;
}

Channel::~Channel() {
    if (socket != INVALID_SOCKET)
        closesocket(socket);
}

void Channel::send(Kind kind, Bytes bytes) {
    Message message;
    message.kind = kind;
    message.bytes = std::move(bytes);
    sending.push_back(std::move(message));
    closing = closing || kind == Kind::close;
}

void Channel::take_ack(const Ack& ack) {
    bool later_arrived = false;
    for (size_t i = sending.size(); i-- > 0;) {
        Message& message = sending[i];
        const uint32_t number = first_sending + static_cast<uint32_t>(i);
        if (message.arrived)
            continue;
        const bool arrived =
            message.times > 0 && (number < ack.next || (number > ack.next && number - ack.next <= 64 &&
                                                        (ack.after >> (number - ack.next - 1) & 1) != 0));
        if (arrived) {
            message.arrived = later_arrived = true;
        } else if (later_arrived) {
            ++message.passed;
        }
    }
    while (!sending.empty() && sending.front().arrived) {
        sending.pop_front();
        ++first_sending;
    }
}

void Channel::take(uint32_t number, Message message) {
    if (number < next_ || number - next_ > window)
        return;
    early_.try_emplace(number, std::move(message));
    for (auto first = early_.begin(); first != early_.end() && first->first == next_; first = early_.erase(first)) {
        ready_.push_back(std::move(first->second));
        ++next_;
    }
}

std::optional<Channel::Message> Channel::next_ready() {
    if (ready_.empty())
        return std::nullopt;
    Message out = std::move(ready_.front());
    ready_.pop_front();
    return out;
}

Ack Channel::ack() const {
    Ack out;
    out.next = next_;
    for (const auto& [number, message] : early_)
        if (number - next_ <= 64)
            out.after |= uint64_t{1} << (number - next_ - 1);
    return out;
}

namespace {

struct Session {
    Nonce host_nonce{}, join_nonce{};
    std::unique_ptr<Seal> seal;
    Address peer;
    Time heard{};
};

class Link {
  public:
    explicit Link(const Options& options) : options_(options) {
        udp_ = bound(SOCK_DGRAM, options.udp);
        // Without this, an answer that nobody listens at the other address ends up as an error of the next read.
        constexpr DWORD connection_resets = _WSAIOW(IOC_VENDOR, 12); // SIO_UDP_CONNRESET, which MinGW does not name
        BOOL off = FALSE;
        DWORD size = 0;
        WSAIoctl(udp_, connection_resets, &off, sizeof off, nullptr, 0, &size, nullptr, nullptr);
        say("rtr-link: udp %s", text(address_of(udp_)).c_str());
        if (!options.host) {
            listener_ = bound(SOCK_STREAM, options.tcp);
            say("rtr-link: listening on %s", text(address_of(listener_)).c_str());
        }
        nonce_ = random_nonce();
        half_ = random_nonce();
        const Nonce question = random_nonce();
        std::copy_n(question.begin(), question_.size(), question_.begin());
        started_ = Clock::now();
        if (!options.key.empty()) {
            key_ = text_key(options.key);
            if (options.peer)
                try_at_ = {*options.peer};
            return;
        }
        for (const std::string& name : options.address_services)
            if (const auto address = parse_address(name, 3478, true))
                services_.push_back(*address);
        std::thread([this] { read_lines(); }).detach();
    }

    ~Link() {
        channels_.clear();
        for (const SOCKET socket : {udp_, listener_})
            if (socket != INVALID_SOCKET)
                closesocket(socket);
    }

    void run() {
        while (!stopping) {
            wait();
            now_ = Clock::now();
            read_udp();
            accept_games();
            run_channels();
            run_session();
            run_address();
            take_lines();
            send_delayed();
        }
        if (session_.seal != nullptr)
            for (int i = 0; i < 3; ++i)
                send_sealed({frame_bye});
        while (!delayed_.empty()) {
            std::this_thread::sleep_for(1ms);
            now_ = Clock::now();
            send_delayed();
        }
    }

  private:
    // --- the socket ---

    void send_now(const Address& to, const Bytes& packet) {
        const sockaddr_in at = native(to);
        sendto(udp_, reinterpret_cast<const char*>(packet.data()), static_cast<int>(packet.size()), 0,
               reinterpret_cast<const sockaddr*>(&at), sizeof at);
    }

    void send_packet(const Address& to, Bytes packet) {
        if (options_.loss > 0 && std::uniform_real_distribution<double>(0, 100)(random_) < options_.loss)
            return;
        if (options_.delay_ms > 0)
            delayed_.emplace(Clock::now() + std::chrono::milliseconds(options_.delay_ms),
                             std::make_pair(to, std::move(packet)));
        else
            send_now(to, packet);
    }

    void send_delayed() {
        while (!delayed_.empty() && delayed_.begin()->first <= now_) {
            send_now(delayed_.begin()->second.first, delayed_.begin()->second.second);
            delayed_.erase(delayed_.begin());
        }
    }

    void send_sealed(const Bytes& frame) { send_packet(session_.peer, session_.seal->close(frame)); }

    void wait() {
        std::vector<WSAPOLLFD> sockets{{udp_, POLLIN, 0}};
        if (listener_ != INVALID_SOCKET)
            sockets.push_back({listener_, POLLIN, 0});
        bool resending = false;
        for (const auto& [id, channel] : channels_) {
            const SHORT events = static_cast<SHORT>((readable(*channel) ? POLLIN : 0) |
                                                    (channel->connecting || !channel->waiting.empty() ? POLLOUT : 0));
            if (channel->socket != INVALID_SOCKET && events != 0)
                sockets.push_back({channel->socket, events, 0});
            resending = resending || !channel->sending.empty();
        }
        auto longest = resending ? 5ms : 50ms;
        if (!delayed_.empty())
            longest = std::clamp(
                std::chrono::duration_cast<std::chrono::milliseconds>(delayed_.begin()->first - Clock::now() + 999us),
                0ms, longest);
        WSAPoll(sockets.data(), static_cast<ULONG>(sockets.size()), static_cast<INT>(longest.count()));
    }

    void read_udp() {
        uint8_t packet[2048];
        for (int i = 0; i < 256; ++i) {
            sockaddr_in at{};
            int at_size = sizeof at;
            const int size = recvfrom(udp_, reinterpret_cast<char*>(packet), sizeof packet, 0,
                                      reinterpret_cast<sockaddr*>(&at), &at_size);
            if (size < 0) {
                if (WSAGetLastError() == WSAEWOULDBLOCK)
                    return;
                continue;
            }
            if (size == 0)
                continue;
            const Address from = from_native(at);
            if (packet[0] == 'D')
                take_sealed(from, packet, static_cast<size_t>(size));
            else if (packet[0] == 'H')
                take_hello(from, packet, static_cast<size_t>(size));
            else if (packet[0] == 1)
                take_address(from, packet, static_cast<size_t>(size));
        }
    }

    // --- who is there ---

    static constexpr size_t hello_bytes = 1 + 1 + 16 + 16;

    Bytes hello(const Nonce& mine, const Nonce& theirs) const {
        Bytes out{'H', static_cast<uint8_t>(options_.host ? 1 : 2)};
        out.insert(out.end(), mine.begin(), mine.end());
        out.insert(out.end(), theirs.begin(), theirs.end());
        const Key proof = keyed_hash(*key_, out.data(), out.size());
        out.insert(out.end(), proof.begin(), proof.end());
        return out;
    }

    std::unique_ptr<Seal> session_seal(const Nonce& host, const Nonce& join) const {
        std::array<uint8_t, 1 + 2 * sizeof(Nonce)> both{'S'};
        std::copy(host.begin(), host.end(), both.begin() + 1);
        std::copy(join.begin(), join.end(), both.begin() + 1 + host.size());
        return std::make_unique<Seal>(keyed_hash(*key_, both.data(), both.size()), options_.host);
    }

    void take_hello(const Address& from, const uint8_t* packet, size_t size) {
        if (!key_ || size != hello_bytes + sizeof(Key) || packet[1] != (options_.host ? 2 : 1))
            return;
        const Key proof = keyed_hash(*key_, packet, hello_bytes);
        uint8_t different = 0;
        for (size_t i = 0; i < proof.size(); ++i)
            different |= proof[i] ^ packet[hello_bytes + i];
        if (different != 0)
            return;
        Nonce theirs, echo;
        std::memcpy(theirs.data(), &packet[2], theirs.size());
        std::memcpy(echo.data(), &packet[2 + theirs.size()], echo.size());
        if (options_.host) {
            const bool known = session_.seal != nullptr && session_.join_nonce == theirs;
            if (!known && (coming_.seal == nullptr || coming_.join_nonce != theirs)) {
                coming_.host_nonce = random_nonce();
                coming_.join_nonce = theirs;
                coming_.seal = session_seal(coming_.host_nonce, theirs);
            }
            send_packet(from, hello(known ? session_.host_nonce : coming_.host_nonce, theirs));
        } else if (session_.seal == nullptr && echo == nonce_) {
            session_.host_nonce = theirs;
            session_.join_nonce = nonce_;
            session_.seal = session_seal(theirs, nonce_);
            begin(from);
        }
    }

    void begin(const Address& peer) {
        session_.peer = peer;
        session_.heard = now_;
        round_trip_ = unknown_round_trip;
        told_ = false;
        pinged_ = {};
        channels_.clear();
        over_.clear();
        last_id_ = 0;
        ping();
    }

    void end(const char* why) {
        say("rtr-link: %s; %zu game connections closed", why, channels_.size());
        channels_.clear();
        session_ = {};
        nonce_ = random_nonce();
    }

    void ping() {
        Bytes frame{frame_ping};
        put(frame, static_cast<int64_t>(now_.time_since_epoch().count()));
        send_sealed(frame);
        pinged_ = now_;
    }

    void run_session() {
        if (session_.seal != nullptr) {
            if (now_ - session_.heard > dead_after)
                end("nothing heard from the other side for 15 seconds");
            else if (now_ - pinged_ > ping_every)
                ping();
            return;
        }
        if (!key_ || now_ - greeted_ < hello_every)
            return;
        greeted_ = now_;
        for (const Address& address : try_at_)
            send_packet(address, hello(nonce_, Nonce{}));
    }

    void take_sealed(const Address& from, const uint8_t* packet, size_t size) {
        std::optional<Bytes> frame;
        if (session_.seal != nullptr) {
            const uint64_t before = session_.seal->newest();
            frame = session_.seal->open(packet, size);
            if (frame && session_.seal->newest() > before)
                session_.peer = from; // a router can give the other side a new address in the middle
        }
        if (!frame && coming_.seal != nullptr && (frame = coming_.seal->open(packet, size))) {
            if (session_.seal != nullptr)
                end("the friend's link started again");
            session_ = std::move(coming_);
            coming_ = {};
            begin(from);
        }
        if (!frame)
            return;
        session_.heard = now_;
        take_frame(*frame);
    }

    void take_frame(const Bytes& frame) {
        Reader read{frame};
        switch (read.get<uint8_t>()) {
        case frame_message: {
            const auto id = read.get<uint32_t>();
            const auto number = read.get<uint32_t>();
            const auto kind = read.get<uint8_t>();
            if (read.ok && kind <= static_cast<uint8_t>(Kind::close))
                take_message(id, number, static_cast<Kind>(kind), read.rest());
            break;
        }
        case frame_ack: {
            const auto id = read.get<uint32_t>();
            Ack ack;
            ack.next = read.get<uint32_t>();
            ack.after = read.get<uint64_t>();
            const auto found = channels_.find(id);
            if (read.ok && found != channels_.end())
                found->second->take_ack(ack);
            break;
        }
        case frame_ping: {
            Bytes answer = frame;
            answer[0] = frame_pong;
            send_sealed(answer);
            break;
        }
        case frame_pong: {
            const Time asked{Clock::duration(read.get<int64_t>())};
            if (!read.ok)
                break;
            // Measured on the pings alone: an answer to a message sent twice does not say which one it answers.
            const auto took = std::chrono::duration_cast<std::chrono::microseconds>(now_ - asked);
            round_trip_ = told_ ? (round_trip_ * 7 + took) / 8 : took;
            if (told_)
                break;
            told_ = true;
            say("rtr-link: linked with %s, %lld ms there and back", text(session_.peer).c_str(),
                static_cast<long long>(took.count() / 1000));
            break;
        }
        case frame_bye: end("the other side closed its link"); break;
        }
    }

    // --- the game's connections ---

    static bool readable(const Channel& channel) { return !channel.connecting && channel.room(); }

    void take_message(uint32_t id, uint32_t number, Kind kind, Bytes bytes) {
        Ack ack;
        auto found = channels_.find(id);
        if (found == channels_.end() && options_.host && !over_.contains(id))
            found = channels_.emplace(id, std::make_unique<Channel>(INVALID_SOCKET)).first;
        if (found == channels_.end()) {
            ack.next = everything;
        } else {
            Channel& channel = *found->second;
            if (channel.waiting.size() > Channel::most_waiting)
                return; // not taken, so it comes again when the game has caught up
            Channel::Message message;
            message.kind = kind;
            message.bytes = std::move(bytes);
            channel.take(number, std::move(message));
            while (auto next = channel.next_ready())
                hand_on(id, channel, *next);
            ack = channel.ack();
        }
        Bytes frame{frame_ack};
        put(frame, id);
        put(frame, ack.next);
        put(frame, ack.after);
        send_sealed(frame);
    }

    void hand_on(uint32_t id, Channel& channel, const Channel::Message& message) {
        switch (message.kind) {
        case Kind::open:
            if (options_.host)
                connect_to_server(id, channel);
            break;
        case Kind::data:
            channel.bytes_in += message.bytes.size();
            if (channel.socket != INVALID_SOCKET)
                channel.waiting.insert(channel.waiting.end(), message.bytes.begin(), message.bytes.end());
            break;
        case Kind::close: channel.other_closed = true; break;
        }
    }

    void connect_to_server(uint32_t id, Channel& channel) {
        channel.socket = socket(AF_INET, SOCK_STREAM, 0);
        game_socket(channel.socket);
        const sockaddr_in at = native(options_.tcp);
        channel.connecting = true;
        say("rtr-link: game connection %u opened", id);
        if (connect(channel.socket, reinterpret_cast<const sockaddr*>(&at), sizeof at) != 0 &&
            WSAGetLastError() != WSAEWOULDBLOCK)
            hang_up(channel);
    }

    // Our side's socket is done: the other end hears it after everything read from it.
    static void hang_up(Channel& channel) {
        if (channel.socket != INVALID_SOCKET)
            closesocket(channel.socket);
        channel.socket = INVALID_SOCKET;
        channel.connecting = false;
        channel.waiting.clear();
        if (!channel.closing)
            channel.send(Kind::close, {});
    }

    void accept_games() {
        if (listener_ == INVALID_SOCKET)
            return;
        for (SOCKET game; (game = accept(listener_, nullptr, nullptr)) != INVALID_SOCKET;) {
            if (session_.seal == nullptr) {
                say("rtr-link: the game tried to connect, but the link is not up yet");
                closesocket(game);
                continue;
            }
            game_socket(game);
            const uint32_t id = ++last_id_;
            channels_.emplace(id, std::make_unique<Channel>(game)).first->second->send(Kind::open, {});
            say("rtr-link: game connection %u opened", id);
        }
    }

    void run_channels() {
        for (auto at = channels_.begin(); at != channels_.end();) {
            Channel& channel = *at->second;
            if (channel.connecting)
                finish_connect(channel);
            write_game(channel);
            read_game(channel);
            if (channel.other_closed && channel.waiting.empty() && !channel.connecting)
                hang_up(channel);
            send_messages(at->first, channel);
            if (channel.closing && channel.other_closed && channel.all_arrived() && channel.socket == INVALID_SOCKET) {
                say("rtr-link: game connection %u closed: %llu bytes out, %llu in, %u messages sent again, %.0f ms "
                    "there "
                    "and back",
                    at->first, static_cast<unsigned long long>(channel.bytes_out),
                    static_cast<unsigned long long>(channel.bytes_in), again_, round_trip_.count() / 1000.0);
                over_.insert(at->first);
                at = channels_.erase(at);
            } else {
                ++at;
            }
        }
    }

    static void finish_connect(Channel& channel) {
        WSAPOLLFD state{channel.socket, POLLOUT, 0};
        if (WSAPoll(&state, 1, 0) <= 0)
            return;
        if ((state.revents & (POLLERR | POLLHUP)) != 0)
            hang_up(channel);
        else
            channel.connecting = false;
    }

    static void write_game(Channel& channel) {
        if (channel.connecting || channel.waiting.empty() || channel.socket == INVALID_SOCKET)
            return;
        const int written = ::send(channel.socket, reinterpret_cast<const char*>(channel.waiting.data()),
                                   static_cast<int>(channel.waiting.size()), 0);
        if (written > 0)
            channel.waiting.erase(channel.waiting.begin(), channel.waiting.begin() + written);
        else if (WSAGetLastError() != WSAEWOULDBLOCK)
            hang_up(channel);
    }

    static void read_game(Channel& channel) {
        while (channel.socket != INVALID_SOCKET && readable(channel)) {
            Bytes bytes(Channel::most_bytes);
            const int size =
                recv(channel.socket, reinterpret_cast<char*>(bytes.data()), static_cast<int>(bytes.size()), 0);
            if (size < 0 && WSAGetLastError() == WSAEWOULDBLOCK)
                return;
            if (size <= 0) {
                hang_up(channel);
                return;
            }
            bytes.resize(static_cast<size_t>(size));
            channel.bytes_out += bytes.size();
            channel.send(Kind::data, std::move(bytes));
        }
    }

    void send_messages(uint32_t id, Channel& channel) {
        const auto base =
            std::clamp<std::chrono::microseconds>(round_trip_ * 3 / 2 + 20ms, shortest_resend, longest_resend);
        for (size_t i = 0; i < channel.sending.size() && i < Channel::window; ++i) {
            Channel::Message& message = channel.sending[i];
            if (message.arrived)
                continue;
            const auto late =
                std::min<std::chrono::microseconds>(base * (1 << std::min(message.times, 5)) / 2, longest_resend);
            if (message.times > 0 && message.passed < 3 && now_ - message.sent < late)
                continue;
            again_ += message.times > 0;
            ++message.times;
            message.passed = 0;
            message.sent = now_;
            Bytes frame{frame_message};
            put(frame, id);
            put(frame, channel.first_sending + static_cast<uint32_t>(i));
            put(frame, static_cast<uint8_t>(message.kind));
            frame.insert(frame.end(), message.bytes.begin(), message.bytes.end());
            send_sealed(frame);
        }
    }

    // --- the pasted lines ---

    void run_address() {
        if (!options_.key.empty() || session_.seal != nullptr)
            return;
        if (now_ - asked_ >= (outside_ ? address_kept_every : address_every) &&
            (outside_ || now_ - started_ < address_given_up)) {
            asked_ = now_;
            Bytes question{0, 1, 0, 0, 0x21, 0x12, 0xA4, 0x42};
            question.insert(question.end(), question_.begin(), question_.end());
            for (const Address& service : services_)
                send_packet(service, question);
        }
        if (!line_shown_ && (outside_ || services_.empty() || now_ - started_ > address_given_up))
            show_line();
    }

    void take_address(const Address& from, const uint8_t* packet, size_t size) {
        const auto word = [&](size_t at) { return static_cast<uint32_t>(packet[at] << 8 | packet[at + 1]); };
        if (std::find(services_.begin(), services_.end(), from) == services_.end() || size < 20 || word(0) != 0x101 ||
            (word(4) << 16 | word(6)) != stun_cookie ||
            std::memcmp(&packet[8], question_.data(), question_.size()) != 0)
            return;
        for (size_t at = 20; at + 4 <= size; at += 4 + (word(at + 2) + 3) / 4 * 4) {
            if (word(at) != 0x20 || word(at + 2) != 8 || at + 12 > size || packet[at + 5] != 1)
                continue;
            const Address seen{(word(at + 8) << 16 | word(at + 10)) ^ stun_cookie,
                               static_cast<uint16_t>(word(at + 6) ^ stun_cookie >> 16)};
            if (outside_ && *outside_ != seen && !session_.seal)
                say("rtr-link: your router gives this PC a new address for each place it talks to (%s, %s). If the "
                    "link "
                    "does not come up, that is why: use Tailscale.",
                    text(*outside_).c_str(), text(seen).c_str());
            if (!outside_)
                outside_ = seen;
        }
    }

    void show_line() {
        line_shown_ = true;
        Line line{options_.host, half_, {}};
        if (outside_)
            line.addresses.push_back(*outside_);
        else
            say("rtr-link: no address service answered, so only a friend in this home, or on Tailscale, can link.");
        for (const Address& address : home_addresses())
            if (line.addresses.size() < most_addresses)
                line.addresses.push_back(address);
        if (line.addresses.empty()) {
            say("rtr-link: this PC has no network.");
            return;
        }
        say("rtr-link: send this line to your friend, and to nobody else. It holds your internet address:\n\n%s\n\n"
            "rtr-link: then paste your friend's line here and press Enter.",
            write_line(line).c_str());
    }

    // This PC's own addresses, for a friend in the same home or on Tailscale.
    std::vector<Address> home_addresses() const {
        const Address mine = address_of(udp_);
        if (mine.ip != 0)
            return {mine};
        std::vector<Address> out;
        char name[256] = "";
        addrinfo hints{};
        hints.ai_family = AF_INET;
        hints.ai_socktype = SOCK_DGRAM;
        addrinfo* found = nullptr;
        if (gethostname(name, sizeof name) != 0 || getaddrinfo(name, nullptr, &hints, &found) != 0)
            return out;
        for (const addrinfo* at = found; at != nullptr; at = at->ai_next)
            out.push_back({ntohl(reinterpret_cast<const sockaddr_in*>(at->ai_addr)->sin_addr.s_addr), mine.port});
        freeaddrinfo(found);
        return out;
    }

    void read_lines() {
        char buffer[512];
        while (std::fgets(buffer, sizeof buffer, stdin) != nullptr) {
            const std::lock_guard lock(typed_lock_);
            typed_.emplace_back(buffer);
        }
    }

    void take_lines() {
        std::vector<std::string> typed;
        {
            const std::lock_guard lock(typed_lock_);
            typed.swap(typed_);
        }
        for (const std::string& words : typed) {
            if (words.find_first_not_of(" \t\r\n") == std::string::npos)
                continue;
            const std::optional<Line> line = read_line(words);
            if (!line) {
                say("rtr-link: that is not a line from rtr-link, or a part of it is missing. Copy the whole line "
                    "again.");
            } else if (line->half == half_) {
                say("rtr-link: that is your own line. Paste the one your friend sent you.");
            } else if (line->host == options_.host) {
                say(options_.host ? "rtr-link: your friend started as the host too. One of you must join."
                                  : "rtr-link: your friend started as a joiner too. One of you must host.");
            } else if (session_.seal != nullptr) {
                say("rtr-link: already linked.");
            } else {
                Bytes both;
                for (const Nonce* half : {options_.host ? &half_ : &line->half, options_.host ? &line->half : &half_})
                    both.insert(both.end(), half->begin(), half->end());
                key_ = hash(both.data(), both.size());
                try_at_ = line->addresses;
                greeted_ = {};
                say("rtr-link: looking for your friend...");
            }
        }
    }

    const Options options_;
    SOCKET udp_ = INVALID_SOCKET, listener_ = INVALID_SOCKET;
    Time now_ = Clock::now(), started_{}, greeted_{}, pinged_{}, asked_{};
    std::multimap<Time, std::pair<Address, Bytes>> delayed_;
    std::mt19937_64 random_{std::random_device{}()};

    std::optional<Key> key_;
    Nonce nonce_{}, half_{};
    std::vector<Address> try_at_;
    Session session_, coming_; // coming_: a friend said hello, and has not used the key yet
    bool told_ = false;
    std::chrono::microseconds round_trip_{};
    uint32_t again_ = 0;

    std::map<uint32_t, std::unique_ptr<Channel>> channels_;
    std::set<uint32_t> over_;
    uint32_t last_id_ = 0;

    std::vector<Address> services_;
    std::array<uint8_t, 12> question_{};
    std::optional<Address> outside_;
    bool line_shown_ = false;
    std::mutex typed_lock_;
    std::vector<std::string> typed_;
};

} // namespace

void ask_to_stop() { stopping = true; }

int run(const Options& options) {
    timeBeginPeriod(1); // the waits are a few milliseconds long
    int result = 0;
    try {
        // Never destroyed: the thread that reads the pasted lines waits in it until the program ends.
        auto* const link = new Link(options);
        link->run();
    } catch (const std::exception& error) {
        say("rtr-link: %s", error.what());
        result = 1;
    }
    timeEndPeriod(1);
    return result;
}

} // namespace rtr_link
