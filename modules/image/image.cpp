module;

#include <utility>
#include <string>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <sstream>

export module image : image;

import : color;
import log;

namespace tire {

// ============================================================================
// ======================= Image ==============================================
// ============================================================================

export struct Image {
    Image() = default;

    Image( int32_t width, int32_t height, const Colori& dc );
    explicit Image( const Image& other );
    explicit Image( Image&& other ) noexcept;

    auto operator=( const Image& other ) noexcept -> Image& {
        Image{ other }.swap( *this );
        return *this;
    }

    auto operator=( Image&& other ) noexcept -> Image& {
        Image{ std::move( other ) }.swap( *this );
        return *this;
    }

    [[nodiscard]] auto bpp() const -> int;
    [[nodiscard]] auto components() const -> int;
    [[nodiscard]] auto width() const -> int;
    [[nodiscard]] auto height() const -> int;
    [[nodiscard]] auto data() const -> uint8_t*;

    [[nodiscard]] auto asPPM() const -> std::string;

    /**
     * @brief Exports image as simple PPM format file.
     */
    auto writeToFile( const std::string& path ) const -> void;

    ~Image();

private:
    auto swap( Image& other ) noexcept -> void {
        using std::swap;
        swap( _width, other._width );
        swap( _height, other._height );
        swap( _data, other._data );
    }

protected:
    int _width{};
    int _height{};

    uint8_t* _data{};
};

Image::Image( int32_t width, int32_t height, const Colori& dc )
    : _width{ width }
    , _height{ height } {
    _data = new uint8_t[_width * _height * components()];

    // Fill with provided default color.
    for ( int j = 0; j < _width * _height; j++ ) {
        size_t base = j * components();
        _data[base + 0] = dc.r();
        _data[base + 1] = dc.g();
        _data[base + 2] = dc.b();
        _data[base + 3] = dc.a();
    }
};

Image::Image( const Image& other )
    : _width{ other._width }
    , _height{ other._height }
    , _data{ new uint8_t[_width * _height * components()] } {
    //
    std::copy( other._data, other._data + _width * _height * components(), _data );
}

Image::Image( Image&& other ) noexcept {
    _width = std::exchange( other._width, 0 );
    _height = std::exchange( other._height, 0 );
    _data = std::exchange( other._data, nullptr );
}

Image::~Image() {
    //
    delete[] _data;
};

auto Image::bpp() const -> int {
    //
    return 32;
};

auto Image::components() const -> int {
    //
    return 4;
};

auto Image::width() const -> int {
    //
    return _width;
};

auto Image::height() const -> int {
    //
    return _height;
};

auto Image::data() const -> uint8_t* {
    //
    return _data;
};

auto Image::asPPM() const -> std::string {
    auto stream = std::stringstream{};

    // Write header.
    stream << "P3\n" << _width << ' ' << _height << "\n255\n";

    // Write body.
    for ( int j = 0; j < _width * _height; j++ ) {
        size_t base = j * components();
        const auto ir = static_cast<int>( _data[base + 0] );
        const auto ig = static_cast<int>( _data[base + 1] );
        const auto ib = static_cast<int>( _data[base + 2] );

        stream << ir << ' ' << ig << ' ' << ib << '\n';
    }

    stream.flush();

    return stream.str();
}

auto Image::writeToFile( const std::string& path ) const -> void {
    const auto filePath = std::filesystem::path{ path };

    if ( std::filesystem::exists( filePath ) ) {
        log::info()( "trying to overwrite existing file \"{}\"", filePath.filename().string() );
    }

    std::ofstream file{ filePath.string(), std::ios::trunc };

    file << asPPM();

    file.close();
}

}  // namespace tire
