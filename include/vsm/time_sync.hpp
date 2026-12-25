#pragma once
#include <chrono>
#include <cmath>
#include <cstdint>
#include <functional>
#include <limits>

namespace vsm {

class TimeSync {
public:
    TimeSync(std::function<int64_t(void)> local_time)
            : _offset_estimate(-local_time())
            , _local_time(std::move(local_time)) {}

    void syncTime(int64_t time, double weight = 1.0) {
        if (!std::isfinite(weight) || weight == 0.0) {
            return;
        }
        int64_t offset = satSub(time, _local_time());
        if (weight == 1.0) {
            _offset_estimate = offset;
            return;
        }
        int64_t delta = satSub(offset, _offset_estimate);
        double scaled = static_cast<double>(delta) * weight;
        constexpr int64_t kMax = std::numeric_limits<int64_t>::max();
        constexpr int64_t kMin = std::numeric_limits<int64_t>::min();
        int64_t offset_correction = 0;
        if (scaled >= static_cast<double>(kMax)) {
            offset_correction = kMax;
        } else if (scaled <= static_cast<double>(kMin)) {
            offset_correction = kMin;
        } else {
            offset_correction = static_cast<int64_t>(scaled);
        }
        _offset_estimate = satAdd(_offset_estimate, offset_correction);
    };

    int64_t getTime() const { return _local_time() + _offset_estimate; }
    int64_t getLocalTime() const { return _local_time(); }
    int64_t getOffset() const { return _offset_estimate; }

    int64_t fromLocalTime(int64_t time) const { return time + _offset_estimate; }
    int64_t toLocalTime(int64_t time) const { return time - _offset_estimate; }

private:
    static int64_t satSub(int64_t a, int64_t b) {
        constexpr int64_t kMax = std::numeric_limits<int64_t>::max();
        constexpr int64_t kMin = std::numeric_limits<int64_t>::min();
        if (b < 0 && a > kMax + b) {
            return kMax;
        }
        if (b > 0 && a < kMin + b) {
            return kMin;
        }
        return a - b;
    }

    static int64_t satAdd(int64_t a, int64_t b) {
        constexpr int64_t kMax = std::numeric_limits<int64_t>::max();
        constexpr int64_t kMin = std::numeric_limits<int64_t>::min();
        if (b > 0 && a > kMax - b) {
            return kMax;
        }
        if (b < 0 && a < kMin - b) {
            return kMin;
        }
        return a + b;
    }

    int64_t _offset_estimate;
    std::function<int64_t(void)> _local_time;
};

}  // namespace vsm
