#include "SwfImages.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <ranges>

#include <zlib.h>

#include "core/common/CommonUtils.h"

using namespace mods_config;

namespace
{
    using Matrix = mcm::SwfFile::Matrix;
    using ColorTransform = mcm::SwfFile::ColorTransform;

    // the tags of an SWF file that are read, by their codes
    constexpr int TAG_END = 0;
    constexpr int TAG_DEFINE_SHAPE = 2;
    constexpr int TAG_PLACE_OBJECT = 4;
    constexpr int TAG_DEFINE_BITS = 6;
    constexpr int TAG_DEFINE_TEXT = 11;
    constexpr int TAG_DEFINE_BITS_LOSSLESS = 20;
    constexpr int TAG_DEFINE_BITS_JPEG2 = 21;
    constexpr int TAG_DEFINE_SHAPE2 = 22;
    constexpr int TAG_PLACE_OBJECT2 = 26;
    constexpr int TAG_DEFINE_SHAPE3 = 32;
    constexpr int TAG_DEFINE_TEXT2 = 33;
    constexpr int TAG_DEFINE_BITS_JPEG3 = 35;
    constexpr int TAG_DEFINE_BITS_LOSSLESS2 = 36;
    constexpr int TAG_DEFINE_EDIT_TEXT = 37;
    constexpr int TAG_DEFINE_SPRITE = 39;
    constexpr int TAG_PLACE_OBJECT3 = 70;
    constexpr int TAG_SYMBOL_CLASS = 76;
    constexpr int TAG_DEFINE_SHAPE4 = 83;
    constexpr int TAG_DEFINE_BITS_JPEG4 = 90;

    // the formats of a bitmap that is stored without loss: a byte a pixel into a table of colors, and four bytes a pixel
    constexpr int FORMAT_COLOR_TABLE = 3;
    constexpr int FORMAT_FOUR_BYTES = 5;

    // a fill of a shape: one color, the three kinds of a gradient, and the four kinds of a bitmap
    constexpr int FILL_SOLID = 0x00;
    constexpr int FILL_LINEAR_GRADIENT = 0x10;
    constexpr int FILL_RADIAL_GRADIENT = 0x12;
    constexpr int FILL_FOCAL_GRADIENT = 0x13;
    constexpr int FILL_BITMAP_FIRST = 0x40;
    constexpr int FILL_BITMAP_LAST = 0x43;

    // the bitmap a Flash editor names in a fill that fills nothing
    constexpr std::uint16_t NO_BITMAP = 0xFFFF;

    // a place or a size in a file is in these parts of a pixel
    constexpr float TWIPS_IN_PIXEL = 20.0f;

    // The most a file and a bitmap are read at, so a file that is wrong asks for no memory it has no use for
    constexpr std::size_t MAX_FILE_SIZE = 256u * 1024 * 1024;
    constexpr std::size_t MAX_BITMAP_PIXELS = 8192u * 8192;

    // a class that shows another, which shows another: more than this deep is a file that is wrong
    constexpr int MAX_DEPTH = 8;

    // the most parts a class is walked through, each time a part is placed: a file that is wrong places a sprite in
    // itself, or one that places many in many, and is not walked for ever
    constexpr int MAX_PARTS = 10000;

    // the number the class of the file itself has, which Flash makes as the file is loaded
    constexpr std::uint16_t MAIN_CHARACTER = 0;

    // a drawing is made into pixels at twice its size, so the panel shows it sharp when it shows it larger than
    // MCM's menu does, and no larger than this on a side
    constexpr float DRAWING_SCALE = 2.0f;
    constexpr float MAX_DRAWING_SIDE = 2048.0f;

    // the lines across a row of pixels a drawing is sampled at, which smooths its edges up and down
    constexpr int SAMPLES_IN_ROW = 4;

    // how far a curve is drawn from where it is, in twips, at most, with the most lines it is drawn as
    constexpr float CURVE_TOLERANCE = 2.0f;
    constexpr int MAX_CURVE_LINES = 64;

    /**
     * Reads the values of a tag in the order they are stored: whole bytes with the low one first, and bits
     * from the high one of a byte. A read past the end gives 0 and marks the reader as failed.
     */
    class Reader
    {
    public:
        explicit Reader(const std::span<const std::uint8_t> data)
            : _data(data)
        {}

        bool failed() const
        {
            return _failed;
        }

        void fail()
        {
            _failed = true;
        }

        std::uint8_t u8()
        {
            align();
            if (_pos >= _data.size()) {
                _failed = true;
                return 0;
            }
            return _data[_pos++];
        }

        std::uint16_t u16()
        {
            const std::uint16_t low = u8();
            return static_cast<std::uint16_t>(low | u8() << 8);
        }

        std::uint32_t bits(const int count)
        {
            std::uint32_t value = 0;
            for (int i = 0; i < count; ++i) {
                if (_pos >= _data.size()) {
                    _failed = true;
                    return 0;
                }
                value = value << 1 | ((_data[_pos] >> (7 - _bit)) & 1u);
                if (++_bit == 8) {
                    _bit = 0;
                    ++_pos;
                }
            }
            return value;
        }

        std::int32_t signedBits(const int count)
        {
            const auto value = bits(count);
            const bool negative = count > 0 && count < 32 && (value >> (count - 1)) != 0;
            return static_cast<std::int32_t>(negative ? value | ~0u << count : value);
        }

        /**
         * To the start of the next byte, after values that are read as bits.
         */
        void align()
        {
            if (_bit != 0) {
                _bit = 0;
                ++_pos;
            }
        }

        /**
         * A text that ends in a zero byte.
         */
        std::string text()
        {
            std::string text;
            for (auto letter = u8(); letter != 0 && !_failed; letter = u8()) {
                text.push_back(static_cast<char>(letter));
            }
            return text;
        }

