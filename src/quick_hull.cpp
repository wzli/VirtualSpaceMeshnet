#include <vsm/quick_hull.hpp>
#include <quickhull.hpp>

namespace vsm {

QuickHull::PointSet QuickHull::convexHull(
        const std::vector<Point>& points, bool include_coplanar, Value epsilon) {
    PointSet hull_points;
    // reject empty input
    if (points.empty() || points.front().empty()) {
        return hull_points;
    }
    // filter input
    std::vector<Point> filtered_points;
    std::vector<const Point*> original_points;
    filtered_points.reserve(points.size());
    original_points.reserve(points.size());
    for (const auto& point : points) {
        // filter out if any coordinate extends to infinity from input
        if (std::any_of(point.cbegin(), point.cend(), [](Value coord) {
                return std::abs(coord) >= std::numeric_limits<Value>::max();
            })) {
            // add infinite points directly to hull
            hull_points.insert(point);
        } else {
            // append point after filters
            filtered_points.push_back(point);
            original_points.push_back(&point);
        }
    }
    if (filtered_points.empty()) {
        return hull_points;
    }
    bool found_hull = false;
    for (auto n_dims = filtered_points.front().size(); n_dims > 1; --n_dims) {
        // force uniform dimensions
        for (auto& filtered_point : filtered_points) {
            filtered_point.resize(n_dims, 0);
        }
        // return if fewer points than required for initial basis
        if (filtered_points.size() <= n_dims) {
            for (const auto* original_point : original_points) {
                hull_points.insert(*original_point);
            }
            found_hull = true;
            break;
        }
        // skip empty dimensions
        if (std::all_of(filtered_points.cbegin(), filtered_points.cend(),
                    [&](const Point& filtered_point) {
                        return std::abs(filtered_point.back() - filtered_points.front().back()) <
                               epsilon;
                    })) {
            continue;
        }
        // instantiate quick hull
        quick_hull<std::vector<Point>::const_iterator> quick_hull(n_dims, epsilon);
        // add points and find initial simplex
        quick_hull.add_points(filtered_points.cbegin(), filtered_points.cend());
        const auto initial_simplex = quick_hull.get_affine_basis();
        // check for degenerate input dimensions
        if (initial_simplex.size() == quick_hull.dimension_ + 1) {
            // compute convex hull
            quick_hull.create_initial_simplex(
                    initial_simplex.cbegin(), std::prev(initial_simplex.cend()));
            quick_hull.create_convex_hull();
            // convert facet to hull points using original un-truncated points
            for (const auto& facet : quick_hull.facets_) {
                for (const auto& vertex : facet.vertices_) {
                    const auto idx = static_cast<size_t>(vertex - filtered_points.cbegin());
                    hull_points.insert(*original_points[idx]);
                }
                if (include_coplanar) {
                    for (const auto& vertex : facet.coplanar_) {
                        const auto idx = static_cast<size_t>(vertex - filtered_points.cbegin());
                        hull_points.insert(*original_points[idx]);
                    }
                }
            }
            found_hull = true;
            break;
        }
    }
    if (!found_hull) {
        // handle 1D / collinear inputs by selecting extreme points along the widest axis
        size_t max_dims = 0;
        for (const auto* point : original_points) {
            max_dims = std::max(max_dims, point->size());
        }
        size_t min_idx = 0;
        size_t max_idx = 0;
        Value best_span = -1;
        for (size_t d = 0; d < max_dims; ++d) {
            size_t cur_min_idx = 0;
            size_t cur_max_idx = 0;
            Value cur_min = d < original_points[0]->size() ? (*original_points[0])[d] : Value{0};
            Value cur_max = cur_min;
            for (size_t i = 1; i < original_points.size(); ++i) {
                Value val = d < original_points[i]->size() ? (*original_points[i])[d] : Value{0};
                if (val < cur_min) {
                    cur_min = val;
                    cur_min_idx = i;
                }
                if (val > cur_max) {
                    cur_max = val;
                    cur_max_idx = i;
                }
            }
            Value span = cur_max - cur_min;
            if (span > best_span) {
                best_span = span;
                min_idx = cur_min_idx;
                max_idx = cur_max_idx;
            }
        }
        hull_points.insert(*original_points[min_idx]);
        hull_points.insert(*original_points[max_idx]);
    }
    return hull_points;
}

void QuickHull::sphereInversion(std::vector<Point>& points, const Point& origin) {
    for (auto& point : points) {
        // center points around origin
        point.resize(origin.size(), 0);
        for (size_t i = 0; i < origin.size(); ++i) {
            point[i] -= origin[i];
        }
        // calculate distance from origin
        Value r2 = 0;
        for (auto coord : point) {
            r2 += coord * coord;
        }
        // divide by zero check
        if (r2 == 0) {
            point = Point(point.size(), std::numeric_limits<Value>::max());
            continue;
        }
        // invert distance from origin
        for (auto& coord : point) {
            coord /= r2;
        }
    }
}

}  // namespace vsm
