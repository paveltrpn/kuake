
module;

#include <vector>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <expected>
#include <format>
#include <memory>
#include <utility>

#include <vulkan/vulkan.h>
#include <vulkan/vk_enum_string_helper.h>

export module models : mdl;

import common;
import context;
import fileres;

import : mdldef;
import : mdlbuffer;

namespace tire {

// ============================================================================
// ============== Mdl =========================================================
// ============================================================================

export struct Mdl final {
public:
    Mdl() = delete;

    Mdl( std::vector<std::byte> mdlData, std::shared_ptr<Palette> palette, VkDescriptorSetLayout skinLayout )
        : _data{ std::move( mdlData ) }
        , _palette{ std::move( palette ) } {
        //

        exception::require(
            _data.size() > sizeof( MdlHeader ), [] { return "data too small"; }, exception::ErrCode::RESOURCE );

        std::memcpy( &_mdlHeader, _data.data(), sizeof( MdlHeader ) );

        exception::require(
            _mdlHeader._ident == d_mdlMagic, [] { return "bad magic failed"; }, exception::ErrCode::RESOURCE );

        exception::require(
            _mdlHeader._version == 6, [] { return "unsupported version"; }, exception::ErrCode::RESOURCE );

        // === PARANOID ===
        exception::require( _mdlHeader._numSkins > 0, [] { return "skin count <= 0"; }, exception::ErrCode::RESOURCE );

        // exception::require( ( _mdlHeader._skinWidth > 1 ) || ( _mdlHeader._skinHeight > 1 ),
        //                     [] { return "invalid skin dimansions"; }, exception::ErrCode::RESOURCE );

        exception::require( _mdlHeader._numVerts > 1, [] { return "no vertices"; }, exception::ErrCode::RESOURCE );

        exception::require( _mdlHeader._numTris >= 1, [] { return "no triangles"; }, exception::ErrCode::RESOURCE );

        // exception::require( _mdlHeader._numFrames >= 1, [] { return "no frames"; }, exception::ErrCode::RESOURCE );
        // ===============

        // Skip header.
        _offset += sizeof( MdlHeader );

        _skins = parseSkins( _mdlHeader._numSkins, _mdlHeader._skinWidth, _mdlHeader._skinHeight );
        _texCoords = parseTexCoords( _mdlHeader._numVerts );
        _triangles = parseTriangles( _mdlHeader._numTris );
        _frames = parseFrames( _mdlHeader._numVerts, _mdlHeader._numFrames );

        _buffer = std::make_unique<MdlBuffer>( _mdlHeader, _frames, _triangles, _texCoords );

        // Skin 0 image 0, expanded to RGBA by the Quake palette.
        auto image = _skins[0]._images[0];
        auto skin = QuakeImage{ _mdlHeader._skinWidth, _mdlHeader._skinHeight, std::move( image ), _palette };

        _texture = std::make_unique<TextureImage>( skin );

        initSampler();
        initDescriptorSet( skinLayout );
    }

    Mdl( const Mdl& other ) = delete;
    Mdl( Mdl&& other ) = delete;

    auto operator=( const Mdl& other ) -> Mdl& = delete;
    auto operator=( Mdl&& other ) -> Mdl& = delete;

    ~Mdl() {
        vkDestroySampler( Context::instance().device(), _sampler, nullptr );
    }

    [[nodiscard]]
    auto header() const -> MdlHeader {
        //
        return _mdlHeader;
    }

    [[nodiscard]]
    auto skins() const -> std::vector<MdlSkin> {
        //
        return _skins;
    }

    [[nodiscard]]
    auto texCoords() const -> std::vector<MdlTexCoord> {
        //
        return _texCoords;
    }

    [[nodiscard]]
    auto triangles() const -> std::vector<MdlTriangle> {
        //
        return _triangles;
    }

    [[nodiscard]]
    auto frames() const -> std::vector<MdlFrame> {
        //
        return _frames;
    }

    auto recordLogicalFrameDrawCmd( const VkCommandBuffer cb, const size_t logicalFrame, const float animTime ) -> void {
        _buffer->recordLogicalFrameDrawCmd( cb, logicalFrame, animTime );
    }

    [[nodiscard]]
    auto descriptorSet() const -> VkDescriptorSet {
        //
        return _descSet;
    }

private:
    // Linear filtering with repeat addressing, mirrors Console font sampling.
    auto initSampler() -> void {
        const auto info = VkSamplerCreateInfo{
            //
            .sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
            .pNext = nullptr,
            .magFilter = VK_FILTER_LINEAR,
            .minFilter = VK_FILTER_LINEAR,
            .mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR,
            .addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT,
            .addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT,
            .addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT,
            .mipLodBias = 0.0f,
            .minLod = 0.0f,
            .maxLod = VK_LOD_CLAMP_NONE,
        };

        {
            const auto err = vkCreateSampler( Context::instance().device(), &info, nullptr, &_sampler );
            exception::assert( ( err == VK_SUCCESS ), [&]{ return std::format( "failed to create sampler with code {}!",
                                                                               string_VkResult( err ) ); } );
        }
    }