        /**
         * What is left of the data, from the next byte.
         */
        std::span<const std::uint8_t> rest()
        {
            align();
            return _data.subspan((std::min)(_pos, _data.size()));
        }

    private:
        std::span<const std::uint8_t> _data;
        std::size_t _pos = 0;
        int _bit = 0;
        bool _failed = false;
    };

    /**
     * A rectangle of a file, in twips.
     */
    struct Rect
    {
        std::int32_t left = 0;
        std::int32_t right = 0;
        std::int32_t top = 0;
        std::int32_t bottom = 0;
    };

    Rect readRect(Reader& reader)
    {
        const int count = static_cast<int>(reader.bits(5));
        Rect rect;
        rect.left = reader.signedBits(count);
        rect.right = reader.signedBits(count);
        rect.top = reader.signedBits(count);
        rect.bottom = reader.signedBits(count);
        reader.align();
        return rect;
    }

    /**
     * A matrix of a file: its scale and its turn are fixed numbers of 16 bits after the point, and its move is
     * in twips. A matrix that has no scale or no turn has the one that changes nothing.
     */
    Matrix readMatrix(Reader& reader)
    {
        constexpr float FIXED_ONE = 65536.0f;
        Matrix matrix;
        if (reader.bits(1) != 0) {
            const int count = static_cast<int>(reader.bits(5));
            matrix.a = static_cast<float>(reader.signedBits(count)) / FIXED_ONE;
            matrix.d = static_cast<float>(reader.signedBits(count)) / FIXED_ONE;
        }
        if (reader.bits(1) != 0) {
            const int count = static_cast<int>(reader.bits(5));
            matrix.b = static_cast<float>(reader.signedBits(count)) / FIXED_ONE;
            matrix.c = static_cast<float>(reader.signedBits(count)) / FIXED_ONE;
        }
        const int count = static_cast<int>(reader.bits(5));
        matrix.tx = static_cast<float>(reader.signedBits(count));
        matrix.ty = static_cast<float>(reader.signedBits(count));
        reader.align();
        return matrix;
    }

    /**
     * A change of colors that a place of a sprite has, with an alpha: its multipliers are fixed numbers of 8
     * bits after the point.
     */
    ColorTransform readColorTransform(Reader& reader)
    {
        constexpr float FIXED_ONE = 256.0f;
        ColorTransform color;
        reader.align();
        const bool hasAdd = reader.bits(1) != 0;
        const bool hasMultiply = reader.bits(1) != 0;
        const int count = static_cast<int>(reader.bits(4));
        if (hasMultiply) {
            for (auto& multiply : color.multiply) {
                multiply = static_cast<float>(reader.signedBits(count)) / FIXED_ONE;
            }
        }
        if (hasAdd) {
            for (auto& add : color.add) {
                add = static_cast<float>(reader.signedBits(count));
            }
        }
        reader.align();
        return color;
    }

    /**
     * A matrix that does what the inner one does, and then the outer one.
     */
    Matrix combined(const Matrix& outer, const Matrix& inner)
    {
        return Matrix{
            .a = outer.a * inner.a + outer.c * inner.b,
            .b = outer.b * inner.a + outer.d * inner.b,
            .c = outer.a * inner.c + outer.c * inner.d,
            .d = outer.b * inner.c + outer.d * inner.d,
            .tx = outer.a * inner.tx + outer.c * inner.ty + outer.tx,
            .ty = outer.b * inner.tx + outer.d * inner.ty + outer.ty,
        };
    }

    /**
     * A change of colors that does what the inner one does, and then the outer one.
     */
    ColorTransform combined(const ColorTransform& outer, const ColorTransform& inner)
    {
        ColorTransform color;
        for (std::size_t i = 0; i < color.multiply.size(); ++i) {
            color.multiply[i] = inner.multiply[i] * outer.multiply[i];
            color.add[i] = inner.add[i] * outer.multiply[i] + outer.add[i];
        }
        return color;
    }

    /**
     * A color of a file: red, green and blue, and an alpha where the tag has one.
     */
    std::array<std::uint8_t, 4> readColor(Reader& reader, const bool hasAlpha)
    {
        std::array<std::uint8_t, 4> color{ reader.u8(), reader.u8(), reader.u8(), 255 };
        if (hasAlpha) {
            color[3] = reader.u8();
        }
        return color;
    }

    bool hasAlphaColors(const int shapeCode)
    {
        return shapeCode == TAG_DEFINE_SHAPE3 || shapeCode == TAG_DEFINE_SHAPE4;
    }

    /**
     * A fill of a shape: one color, a gradient or a bitmap, with the color of the first and the bitmap of the last.
     */
    struct FillStyle
    {
        int type = FILL_SOLID;
        std::array<std::uint8_t, 4> color{};
        std::uint16_t bitmap = NO_BITMAP;
    };

    FillStyle readFillStyle(Reader& reader, const int shapeCode)
    {
        FillStyle fill{ .type = reader.u8() };
        if (fill.type == FILL_SOLID) {
            fill.color = readColor(reader, hasAlphaColors(shapeCode));
        } else if (fill.type == FILL_LINEAR_GRADIENT || fill.type == FILL_RADIAL_GRADIENT || fill.type == FILL_FOCAL_GRADIENT) {
            readMatrix(reader);
            const int colors = reader.u8() & 0x0F;
            for (int i = 0; i < colors && !reader.failed(); ++i) {
                reader.u8();
                readColor(reader, hasAlphaColors(shapeCode));
            }
            if (fill.type == FILL_FOCAL_GRADIENT) {
                reader.u16();
            }
        } else if (fill.type >= FILL_BITMAP_FIRST && fill.type <= FILL_BITMAP_LAST) {
            fill.bitmap = reader.u16();
            readMatrix(reader);
        } else {
            reader.fail();
        }
        return fill;
    }

