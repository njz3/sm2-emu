// ██╗  ██╗███████╗██╗███████╗██╗  ██╗ ██████╗
// ██║ ██╔╝██╔════╝██║██╔════╝██║  ██║██╔═══██╗
// █████╔╝ █████╗  ██║███████╗███████║██║   ██║
// ██╔═██╗ ██╔══╝  ██║╚════██║██╔══██║██║   ██║
// ██║  ██╗███████╗██║███████║██║  ██║╚██████╔╝
// ╚═╝  ╚═╝╚══════╝╚═╝╚══════╝╚═╝  ╚═╝ ╚═════╝
//            継 承  ( k e i s h ō )
//
// A Sega Model 1, 2 & 3 arcade emulator.
// Copyright (c) 2025+ Daniel Martin (dmanlfc)
// SPDX-License-Identifier: GPL-3.0-or-later
//
// This header must not be removed. Keisho is licensed under the GNU General
// Public License, version 3 or later, with additional terms under section 7 of
// that licence. See LICENSE and NOTICE.
//
// See net.h. Platform sockets and interface enumeration behind one set of
// #ifdefs.

#include "core/net.h"

#include "core/log.h"

#include <cstring>
#include <utility>

#if defined(_WIN32)
#    include <winsock2.h>
#    include <ws2tcpip.h>
#    include <iphlpapi.h>
#    include <mstcpip.h>
#    pragma comment(lib, "Ws2_32.lib")
#    pragma comment(lib, "Iphlpapi.lib")
#else
#    include <arpa/inet.h>
#    include <errno.h>
#    include <fcntl.h>
#    include <ifaddrs.h>
#    include <net/if.h>
#    include <netinet/in.h>
#    include <netinet/tcp.h>
#    include <sys/select.h>
#    include <sys/socket.h>
#    include <unistd.h>
#endif

namespace sm2::net {

namespace {

#if defined(_WIN32)
std::string last_socket_error()
{
    return "winsock error " + std::to_string(WSAGetLastError());
}
#else
std::string last_socket_error()
{
    return std::strerror(errno);
}
#endif

}  // namespace

// ---------------------------------------------------------------------------
// Interface enumeration
// ---------------------------------------------------------------------------

#if defined(_WIN32)

std::vector<Interface> interfaces()
{
    std::vector<Interface> result;

    ULONG                 size  = 0;
    const ULONG           flags = GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST
                                | GAA_FLAG_SKIP_DNS_SERVER;
    if (GetAdaptersAddresses(AF_INET, flags, nullptr, nullptr, &size)
        != ERROR_BUFFER_OVERFLOW) {
        return result;
    }
    std::vector<u8> buffer(size);
    auto* adapters = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.data());
    if (GetAdaptersAddresses(AF_INET, flags, nullptr, adapters, &size) != NO_ERROR) {
        return result;
    }

    for (auto* a = adapters; a != nullptr; a = a->Next) {
        if (a->OperStatus != IfOperStatusUp) continue;
        const bool loopback = a->IfType == IF_TYPE_SOFTWARE_LOOPBACK;
        for (auto* ua = a->FirstUnicastAddress; ua != nullptr; ua = ua->Next) {
            if (ua->Address.lpSockaddr->sa_family != AF_INET) continue;
            auto* sin = reinterpret_cast<sockaddr_in*>(ua->Address.lpSockaddr);
            char  ip[INET_ADDRSTRLEN] = {};
            inet_ntop(AF_INET, &sin->sin_addr, ip, sizeof ip);

            // Prefix length -> dotted-quad mask.
            std::string mask;
            {
                const ULONG bits = ua->OnLinkPrefixLength;
                const u32   m    = bits == 0 ? 0u : (0xffffffffu << (32 - bits));
                char        mbuf[INET_ADDRSTRLEN] = {};
                in_addr     ma{};
                ma.s_addr = htonl(m);
                inet_ntop(AF_INET, &ma, mbuf, sizeof mbuf);
                mask = mbuf;
            }

            char nbuf[256] = {};
            WideCharToMultiByte(CP_UTF8, 0, a->FriendlyName, -1, nbuf, sizeof nbuf,
                                nullptr, nullptr);
            result.push_back(Interface{nbuf, ip, mask, loopback});
        }
    }
    return result;
}

#else

