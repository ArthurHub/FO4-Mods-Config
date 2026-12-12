#pragma once

#include <array>
#include <cstdint>
#include <expected>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "model/ConfigDefinition.h"

namespace mods_config::mcm
{
    /**
     * A mod's `lib.swf`, which holds the images of its MCM menu. An image row names a class of the file, and
     * MCM's own menu makes an object of that class with Flash. This reads the bitmap the class shows out of the
     * file's tags, and runs no Flash:
     *
     *     if (const auto swf = SwfFile::read(bytes)) {
     *         const auto image = swf->image("Logo");
     *     }
     *
     * A class that shows a bitmap is found as the two kinds of the MCM mods have it: a sprite that places one
     * shape filled with a bitmap, and a class of code with the bitmap in a class of its own, named
     * `<class>_<member>`. A bitmap is one that is stored without loss.
     * A class that shows no bitmap is drawn from its shapes, each filled with one color, and without its text,
     * whose fonts are not read. An image that is a JPEG, that is animated, or that has a gradient, lines or a mask
     * is not read, and the error says which.
     */
    class SwfFile
    {
    public:
        static std::expected<SwfFile, std::string> read(std::span<const std::uint8_t> file);

        std::expected<model::Image, std::string> image(std::string_view className) const;
        std::string mainClass() const;
        bool isCodeOnly(std::string_view className) const;

        /**
         * How a placed thing is moved, turned and scaled: x' = a x + c y + tx and y' = b x + d y + ty, with the
         * move in twips.
         */
        struct Matrix
        {
            float a = 1.0f;
            float b = 0.0f;
            float c = 0.0f;
            float d = 1.0f;
            float tx = 0.0f;
            float ty = 0.0f;
        };

        /**
         * How a placed thing's colors are changed: each of red, green, blue and alpha is multiplied, and then
         * added to, in values of 0 to 255.
         */
        struct ColorTransform
        {
            std::array<float, 4> multiply{ 1.0f, 1.0f, 1.0f, 1.0f };
            std::array<float, 4> add{};
        };

    private:
        /**
         * A tag of the file: its code, and where its body is in the data.
         */
        struct Tag
        {
            int code = 0;
            std::size_t offset = 0;
            std::size_t length = 0;
        };

        /**
         * The pixels of a bitmap, and the size Flash shows it at, in the file's pixels.
         */
        struct Picture
        {
            std::shared_ptr<model::ImagePixels> pixels;
            float width = 0.0f;
            float height = 0.0f;
        };

        /**
         * What a sprite places at one depth of its frame.
         */
        struct Placement
        {
            std::uint16_t character = 0;
            Matrix matrix;
            ColorTransform color;
        };

        /**
         * An edge of a filled area, in twips, from top to bottom.
         */
        struct Edge
        {
            float x0 = 0.0f;
            float y0 = 0.0f;
            float x1 = 0.0f;
            float y1 = 0.0f;
        };

        /**
         * The area of a shape that one fill of one color fills, by its edges, with the color not multiplied by
         * its alpha.
         */
        struct Layer
        {
            std::array<float, 4> color{};
            std::vector<Edge> edges;
        };

        void readTags();
        std::span<const std::uint8_t> bodyOf(const Tag& tag) const;
        std::expected<std::vector<Placement>, std::string> placementsOf(const Tag& tag) const;
        bool showsBitmap(std::uint16_t character, int depth, int& parts) const;
        std::expected<Picture, std::string> pictureOf(std::uint16_t character, int depth) const;
        std::expected<Picture, std::string> bitmapPicture(const Tag& tag) const;
        std::expected<Picture, std::string> shapePicture(const Tag& tag, int depth) const;
        std::expected<Picture, std::string> spritePicture(const Tag& tag, int depth) const;
        std::expected<Picture, std::string> drawnPicture(std::uint16_t character) const;
        std::expected<void, std::string> addLayers(std::uint16_t character, const Matrix& matrix, const ColorTransform& color, int depth, int& parts,
            std::vector<Layer>& layers) const;
        std::expected<void, std::string> addShapeLayers(const Tag& tag, const Matrix& matrix, const ColorTransform& color, std::vector<Layer>& layers) const;
        static void fillLayer(const Layer& layer, float left, float top, float pixelSize, std::size_t width, std::vector<float>& canvas);

        // the file without its first 8 bytes, and not compressed
        std::vector<std::uint8_t> _data;

        // what the file defines, by the number each has in it
        std::unordered_map<std::uint16_t, Tag> _characters;

        // the classes of the file, each with the number of what it shows
        std::vector<std::pair<std::string, std::uint16_t>> _symbols;
    };
}