    // Allocates one combined image sampler set from the shared descriptor
    // pool using the PipelineMdl set layout and writes own sampler + skin
    // image view into binding 0.
    auto initDescriptorSet( VkDescriptorSetLayout skinLayout ) -> void {
        const auto allocInfo = VkDescriptorSetAllocateInfo{
            //
            .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
            .pNext = nullptr,
            .descriptorPool = Context::instance().descriptorPool(),
            .descriptorSetCount = 1,
            .pSetLayouts = &skinLayout,
        };

        {
            const auto err = vkAllocateDescriptorSets( Context::instance().device(), &allocInfo, &_descSet );
            exception::assert( ( err == VK_SUCCESS ), [&]{ return std::format( "failed to allocate descriptor set with code {}!",
                                                                               string_VkResult( err ) ); } );
        }

        const auto imageInfo = VkDescriptorImageInfo{
            //
            .sampler = _sampler,
            .imageView = _texture->view(),
            .imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        };

        const auto write = VkWriteDescriptorSet{
            //
            .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
            .pNext = nullptr,
            .dstSet = _descSet,
            .dstBinding = 0,
            .descriptorCount = 1,
            .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
            .pImageInfo = &imageInfo,
        };

        vkUpdateDescriptorSets( Context::instance().device(), 1, &write, 0, nullptr );
    }

    // DEAR AGENT: introduce a concept for this.
    template <typename T>
    auto read() -> std::pair<T, int> {
        // Do not read past file end.
        if ( ( _offset + sizeof( T ) ) > _data.size() ) {
            return std::make_pair( T{}, 0 );
        }

        if constexpr ( std::is_same_v<T, int32_t> ) {
            auto value{ int32_t{} };

            std::memcpy( &value, _data.data() + _offset, sizeof( value ) );
            _offset += sizeof( value );

            return std::make_pair( value, sizeof( T ) );
        } else if constexpr ( std::is_same_v<T, float> ) {
            auto value{ float{} };

            std::memcpy( &value, _data.data() + _offset, sizeof( value ) );
            _offset += sizeof( value );

            return std::make_pair( value, sizeof( T ) );
        } else if constexpr ( std::is_same_v<T, MdlVertex> ) {
            auto value = MdlVertex{};

            std::memcpy( &value, _data.data() + _offset, sizeof( value ) );
            _offset += sizeof( value );

            return std::make_pair( value, sizeof( T ) );
        } else if constexpr ( std::is_same_v<T, std::array<char, d_mdlNameSize>> ) {
            auto value = std::array<char, d_mdlNameSize>{};

            std::memcpy( value.data(), _data.data() + _offset, d_mdlNameSize );
            _offset += d_mdlNameSize;

            return std::make_pair( value, sizeof( T ) );
        } else {
            static_assert( false, "unsupported type" );
        }
    }

    auto read( size_t count ) -> std::pair<std::vector<std::byte>, int> {
        if ( ( count <= 0 ) || ( _offset + count ) > _data.size() ) {
            return std::make_pair( std::vector<std::byte>{}, 0 );
        }

        auto bytes = std::vector<std::byte>{};
        bytes.resize( count );

        std::memcpy( bytes.data(), _data.data() + _offset, count );

        _offset += count;

        return std::make_pair( bytes, count );
    }

    // Parses numSkins skin entries, each a single skinWidth * skinHeight
    // palette-index image or an animated group of images with cumulative end-time
    // intervals.
    auto parseSkins( int32_t numSkins, int32_t skinWidth, int32_t skinHeight ) -> std::vector<MdlSkin> {
        //

        auto skins = std::vector<MdlSkin>{};

        const auto imageSize = static_cast<size_t>( skinWidth ) * static_cast<size_t>( skinHeight );

        for ( size_t i{ 0 }; i < static_cast<size_t>( numSkins ); ++i ) {
            const auto [rawType, rtc] = read<int32_t>();

            auto skin = MdlSkin{};

            if ( rawType == 0 ) {
                skin._type = MdlSkinType::SINGLE;

                auto [image, ic] = read( imageSize );

                const auto canary = ( rtc * ic ) == 0;
                exception::require( !canary, [] { return "error while parse skins"; } );

                skin._images.push_back( std::move( image ) );

            } else {
                skin._type = MdlSkinType::GROUP;

                const auto [count, cc] = read<int32_t>();
                const auto images = static_cast<size_t>( count );

                for ( size_t j{ 0 }; j < images; ++j ) {
                    const auto [interval, ic] = read<float>();

                    const auto canary = ( rtc * cc * ic ) == 0;
                    exception::require( !canary, [] { return "error while parse skin intervals"; } );

                    skin._intervals.push_back( interval );
                }

                for ( size_t j{ 0 }; j < images; ++j ) {
                    auto [image, ic] = read( imageSize );

                    const auto canary = ( rtc * cc * ic ) == 0;
                    exception::require( !canary, [] { return "error while parse skin images"; } );

                    skin._images.push_back( std::move( image ) );
                }
            }

            skins.push_back( std::move( skin ) );
        }

        return skins;
    }

