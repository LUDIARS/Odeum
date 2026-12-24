// Domain: remote-runner
#include "rtp_receiver.hpp"

#ifdef _WIN32
#  include <winsock2.h>
#  include <ws2tcpip.h>
using socklen_type = int;
#else
#  include <arpa/inet.h>
#  include <netinet/in.h>
#  include <sys/socket.h>
#  include <unistd.h>
using socklen_type = socklen_t;
#endif

namespace odeum::remote_play {
namespace {

constexpr std::size_t kDatagram = 2048;

void close_socket(std::intptr_t s) {
#ifdef _WIN32
    closesocket(static_cast<SOCKET>(s));
#else
    ::close(static_cast<int>(s));
#endif
}

} // namespace

RtpReceiver::~RtpReceiver() { stop(); }

bool RtpReceiver::start(PacketFn on_packet, std::string& err) {
#ifdef _WIN32
    WSADATA wsa{};
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        err = "WSAStartup failed";
        return false;
    }
    const SOCKET s = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s == INVALID_SOCKET) {
        err = "UDP socket failed";
        return false;
    }
    socket_ = static_cast<std::intptr_t>(s);
#else
    const int s = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s < 0) {
        err = "UDP socket failed";
        return false;
    }
    socket_ = s;
#endif
    sockaddr_in addr{};
    addr.sin_family      = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port        = 0;
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): the socket API takes every address as sockaddr* (§C2.5)
    if (::bind(static_cast<decltype(s)>(socket_), reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
        err = "UDP bind failed";
        close_socket(socket_);
        socket_ = -1;
        return false;
    }
    socklen_type len = sizeof(addr);
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): the socket API takes every address as sockaddr* (§C2.5)
    getsockname(static_cast<decltype(s)>(socket_), reinterpret_cast<sockaddr*>(&addr), &len);
    port_      = ntohs(addr.sin_port);
    on_packet_ = std::move(on_packet);
    running_.store(true);
    thread_ = std::thread([this] { loop(); });
    return true;
}

void RtpReceiver::stop() {
    if (socket_ == -1) return;
    running_.store(false);
#ifndef _WIN32
    ::shutdown(static_cast<int>(socket_), SHUT_RDWR);   // close() alone may not wake recv()
#endif
    close_socket(socket_);   // ends the blocking recv
    if (thread_.joinable()) thread_.join();
    socket_ = -1;
#ifdef _WIN32
    WSACleanup();
#endif
}

void RtpReceiver::loop() {
    char buf[kDatagram];
    while (running_.load()) {
#ifdef _WIN32
        const int n = ::recv(static_cast<SOCKET>(socket_), buf, static_cast<int>(sizeof(buf)), 0);
#else
        const auto n = ::recv(static_cast<int>(socket_), buf, sizeof(buf), 0);
#endif
        if (n <= 0) {
            if (!running_.load()) break;
            continue;   // e.g. WSAECONNRESET from an ICMP; keep reading
        }
        if (static_cast<std::size_t>(n) >= kDatagram) continue;   // truncated
        if (on_packet_) on_packet_(std::string_view(buf, static_cast<std::size_t>(n)));
    }
}

} // namespace odeum::remote_play
