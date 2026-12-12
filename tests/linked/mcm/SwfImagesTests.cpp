#include <catch2/catch_test_macros.hpp>

#include "TestSwf.h"
#include "core/common/CommonUtils.h"
#include "mcm/SwfImages.h"

using namespace mods_config;
using test_swf::Path;
using test_swf::Pixel;
using test_swf::Place;
using test_swf::Point;
using test_swf::SwfBuilder;

namespace
{
    constexpr Pixel RED{ 255, 0, 0, 255 };
    constexpr Pixel GREEN{ 0, 255, 0, 255 };
    constexpr Pixel BLUE{ 0, 0, 255, 255 };
    constexpr Pixel HALF_WHITE{ 255, 255, 255, 128 };
    constexpr Pixel CLEAR{ 0, 0, 0, 0 };

    /**
     * A file that has to be read.
     */
    mcm::SwfFile readFile(const test_swf::Bytes& bytes)
    {
        auto swf = mcm::SwfFile::read(bytes);
        if (!swf) {
            FAIL(swf.error());
        }
        return std::move(*swf);
    }

    /**
     * An image of a file that has to be read.
     */
    model::Image imageOf(const SwfBuilder& builder, const std::string_view className, const bool compressed = true)
    {
        auto image = readFile(builder.build(compressed)).image(className);
        if (!image) {
            FAIL(image.error());
        }
        return std::move(*image);
    }

    /**
     * Why a class of a file has no image.
     */
    std::string errorOf(const SwfBuilder& builder, const std::string_view className)
    {
        const auto image = readFile(builder.build()).image(className);
        return image ? "an image" : image.error();
    }

    std::vector<std::uint8_t> rgbaOf(const std::vector<Pixel>& pixels)
    {
        std::vector<std::uint8_t> rgba;
        for (const auto& pixel : pixels) {
            rgba.insert(rgba.end(), { pixel.red, pixel.green, pixel.blue, pixel.alpha });
        }
        return rgba;
    }
}

TEST_CASE("SwfImages: a class that is a bitmap is its pixels, at its size")
{
    SwfBuilder swf;
    swf.bitmap(1, 3, 2, { RED, GREEN, BLUE, HALF_WHITE, CLEAR, RED });
    swf.symbol(1, "Logo");

    const auto image = imageOf(swf, "Logo");

    REQUIRE(image.pixels);
    CHECK(image.pixels->name == "Logo");
    CHECK(image.pixels->width == 3);
    CHECK(image.pixels->height == 2);
    // a color is stored multiplied by its alpha, and is read as the color itself
    CHECK(image.pixels->rgba == rgbaOf({ RED, GREEN, BLUE, HALF_WHITE, CLEAR, RED }));
    CHECK(image.width == 3.0f);
    CHECK(image.height == 2.0f);
}

TEST_CASE("SwfImages: a file that is not compressed is read as one that is")
{
    SwfBuilder swf;
    swf.bitmap(1, 2, 1, { RED, BLUE });
    swf.symbol(1, "Logo");

    CHECK(imageOf(swf, "Logo", false).pixels->rgba == rgbaOf({ RED, BLUE }));
}

TEST_CASE("SwfImages: a bitmap with a table of colors has the color of each pixel")
{
    SwfBuilder swf;
    // five pixels a row, so a row is filled to eight bytes
    swf.colorTableBitmap(1, 5, 2, { RED, GREEN, BLUE }, { 0, 1, 2, 1, 0, 2, 2, 0, 0, 1 });
    swf.symbol(1, "Logo");

    const auto image = imageOf(swf, "Logo");

    CHECK(image.pixels->width == 5);
    CHECK(image.pixels->height == 2);
    CHECK(image.pixels->rgba == rgbaOf({ RED, GREEN, BLUE, GREEN, RED, BLUE, BLUE, RED, RED, GREEN }));
}

