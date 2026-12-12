#include "document.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
namespace paint {
namespace {
// The run holding a node: its index in path.runs (path.runs.size() for the
// run still being extended), its first node, its node count, and whether it
// closes on itself.
struct PathRunPlace {
    std::size_t run = 0, start = 0, count = 0;
    bool closed = false;
    bool found = false;
};
PathRunPlace path_run_of(const EditablePath& path, bool extending_closed, std::size_t node) {
    PathRunPlace place;
    for (std::size_t run = 0; run < path.runs.size(); ++run) {
        const PathRun& saved = path.runs[run];
        if (node >= saved.start && node - saved.start < saved.count) {
            place = {run, saved.start, saved.count, !saved.continuous, true};
            return place;
        }
    }
    if (path.extending && node >= path.start && node < path.nodes.size()) {
        place = {path.runs.size(), path.start, path.nodes.size() - path.start, extending_closed, true};
    }
    return place;
}
std::size_t path_run_minimum(bool closed) {
    return closed ? 3 : 2;
}
bool curved_path_edge(const EditablePath& path, PathEdge edge) {
    for (const PathSegment& segment : path.segments) {
        if (segment.first == edge.first && segment.last == edge.last) {
            return true;
        }
    }
    return false;
}
// The distance from `point` to the line segment a-b, and the nearest point
// on it.
double distance_to_segment(Point point, Point a, Point b, Point& nearest) {
    const double dx = b.x - a.x, dy = b.y - a.y, length = dx * dx + dy * dy;
    const double t = length > 0 ? std::clamp(((point.x - a.x) * dx + (point.y - a.y) * dy) / length, 0.0, 1.0) : 0;
    nearest = {a.x + t * dx, a.y + t * dy};
    const double distance = std::hypot(point.x - nearest.x, point.y - nearest.y);
    return distance;
}
// Removes node `index` from the path's indices: the run holding it shrinks,
// later runs and segments move down, and the segments ending at it go (the
// edge that replaces them is straight).
void erase_path_node(EditablePath& path, const PathRunPlace& place, std::size_t index) {
    std::vector<PathSegment> kept;
    kept.reserve(path.segments.size());
    for (PathSegment segment : path.segments) {
        if (segment.first == index || segment.last == index) {
            continue;
        }
        if (segment.first > index) {
            --segment.first;
        }
        if (segment.last > index) {
            --segment.last;
        }
        kept.push_back(segment);
    }
    path.segments = std::move(kept);
    for (std::size_t run = 0; run < path.runs.size(); ++run) {
        if (run == place.run) {
            --path.runs[run].count;
        } else if (path.runs[run].start > index) {
            --path.runs[run].start;
        }
    }
    if (place.run != path.runs.size() && path.start > index) {
        --path.start;
    }
    path.nodes.erase(path.nodes.begin() + static_cast<std::ptrdiff_t>(index));
}
// Inserts `point` as node `index` of the run `run` (an index into path.runs,
// or path.runs.size() for the run being extended): that run grows, later
// runs and segments move up.
void insert_path_node(EditablePath& path, std::size_t run, std::size_t index, Point point) {
    path.nodes.insert(path.nodes.begin() + static_cast<std::ptrdiff_t>(index), point);
    for (std::size_t other = 0; other < path.runs.size(); ++other) {
        if (other == run) {
            ++path.runs[other].count;
        } else if (path.runs[other].start >= index) {
            ++path.runs[other].start;
        }
    }
    if (run != path.runs.size() && path.start >= index) {
        ++path.start;
    }
    for (PathSegment& segment : path.segments) {
        if (segment.first >= index) {
            ++segment.first;
        }
        if (segment.last >= index) {
            ++segment.last;
        }
    }
}
bool same_place(Point a, Point b) {
    return a.x == b.x && a.y == b.y;
}
// A run whose last node was snapped onto its first is a closed outline drawn
// as an open run.
bool ends_joined(const EditablePath& path, const PathRunPlace& place) {
    return place.count > 2 && same_place(path.nodes[place.start], path.nodes[place.start + place.count - 1]);
}
// The run's distinct knob places: snapped nodes are one knob.
std::size_t distinct_places(const EditablePath& path, const PathRunPlace& place) {
    std::size_t count = 0;
    for (std::size_t node = place.start; node < place.start + place.count; ++node) {
        bool seen = false;
        for (std::size_t earlier = place.start; earlier < node && !seen; ++earlier) {
            seen = same_place(path.nodes[earlier], path.nodes[node]);
        }
        if (!seen) {
            ++count;
        }
    }
    return count;
}
} // namespace
std::vector<PathEdge> Document::path_edges() const {
    std::vector<PathEdge> result;
    for (std::size_t run = 0; run <= path.runs.size(); ++run) {
        if (run == path.runs.size() && !path.extending) {
            break;
        }
        const std::size_t first = run < path.runs.size() ? path.runs[run].start : path.start;
        const std::size_t count = run < path.runs.size() ? path.runs[run].count : path.nodes.size() - first;
        const bool closed = run < path.runs.size() ? !path.runs[run].continuous : !continuous_path;
        for (std::size_t index = 1; index < count; ++index) {
            result.push_back({first + index - 1, first + index});
        }
        if (closed && count > 2) {
            result.push_back({first + count - 1, first});
        }
    }
    return result;
}
int Document::swap_path_segment(PathEdge edge, CurveKind kind) {
    const std::vector<PathEdge> edges = path_edges();
    bool valid = false;
    for (std::size_t index = 0; index < edges.size(); ++index) {
        valid = valid || (edge.first == edges[index].first && edge.last == edges[index].last);
    }
    if (!valid) {
        return -1;
    }
    checkpoint();
    int selected = -1;
    for (std::size_t index = 0; index < path.segments.size(); ++index) {
        if (path.segments[index].first == edge.first && path.segments[index].last == edge.last) {
            selected = static_cast<int>(index);
            break;
        }
    }
    if (selected < 0) {
        path.segments.push_back({edge.first, edge.last, {}});
        selected = static_cast<int>(path.segments.size()) - 1;
    }
    CurveGeometry& geometry = path.segments[selected].geometry;
    geometry.kind = kind;
    geometry.set_line(path.nodes[edge.first], path.nodes[edge.last]);
    sync_path();
    return selected;
}
PathEdge Document::nearest_straight_path_edge(Point point, double reach) const {
    PathEdge result;
    double closest = reach;
    const std::vector<PathEdge> edges = path_edges();
    for (const PathEdge& edge : edges) {
        if (curved_path_edge(path, edge)) {
            continue;
        }
        Point nearest;
        const double distance = distance_to_segment(point, path.nodes[edge.first], path.nodes[edge.last], nearest);
        if (distance <= closest) {
            closest = distance;
            result = edge;
        }
    }
    return result;
}
int Document::split_path_edge(PathEdge edge, Point point) {
    const std::vector<PathEdge> edges = path_edges();
    bool valid = false;
    for (const PathEdge& candidate : edges) {
        valid = valid || (edge.first == candidate.first && edge.last == candidate.last);
    }
    if (!valid || curved_path_edge(path, edge)) {
        return -1;
    }
    const PathRunPlace place = path_run_of(path, !continuous_path, edge.first);
    if (!place.found) {
        return -1;
    }
    // A run's edges join consecutive nodes, and a closed run's last edge
    // joins its last node to its first: the new node goes between the two,
    // or after the last.
    const bool closing = edge.last == place.start && edge.first == place.start + place.count - 1;
    const std::size_t inserted = closing ? place.start + place.count : edge.last;
    checkpoint();
    insert_path_node(path, place.run, inserted, point);
    sync_path();
    return static_cast<int>(inserted);
}
bool Document::remove_path_node(std::size_t index) {
    if (index >= path.nodes.size()) {
        return false;
    }
    const Point target = path.nodes[index];
    // Every node at the knob's place goes: snapped runs share one junction.
    std::vector<std::size_t> junction;
    for (std::size_t node = 0; node < path.nodes.size(); ++node) {
        if (same_place(path.nodes[node], target)) {
            junction.push_back(node);
        }
    }
    // Refused before anything changes when a run would fall below its
    // minimum: three knobs for a closed outline (closed, or its ends
    // snapped together), two for an open one. Each run loses one knob place.
    std::vector<std::size_t> rejoin;
    std::size_t checked_run = path.runs.size() + 1;
    for (const std::size_t node : junction) {
        const PathRunPlace place = path_run_of(path, !continuous_path, node);
        if (!place.found) {
            return false;
        }
        if (place.run == checked_run) {
            continue;
        }
        checked_run = place.run;
        const bool joined = ends_joined(path, place);
        if (distinct_places(path, place) - 1 < path_run_minimum(place.closed || joined)) {
            return false;
        }
        // A snapped-shut run whose snap knob goes stays shut on its new first knob.
        if (joined && same_place(path.nodes[place.start], target)) {
            rejoin.push_back(place.run);
        }
    }
    checkpoint();
    for (std::size_t position = junction.size(); position > 0; --position) {
        const std::size_t node = junction[position - 1];
        const PathRunPlace place = path_run_of(path, !continuous_path, node);
        erase_path_node(path, place, node);
    }
    for (const std::size_t run : rejoin) {
        const std::size_t first = run < path.runs.size() ? path.runs[run].start : path.start;
        const std::size_t count = run < path.runs.size() ? path.runs[run].count : path.nodes.size() - path.start;
        insert_path_node(path, run, first + count, path.nodes[first]);
    }
    sync_path();
    return true;
}
std::vector<Point> Document::path_contour(std::size_t start, std::size_t count, bool closed,
                                          double tolerance) const {
    std::vector<Point> result;
    if (count == 0 || start >= path.nodes.size() || count > path.nodes.size() - start) {
        return result;
    }
    result.push_back(path.nodes[start]);
    const std::size_t edges = count - 1 + (closed && count > 2 ? 1 : 0);
    for (std::size_t index = 0; index < edges; ++index) {
        const std::size_t first = start + index, last = start + (index + 1) % count;
        bool curved = false;
        for (std::size_t curve = 0; curve < path.segments.size(); ++curve) {
            const PathSegment& segment = path.segments[curve];
            if (segment.first == first && segment.last == last) {
                const std::vector<Point> samples = segment.geometry.samples(tolerance);
                if (samples.size() > 1) {
                    result.insert(result.end(), samples.begin() + 1, samples.end());
                }
                curved = true;
                break;
            }
        }
        if (!curved) {
            result.push_back(path.nodes[last]);
        }
    }
    return result;
}
} // namespace paint