    /**
     * The fills of a shape, which its edges name from 1. A count of 255 is followed by the real count, but in
     * the first kind of shape.
     */
    std::vector<FillStyle> readFillStyles(Reader& reader, const int shapeCode)
    {
        int count = reader.u8();
        if (count == 0xFF && shapeCode != TAG_DEFINE_SHAPE) {
            count = reader.u16();
        }
        std::vector<FillStyle> fills;
        for (int i = 0; i < count && !reader.failed(); ++i) {
            fills.push_back(readFillStyle(reader, shapeCode));
        }
        return fills;
    }

    /**
     * Passes over the lines of a shape, which are drawn along its edges, and gives how many there are. The
     * fourth kind of shape stores more of a line: its ends and joins, and a fill in the place of a color.
     */
    int readLineStyles(Reader& reader, const int shapeCode)
    {
        constexpr int JOIN_MITER = 2;
        int count = reader.u8();
        if (count == 0xFF) {
            count = reader.u16();
        }
        for (int i = 0; i < count && !reader.failed(); ++i) {
            reader.u16();
            if (shapeCode != TAG_DEFINE_SHAPE4) {
                readColor(reader, hasAlphaColors(shapeCode));
                continue;
            }
            const int flags = reader.u8();
            reader.u8();
            if ((flags >> 4 & 3) == JOIN_MITER) {
                reader.u16();
            }
            if ((flags & 0x08) != 0) {
                readFillStyle(reader, shapeCode);
            } else {
                readColor(reader, true);
            }
        }
        return count;
    }

    /**
     * Calls the visitor with the code of every tag of the data, and with where its body starts and how long
     * it is. It ends at the end tag, and at a tag that is longer than the data that is left.
     */
    template <typename Visitor>
    void forEachTag(const std::span<const std::uint8_t> data, std::size_t pos, Visitor&& visit)
    {
        while (pos + 2 <= data.size()) {
            const unsigned header = data[pos] | data[pos + 1] << 8;
            pos += 2;
            const int code = static_cast<int>(header >> 6);
            std::size_t length = header & 0x3F;
            if (length == 0x3F) {
                if (pos + 4 > data.size()) {
                    return;
                }
                length = data[pos] | data[pos + 1] << 8 | data[pos + 2] << 16 | static_cast<std::size_t>(data[pos + 3]) << 24;
                pos += 4;
            }
            if (code == TAG_END || length > data.size() - pos) {
                return;
            }
            visit(code, pos, length);
            pos += length;
        }
    }

    /**
     * Data that zlib compressed, as the given number of bytes it holds. None for data that is not zlib's, and
     * for data that holds less.
     */
    std::optional<std::vector<std::uint8_t>> inflateTo(const std::span<const std::uint8_t> compressed, const std::size_t size)
    {
        std::vector<std::uint8_t> data(size);
        if (size == 0 || compressed.empty()) {
            return size == 0 ? std::optional(std::move(data)) : std::nullopt;
        }
        z_stream stream{};
        if (inflateInit(&stream) != Z_OK) {
            return std::nullopt;
        }
        stream.next_in = const_cast<Bytef*>(compressed.data());
        stream.avail_in = static_cast<uInt>(compressed.size());
        stream.next_out = data.data();
        stream.avail_out = static_cast<uInt>(size);
        const int result = inflate(&stream, Z_FINISH);
        const bool filled = stream.avail_out == 0;
        inflateEnd(&stream);
        // data that holds more than was asked for ends with a full buffer and no end of the stream
        if (!filled || (result != Z_STREAM_END && result != Z_OK && result != Z_BUF_ERROR)) {
            return std::nullopt;
        }
        return data;
    }

    /**
     * Adds a pixel of a bitmap to the pixels of an image. A file stores a color already multiplied by its
     * alpha, and an image has the color itself.
     */
    void addPixel(std::vector<std::uint8_t>& rgba, const std::uint8_t alpha, const std::uint8_t red, const std::uint8_t green, const std::uint8_t blue)
    {
        const auto color = [alpha](const std::uint8_t value) {
            return alpha == 0 || alpha == 255 ? value : static_cast<std::uint8_t>((std::min)(value * 255 / alpha, 255));
        };
        rgba.push_back(color(red));
        rgba.push_back(color(green));
        rgba.push_back(color(blue));
        rgba.push_back(alpha);
    }

    /**
     * Adds a span of a line across a row of pixels to how much of each pixel is covered, with the pixels at
     * its ends covered in part. The span is in pixels from the left of the row, and is cut to the row.
     */
    void addSpan(std::vector<float>& coverage, float from, float to, const float weight)
    {
        const auto width = static_cast<float>(coverage.size());
        from = std::clamp(from, 0.0f, width);
        to = std::clamp(to, 0.0f, width);
        if (to <= from) {
            return;
        }
        const auto first = static_cast<std::size_t>(from);
        const auto last = static_cast<std::size_t>(to);
        if (first == last) {
            coverage[first] += (to - from) * weight;
            return;
        }
        coverage[first] += (static_cast<float>(first + 1) - from) * weight;
        for (auto x = first + 1; x < last; ++x) {
            coverage[x] += weight;
        }
        if (last < coverage.size()) {
            coverage[last] += (to - static_cast<float>(last)) * weight;
        }
    }

    bool isBitmap(const int code)
    {
        return code == TAG_DEFINE_BITS_LOSSLESS || code == TAG_DEFINE_BITS_LOSSLESS2;
    }

    bool isJpeg(const int code)
    {
        return code == TAG_DEFINE_BITS || code == TAG_DEFINE_BITS_JPEG2 || code == TAG_DEFINE_BITS_JPEG3 || code == TAG_DEFINE_BITS_JPEG4;
    }