TEST_CASE("SwfImages: a sprite that places a shape with a bitmap is the bitmap, at the size of the shape")
{
    SwfBuilder swf;
    swf.bitmap(1, 2, 2, { RED, GREEN, BLUE, RED });
    swf.bitmapShape(2, 1, 180, 183);
    swf.sprite(3, { 2 });
    swf.symbol(3, "Logo");

    const auto image = imageOf(swf, "Logo");

    CHECK(image.pixels->width == 2);
    CHECK(image.pixels->rgba == rgbaOf({ RED, GREEN, BLUE, RED }));
    CHECK(image.width == 180.0f);
    CHECK(image.height == 183.0f);
}

TEST_CASE("SwfImages: a sprite that scales its shape shows it at that size")
{
    SwfBuilder swf;
    swf.bitmap(1, 1, 1, { RED });
    swf.bitmapShape(2, 1, 100, 40);
    swf.sprite(3, { 2 }, 0.5f);
    swf.symbol(3, "Logo");

    const auto image = imageOf(swf, "Logo");

    CHECK(image.width == 50.0f);
    CHECK(image.height == 20.0f);
}

TEST_CASE("SwfImages: a class of code has its bitmap in a class that is named after it")
{
    SwfBuilder swf;
    swf.bitmap(1, 1, 1, { RED });
    swf.bitmap(2, 1, 1, { BLUE });
    swf.symbol(1, "M8r.View.Images.Fonts_bitmap");
    swf.symbol(2, "M8r.View.Intro_bitmap");
    // the class of the file itself shows nothing the file defines
    swf.symbol(0, "M8r.View.Intro");

    // the class of the first is not among the file's classes
    CHECK(imageOf(swf, "M8r.View.Images.Fonts").pixels->rgba == rgbaOf({ RED }));
    CHECK(imageOf(swf, "M8r.View.Intro").pixels->rgba == rgbaOf({ BLUE }));
    CHECK(errorOf(swf, "M8r.View.Images") == "No such class in the file");
}

TEST_CASE("SwfImages: the class of the file itself is its main class")
{
    SwfBuilder swf;
    swf.bitmap(1, 1, 1, { RED });
    swf.symbol(1, "Intro_bitmap");
    CHECK(readFile(swf.build()).mainClass().empty());

    swf.symbol(0, "Intro");
    CHECK(readFile(swf.build()).mainClass() == "Intro");
}

TEST_CASE("SwfImages: the class of the file itself with no member class beside it is code alone")
{
    SwfBuilder swf;
    swf.bitmap(1, 1, 1, { RED });
    swf.symbol(1, "Logo");
    swf.symbol(0, "M8r.MyMod.Controller.McmPlugin");
    const auto controls = readFile(swf.build());
    CHECK(controls.isCodeOnly("M8r.MyMod.Controller.McmPlugin"));
    // a class that is not the file's own, and one that is not in the file
    CHECK_FALSE(controls.isCodeOnly("Logo"));
    CHECK_FALSE(controls.isCodeOnly("M8r.Other"));
    CHECK_FALSE(controls.isCodeOnly(""));

    // an intro whose bitmap is its member
    SwfBuilder intro;
    intro.bitmap(1, 1, 1, { RED });
    intro.symbol(1, "M8r.View.Intro_bitmap");
    intro.symbol(0, "M8r.View.Intro");
    CHECK_FALSE(readFile(intro.build()).isCodeOnly("M8r.View.Intro"));
}

TEST_CASE("SwfImages: an image that is not a stored bitmap says what it is")
{
    SwfBuilder swf;
    swf.bitmap(1, 1, 1, { RED });
    swf.bitmapShape(2, 1, 10, 10);
    swf.colorShape(3, 10, 10);
    swf.sprite(4, { 3 });
    swf.sprite(5, { 2 }, 1.0f, 12);
    swf.sprite(6, { 2, 3 });
    swf.tag(test_swf::TAG_DEFINE_BITS_JPEG2, { 7, 0, 0xFF, 0xD8, 0xFF, 0xD9 });
    swf.symbol(4, "Vectors");
    swf.symbol(5, "Animated");
    swf.symbol(6, "Drawing");
    swf.symbol(7, "Photo");

    CHECK(errorOf(swf, "Vectors") == "The class shows nothing that is read");
    CHECK(errorOf(swf, "Animated") == "An animated image, which is not read");
    CHECK(errorOf(swf, "Drawing") == "A sprite of 2 parts, which is not read");
    CHECK(errorOf(swf, "Photo") == "A JPEG image, which is not read");
    CHECK(errorOf(swf, "NoSuchClass") == "No such class in the file");
}

