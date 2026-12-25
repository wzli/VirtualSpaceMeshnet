#pragma once
#include <functional>
#include <limits>
#include <string>
#include <vector>
#include <unordered_set>

namespace vsm {

class QuickHull {
public:
    using Value = float;
    using Point = std::vector<Value>;

    struct PointHash {
        std::size_t operator()(const Point& point) const {
            std::size_t seed = point.size();
            for (const auto& coord : point) {
                Value normalized = (coord == Value{0}) ? Value{0} : coord;
                seed ^= std::hash<Value>{}(normalized) + 0x9e3779b9 + (seed << 6) + (seed >> 2);
            }
            return seed;
        }
    };

    using PointSet = std::unordered_set<Point, PointHash>;

    static PointSet convexHull(const std::vector<Point>& points, bool include_coplanar = false,
            Value epsilon = std::numeric_limits<Value>::epsilon());
    static void sphereInversion(std::vector<Point>& points, const Point& origin);
};
}  // namespace vsm