    bool isShape(const int code)
    {
        return code == TAG_DEFINE_SHAPE || code == TAG_DEFINE_SHAPE2 || code == TAG_DEFINE_SHAPE3 || code == TAG_DEFINE_SHAPE4;
    }

    bool isText(const int code)
    {
        return code == TAG_DEFINE_TEXT || code == TAG_DEFINE_TEXT2 || code == TAG_DEFINE_EDIT_TEXT;
    }
}

namespace mods_config::mcm
{
    /**
     * Reads the bytes of an SWF file: it finds what the file defines and the classes it has, and reads no
     * image yet. A file that zlib compressed is read, and one that is not compressed.
     * The error says why a file cannot be read.
     */
    std::expected<SwfFile, std::string> SwfFile::read(const std::span<const std::uint8_t> file)
    {
        constexpr std::size_t HEADER_SIZE = 8;
        if (file.size() < HEADER_SIZE || file[1] != 'W' || file[2] != 'S' || (file[0] != 'F' && file[0] != 'C' && file[0] != 'Z')) {
            return std::unexpected("Not an SWF file"s);
        }
        if (file[0] == 'Z') {
            return std::unexpected("Compressed with LZMA, which is not read"s);
        }
        const std::size_t length = file[4] | file[5] << 8 | file[6] << 16 | static_cast<std::size_t>(file[7]) << 24;
        if (length < HEADER_SIZE || length > MAX_FILE_SIZE) {
            return std::unexpected(std::format("A file of {} bytes is not read", length));
        }

        SwfFile swf;
        if (file[0] == 'C') {
            auto data = inflateTo(file.subspan(HEADER_SIZE), length - HEADER_SIZE);
            if (!data) {
                return std::unexpected("The file cannot be decompressed"s);
            }
            swf._data = std::move(*data);
        } else {
            swf._data.assign(file.begin() + HEADER_SIZE, file.end());
        }
        swf.readTags();
        return swf;
    }

    /**
     * The image a class of the file shows, at the size Flash shows it: its bitmap, or one that its shapes are
     * drawn into where it shows no bitmap.
     * A class that shows nothing by itself is a class of code. Its bitmap is then in a class of its own, which
     * the compiler names after it: `<class>_<member>`. A bitmap of the class or of a member is found first, so a
     * member that is drawn as vectors, as a frame, is not taken for the bitmap beside it.
     * The error says why the class itself has no image that is read.
     */
    std::expected<model::Image, std::string> SwfFile::image(const std::string_view className) const
    {
        // the class itself, and then its members
        std::vector<std::uint16_t> characters;
        const auto exact = std::ranges::find(_symbols, className, &std::pair<std::string, std::uint16_t>::first);
        if (exact != _symbols.end()) {
            characters.push_back(exact->second);
        }
        const auto prefix = std::string(className) + "_";
        for (const auto& [name, character] : _symbols) {
            if (name.starts_with(prefix)) {
                characters.push_back(character);
            }
        }

        std::string error = exact == _symbols.end() ? "No such class in the file"s : std::string();
        for (const bool bitmaps : { true, false }) {
            for (std::size_t i = 0; i < characters.size(); ++i) {
                int parts = MAX_PARTS;
                if (showsBitmap(characters[i], 0, parts) != bitmaps) {
                    continue;
                }
                auto picture = bitmaps ? pictureOf(characters[i], 0) : drawnPicture(characters[i]);
                if (picture) {
                    picture->pixels->name = className;
                    return model::Image{ .pixels = std::move(picture->pixels), .width = picture->width, .height = picture->height };
                }
                if (i == 0 && error.empty()) {
                    error = picture.error();
                }
            }
        }
        return std::unexpected(error);
    }

    /**
     * The name of the class of the file itself, which Flash makes when another file loads it, as a mod's code
     * loads its logo. Empty for a file that has none.
     */
    std::string SwfFile::mainClass() const
    {
        const auto found = std::ranges::find(_symbols, MAIN_CHARACTER, &std::pair<std::string, std::uint16_t>::second);
        return found != _symbols.end() ? found->first : std::string();
    }

    /**
     * Whether a class is the class of the file itself with no `<class>_<member>` class beside it: code alone,
     * which draws what it shows as it runs, as the controls of MCM Settings Manager and FallUI HUD. An intro
     * that is the class of its file has its bitmap in such a member.
     */
    bool SwfFile::isCodeOnly(const std::string_view className) const
    {
        if (className.empty() || mainClass() != className) {
            return false;
        }
        const auto prefix = std::string(className) + "_";
        return std::ranges::none_of(_symbols, [&prefix](const auto& symbol) {
            return symbol.first.starts_with(prefix);
        });
    }

    /**
     * Finds what the file defines, each by its number, and its classes. The tags start after the size of the
     * stage, the frame rate and the number of frames.
     */
    void SwfFile::readTags()
    {
        Reader header(_data);
        readRect(header);
        header.u16();
        header.u16();
        if (header.failed()) {
            return;
        }
        const std::span<const std::uint8_t> data(_data);
        forEachTag(data, _data.size() - header.rest().size(), [this, data](const int code, const std::size_t offset, const std::size_t length) {
            Reader reader(data.subspan(offset, length));
            if (code == TAG_SYMBOL_CLASS) {
                const int count = reader.u16();
                for (int i = 0; i < count && !reader.failed(); ++i) {
                    const auto character = reader.u16();
                    _symbols.emplace_back(reader.text(), character);
                }
            } else if (isBitmap(code) || isJpeg(code) || isShape(code) || isText(code) || code == TAG_DEFINE_SPRITE) {
                const auto character = reader.u16();
                if (!reader.failed()) {
                    _characters[character] = Tag{ .code = code, .offset = offset, .length = length };
                }
            }
        });
    }