TEST_CASE("SwfImages: a file that cannot be read says why")
{
    const auto errorOfFile = [](const test_swf::Bytes& bytes) {
        const auto swf = mcm::SwfFile::read(bytes);
        return swf ? "a file" : swf.error();
    };
    SwfBuilder swf;
    swf.bitmap(1, 1, 1, { RED });
    swf.symbol(1, "Logo");

    CHECK(errorOfFile({}) == "Not an SWF file");
    CHECK(errorOfFile({ 'P', 'K', 3, 4, 0, 0, 0, 0, 0, 0 }) == "Not an SWF file");

    auto lzma = swf.build();
    lzma[0] = 'Z';
    CHECK(errorOfFile(lzma) == "Compressed with LZMA, which is not read");

    auto cut = swf.build();
    cut.resize(cut.size() / 2);
    CHECK(errorOfFile(cut) == "The file cannot be decompressed");
}

TEST_CASE("SwfImages: a bitmap whose data is cut is not read, and the others of the file are")
{
    SwfBuilder swf;
    swf.bitmap(1, 1, 1, { RED });
    // a bitmap of 4 by 4 pixels with no data
    swf.tag(test_swf::TAG_DEFINE_BITS_LOSSLESS2, { 2, 0, 5, 4, 0, 4, 0 });
    // and one that is cut before its size
    swf.tag(test_swf::TAG_DEFINE_BITS_LOSSLESS2, { 3, 0, 5 });
    swf.symbol(1, "Good");
    swf.symbol(2, "NoData");
    swf.symbol(3, "Cut");

    CHECK(imageOf(swf, "Good").pixels->rgba == rgbaOf({ RED }));
    CHECK(errorOf(swf, "NoData") == "The bitmap cannot be decompressed");
    CHECK(errorOf(swf, "Cut") == "A bitmap of 0 by 0 pixels is not read");
}

namespace
{
    /**
     * A pixel of an image's pixels, by its column and row.
     */
    Pixel pixelAt(const model::Image& image, const std::uint32_t x, const std::uint32_t y)
    {
        const auto* rgba = image.pixels->rgba.data() + (static_cast<std::size_t>(y) * image.pixels->width + x) * 4;
        return Pixel{ rgba[0], rgba[1], rgba[2], rgba[3] };
    }

    bool same(const Pixel& left, const Pixel& right)
    {
        return left.red == right.red && left.green == right.green && left.blue == right.blue && left.alpha == right.alpha;
    }

    /**
     * A square of a size in pixels from the origin, filled with the shape's first fill on the right of its edges.
     */
    Path square(const float size)
    {
        return Path{ .fill1 = 1, .points = { { 0, 0 }, { size, 0 }, { size, size }, { 0, size } } };
    }
}

TEST_CASE("SwfImages: a sprite of shapes of colors is drawn, each where it is placed, at twice its size")
{
    SwfBuilder swf;
    swf.vectorShape(1, { test_swf::solidFill(RED) }, { square(4) });
    swf.vectorShape(2, { test_swf::solidFill(BLUE) }, { square(4) });
    swf.spriteOf(3, { Place{ .character = 1 }, Place{ .character = 2, .x = 6 } });
    swf.symbol(3, "Drawing");

    const auto image = imageOf(swf, "Drawing");

    CHECK(common::fEqual(image.width, 10.0f));
    CHECK(common::fEqual(image.height, 4.0f));
    CHECK(image.pixels->width == 20);
    CHECK(image.pixels->height == 8);
    CHECK(same(pixelAt(image, 1, 1), RED));
    CHECK(same(pixelAt(image, 7, 7), RED));
    CHECK(pixelAt(image, 9, 3).alpha == 0);
    CHECK(same(pixelAt(image, 12, 4), BLUE));
    CHECK(same(pixelAt(image, 19, 7), BLUE));
}