std::vector<Interface> interfaces()
{
    std::vector<Interface> result;

    ifaddrs* list = nullptr;
    if (getifaddrs(&list) != 0 || list == nullptr) {
        return result;
    }

    for (ifaddrs* ifa = list; ifa != nullptr; ifa = ifa->ifa_next) {
        if (ifa->ifa_addr == nullptr) continue;
        if (ifa->ifa_addr->sa_family != AF_INET) continue;
        if ((ifa->ifa_flags & IFF_UP) == 0) continue;

        auto* sin = reinterpret_cast<sockaddr_in*>(ifa->ifa_addr);
        char  ip[INET_ADDRSTRLEN] = {};
        inet_ntop(AF_INET, &sin->sin_addr, ip, sizeof ip);

        std::string mask;
        if (ifa->ifa_netmask != nullptr) {
            auto* nm = reinterpret_cast<sockaddr_in*>(ifa->ifa_netmask);
            char  mbuf[INET_ADDRSTRLEN] = {};
            inet_ntop(AF_INET, &nm->sin_addr, mbuf, sizeof mbuf);
            mask = mbuf;
        }

        const bool loopback = (ifa->ifa_flags & IFF_LOOPBACK) != 0;
        result.push_back(Interface{ifa->ifa_name ? ifa->ifa_name : "", ip, mask,
                                    loopback});
    }

    freeifaddrs(list);
    return result;
}

#endif

std::optional<Interface> primary_interface()
{
    for (const Interface& iface : interfaces()) {
        if (!iface.loopback && !iface.ipv4.empty()) {
            return iface;
        }
    }
    return std::nullopt;
}

// ---------------------------------------------------------------------------
// UDP socket
// ---------------------------------------------------------------------------

UdpSocket::~UdpSocket()
{
    close();
}

UdpSocket::UdpSocket(UdpSocket&& other) noexcept
    : m_fd(other.m_fd), m_last_error(std::move(other.m_last_error))
{
    other.m_fd = kInvalid;
}

UdpSocket& UdpSocket::operator=(UdpSocket&& other) noexcept
{
    if (this != &other) {
        close();
        m_fd         = other.m_fd;
        m_last_error = std::move(other.m_last_error);
        other.m_fd   = kInvalid;
    }
    return *this;
}

bool UdpSocket::open(const std::string& bind_ip, u16 port)
{
    close();

#if defined(_WIN32)
    const Fd fd = static_cast<Fd>(::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP));
    if (fd == static_cast<Fd>(INVALID_SOCKET)) {
        m_last_error = last_socket_error();
        return false;
    }
#else
    const Fd fd = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (fd < 0) {
        m_last_error = last_socket_error();
        return false;
    }
#endif

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port   = htons(port);
    if (bind_ip.empty()) {
        addr.sin_addr.s_addr = htonl(INADDR_ANY);
    } else if (inet_pton(AF_INET, bind_ip.c_str(), &addr.sin_addr) != 1) {
        m_last_error = "invalid bind address '" + bind_ip + "'";
#if defined(_WIN32)
        ::closesocket(static_cast<SOCKET>(fd));
#else
        ::close(fd);
#endif
        return false;
    }

    if (::bind(
#if defined(_WIN32)
            static_cast<SOCKET>(fd),
#else
            fd,
#endif
            reinterpret_cast<sockaddr*>(&addr), sizeof addr)
        != 0) {
        m_last_error = "bind " + (bind_ip.empty() ? std::string("*") : bind_ip) + ":"
                     + std::to_string(port) + ": " + last_socket_error();
#if defined(_WIN32)
        ::closesocket(static_cast<SOCKET>(fd));
#else
        ::close(fd);
#endif
        return false;
    }

#if defined(_WIN32)
    u_long nonblock = 1;
    ioctlsocket(static_cast<SOCKET>(fd), FIONBIO, &nonblock);
#else
    const int fl = fcntl(fd, F_GETFL, 0);
    fcntl(fd, F_SETFL, fl | O_NONBLOCK);
#endif

    m_fd = fd;
    m_last_error.clear();
    return true;
}

void UdpSocket::close()
{
    if (m_fd != kInvalid) {
#if defined(_WIN32)
        ::closesocket(static_cast<SOCKET>(m_fd));
#else
        ::close(m_fd);
#endif
        m_fd = kInvalid;
    }
}

