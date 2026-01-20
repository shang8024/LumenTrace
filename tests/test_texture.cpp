#include "support.h"

#include "geometry/quad.h"
#include "render/integrator.h"
#include "render/renderer.h"
#include "scene/texture.h"

#include <limits>
#include <memory>
#include <stdexcept>

using namespace lt;

namespace {

// An image whose pixels all have different colours.
Image numbered_pixels(int width, int height)
{
    Image image(width, height);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            image.at(x, y) = {0.1 * x, 0.1 * y, 0.01 * (x * x + 5 * y)};
        }
    }
    return image;
}

// The place in a picture where the centre of an image's pixel is.
Uv center_of(const Image& image, int x, int y)
{
    return {(x + 0.5) / image.width(), 1.0 - (y + 0.5) / image.height()};
}

Color average(Color a, Color b)
{
    return 0.5 * (a + b);
}

#define CHECK_SAME_COLOR(actual, expected) \
    test::expect_color((actual), (expected), __FILE__, __LINE__)

}  // namespace

TEST_CASE("checkerboard: the colours take turns from the lower left corner")
{
    const Checkerboard board({1, 0, 0}, {0, 0, 1}, 4, 2);
    for (int row = 0; row < 2; ++row) {
        for (int column = 0; column < 4; ++column) {
            const double red = (row + column) % 2 == 0 ? 1.0 : 0.0;
            for (const double place : {0.01, 0.5, 0.99}) {
                const Uv uv{(column + place) / 4.0, (row + place) / 2.0};
                CHECK_COLOR(board.at(uv), red, 0, 1.0 - red);
            }
        }
    }
}

TEST_CASE("checkerboard: the edges belong to the squares along them")
{
    const Checkerboard board({1, 0, 0}, {0, 0, 1}, 4, 2);
    CHECK_COLOR(board.at({0, 0}), 1, 0, 0);
    CHECK_COLOR(board.at({1, 0}), 0, 0, 1);
    CHECK_COLOR(board.at({0, 1}), 0, 0, 1);
    CHECK_COLOR(board.at({1, 1}), 1, 0, 0);

    // As can come out of the arithmetic for a point on an edge.
    CHECK_COLOR(board.at({-1e-15, 1.0 + 1e-15}), 0, 0, 1);

    const Checkerboard plain({1, 0, 0}, {0, 0, 1}, 1, 1);
    CHECK_COLOR(plain.at({1, 1}), 1, 0, 0);
}

TEST_CASE("checkerboard: there must be a square")
{
    CHECK_THROWS_AS(Checkerboard({}, {}, 0, 1), std::invalid_argument);
    CHECK_THROWS_AS(Checkerboard({}, {}, 1, 0), std::invalid_argument);
    CHECK_THROWS_AS(Checkerboard({}, {}, -2, 2), std::invalid_argument);
}

TEST_CASE("image texture: the centre of a pixel has the pixel's colour")
{
    const Image image = numbered_pixels(4, 3);
    const ImageTexture texture(image);
    for (int y = 0; y < 3; ++y) {
        for (int x = 0; x < 4; ++x) {
            CHECK_SAME_COLOR(texture.at(center_of(image, x, y)), image.at(x, y));
        }
    }
}

TEST_CASE("image texture: colours blend evenly between the centres of pixels")
{
    const Image image = numbered_pixels(4, 3);
    const ImageTexture texture(image);
    const Uv center = center_of(image, 1, 1);
    const double right = 1.0 / 4.0;  // One pixel over.
    const double down = -1.0 / 3.0;  // One pixel down.
    CHECK_SAME_COLOR(texture.at({center.u + 0.5 * right, center.v}),
                     average(image.at(1, 1), image.at(2, 1)));
    CHECK_SAME_COLOR(texture.at({center.u, center.v + 0.5 * down}),
                     average(image.at(1, 1), image.at(1, 2)));
    CHECK_SAME_COLOR(texture.at({center.u + 0.25 * right, center.v}),
                     0.75 * image.at(1, 1) + 0.25 * image.at(2, 1));
    CHECK_SAME_COLOR(texture.at({center.u, center.v + 0.25 * down}),
                     0.75 * image.at(1, 1) + 0.25 * image.at(1, 2));

    // A corner where four pixels meet.
    CHECK_SAME_COLOR(texture.at({center.u + 0.5 * right, center.v + 0.5 * down}),
                     average(average(image.at(1, 1), image.at(2, 1)),
                             average(image.at(1, 2), image.at(2, 2))));
}