TEST_CASE("SwfImages: a shape of colors that is a class of its own is drawn")
{
    SwfBuilder swf;
    swf.vectorShape(1, { test_swf::solidFill(GREEN) }, { square(3) });
    swf.symbol(1, "Square");

    const auto image = imageOf(swf, "Square");

    CHECK(common::fEqual(image.width, 3.0f));
    CHECK(same(pixelAt(image, 2, 2), GREEN));
}

TEST_CASE("SwfImages: a part that is placed deeper is drawn over the ones before it")
{
    SwfBuilder swf;
    swf.vectorShape(1, { test_swf::solidFill(RED) }, { square(4) });
    swf.vectorShape(2, { test_swf::solidFill(GREEN) }, { square(2) });
    swf.spriteOf(3, { Place{ .character = 1 }, Place{ .character = 2, .x = 1, .y = 1 } });
    swf.symbol(3, "Drawing");

    const auto image = imageOf(swf, "Drawing");

    CHECK(same(pixelAt(image, 0, 0), RED));
    CHECK(same(pixelAt(image, 4, 4), GREEN));
}

TEST_CASE("SwfImages: a sprite's scale and color transform change what it places")
{
    SwfBuilder swf;
    swf.vectorShape(1, { test_swf::solidFill(RED) }, { square(4) });
    swf.spriteOf(2, { Place{ .character = 1, .scale = 0.5f, .multiply = std::array{ 0.5f, 1.0f, 1.0f, 0.5f } } });
    swf.symbol(2, "Faded");

    const auto image = imageOf(swf, "Faded");

    CHECK(common::fEqual(image.width, 2.0f));
    CHECK(image.pixels->width == 4);
    CHECK(same(pixelAt(image, 1, 1), Pixel{ 128, 0, 0, 128 }));
}

TEST_CASE("SwfImages: a path whose fill is on its other side is a hole in the area around it")
{
    SwfBuilder swf;
    // the inner square runs the same way as the outer one, with the fill on its outside
    swf.vectorShape(1, { test_swf::solidFill(RED) }, { square(6), Path{ .fill0 = 1, .points = { { 2, 2 }, { 4, 2 }, { 4, 4 }, { 2, 4 } } } });
    swf.symbol(1, "Frame");

    const auto image = imageOf(swf, "Frame");

    CHECK(same(pixelAt(image, 1, 1), RED));
    CHECK(pixelAt(image, 6, 6).alpha == 0);
    CHECK(same(pixelAt(image, 10, 10), RED));
}

TEST_CASE("SwfImages: two paths of one fill that overlap leave their overlap empty, as Flash fills them")
{
    SwfBuilder swf;
    swf.vectorShape(1, { test_swf::solidFill(RED) }, { square(4), Path{ .fill1 = 1, .points = { { 2, 2 }, { 6, 2 }, { 6, 6 }, { 2, 6 } } } });
    swf.symbol(1, "Overlap");

    const auto image = imageOf(swf, "Overlap");

    CHECK(same(pixelAt(image, 1, 1), RED));
    CHECK(pixelAt(image, 6, 6).alpha == 0);
    CHECK(same(pixelAt(image, 10, 10), RED));
}

TEST_CASE("SwfImages: the bitmap of a class's member is found before the class's own shapes")
{
    SwfBuilder swf;
    swf.vectorShape(1, { test_swf::solidFill(GREEN) }, { square(4) });
    swf.spriteOf(2, { Place{ .character = 1 } });
    swf.bitmap(3, 1, 1, { RED });
    swf.symbol(2, "Logo");
    swf.symbol(3, "Logo_bitmap");

    CHECK(imageOf(swf, "Logo").pixels->rgba == rgbaOf({ RED }));
}

TEST_CASE("SwfImages: a sprite that places itself, or more parts than are read, is not walked for ever")
{
    SwfBuilder swf;
    swf.vectorShape(1, { test_swf::solidFill(RED) }, { square(1) });
    const std::vector twenty(20, Place{ .character = 2 });
    swf.spriteOf(2, twenty);
    // four sprites, each placing the one before twenty times: 160,000 squares
    swf.spriteOf(3, std::vector(20, Place{ .character = 1 }));
    swf.spriteOf(4, std::vector(20, Place{ .character = 3 }));
    swf.spriteOf(5, std::vector(20, Place{ .character = 4 }));
    swf.spriteOf(6, std::vector(20, Place{ .character = 5 }));
    swf.symbol(2, "Itself");
    swf.symbol(6, "Many");

    CHECK(errorOf(swf, "Itself") == "The image has a part that is not read");
    CHECK(errorOf(swf, "Many") == "An image of more parts than are read");
}

