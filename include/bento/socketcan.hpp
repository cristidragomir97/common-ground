/**
 * @file
 * Nonblocking Linux SocketCAN adapter.
 */
#pragma once
#include <bento/api_contract.hpp>
namespace bento {
/** Own one filtered extended-frame CAN FD socket. */
class SocketCan {
    int fd_ = -1;
public:
    /** Open the named interface. Check fd() before use. */
    explicit SocketCan(const char* interface);
    ~SocketCan();
    SocketCan(const SocketCan&) = delete;
    SocketCan& operator=(const SocketCan&) = delete;
    /** File descriptor for polling, or -1 on open failure. */
    int fd() const { return fd_; }
    /** Most recent socket errno, including EAGAIN for an empty queue. */
    int error = 0;
    /** Kernel receive queue overflow counter as of the most recent report. */
    std::uint32_t dropped = 0;
    /** Optional duplicate-ID guard. Raw CAN sockets exclude their own sends. */
    int guarded_id = -1;
    /** Latched until this socket closes. Suppresses sends after a collision. */
    bool conflict = false;
    /** Platform send hook. Context must point to this SocketCan instance. */
    static bool send(void*, const Frame&);
    /** Platform receive hook. Context must point to this SocketCan instance. */
    static bool receive(void*, Frame&);
};
}
