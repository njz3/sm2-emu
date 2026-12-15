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
// Cross-platform networking helpers: host interface enumeration (to prefill the
// cabinet-link settings) and a non-blocking UDP socket for the link transport.
#pragma once

#include "core/types.h"

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace sm2::net {

/// One host network interface, IPv4 only (the comms ring is IPv4).
struct Interface {
    std::string name;         ///< OS interface name, e.g. "en0" or "eth0".
    std::string ipv4;         ///< Dotted-quad address, e.g. "192.168.1.42".
    std::string subnet_mask;  ///< Dotted-quad mask, e.g. "255.255.255.0".
    bool        loopback = false;
};

/// Every up, address-carrying IPv4 interface; loopback is included but flagged.
[[nodiscard]] std::vector<Interface> interfaces();

/// First non-loopback IPv4 interface, or nullopt if only loopback exists.
[[nodiscard]] std::optional<Interface> primary_interface();

/// A non-blocking datagram socket. Errors surface through valid()/last_error()
/// so a link that cannot bind degrades to "not linked" rather than throwing.
class UdpSocket {
public:
    UdpSocket() = default;
    ~UdpSocket();

    UdpSocket(const UdpSocket&)            = delete;
    UdpSocket& operator=(const UdpSocket&) = delete;
    UdpSocket(UdpSocket&& other) noexcept;
    UdpSocket& operator=(UdpSocket&& other) noexcept;

    /// Bind to bind_ip:port; an empty bind_ip is INADDR_ANY. False on failure.
    bool open(const std::string& bind_ip, u16 port);

    void close();

    [[nodiscard]] bool valid() const { return m_fd != kInvalid; }

    /// Send one datagram to dest_ip:port. False on error, including a full send
    /// buffer, which the caller treats as back-pressure.
    bool send_to(std::span<const u8> data, const std::string& dest_ip, u16 port);

    /// Receive one datagram into out. False when nothing is waiting or on error.
    bool recv_from(std::vector<u8>& out);

    [[nodiscard]] const std::string& last_error() const { return m_last_error; }

private:
#if defined(_WIN32)
    // Windows SOCKET is a pointer-sized unsigned handle.
    using Fd                       = std::uintptr_t;
    static constexpr Fd kInvalid   = static_cast<Fd>(~0ull);
#else
    using Fd                       = int;
    static constexpr Fd kInvalid   = -1;
#endif

    Fd          m_fd = kInvalid;
    std::string m_last_error;
};

/// A non-blocking TCP server that queues text for its clients. A client that
/// stops reading is disconnected rather than buffered without limit.
class TcpServer {
public:
    TcpServer() = default;
    ~TcpServer();

    TcpServer(const TcpServer&)            = delete;
    TcpServer& operator=(const TcpServer&) = delete;

    /// Listen on every interface at port. False on failure.
    bool open(u16 port);
    void close();
    [[nodiscard]] bool valid() const { return m_listen != kInvalid; }

    /// Accept waiting connections, calling on_connect(id) for each so the caller
    /// can greet it, then flush queued text and drop closed clients.
    template <typename OnConnect>
    void poll(OnConnect&& on_connect)
    {
        while (const std::optional<u64> id = accept_one()) {
            on_connect(*id);
        }
        flush();
    }

    /// Queue text for one client, or for every client.
    void send(u64 client, std::string_view text);
    void broadcast(std::string_view text);

    /// A line a client sent, its line end (\n, \r\n or \r) removed.
    struct Line {
        u64         client = 0;
        std::string text;
    };

    /// The complete lines the clients sent since the last call, in order.
    /// poll() reads them.
    [[nodiscard]] std::vector<Line> take_lines();

    [[nodiscard]] bool has_client(u64 id) const;

    [[nodiscard]] usize client_count() const { return m_clients.size(); }
    [[nodiscard]] const std::string& last_error() const { return m_last_error; }

    /// The last open() failed because something else already listens on the port.
    [[nodiscard]] bool address_in_use() const { return m_address_in_use; }

private:
#if defined(_WIN32)
    using Fd                       = std::uintptr_t;
    static constexpr Fd kInvalid   = static_cast<Fd>(~0ull);
#else
    using Fd                       = int;
    static constexpr Fd kInvalid   = -1;
#endif

    struct Client {
        u64         id = 0;
        Fd          fd = kInvalid;
        std::string pending;
        std::string inbox;  ///< Received, up to its last line end, for take_lines().
        bool        after_cr = false;  ///< The last line ended at a \r, its \n maybe still to come.
    };

    std::optional<u64> accept_one();
    void flush();

    Fd                  m_listen  = kInvalid;
    u64                 m_next_id = 1;
    std::vector<Client> m_clients;
    std::string         m_last_error;
    bool                m_address_in_use = false;
};

// -- TCP connections --------------------------------------------------------

/// A blocking TCP connection for a link whose small messages go back and forth
/// each frame: sends are not held back to be grouped (Nagle's algorithm off),
/// and a far end gone raises no signal. Errors surface through valid() and
/// last_error(); a failed send or read closes the connection. Idle, it is
/// probed (keepalive), so that a far end that vanished without a word, its
/// computer restarted, is found out within 15 seconds or so.
class TcpStream {
public:
    TcpStream() = default;
    ~TcpStream();

    TcpStream(const TcpStream&)            = delete;
    TcpStream& operator=(const TcpStream&) = delete;
    TcpStream(TcpStream&& other) noexcept;
    TcpStream& operator=(TcpStream&& other) noexcept;

    /// Connect to ip:port, waiting timeout_ms at most. False when it cannot.
    bool connect(const std::string& ip, u16 port, int timeout_ms);

    void close();

    [[nodiscard]] bool valid() const { return m_fd != kInvalid; }

    /// Send all of data; false (the connection closed) when it cannot.
    bool send_all(std::span<const u8> data);

    /// Wait timeout_ms at most for something to read (or the far end gone);
    /// 0 only looks.
    [[nodiscard]] bool wait_readable(int timeout_ms) const;

    /// Whether the far end is still there, without reading what it sent; closes
    /// the connection when not. Never waits. A far end gone after data not yet
    /// read shows once they are.
    bool check_alive();

    /// Read exactly size bytes, each part waited for timeout_ms at most. False
    /// (the connection closed) when the far end has gone or is silent.
    bool read_exact(u8* data, usize size, int timeout_ms);

    [[nodiscard]] const std::string& last_error() const { return m_last_error; }

private:
    friend class TcpListener;

#if defined(_WIN32)
    using Fd                     = std::uintptr_t;
    static constexpr Fd kInvalid = static_cast<Fd>(~0ull);
#else
    using Fd                     = int;
    static constexpr Fd kInvalid = -1;
#endif

    void adopt(Fd fd);

    Fd          m_fd = kInvalid;
    std::string m_last_error;
};

/// A non-blocking TCP listening socket, handing out each connection made to it.
class TcpListener {
public:
    TcpListener() = default;
    ~TcpListener();

    TcpListener(const TcpListener&)            = delete;
    TcpListener& operator=(const TcpListener&) = delete;

    /// Listen on bind_ip:port; an empty bind_ip is every interface. False on
    /// failure.
    bool open(const std::string& bind_ip, u16 port);
    void close();
    [[nodiscard]] bool valid() const { return m_fd != kInvalid; }

    /// A connection waiting to be accepted, or an invalid stream when none.
    [[nodiscard]] TcpStream accept();

    [[nodiscard]] const std::string& last_error() const { return m_last_error; }

private:
#if defined(_WIN32)
    using Fd                     = std::uintptr_t;
    static constexpr Fd kInvalid = static_cast<Fd>(~0ull);
#else
    using Fd                     = int;
    static constexpr Fd kInvalid = -1;
#endif

    Fd          m_fd = kInvalid;
    std::string m_last_error;
};

/// Process-wide WSAStartup/WSACleanup on Windows, a no-op elsewhere. Refcounted,
/// so call in matched pairs.
bool startup();
void shutdown();

}  // namespace sm2::net