    std::span<const std::uint8_t> SwfFile::bodyOf(const Tag& tag) const
    {
        return std::span<const std::uint8_t>(_data).subspan(tag.offset, tag.length);
    }

    /**
     * What a sprite of one frame places, by depth from the back: a later place at a depth takes the place of
     * the one before. A sprite of more frames is animated, and one with a mask is not drawn as Flash shows it.
     */
    std::expected<std::vector<SwfFile::Placement>, std::string> SwfFile::placementsOf(const Tag& tag) const
    {
        constexpr std::size_t TAGS_START = 4;
        constexpr int HAS_CHARACTER = 0x02;
        constexpr int HAS_MATRIX = 0x04;
        constexpr int HAS_COLOR_TRANSFORM = 0x08;
        constexpr int HAS_CLIP_DEPTH = 0x40;
        constexpr int HAS_CLASS_NAME = 0x08;
        constexpr int HAS_IMAGE = 0x10;

        const auto body = bodyOf(tag);
        Reader header(body);
        header.u16();
        const int frames = header.u16();
        if (header.failed() || frames > 1) {
            return std::unexpected("An animated image, which is not read"s);
        }

        std::map<int, Placement> byDepth;
        bool masks = false;
        forEachTag(body, TAGS_START, [&](const int code, const std::size_t offset, const std::size_t length) {
            Reader reader(body.subspan(offset, length));
            Placement placement;
            int depth = 0;
            if (code == TAG_PLACE_OBJECT) {
                placement.character = reader.u16();
                depth = reader.u16();
                placement.matrix = readMatrix(reader);
            } else if (code == TAG_PLACE_OBJECT2 || code == TAG_PLACE_OBJECT3) {
                const int flags = reader.u8();
                const int moreFlags = code == TAG_PLACE_OBJECT3 ? reader.u8() : 0;
                depth = reader.u16();
                if ((moreFlags & HAS_CLASS_NAME) != 0 || ((moreFlags & HAS_IMAGE) != 0 && (flags & HAS_CHARACTER) != 0)) {
                    reader.text();
                }
                if ((flags & HAS_CHARACTER) == 0) {
                    return;
                }
                placement.character = reader.u16();
                if ((flags & HAS_MATRIX) != 0) {
                    placement.matrix = readMatrix(reader);
                }
                if ((flags & HAS_COLOR_TRANSFORM) != 0) {
                    placement.color = readColorTransform(reader);
                }
                masks = masks || (flags & HAS_CLIP_DEPTH) != 0;
            } else {
                return;
            }
            byDepth[depth] = placement;
        });
        if (masks) {
            return std::unexpected("An image with a mask, which is not read"s);
        }
        std::vector<Placement> placements;
        for (const auto& placement : byDepth | std::views::values) {
            placements.push_back(placement);
        }
        return placements;
    }

    /**
     * Whether a class shows a bitmap: is one, is a shape that a bitmap fills, or is a sprite that places one
     * of them. A class that shows none is drawn from its shapes. Each part walked takes one of the parts left,
     * and none is walked past the last.
     */
    bool SwfFile::showsBitmap(const std::uint16_t character, const int depth, int& parts) const
    {
        const auto found = _characters.find(character);
        if (found == _characters.end() || depth > MAX_DEPTH || --parts < 0) {
            return false;
        }
        const auto& tag = found->second;
        if (isBitmap(tag.code) || isJpeg(tag.code)) {
            return true;
        }
        if (isShape(tag.code)) {
            Reader reader(bodyOf(tag));
            reader.u16();
            readRect(reader);
            if (tag.code == TAG_DEFINE_SHAPE4) {
                readRect(reader);
                reader.u8();
            }
            return std::ranges::any_of(readFillStyles(reader, tag.code), [](const FillStyle& fill) {
                return fill.type >= FILL_BITMAP_FIRST && fill.type <= FILL_BITMAP_LAST && fill.bitmap != NO_BITMAP;
            });
        }
        if (tag.code != TAG_DEFINE_SPRITE) {
            return false;
        }
        const auto placements = placementsOf(tag);
        return placements && std::ranges::any_of(*placements, [this, depth, &parts](const Placement& placement) {
            return showsBitmap(placement.character, depth + 1, parts);
        });
    }

    /**
     * The picture of what the file defines under a number, which shows a bitmap: the bitmap, a shape that is
     * filled with one, or a sprite that places one of them.
     */
    std::expected<SwfFile::Picture, std::string> SwfFile::pictureOf(const std::uint16_t character, const int depth) const
    {
        const auto found = _characters.find(character);
        if (found == _characters.end() || depth > MAX_DEPTH) {
            return std::unexpected("The class shows nothing that is read"s);
        }
        const auto& tag = found->second;
        if (isBitmap(tag.code)) {
            return bitmapPicture(tag);
        }
        if (isJpeg(tag.code)) {
            return std::unexpected("A JPEG image, which is not read"s);
        }
        if (isShape(tag.code)) {
            return shapePicture(tag, depth);
        }
        if (isText(tag.code)) {
            return std::unexpected("An image with text, which is not read"s);
        }
        return spritePicture(tag, depth);
    }

