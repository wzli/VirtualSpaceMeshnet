#include <vsm/zmq_transport.hpp>
#include <algorithm>
#include <limits>

namespace vsm {

ZmqTransport::ZmqTransport(std::string address)
        : _address(std::move(address))
        , _tx_socket(_zmq_ctx, zmq::socket_type::radio)
        , _rx_socket(_zmq_ctx, zmq::socket_type::dish) {
    _rx_socket.bind(_address);
}

int ZmqTransport::poll(size_t timeout_ms) {
    _timers.execute();
    const size_t max_timeout = static_cast<size_t>(std::numeric_limits<int>::max());
    const long timer_timeout = _timers.timeout();
    int next_timeout = -1;
    if (timeout_ms == static_cast<size_t>(-1)) {
        if (timer_timeout >= 0) {
            next_timeout = static_cast<int>(
                    std::min<size_t>(static_cast<size_t>(timer_timeout), max_timeout));
        }
    } else {
        size_t effective_timeout = timeout_ms;
        if (timer_timeout >= 0) {
            effective_timeout = std::min(effective_timeout, static_cast<size_t>(timer_timeout));
        }
        next_timeout = static_cast<int>(std::min(effective_timeout, max_timeout));
    }
    _rx_socket.set(zmq::sockopt::rcvtimeo, next_timeout);
    int n_msgs = 0;
    while (zmq_recvmsg(_rx_socket.handle(), _rx_message.handle(), n_msgs ? ZMQ_DONTWAIT : 0) >= 0) {
        ++n_msgs;
        auto receiver_callback = _receiver_callbacks.find(_rx_message.group());
        if (receiver_callback != _receiver_callbacks.end()) {
            receiver_callback->second(_rx_message.data(), _rx_message.size());
        }
    }
    return n_msgs ? 0 : zmq_errno();
}

}  // namespace vsm
