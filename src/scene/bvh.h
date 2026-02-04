#pragma once

#include "core/box.h"
#include "core/ray.h"
#include "core/vec.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstddef>
#include <span>
#include <utility>
#include <vector>

namespace lt {

// A bounding volume hierarchy: a tree that finds the few of many items which a ray may
// hit. Each node has a box around all that is below it. A ray that misses the box misses
// all of that, and need not be tried on it.
//
// The items of a node are split between the two nodes below it as the surface area
// heuristic says. Of the rays that enter a box, the share that also enters a smaller box
// inside it is about as large as that one's share of the surface. So a good split leaves
// few items in large boxes.
class Bvh {
public:
    // The tree knows an item by its number, the place of its box in this list. The boxes
    // must be finite. They must be a little larger than the items, because rounding can make
    // a ray miss the rim of a box.
    explicit Bvh(std::span<const Box> boxes);

    // Calls try_item(number) for each item whose box the ray goes through between t_min and
    // t_max, and for few others. Near items mostly come before far ones. try_item returns
    // the t_max to go on with: the old one, or where the ray hits the item, as nothing
    // behind that matters. With -infinity the search ends.
    template <typename TryItem>
    void search(const Ray& ray, double t_min, double t_max, TryItem try_item) const;

private:
    // As large as a cache line of the processor, so it takes one access to memory to read.
    struct alignas(64) Node {
        std::array<Vec3, 2> corners;  // The low and the high corner of the box.

        // A leaf has items, count of them, and items_[first] is the first. Any other node
        // has a count of 0, and nodes_[first] and the next one are below it.
        std::size_t first = 0;
        std::size_t count = 0;
    };
    static_assert(sizeof(Node) == 64);

    // No leaf is more nodes away from the root than this.
    static constexpr std::size_t max_depth = 64;

    // Fill in a node for some of the items, from items_[begin] to items_[end - 1], and make
    // the nodes below it. This changes the order of the items. depth is how many nodes away
    // from the root it is.
    void build(std::size_t node, std::span<const Box> boxes, std::size_t begin, std::size_t end,
               std::size_t depth);

    std::vector<std::size_t> items_;
    std::vector<Node> nodes_;  // The root comes first. There is none without items.
};

template <typename TryItem>
void Bvh::search(const Ray& ray, double t_min, double t_max, TryItem try_item) const
{
    if (nodes_.empty()) {
        return;
    }

    const Vec3 inverse{1.0 / ray.direction.x, 1.0 / ray.direction.y, 1.0 / ray.direction.z};

    // Which corner of a box has the side that the ray comes to first, for each axis.
    const std::size_t x_side = inverse.x < 0.0 ? 1 : 0;
    const std::size_t y_side = inverse.y < 0.0 ? 1 : 0;
    const std::size_t z_side = inverse.z < 0.0 ? 1 : 0;

    // Where the ray enters a node's box, or infinity if it is outside all the way from t_min
    // to t_max. It is inside while it is between both sides on every axis.
    const auto entry = [&](const Node& node) {
        const auto& corners = node.corners;
        const double x_in = (corners[x_side].x - ray.origin.x) * inverse.x;
        const double y_in = (corners[y_side].y - ray.origin.y) * inverse.y;
        const double z_in = (corners[z_side].z - ray.origin.z) * inverse.z;
        const double x_out = (corners[1 - x_side].x - ray.origin.x) * inverse.x;
        const double y_out = (corners[1 - y_side].y - ray.origin.y) * inverse.y;
        const double z_out = (corners[1 - z_side].z - ray.origin.z) * inverse.z;
        const double in = std::max(std::max(x_in, y_in), std::max(z_in, t_min));
        const double out = std::min(std::min(x_out, y_out), std::min(z_out, t_max));
        return in <= out ? in : infinity;
    };

    // The nodes to go back to, and where the ray enters them. There is one at most for each
    // node on the way down.
    struct Waiting {
        const Node* node;
        double t;
    };
    std::array<Waiting, max_depth> waiting;
    std::size_t waiting_count = 0;

    const Node* node = &nodes_.front();
    if (entry(*node) == infinity) {
        return;
    }
    for (;;) {
        if (node->count == 0) {
            // Go on with the node that the ray enters first. The other one waits.
            const Node* const below = &nodes_[node->first];
            Waiting first{&below[0], entry(below[0])};
            Waiting second{&below[1], entry(below[1])};
            if (second.t < first.t) {
                std::swap(first, second);
            }
            if (first.t < infinity) {
                if (second.t < infinity) {
                    assert(waiting_count < waiting.size());
                    waiting[waiting_count++] = second;
                }
                node = first.node;
                continue;
            }
        } else {
            for (std::size_t i = 0; i < node->count; ++i) {
                t_max = try_item(items_[node->first + i]);
                if (t_max < t_min) {
                    return;
                }
            }
        }

        // Go back, but not to a node that the ray enters only behind its nearest hit so far.
        do {
            if (waiting_count == 0) {
                return;
            }
            --waiting_count;
        } while (waiting[waiting_count].t > t_max);
        node = waiting[waiting_count].node;
    }
}

}  // namespace lt
