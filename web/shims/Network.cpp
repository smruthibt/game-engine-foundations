// Browser stand-in for the engine's Network.cpp. Browsers cannot open ZeroMQ
// sockets, so every operation fails cleanly. The web games never use it.
#include "engine/Network.hpp"

namespace engine {
namespace net {

struct Socket::Impl {
    std::string error = "Networking is not available in the web build";
};

Socket::Socket(SocketType) : impl(std::make_unique<Impl>()) {}
Socket::~Socket() = default;
Socket::Socket(Socket &&) noexcept = default;
Socket &Socket::operator=(Socket &&) noexcept = default;

bool Socket::Bind(const std::string &) { return false; }
bool Socket::Connect(const std::string &) { return false; }
const std::string &Socket::LastError() const { return impl->error; }
void Socket::Subscribe(const std::string &) {}
void Socket::SetReceiveTimeoutMs(int) {}
#ifndef WEB_ENGINE_M2 // Milestone 2's Socket has no queue limits
void Socket::SetSendQueue(int) {}
void Socket::SetReceiveQueue(int) {}
#endif
bool Socket::Send(const std::string &) { return false; }
bool Socket::Receive(std::string &) { return false; }

} // namespace net
} // namespace engine