bool UdpSocket::send_to(std::span<const u8> data, const std::string& dest_ip, u16 port)
{
    if (m_fd == kInvalid) return false;

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port   = htons(port);
    if (dest_ip.empty() || inet_pton(AF_INET, dest_ip.c_str(), &addr.sin_addr) != 1) {
        return false;
    }

    const auto n = ::sendto(
#if defined(_WIN32)
        static_cast<SOCKET>(m_fd),
        reinterpret_cast<const char*>(data.data()), static_cast<int>(data.size()),
#else
        m_fd, data.data(), data.size(),
#endif
        0, reinterpret_cast<sockaddr*>(&addr), sizeof addr);

    if (n < 0) {
        m_last_error = last_socket_error();
        return false;
    }
    return true;
}

bool UdpSocket::recv_from(std::vector<u8>& out)
{
    if (m_fd == kInvalid) return false;

    // Model 2 comm frames top out at 0x1001 bytes.
    u8 buffer[0x10000];
    const auto n = ::recvfrom(
#if defined(_WIN32)
        static_cast<SOCKET>(m_fd), reinterpret_cast<char*>(buffer), sizeof buffer,
#else
        m_fd, buffer, sizeof buffer,
#endif
        0, nullptr, nullptr);

    if (n <= 0) {
        // n==0 empty datagram, or n<0 would-block (the normal no-data path).
        return false;
    }
    out.assign(buffer, buffer + n);
    return true;
}

// ---------------------------------------------------------------------------
// TcpServer
// ---------------------------------------------------------------------------

namespace {

/// Largest backlog a client may build up before it is dropped.
constexpr usize kMaxPending = 64 * 1024;

#if defined(_WIN32)
void close_fd(std::uintptr_t fd) { ::closesocket(static_cast<SOCKET>(fd)); }
void set_nonblocking(std::uintptr_t fd)
{
    u_long nonblock = 1;
    ioctlsocket(static_cast<SOCKET>(fd), FIONBIO, &nonblock);
}
bool would_block() { return WSAGetLastError() == WSAEWOULDBLOCK; }
#else
void close_fd(int fd) { ::close(fd); }
void set_nonblocking(int fd)
{
    const int fl = fcntl(fd, F_GETFL, 0);
    fcntl(fd, F_SETFL, fl | O_NONBLOCK);
}
bool would_block()
{
#if EAGAIN != EWOULDBLOCK
    if (errno == EWOULDBLOCK) return true;
#endif
    return errno == EAGAIN;
}
#endif

}  // namespace

TcpServer::~TcpServer()
{
    close();
}

bool TcpServer::open(u16 port)
{
    close();
    m_address_in_use = false;

#if defined(_WIN32)
    const Fd fd = static_cast<Fd>(::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP));
    if (fd == static_cast<Fd>(INVALID_SOCKET)) {
        m_last_error = last_socket_error();
        return false;
    }
#else
    const Fd fd = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (fd < 0) {
        m_last_error = last_socket_error();
        return false;
    }
    // Rebind straight away after a restart instead of waiting out TIME_WAIT.
    const int reuse = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof reuse);
#endif

    sockaddr_in addr{};
    addr.sin_family      = AF_INET;
    addr.sin_port        = htons(port);
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    if (::bind(fd, reinterpret_cast<sockaddr*>(&addr), sizeof addr) != 0
        || ::listen(fd, SOMAXCONN) != 0) {
#if defined(_WIN32)
        m_address_in_use = WSAGetLastError() == WSAEADDRINUSE;
#else
        m_address_in_use = errno == EADDRINUSE;
#endif
        m_last_error = "listen *:" + std::to_string(port) + ": " + last_socket_error();
        close_fd(fd);
        return false;
    }
    set_nonblocking(fd);
    m_listen = fd;
    return true;
}

void TcpServer::close()
{
    for (Client& client : m_clients) {
        close_fd(client.fd);
    }
    m_clients.clear();
    if (m_listen != kInvalid) {
        close_fd(m_listen);
        m_listen = kInvalid;
    }
}

std::optional<u64> TcpServer::accept_one()
{
    if (m_listen == kInvalid) {
        return std::nullopt;
    }
#if defined(_WIN32)
    const Fd fd = static_cast<Fd>(::accept(static_cast<SOCKET>(m_listen), nullptr, nullptr));
    if (fd == static_cast<Fd>(INVALID_SOCKET)) {
        return std::nullopt;
    }
#else
    const Fd fd = ::accept(m_listen, nullptr, nullptr);
    if (fd < 0) {
        return std::nullopt;
    }
#endif
    set_nonblocking(fd);
    const int nodelay = 1;
    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&nodelay),
               sizeof nodelay);
    Client client;
    client.id = m_next_id++;
    client.fd = fd;
    m_clients.push_back(std::move(client));
    return m_clients.back().id;
}