    /**
     * The pixels of a bitmap that is stored without loss, in one of its two formats: four bytes a pixel, and
     * a byte a pixel into a table of colors, with each row filled to four bytes.
     * Only the tag of the second kind has an alpha.
     */
    std::expected<SwfFile::Picture, std::string> SwfFile::bitmapPicture(const Tag& tag) const
    {
        Reader reader(bodyOf(tag));
        reader.u16();
        const int format = reader.u8();
        const std::size_t width = reader.u16();
        const std::size_t height = reader.u16();
        const bool hasAlpha = tag.code == TAG_DEFINE_BITS_LOSSLESS2;
        if (reader.failed() || width == 0 || height == 0 || width * height > MAX_BITMAP_PIXELS) {
            return std::unexpected(std::format("A bitmap of {} by {} pixels is not read", width, height));
        }

        auto pixels = std::make_shared<model::ImagePixels>();
        pixels->width = static_cast<std::uint32_t>(width);
        pixels->height = static_cast<std::uint32_t>(height);
        pixels->rgba.reserve(width * height * 4);

        if (format == FORMAT_FOUR_BYTES) {
            const auto data = inflateTo(reader.rest(), width * height * 4);
            if (!data) {
                return std::unexpected("The bitmap cannot be decompressed"s);
            }
            for (std::size_t i = 0; i < data->size(); i += 4) {
                const auto* pixel = data->data() + i;
                addPixel(pixels->rgba, hasAlpha ? pixel[0] : 255, pixel[1], pixel[2], pixel[3]);
            }
        } else if (format == FORMAT_COLOR_TABLE) {
            const std::size_t colors = reader.u8() + 1u;
            const std::size_t colorSize = hasAlpha ? 4 : 3;
            const std::size_t rowSize = (width + 3) & ~std::size_t{ 3 };
            const auto data = inflateTo(reader.rest(), colors * colorSize + rowSize * height);
            if (!data) {
                return std::unexpected("The bitmap cannot be decompressed"s);
            }
            const auto* rows = data->data() + colors * colorSize;
            for (std::size_t y = 0; y < height; ++y) {
                for (std::size_t x = 0; x < width; ++x) {
                    // a pixel that names a color the table lacks is the table's first
                    const std::size_t index = rows[y * rowSize + x];
                    const auto* color = data->data() + (index < colors ? index : 0) * colorSize;
                    addPixel(pixels->rgba, hasAlpha ? color[3] : 255, color[0], color[1], color[2]);
                }
            }
        } else {
            return std::unexpected(std::format("A bitmap of format {} is not read", format));
        }
        return Picture{ .pixels = std::move(pixels), .width = static_cast<float>(width), .height = static_cast<float>(height) };
    }

    /**
     * The picture of a shape that is filled with a bitmap: the bitmap, at the size of the shape.
     * A Flash editor stores a bitmap that is put on the stage as such a shape, after a fill that names no
     * bitmap.
     */
    std::expected<SwfFile::Picture, std::string> SwfFile::shapePicture(const Tag& tag, const int depth) const
    {
        Reader reader(bodyOf(tag));
        reader.u16();
        const auto bounds = readRect(reader);
        if (tag.code == TAG_DEFINE_SHAPE4) {
            readRect(reader);
            reader.u8();
        }
        for (const auto& fill : readFillStyles(reader, tag.code)) {
            if (fill.type < FILL_BITMAP_FIRST || fill.type > FILL_BITMAP_LAST || fill.bitmap == NO_BITMAP) {
                continue;
            }
            const auto found = _characters.find(fill.bitmap);
            if (found == _characters.end() || isShape(found->second.code)) {
                break;
            }
            auto picture = pictureOf(fill.bitmap, depth + 1);
            if (picture) {
                picture->width = static_cast<float>(bounds.right - bounds.left) / TWIPS_IN_PIXEL;
                picture->height = static_cast<float>(bounds.bottom - bounds.top) / TWIPS_IN_PIXEL;
            }
            return picture;
        }
        return std::unexpected("An image that is drawn as vectors, which is not read"s);
    }

    /**
     * The picture of a sprite of one frame that places one thing that shows a bitmap: that thing, as large as
     * the sprite scales it. One that places more has a bitmap among other things, which is not read.
     */
    std::expected<SwfFile::Picture, std::string> SwfFile::spritePicture(const Tag& tag, const int depth) const
    {
        const auto placements = placementsOf(tag);
        if (!placements) {
            return std::unexpected(placements.error());
        }
        if (placements->size() != 1) {
            return std::unexpected(std::format("A sprite of {} parts, which is not read", placements->size()));
        }

        const auto& placement = placements->front();
        auto picture = pictureOf(placement.character, depth + 1);
        if (picture) {
            picture->width *= std::abs(placement.matrix.a);
            picture->height *= std::abs(placement.matrix.d);
        }
        return picture;
    }

