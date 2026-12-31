#pragma once

#include <memory>
#include <string>

namespace engine {
namespace net {

enum class SocketType {
    Request,
    Reply,
    Publish,
    Subscribe,
};

// Thin RAII wrapper over a 0MQ socket with string messages.
class Socket {
public:
    explicit Socket(SocketType type);
    ~Socket();

    Socket(Socket &&) noexcept;
    Socket &operator=(Socket &&) noexcept;
    Socket(const Socket &) = delete;
    Socket &operator=(const Socket &) = delete;

    // Return false on failure; see LastError().
    bool Bind(const std::string &endpoint);
    bool Connect(const std::string &endpoint);
    const std::string &LastError() const;

    // Required for SUB sockets; an empty topic receives everything.
    void Subscribe(const std::string &topic = "");

    void SetReceiveTimeoutMs(int milliseconds);

    // High-water marks; set before Bind/Connect.
    void SetSendQueue(int messages);
    void SetReceiveQueue(int messages);

    bool Send(const std::string &payload);

    // False on timeout or error.
    bool Receive(std::string &out);

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace net
} // namespace engine