TEST_CASE("image texture: opposite edges blend into each other")
{
    const Image image = numbered_pixels(4, 3);
    const ImageTexture texture(image);
    for (const double edge : {0.0, 1.0}) {
        CHECK_SAME_COLOR(texture.at({edge, center_of(image, 0, 1).v}),
                         average(image.at(0, 1), image.at(3, 1)));
        CHECK_SAME_COLOR(texture.at({center_of(image, 1, 0).u, edge}),
                         average(image.at(1, 0), image.at(1, 2)));
    }

    // There is only one colour to blend.
    const ImageTexture dot(numbered_pixels(1, 1));
    CHECK_SAME_COLOR(dot.at({0.2, 0.9}), numbered_pixels(1, 1).at(0, 0));
}

TEST_CASE("image texture: the image repeats from the lower left corner")
{
    const Image image = numbered_pixels(4, 3);
    const ImageTexture whole(image, 2.0, 3.0);
    const ImageTexture fraction(image, 1.5, 0.5);
    for (int y = 0; y < 3; ++y) {
        for (int x = 0; x < 4; ++x) {
            const Uv center = center_of(image, x, y);
            for (const double across : {0.0, 1.0}) {
                for (const double up : {0.0, 1.0, 2.0}) {
                    CHECK_SAME_COLOR(whole.at({(across + center.u) / 2.0, (up + center.v) / 3.0}),
                                     image.at(x, y));
                }
            }
            CHECK_SAME_COLOR(fraction.at({center.u / 1.5, center.v / 0.5}), image.at(x, y));
        }
    }
}

TEST_CASE("image texture: the image must repeat a possible number of times")
{
    for (const double repeat : {0.0, -1.0, 10001.0, test::infinity,
                                std::numeric_limits<double>::quiet_NaN()}) {
        CHECK_THROWS_AS(ImageTexture(Image(2, 2), repeat, 1.0), std::invalid_argument);
        CHECK_THROWS_AS(ImageTexture(Image(2, 2), 1.0, repeat), std::invalid_argument);
    }

    const ImageTexture most(numbered_pixels(4, 3), ImageTexture::max_repeat,
                            ImageTexture::max_repeat);
    static_cast<void>(most.at({1.0, 1.0}));
}

TEST_CASE("texture: filters the colour of the material")
{
    Material material{.color = {0.5, 1.0, 0.2}};
    CHECK_COLOR(material.color_at({0.5, 0.5}), 0.5, 1.0, 0.2);

    material.texture = std::make_shared<Checkerboard>(Color{1, 0.5, 0.5}, Color{0, 0, 1}, 1, 1);
    CHECK_COLOR(material.color_at({0.5, 0.5}), 0.5, 0.5, 0.1);
}

TEST_CASE("texture: a square that fills the view shows its image")
{
    // Every pixel of the render is in front of one pixel of the image.
    const Image image = numbered_pixels(4, 4);
    Scene scene;
    scene.add(std::make_unique<Quad>(Transform::translate({0, 0, -1})),
              Material{.texture = std::make_shared<ImageTexture>(image)});
    for (const char* const integrator : {"ambient", "phong", "whitted"}) {
        const Image result =
            render(scene, *make_integrator(integrator), {.width = 4, .height = 4});
        for (int y = 0; y < 4; ++y) {
            for (int x = 0; x < 4; ++x) {
                CHECK_SAME_COLOR(result.at(x, y), image.at(x, y));
            }
        }
    }
}