    /**
     * The picture of a class that shows no bitmap, drawn from its shapes: each filled with its color, by the
     * depth it is placed at, and smoothed at its edges. It is as large as what its shapes fill, and is made
     * into pixels at twice that, so the panel shows it sharp.
     */
    std::expected<SwfFile::Picture, std::string> SwfFile::drawnPicture(const std::uint16_t character) const
    {
        if (!_characters.contains(character)) {
            return std::unexpected("The class shows nothing that is read"s);
        }
        std::vector<Layer> layers;
        int parts = MAX_PARTS;
        if (const auto added = addLayers(character, {}, {}, 0, parts, layers); !added) {
            return std::unexpected(added.error());
        }
        float left = (std::numeric_limits<float>::max)();
        float top = (std::numeric_limits<float>::max)();
        float right = (std::numeric_limits<float>::lowest)();
        float bottom = (std::numeric_limits<float>::lowest)();
        for (const auto& layer : layers) {
            for (const auto& edge : layer.edges) {
                left = (std::min)({ left, edge.x0, edge.x1 });
                right = (std::max)({ right, edge.x0, edge.x1 });
                top = (std::min)(top, edge.y0);
                bottom = (std::max)(bottom, edge.y1);
            }
        }
        if (right <= left || bottom <= top) {
            return std::unexpected("The class shows nothing that is read"s);
        }

        const float width = (right - left) / TWIPS_IN_PIXEL;
        const float height = (bottom - top) / TWIPS_IN_PIXEL;
        const float scale = (std::min)({ DRAWING_SCALE, MAX_DRAWING_SIDE / width, MAX_DRAWING_SIDE / height });
        const auto pixelsWide = (std::max)(std::size_t{ 1 }, static_cast<std::size_t>(std::ceil(width * scale)));
        const auto pixelsHigh = (std::max)(std::size_t{ 1 }, static_cast<std::size_t>(std::ceil(height * scale)));

        std::vector<float> canvas(pixelsWide * pixelsHigh * 4);
        for (const auto& layer : layers) {
            fillLayer(layer, left, top, TWIPS_IN_PIXEL / scale, pixelsWide, canvas);
        }

        auto pixels = std::make_shared<model::ImagePixels>();
        pixels->width = static_cast<std::uint32_t>(pixelsWide);
        pixels->height = static_cast<std::uint32_t>(pixelsHigh);
        pixels->rgba.reserve(canvas.size());
        const auto toByte = [](const float value) {
            return static_cast<std::uint8_t>(std::lround(std::clamp(value, 0.0f, 1.0f) * 255.0f));
        };
        for (std::size_t i = 0; i < canvas.size(); i += 4) {
            const float alpha = canvas[i + 3];
            for (std::size_t part = 0; part < 3; ++part) {
                pixels->rgba.push_back(alpha > 0.0f ? toByte(canvas[i + part] / alpha) : 0);
            }
            pixels->rgba.push_back(toByte(alpha));
        }
        return Picture{ .pixels = std::move(pixels), .width = width, .height = height };
    }

    /**
     * Adds the areas a class fills to a drawing, moved by a matrix and with its colors changed: those of a
     * shape, or of what a sprite places, from the back. A text field adds nothing. Each part placed takes one
     * of the parts left.
     * The error says what the class has that is not drawn.
     */
    std::expected<void, std::string> SwfFile::addLayers(const std::uint16_t character, const Matrix& matrix, const ColorTransform& color, const int depth, int& parts,
        std::vector<Layer>& layers) const
    {
        const auto found = _characters.find(character);
        if (found == _characters.end() || depth > MAX_DEPTH) {
            return std::unexpected("The image has a part that is not read"s);
        }
        if (--parts < 0) {
            return std::unexpected("An image of more parts than are read"s);
        }
        const auto& tag = found->second;
        if (isShape(tag.code)) {
            return addShapeLayers(tag, matrix, color, layers);
        }
        if (isText(tag.code)) {
            // a text field is left out: its font is not read, and the rest of the image is drawn without it
            return {};
        }
        if (tag.code != TAG_DEFINE_SPRITE) {
            return std::unexpected("An image that has a bitmap among its shapes, which is not read"s);
        }
        const auto placements = placementsOf(tag);
        if (!placements) {
            return std::unexpected(placements.error());
        }
        for (const auto& placement : *placements) {
            if (auto added = addLayers(placement.character, combined(matrix, placement.matrix), combined(color, placement.color), depth + 1, parts, layers); !added) {
                return added;
            }
        }
        return {};
    }

