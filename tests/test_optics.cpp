#include "support.h"

#include "core/optics.h"

#include <cmath>
#include <numbers>
#include <optional>

using namespace lt;
using test::nearly_equal;

namespace {

constexpr double glass = 1.5;

double radians(double degrees)
{
    return degrees * std::numbers::pi / 180.0;
}

// Light that comes down on a floor at an angle from its normal, which is +y.
Vec3 downward(double degrees)
{
    return {std::sin(radians(degrees)), -std::cos(radians(degrees)), 0.0};
}

double reflectance(double degrees, double ratio)
{
    return fresnel_reflectance(std::cos(radians(degrees)), ratio);
}

}  // namespace

TEST_CASE("refract: light that comes straight on goes straight on")
{
    for (const double ratio : {1.0 / glass, 1.0, glass}) {
        const std::optional<Vec3> out = refract({0, -1, 0}, {0, 1, 0}, ratio);
        REQUIRE(out.has_value());
        CHECK(nearly_equal(*out, {0, -1, 0}, 1e-15));
    }
}

TEST_CASE("refract: the angles follow Snell's law")
{
    // sin(45 degrees) / 1.5 = sin(28.1255 degrees).
    const std::optional<Vec3> into_glass = refract(downward(45), {0, 1, 0}, 1.0 / glass);
    REQUIRE(into_glass.has_value());
    CHECK(nearly_equal(*into_glass, downward(28.125505702055708), 1e-12));

    for (double degrees = 0; degrees < 90; degrees += 7.5) {
        for (const double ratio : {1.0 / glass, 1.0, 1.0 / 2.4}) {
            const std::optional<Vec3> out = refract(downward(degrees), {0, 1, 0}, ratio);
            REQUIRE(out.has_value());
            const double out_degrees =
                std::asin(std::sin(radians(degrees)) * ratio) * 180.0 / std::numbers::pi;
            CHECK(nearly_equal(*out, downward(out_degrees), 1e-12));
        }
    }
}

TEST_CASE("refract: light can go back the way it came")
{
    const Vec3 normal = normalized({0.3, 0.8, -0.5});
    for (const Vec3 toward : {Vec3{0, -1, 0}, Vec3{1, -2, 1}, Vec3{-3, -1, 0.5}}) {
        const Vec3 in = normalized(toward);
        const std::optional<Vec3> out = refract(in, normal, 1.0 / glass);
        REQUIRE(out.has_value());
        CHECK_NEAR(length(*out), 1.0, 1e-14);
        CHECK_NEAR(dot(cross(in, normal), *out), 0.0, 1e-14);  // All in one plane.

        const std::optional<Vec3> back = refract(-*out, -normal, glass);
        REQUIRE(back.has_value());
        CHECK(nearly_equal(*back, -in, 1e-13));
    }
}

TEST_CASE("refract: light cannot leave glass at too flat an angle")
{
    // The limit is asin(1 / 1.5) = 41.81 degrees.
    CHECK(refract(downward(41.8), {0, 1, 0}, glass).has_value());
    CHECK(!refract(downward(41.82), {0, 1, 0}, glass).has_value());
    CHECK(!refract(downward(89), {0, 1, 0}, glass).has_value());
}

TEST_CASE("fresnel: glass reflects little straight on and everything at a flat angle")
{
    // Straight on, ((n - 1) / (n + 1))^2.
    CHECK_NEAR(reflectance(0, 1.0 / glass), 0.04, 1e-15);
    CHECK_NEAR(reflectance(0, glass), 0.04, 1e-15);
    CHECK_NEAR(reflectance(0, 1.0 / 2.4), std::pow(1.4 / 3.4, 2.0), 1e-15);
    CHECK_NEAR(reflectance(90, 1.0 / glass), 1.0, 1e-12);
    CHECK(reflectance(89, 1.0 / glass) > 0.9);

    // No light gets out past 41.81 degrees.
    CHECK_NEAR(reflectance(41.82, glass), 1.0, 0.0);
    CHECK_NEAR(reflectance(80, glass), 1.0, 0.0);
    CHECK(reflectance(41.8, glass) < 1.0);

    // There is nothing to reflect off where both sides are the same.
    CHECK_NEAR(reflectance(60, 1.0), 0.0, 1e-15);
}

TEST_CASE("fresnel: the reflected share follows the angles")
{
    // Another form of the equations: with angles i and t, the two kinds of
    // light reflect (sin(i - t) / sin(i + t))^2 and (tan(i - t) / tan(i + t))^2.
    for (const double degrees : {10.0, 30.0, 45.0, 60.0, 75.0, 85.0}) {
        const double i = radians(degrees);
        const double t = std::asin(std::sin(i) / glass);
        const double across = std::sin(i - t) / std::sin(i + t);
        const double along = std::tan(i - t) / std::tan(i + t);
        const double expected = 0.5 * (across * across + along * along);
        CHECK_NEAR(reflectance(degrees, 1.0 / glass), expected, 1e-12);

        // The same from the other side.
        CHECK_NEAR(fresnel_reflectance(std::cos(t), glass), expected, 1e-12);
    }

    // At Brewster's angle, atan(1.5), half the light is not reflected at all.
    const double brewster = std::atan(glass) * 180.0 / std::numbers::pi;
    CHECK_NEAR(reflectance(brewster, 1.0 / glass), 0.5 * std::pow(1.25 / 3.25, 2.0), 1e-12);
}