    // Parses numVerts texture coordinates, 12 bytes each.
    auto parseTexCoords( int32_t numVerts ) -> std::vector<MdlTexCoord> {
        auto texCoords = std::vector<MdlTexCoord>{};

        for ( size_t i{ 0 }; i < static_cast<size_t>( numVerts ); ++i ) {
            const auto [onseam, oc] = read<int32_t>();
            const auto [s, sc] = read<int32_t>();
            const auto [t, tc] = read<int32_t>();

            const auto canary = ( oc * sc * tc ) == 0;
            exception::require( !canary, [] { return "error while tex coords read"; } );

            texCoords.emplace_back( onseam, s, t );
        }

        return texCoords;
    }

    // Parses numTris triangles, 16 bytes each.
    auto parseTriangles( int32_t numTris ) -> std::vector<MdlTriangle> {
        auto triangles = std::vector<MdlTriangle>{};

        for ( size_t i{ 0 }; i < static_cast<size_t>( numTris ); ++i ) {
            const auto [facesFront, ffc] = read<int32_t>();

            const auto [v0, v0c] = read<int32_t>();
            const auto [v1, v1c] = read<int32_t>();
            const auto [v2, v2c] = read<int32_t>();

            const auto canary = ( ffc * v0c * v1c * v2c ) == 0;
            exception::require( !canary, [] { return "error while geoemtry data read"; } );

            triangles.emplace_back( facesFront, vector3i{ v0, v1, v2 } );
        }

        return triangles;
    }

    // Reads one pose: bbox min and max, name and numVerts packed vertices,
    // 4 bytes each.
    auto readPose( int32_t numVerts ) -> MdlSimpleFrame {
        const auto [bboxMin, bbmic] = read<MdlVertex>();
        const auto [bboxMax, bbmac] = read<MdlVertex>();
        const auto [name, nc] = read<std::array<char, d_mdlNameSize>>();

        auto verts = std::vector<MdlVertex>{};

        for ( size_t i{ 0 }; i < static_cast<size_t>( numVerts ); ++i ) {
            const auto [vertex, vc] = read<MdlVertex>();

            const auto canary = ( bbmic * bbmac * nc * vc ) == 0;
            exception::require( !canary, [] { return "error while read pose"; } );

            verts.push_back( vertex );
        }

        return MdlSimpleFrame{ bboxMin, bboxMax, name, std::move( verts ) };
    }

    // Parses numFrames frame entries, each a single pose or an animated group of
    // poses with cumulative end-time intervals, group subframes carry no type
    // field of their own.
    auto parseFrames( int32_t numVerts, int32_t numFrames ) -> std::vector<MdlFrame> {
        auto frames = std::vector<MdlFrame>{};

        for ( size_t i{ 0 }; i < static_cast<size_t>( numFrames ); ++i ) {
            const auto [rawType, _] = read<int32_t>();

            auto frame = MdlFrame{};

            if ( rawType == 0 ) {
                frame._type = MdlFrameType::SIMPLE;

                auto pose = readPose( numVerts );
                frame._frames.push_back( std::move( pose ) );

            } else {
                frame._type = MdlFrameType::GROUP;

                const auto [poses, pc] = read<int32_t>();

                const auto [min, mic] = read<MdlVertex>();
                const auto [max, mac] = read<MdlVertex>();

                frame._min = min;
                frame._max = max;

                for ( size_t j{ 0 }; j < poses; ++j ) {
                    const auto [interval, ic] = read<float>();

                    const auto canary = ( pc * mic * mac * ic ) == 0;
                    exception::require( !canary, [] { return "error while parsing frames"; } );

                    frame._intervals.push_back( interval );
                }

                for ( size_t j{ 0 }; j < poses; ++j ) {
                    auto pose = readPose( numVerts );
                    frame._frames.push_back( std::move( pose ) );
                }
            }

            frames.push_back( std::move( frame ) );
        }

        return frames;
    }

private:
    // NOTE: read related data.
    std::vector<std::byte> _data;
    size_t _offset{};

    // NOTE: model related data.
    MdlHeader _mdlHeader{};

    std::vector<MdlSkin> _skins{};
    std::vector<MdlTexCoord> _texCoords{};
    std::vector<MdlTriangle> _triangles{};
    std::vector<MdlFrame> _frames{};

    std::shared_ptr<Palette> _palette{};
    std::unique_ptr<MdlBuffer> _buffer{};
    std::unique_ptr<TextureImage> _texture{};

    VkSampler _sampler{ VK_NULL_HANDLE };
    VkDescriptorSet _descSet{ VK_NULL_HANDLE };
};

}  // namespace tire