    /**
     * Adds the areas a shape fills to a drawing, a layer for each of its fills. An edge has a fill on each side
     * of it, and is an edge of the layer of each: an edge between two parts of one area is added twice, and so
     * crossed twice, which changes nothing. A curve is drawn as lines. A shape is drawn only where it is filled
     * with colors.
     */
    std::expected<void, std::string> SwfFile::addShapeLayers(const Tag& tag, const Matrix& matrix, const ColorTransform& color, std::vector<Layer>& layers) const
    {
        Reader reader(bodyOf(tag));
        reader.u16();
        readRect(reader);
        if (tag.code == TAG_DEFINE_SHAPE4) {
            readRect(reader);
            reader.u8();
        }

        std::vector<FillStyle> fills;
        std::size_t firstLayer = 0;
        int fillBits = 0;
        int lineBits = 0;
        const auto readStyles = [&] {
            fills = readFillStyles(reader, tag.code);
            readLineStyles(reader, tag.code);
            fillBits = static_cast<int>(reader.bits(4));
            lineBits = static_cast<int>(reader.bits(4));
            firstLayer = layers.size();
            for (const auto& fill : fills) {
                Layer layer;
                for (std::size_t i = 0; i < layer.color.size(); ++i) {
                    const float value = static_cast<float>(fill.color[i]) * color.multiply[i] + color.add[i];
                    layer.color[i] = std::clamp(value, 0.0f, 255.0f) / 255.0f;
                }
                layers.push_back(std::move(layer));
            }
        };
        readStyles();

        float x = 0.0f;
        float y = 0.0f;
        std::uint32_t fill0 = 0;
        std::uint32_t fill1 = 0;
        std::uint32_t line = 0;
        std::optional<std::string> error;
        const auto place = [&matrix](const float px, const float py) {
            return std::pair(matrix.a * px + matrix.c * py + matrix.tx, matrix.b * px + matrix.d * py + matrix.ty);
        };
        // adds a line between two points that are already placed to the layer of each fill beside it
        const auto addLine = [&](const std::pair<float, float>& from, const std::pair<float, float>& to) {
            if (line != 0) {
                error = "An image with lines, which is not read";
                return;
            }
            for (const auto fill : { fill0, fill1 }) {
                if (fill == 0) {
                    continue;
                }
                if (fill > fills.size()) {
                    error = "A shape that cannot be read";
                    return;
                }
                if (fills[fill - 1].type != FILL_SOLID) {
                    error =
                        fills[fill - 1].type < FILL_BITMAP_FIRST ? "An image with a gradient, which is not read" : "An image that has a bitmap among its shapes, which is not read";
                    return;
                }
                if (common::fEqual(from.second, to.second)) {
                    continue;
                }
                const auto& upper = from.second < to.second ? from : to;
                const auto& lower = from.second < to.second ? to : from;
                layers[firstLayer + fill - 1].edges.push_back(Edge{ .x0 = upper.first, .y0 = upper.second, .x1 = lower.first, .y1 = lower.second });
            }
        };

        while (!error) {
            if (reader.failed()) {
                return std::unexpected("A shape that cannot be read"s);
            }
            if (reader.bits(1) == 0) {
                const auto flags = reader.bits(5);
                if (flags == 0) {
                    break;
                }
                if ((flags & 0x01) != 0) {
                    const int count = static_cast<int>(reader.bits(5));
                    x = static_cast<float>(reader.signedBits(count));
                    y = static_cast<float>(reader.signedBits(count));
                }
                if ((flags & 0x02) != 0) {
                    fill0 = reader.bits(fillBits);
                }
                if ((flags & 0x04) != 0) {
                    fill1 = reader.bits(fillBits);
                }
                if ((flags & 0x08) != 0) {
                    line = reader.bits(lineBits);
                }
                if ((flags & 0x10) != 0) {
                    readStyles();
                }
            } else if (reader.bits(1) != 0) {
                const int count = static_cast<int>(reader.bits(4)) + 2;
                float dx = 0.0f;
                float dy = 0.0f;
                if (reader.bits(1) != 0) {
                    dx = static_cast<float>(reader.signedBits(count));
                    dy = static_cast<float>(reader.signedBits(count));
                } else if (reader.bits(1) != 0) {
                    dy = static_cast<float>(reader.signedBits(count));
                } else {
                    dx = static_cast<float>(reader.signedBits(count));
                }
                addLine(place(x, y), place(x + dx, y + dy));
                x += dx;
                y += dy;
            } else {
                const int count = static_cast<int>(reader.bits(4)) + 2;
                const float controlX = x + static_cast<float>(reader.signedBits(count));
                const float controlY = y + static_cast<float>(reader.signedBits(count));
                const float endX = controlX + static_cast<float>(reader.signedBits(count));
                const float endY = controlY + static_cast<float>(reader.signedBits(count));
                const auto start = place(x, y);
                const auto control = place(controlX, controlY);
                const auto end = place(endX, endY);
                // a curve is at most a quarter of this from the line between its ends
                const float bend = std::hypot(start.first - 2.0f * control.first + end.first, start.second - 2.0f * control.second + end.second);
                const int lines = std::clamp(static_cast<int>(std::ceil(std::sqrt(bend / 4.0f / CURVE_TOLERANCE))), 1, MAX_CURVE_LINES);
                auto from = start;
                for (int i = 1; i <= lines && !error; ++i) {
                    const float t = static_cast<float>(i) / static_cast<float>(lines);
                    const float u = 1.0f - t;
                    const std::pair to(u * u * start.first + 2.0f * u * t * control.first + t * t * end.first,
                        u * u * start.second + 2.0f * u * t * control.second + t * t * end.second);
                    addLine(from, to);
                    from = to;
                }
                x = endX;
                y = endY;
            }
        }
        if (error) {
            return std::unexpected(*error);
        }
        return {};
    }

    /**
     * Fills the area of a layer into a canvas of colors multiplied by their alpha, over what is there. The
     * area is where a line across it has crossed an odd number of its edges, as Flash fills a shape: two paths
     * of one fill that overlap leave their overlap empty. It is sampled at a few lines across each row of
     * pixels and covered in part at the ends of a span, so its edges are smooth. Where the canvas starts and
     * the size of its pixels are in twips.
     */
    void SwfFile::fillLayer(const Layer& layer, const float left, const float top, const float pixelSize, const std::size_t width, std::vector<float>& canvas)
    {
        auto edges = layer.edges;
        std::ranges::sort(edges, {}, &Edge::y0);
        std::vector<const Edge*> active;
        std::size_t next = 0;
        std::vector<float> crossings;
        std::vector<float> coverage(width);
        const std::size_t height = canvas.size() / 4 / width;
        constexpr float SAMPLE_WEIGHT = 1.0f / static_cast<float>(SAMPLES_IN_ROW);

        for (std::size_t row = 0; row < height; ++row) {
            std::ranges::fill(coverage, 0.0f);
            for (int sample = 0; sample < SAMPLES_IN_ROW; ++sample) {
                const float y = top + (static_cast<float>(row) + (static_cast<float>(sample) + 0.5f) * SAMPLE_WEIGHT) * pixelSize;
                while (next < edges.size() && edges[next].y0 <= y) {
                    active.push_back(&edges[next++]);
                }
                std::erase_if(active, [y](const Edge* edge) {
                    return edge->y1 <= y;
                });
                crossings.clear();
                for (const auto* edge : active) {
                    crossings.push_back(edge->x0 + (y - edge->y0) * (edge->x1 - edge->x0) / (edge->y1 - edge->y0));
                }
                std::ranges::sort(crossings);
                // inside from each crossing of an even number to the next
                for (std::size_t i = 0; i + 1 < crossings.size(); i += 2) {
                    addSpan(coverage, (crossings[i] - left) / pixelSize, (crossings[i + 1] - left) / pixelSize, SAMPLE_WEIGHT);
                }
            }
            for (std::size_t x = 0; x < width; ++x) {
                const float alpha = (std::min)(coverage[x], 1.0f) * layer.color[3];
                if (alpha <= 0.0f) {
                    continue;
                }
                auto* pixel = canvas.data() + (row * width + x) * 4;
                for (std::size_t part = 0; part < 3; ++part) {
                    pixel[part] = layer.color[part] * alpha + pixel[part] * (1.0f - alpha);
                }
                pixel[3] = alpha + pixel[3] * (1.0f - alpha);
            }
        }
    }
}