void TcpServer::send(u64 client, std::string_view text)
{
    for (Client& c : m_clients) {
        if (c.id == client) {
            c.pending.append(text);
        }
    }
}

void TcpServer::broadcast(std::string_view text)
{
    for (Client& c : m_clients) {
        c.pending.append(text);
    }
}

std::vector<TcpServer::Line> TcpServer::take_lines()
{
    std::vector<Line> lines;
    for (Client& c : m_clients) {
        // A line ends at \n, \r\n or a lone \r, as MAME-style output clients
        // end theirs. An empty line stays one: telemetry takes it as an ack.
        usize start = 0;
        if (c.after_cr && !c.inbox.empty()) {
            start      = c.inbox[0] == '\n' ? 1 : 0;  // the \n of a \r\n read apart
            c.after_cr = false;
        }
        for (usize end = c.inbox.find_first_of("\r\n", start); end != std::string::npos;
             end = c.inbox.find_first_of("\r\n", start)) {
            lines.push_back({c.id, c.inbox.substr(start, end - start)});
            start = end + 1;
            if (c.inbox[end] == '\r') {
                if (start == c.inbox.size()) {
                    c.after_cr = true;
                } else if (c.inbox[start] == '\n') {
                    ++start;
                }
            }
        }
        c.inbox.erase(0, start);
    }
    return lines;
}

bool TcpServer::has_client(u64 id) const
{
    for (const Client& c : m_clients) {
        if (c.id == id) {
            return true;
        }
    }
    return false;
}

void TcpServer::flush()
{
#if defined(MSG_NOSIGNAL)
    constexpr int kSendFlags = MSG_NOSIGNAL;
#else
    constexpr int kSendFlags = 0;
#endif
    for (usize i = 0; i < m_clients.size();) {
        Client& c    = m_clients[i];
        bool    dead = false;

        // What clients send is kept for take_lines() (a telemetry client's
        // commands and acknowledgements); reading is also how a closed
        // connection shows up. A client sending without line ends is dropped.
        char scratch[256];
        for (;;) {
            const auto got = ::recv(c.fd, scratch, sizeof scratch, 0);
            if (got > 0) {
                c.inbox.append(scratch, static_cast<usize>(got));
                if (c.inbox.size() > kMaxPending) {
                    dead = true;
                    break;
                }
                continue;
            }
            if (got == 0 || !would_block()) {
                dead = true;
            }
            break;
        }

        while (!dead && !c.pending.empty()) {
            const auto sent = ::send(c.fd, c.pending.data(),
                                     static_cast<int>(c.pending.size()), kSendFlags);
            if (sent > 0) {
                c.pending.erase(0, static_cast<usize>(sent));
            } else {
                dead = sent < 0 && !would_block();
                break;
            }
        }
        if (c.pending.size() > kMaxPending) {
            dead = true;
        }

        if (dead) {
            close_fd(c.fd);
            m_clients.erase(m_clients.begin() + static_cast<std::ptrdiff_t>(i));
        } else {
            ++i;
        }
    }
}

// ---------------------------------------------------------------------------
// TcpStream, TcpListener
// ---------------------------------------------------------------------------

namespace {

#if defined(_WIN32)
SOCKET raw_fd(std::uintptr_t fd) { return static_cast<SOCKET>(fd); }
void set_blocking(std::uintptr_t fd, bool blocking)
{
    u_long nonblock = blocking ? 0 : 1;
    ioctlsocket(raw_fd(fd), FIONBIO, &nonblock);
}
bool connect_in_progress() { return WSAGetLastError() == WSAEWOULDBLOCK; }
constexpr int kNoSignal = 0;
#else
int raw_fd(int fd) { return fd; }
void set_blocking(int fd, bool blocking)
{
    const int fl = fcntl(fd, F_GETFL, 0);
    fcntl(fd, F_SETFL, blocking ? (fl & ~O_NONBLOCK) : (fl | O_NONBLOCK));
}
bool connect_in_progress() { return errno == EINPROGRESS; }
#    if defined(MSG_NOSIGNAL)
constexpr int kNoSignal = MSG_NOSIGNAL;
#    else
constexpr int kNoSignal = 0;
#    endif
#endif

/// Whether fd becomes readable (or writable) within timeout_ms.
template <typename Fd>
bool wait_for(Fd fd, bool write, int timeout_ms)
{
    fd_set set;
    FD_ZERO(&set);
    FD_SET(raw_fd(fd), &set);
    timeval tv{};
    tv.tv_sec  = timeout_ms / 1000;
    tv.tv_usec = (timeout_ms % 1000) * 1000;
    return ::select(static_cast<int>(raw_fd(fd)) + 1, write ? nullptr : &set,
                    write ? &set : nullptr, nullptr, &tv)
         > 0;
}

}  // namespace