TEST_CASE("SwfImages: a curved edge bends toward its control point")
{
    SwfBuilder swf;
    // a quarter of a round square: the curve passes (6, 6), the middle of its corner
    swf.vectorShape(1, { test_swf::solidFill(BLUE) }, { Path{ .fill1 = 1, .points = { { 0, 0 }, { 8, 0 }, Point{ .x = 0, .y = 8, .control = std::pair(8.0f, 8.0f) } } } });
    swf.symbol(1, "Curve");

    const auto image = imageOf(swf, "Curve");

    CHECK(common::fEqual(image.width, 8.0f));
    CHECK(common::fEqual(image.height, 8.0f));
    CHECK(same(pixelAt(image, 10, 10), BLUE));
    CHECK(pixelAt(image, 14, 14).alpha == 0);
    CHECK(pixelAt(image, 15, 15).alpha == 0);
}

TEST_CASE("SwfImages: a pixel that an edge of a drawing crosses is covered in part")
{
    SwfBuilder swf;
    // 1.25 pixels wide is 2.5 pixels of the drawing
    swf.vectorShape(1, { test_swf::solidFill(RED) }, { Path{ .fill1 = 1, .points = { { 0, 0 }, { 1.25f, 0 }, { 1.25f, 2 }, { 0, 2 } } } });
    swf.symbol(1, "Thin");

    const auto image = imageOf(swf, "Thin");

    CHECK(image.pixels->width == 3);
    CHECK(pixelAt(image, 1, 1).alpha == 255);
    const auto edge = pixelAt(image, 2, 1);
    CHECK(edge.red == 255);
    CHECK(edge.alpha >= 127);
    CHECK(edge.alpha <= 128);
}

TEST_CASE("SwfImages: a drawing is drawn without its text, whose font is not read")
{
    SwfBuilder swf;
    swf.vectorShape(1, { test_swf::solidFill(RED) }, { square(4) });
    // a text field, which is read by its number alone
    swf.tag(37, { 2, 0 });
    swf.spriteOf(3, { Place{ .character = 1 }, Place{ .character = 2, .x = 10, .y = 10 } });
    swf.spriteOf(4, { Place{ .character = 2 } });
    swf.symbol(3, "Titled");
    swf.symbol(4, "TextAlone");

    const auto image = imageOf(swf, "Titled");

    CHECK(common::fEqual(image.width, 4.0f));
    CHECK(common::fEqual(image.height, 4.0f));
    CHECK(same(pixelAt(image, 7, 7), RED));
    CHECK(errorOf(swf, "TextAlone") == "The class shows nothing that is read");
}

TEST_CASE("SwfImages: a drawing with a gradient, lines or a mask says what it has")
{
    SwfBuilder swf;
    swf.vectorShape(1, { test_swf::gradientFill(RED, BLUE) }, { square(4) });
    swf.vectorShape(2, { test_swf::solidFill(RED) }, { Path{ .fill1 = 1, .points = square(4).points, .line = 1 } }, { GREEN });
    swf.vectorShape(3, { test_swf::solidFill(RED) }, { square(4) });
    swf.spriteOf(6, { Place{ .character = 3, .mask = true }, Place{ .character = 3 } });
    swf.spriteOf(7, { Place{ .character = 3 }, Place{ .character = 99 } });
    swf.symbol(1, "Gradient");
    swf.symbol(2, "Lines");
    swf.symbol(6, "Masked");
    swf.symbol(7, "Missing");

    CHECK(errorOf(swf, "Gradient") == "An image with a gradient, which is not read");
    CHECK(errorOf(swf, "Lines") == "An image with lines, which is not read");
    CHECK(errorOf(swf, "Masked") == "An image with a mask, which is not read");
    CHECK(errorOf(swf, "Missing") == "The image has a part that is not read");
}
