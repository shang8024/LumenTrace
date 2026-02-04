#include "scene/bvh.h"

#include <numeric>
#include <optional>

namespace lt {
namespace {

// To find where to split items along an axis, they are put into so many bins.
constexpr std::size_t bin_count = 16;

// A leaf has no more items than this.
constexpr std::size_t max_leaf_items = 8;

// How long it takes to try a ray on an item, if it takes 1 to look at the two nodes below
// a node. A rough guess, which decides only how large the leaves are.
constexpr double item_cost = 2.0;

// From this depth on items are split in halves, whatever the surface area heuristic says.
// So the tree soon ends, even with as many items as there can be.
constexpr std::size_t max_uneven_depth = 32;

double along(std::size_t axis, Vec3 v)
{
    return axis == 0 ? v.x : axis == 1 ? v.y : v.z;
}

// The bin for a place between low and high.
std::size_t bin_of(double place, double low, double high)
{
    const double bins = bin_count;
    return static_cast<std::size_t>(std::min(bins - 1.0, (place - low) / (high - low) * bins));
}

// Items, and a box around them.
struct Group {
    Box box;
    std::size_t items = 0;

    void add(const Group& other)
    {
        box.add(other.box);
        items += other.items;
    }

    // What the surface area heuristic wants to be small.
    double cost() const { return box.surface_area() * static_cast<double>(items); }
};

// A way to split items in two: those in the first few bins along an axis, and the rest.
struct Split {
    std::size_t axis;
    std::size_t bins;
    double cost;  // Of both groups together.
};

// The best way to split some items. The centres of their boxes are in a box of their own.
// Empty if they are all in one place.
std::optional<Split> find_split(std::span<const Box> boxes, std::span<const std::size_t> items,
                                const Box& centers)
{
    std::optional<Split> best;
    for (std::size_t axis = 0; axis < 3; ++axis) {
        const double low = along(axis, centers.low);
        const double high = along(axis, centers.high);
        if (!(low < high)) {
            continue;
        }

        std::array<Group, bin_count> bins;
        for (const std::size_t item : items) {
            const Box& box = boxes[item];
            bins[bin_of(along(axis, box.center()), low, high)].add({box, 1});
        }

        // The cost of all the items from each bin on.
        std::array<double, bin_count> cost_from{};
        Group rest;
        for (std::size_t i = bin_count - 1; i > 0; --i) {
            rest.add(bins[i]);
            cost_from[i] = rest.cost();
        }

        // There is an item at low and one at high. So neither group is ever empty.
        Group first;
        for (std::size_t i = 1; i < bin_count; ++i) {
            first.add(bins[i - 1]);
            const double cost = first.cost() + cost_from[i];
            if (!best || cost < best->cost) {
                best = Split{axis, i, cost};
            }
        }
    }
    return best;
}

}  // namespace

Bvh::Bvh(std::span<const Box> boxes)
    : items_(boxes.size())
{
    std::iota(items_.begin(), items_.end(), std::size_t{0});
    if (!items_.empty()) {
        nodes_.resize(1);
        build(0, boxes, 0, items_.size(), 0);
    }
}

void Bvh::build(std::size_t node, std::span<const Box> boxes, std::size_t begin, std::size_t end,
                std::size_t depth)
{
    const std::span<std::size_t> items = std::span{items_}.subspan(begin, end - begin);
    Group all;
    Box centers;
    for (const std::size_t item : items) {
        all.add({boxes[item], 1});
        const Vec3 center = boxes[item].center();
        centers.add({center, center});
    }
    nodes_[node].corners = {all.box.low, all.box.high};

    const std::optional<Split> split =
        depth < max_uneven_depth ? find_split(boxes, items, centers) : std::nullopt;
    if (items.size() <= max_leaf_items) {
        // A leaf costs each ray that enters it all the items. Without one a ray has to look
        // at two more nodes, and then at the items of those that it enters.
        const double leaf_cost = item_cost * all.cost();
        if (!split || leaf_cost <= all.box.surface_area() + item_cost * split->cost) {
            nodes_[node].first = begin;
            nodes_[node].count = items.size();
            return;
        }
    }

    std::size_t middle = begin + items.size() / 2;
    if (split) {
        const double low = along(split->axis, centers.low);
        const double high = along(split->axis, centers.high);
        const auto second = std::partition(items.begin(), items.end(), [&](std::size_t item) {
            return bin_of(along(split->axis, boxes[item].center()), low, high) < split->bins;
        });
        middle = begin + static_cast<std::size_t>(second - items.begin());
    }

    const std::size_t below = nodes_.size();
    nodes_[node].first = below;
    nodes_.resize(below + 2);
    build(below, boxes, begin, middle, depth + 1);
    build(below + 1, boxes, middle, end, depth + 1);
}

}  // namespace lt