TcpStream::~TcpStream()
{
    close();
}

TcpStream::TcpStream(TcpStream&& other) noexcept
    : m_fd(std::exchange(other.m_fd, kInvalid)), m_last_error(std::move(other.m_last_error))
{
}

TcpStream& TcpStream::operator=(TcpStream&& other) noexcept
{
    if (this != &other) {
        close();
        m_fd         = std::exchange(other.m_fd, kInvalid);
        m_last_error = std::move(other.m_last_error);
    }
    return *this;
}

void TcpStream::adopt(Fd fd)
{
    close();
    set_blocking(fd, true);
    const int yes = 1;
    setsockopt(raw_fd(fd), IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&yes),
               sizeof yes);
#if defined(SO_NOSIGPIPE)
    setsockopt(raw_fd(fd), SOL_SOCKET, SO_NOSIGPIPE, &yes, sizeof yes);
#endif
    // Keepalive: probed after 3 idle seconds, then every second, 10 times.
#if defined(_WIN32)
    tcp_keepalive keepalive{1, 3000, 1000};
    DWORD         returned = 0;
    WSAIoctl(raw_fd(fd), SIO_KEEPALIVE_VALS, &keepalive, sizeof keepalive, nullptr, 0, &returned,
             nullptr, nullptr);
#else
    setsockopt(raw_fd(fd), SOL_SOCKET, SO_KEEPALIVE, &yes, sizeof yes);
    const int idle = 3;
#    if defined(TCP_KEEPIDLE)
    setsockopt(raw_fd(fd), IPPROTO_TCP, TCP_KEEPIDLE, &idle, sizeof idle);
#    elif defined(TCP_KEEPALIVE)
    setsockopt(raw_fd(fd), IPPROTO_TCP, TCP_KEEPALIVE, &idle, sizeof idle);
#    endif
#    if defined(TCP_KEEPINTVL) && defined(TCP_KEEPCNT)
    const int interval = 1;
    const int count    = 10;
    setsockopt(raw_fd(fd), IPPROTO_TCP, TCP_KEEPINTVL, &interval, sizeof interval);
    setsockopt(raw_fd(fd), IPPROTO_TCP, TCP_KEEPCNT, &count, sizeof count);
#    endif
#endif
    m_fd = fd;
}

bool TcpStream::connect(const std::string& ip, u16 port, int timeout_ms)
{
    close();
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port   = htons(port);
    if (ip.empty() || inet_pton(AF_INET, ip.c_str(), &addr.sin_addr) != 1) {
        m_last_error = "invalid address '" + ip + "'";
        return false;
    }
#if defined(_WIN32)
    const Fd fd = static_cast<Fd>(::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP));
    if (fd == static_cast<Fd>(INVALID_SOCKET)) {
#else
    const Fd fd = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (fd < 0) {
#endif
        m_last_error = last_socket_error();
        return false;
    }
    // Connecting without blocking, so that a cabinet not there yet costs
    // timeout_ms rather than the system's connect timeout.
    set_blocking(fd, false);
    if (::connect(raw_fd(fd), reinterpret_cast<sockaddr*>(&addr), sizeof addr) != 0) {
        int       error = 0;
        socklen_t size  = sizeof error;
        if (!connect_in_progress() || !wait_for(fd, true, timeout_ms)
            || getsockopt(raw_fd(fd), SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&error), &size)
                   != 0
            || error != 0) {
            m_last_error = "connect " + ip + ":" + std::to_string(port) + ": "
                         + (error != 0 ? std::to_string(error) : last_socket_error());
            close_fd(fd);
            return false;
        }
    }
    adopt(fd);
    return true;
}

void TcpStream::close()
{
    if (m_fd != kInvalid) {
        close_fd(m_fd);
        m_fd = kInvalid;
    }
}

