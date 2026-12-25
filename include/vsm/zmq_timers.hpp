#pragma once
#include <zmq.hpp>

#include <functional>
#include <unordered_map>

namespace vsm {

class ZmqTimers {
public:
    ZmqTimers()
            : _timers(zmq_timers_new()) {}

    ~ZmqTimers() {
        if (_timers) {
            zmq_timers_destroy(&_timers);
        }
    }

    ZmqTimers(const ZmqTimers&) = delete;
    ZmqTimers& operator=(const ZmqTimers&) = delete;
    ZmqTimers(ZmqTimers&&) = delete;
    ZmqTimers& operator=(ZmqTimers&&) = delete;

    int add(size_t interval, std::function<void(int)> handler) {
        if (!_timers) {
            return -1;
        }
        int timer_id = zmq_timers_add(_timers, interval, callback_wrapper, this);
        if (timer_id >= 1) {
            _callbacks[timer_id] = std::move(handler);
        }
        return timer_id;
    }

    int cancel(int timer_id) { return _timers ? zmq_timers_cancel(_timers, timer_id) : -1; }

    int set_interval(int timer_id, size_t interval) {
        return _timers ? zmq_timers_set_interval(_timers, timer_id, interval) : -1;
    }

    int reset(int timer_id) { return _timers ? zmq_timers_reset(_timers, timer_id) : -1; }

    long timeout() { return _timers ? zmq_timers_timeout(_timers) : -1; }

    int execute() { return _timers ? zmq_timers_execute(_timers) : -1; }

private:
    static void callback_wrapper(int timer_id, void* arg) {
        auto* self = reinterpret_cast<ZmqTimers*>(arg);
        auto it = self->_callbacks.find(timer_id);
        if (it != self->_callbacks.end() && it->second) {
            it->second(timer_id);
        }
    }
    std::unordered_map<int, std::function<void(int)>> _callbacks;
    void* _timers;
};

}  // namespace vsm
