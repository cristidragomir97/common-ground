#include <bento/socketcan.hpp>
#include <linux/can/raw.h>
#include <net/if.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>
#include <cerrno>
#include <cstring>

namespace bento {
SocketCan::SocketCan(const char* name) {
    if (!name || std::strlen(name) >= IFNAMSIZ) { error = EINVAL; return; }
    const int fd = socket(PF_CAN, SOCK_RAW | SOCK_NONBLOCK | SOCK_CLOEXEC, CAN_RAW);
    if (fd < 0) { error = errno; return; }
    sockaddr_can addr{};
    addr.can_family = AF_CAN;
    addr.can_ifindex = if_nametoindex(name);
    ifreq req{};
    std::strcpy(req.ifr_name, name);
    const int enabled = 1;
    const can_filter filter{CAN_EFF_FLAG, CAN_EFF_FLAG | CAN_RTR_FLAG};
    if (!addr.can_ifindex || ioctl(fd, SIOCGIFMTU, &req) < 0 ||
        setsockopt(fd, SOL_CAN_RAW, CAN_RAW_FD_FRAMES, &enabled, sizeof enabled) ||
        setsockopt(fd, SOL_CAN_RAW, CAN_RAW_FILTER, &filter, sizeof filter) ||
        setsockopt(fd, SOL_SOCKET, SO_RXQ_OVFL, &enabled, sizeof enabled) ||
        bind(fd, reinterpret_cast<sockaddr*>(&addr), sizeof addr)) error = errno;
    else if (req.ifr_mtu != CANFD_MTU) error = EPROTONOSUPPORT;
    else { fd_ = fd; return; }
    close(fd);
}
SocketCan::~SocketCan() { if (fd_ >= 0) close(fd_); }
bool SocketCan::send(void* ctx, const Frame& frame) {
    auto& self = *static_cast<SocketCan*>(ctx);
    if (self.conflict) { self.error = EADDRINUSE; return false; }
    if (frame.size > 64 || frame.extended_id > CAN_EFF_MASK) { self.error = EINVAL; return false; }
    canfd_frame f{};
    f.can_id = frame.extended_id | CAN_EFF_FLAG;
    f.flags = CANFD_BRS;
    f.len = frame.size;
    std::memcpy(f.data, frame.payload, f.len);
    const auto n = write(self.fd_, &f, sizeof f);
    self.error = n < 0 ? errno : 0;
    return n == sizeof f;
}
bool SocketCan::receive(void* ctx, Frame& frame) {
    auto& self = *static_cast<SocketCan*>(ctx);
    canfd_frame f{};
    iovec iov{&f, sizeof f};
    alignas(cmsghdr) char control[CMSG_SPACE(sizeof(std::uint32_t))]{};
    msghdr msg{};
    msg.msg_iov = &iov;
    msg.msg_iovlen = 1;
    msg.msg_control = control;
    msg.msg_controllen = sizeof control;
    const auto n = recvmsg(self.fd_, &msg, 0);
    self.error = n < 0 ? errno : 0;
    if (n < 0) return false;
    for (auto* c = CMSG_FIRSTHDR(&msg); c; c = CMSG_NXTHDR(&msg, c))
        if (c->cmsg_level == SOL_SOCKET && c->cmsg_type == SO_RXQ_OVFL)
            std::memcpy(&self.dropped, CMSG_DATA(c), sizeof self.dropped);
    if ((n != CANFD_MTU && n != CAN_MTU) || f.len > 64) { self.error = EPROTO; return false; }
    frame.extended_id = f.can_id & CAN_EFF_MASK;
    // Bit 25 selects services. Bit 24 marks anonymous messages only.
    const auto id = frame.extended_id;
    if (self.guarded_id >= 0 && ((id & (1U<<25)) || !(id & (1U<<24))) &&
        (id & 127U) == static_cast<unsigned>(self.guarded_id)) self.conflict = true;
    frame.size = f.len;
    std::memcpy(frame.payload, f.data, f.len);
    return true;
}
}