bool TcpStream::send_all(std::span<const u8> data)
{
    usize sent = 0;
    while (valid() && sent < data.size()) {
        const int n = ::send(raw_fd(m_fd), reinterpret_cast<const char*>(data.data() + sent),
                             static_cast<int>(data.size() - sent), kNoSignal);
        if (n <= 0) {
            m_last_error = last_socket_error();
            close();
            return false;
        }
        sent += static_cast<usize>(n);
    }
    return valid();
}

bool TcpStream::wait_readable(int timeout_ms) const
{
    return valid() && wait_for(m_fd, false, timeout_ms);
}

bool TcpStream::check_alive()
{
    if (!wait_readable(0)) {
        return valid();
    }
    char      byte = 0;
    const int n    = ::recv(raw_fd(m_fd), &byte, 1, MSG_PEEK);
    if (n <= 0) {
        m_last_error = n == 0 ? "closed by the far end" : last_socket_error();
        close();
        return false;
    }
    return true;
}

bool TcpStream::read_exact(u8* data, usize size, int timeout_ms)
{
    while (size > 0) {
        if (!wait_readable(timeout_ms)) {
            m_last_error = valid() ? "nothing to read" : m_last_error;
            close();
            return false;
        }
        const int n = ::recv(raw_fd(m_fd), reinterpret_cast<char*>(data), static_cast<int>(size), 0);
        if (n <= 0) {
            m_last_error = n == 0 ? "closed by the far end" : last_socket_error();
            close();
            return false;
        }
        data += n;
        size -= static_cast<usize>(n);
    }
    return true;
}

TcpListener::~TcpListener()
{
    close();
}

bool TcpListener::open(const std::string& bind_ip, u16 port)
{
    close();
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port   = htons(port);
    if (bind_ip.empty()) {
        addr.sin_addr.s_addr = htonl(INADDR_ANY);
    } else if (inet_pton(AF_INET, bind_ip.c_str(), &addr.sin_addr) != 1) {
        m_last_error = "invalid bind address '" + bind_ip + "'";
        return false;
    }
#if defined(_WIN32)
    const Fd fd = static_cast<Fd>(::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP));
    if (fd == static_cast<Fd>(INVALID_SOCKET)) {
        m_last_error = last_socket_error();
        return false;
    }
#else
    const Fd fd = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (fd < 0) {
        m_last_error = last_socket_error();
        return false;
    }
    // Rebind straight away after a restart instead of waiting out TIME_WAIT.
    const int reuse = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof reuse);
#endif
    if (::bind(raw_fd(fd), reinterpret_cast<sockaddr*>(&addr), sizeof addr) != 0
        || ::listen(raw_fd(fd), 4) != 0) {
        m_last_error = "listen " + (bind_ip.empty() ? std::string("*") : bind_ip) + ":"
                     + std::to_string(port) + ": " + last_socket_error();
        close_fd(fd);
        return false;
    }
    set_blocking(fd, false);
    m_fd = fd;
    return true;
}

void TcpListener::close()
{
    if (m_fd != kInvalid) {
        close_fd(m_fd);
        m_fd = kInvalid;
    }
}

TcpStream TcpListener::accept()
{
    TcpStream stream;
    if (m_fd == kInvalid) {
        return stream;
    }
#if defined(_WIN32)
    const Fd fd = static_cast<Fd>(::accept(raw_fd(m_fd), nullptr, nullptr));
    if (fd != static_cast<Fd>(INVALID_SOCKET)) {
#else
    const Fd fd = ::accept(m_fd, nullptr, nullptr);
    if (fd >= 0) {
#endif
        stream.adopt(fd);
    }
    return stream;
}

// ---------------------------------------------------------------------------
// Process startup / teardown
// ---------------------------------------------------------------------------

#if defined(_WIN32)

namespace {
int g_wsa_refcount = 0;
}

bool startup()
{
    if (g_wsa_refcount++ > 0) return true;
    WSADATA data{};
    if (WSAStartup(MAKEWORD(2, 2), &data) != 0) {
        SM2_WARN("net: WSAStartup failed");
        g_wsa_refcount = 0;
        return false;
    }
    return true;
}

void shutdown()
{
    if (g_wsa_refcount > 0 && --g_wsa_refcount == 0) {
        WSACleanup();
    }
}

#else

bool startup() { return true; }
void shutdown() {}

#endif

}  // namespace sm2::net
