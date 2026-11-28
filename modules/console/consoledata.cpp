module;

#include <cstddef>

export module console : consoledata;

import algebra;

namespace tire {

// ============================================================================
// =================== ConsoleData ============================================
// ============================================================================

export struct ConsoleData {
    ConsoleData() = default;

    ConsoleData( const ConsoleData& other ) = delete;
    ConsoleData( ConsoleData&& other ) = delete;

    auto operator=( const ConsoleData& other ) -> ConsoleData& = delete;
    auto operator=( ConsoleData&& other ) -> ConsoleData& = delete;

    virtual ~ConsoleData() = default;

    virtual auto frameData( float frameDuration ) -> void = 0;
    virtual auto cameraPosData( algebra::vector3f pos ) -> void = 0;
    virtual auto cameraAnglesData( float azimuth, float elevation ) -> void = 0;
    virtual auto eyeVectorData( algebra::vector3f eye ) -> void = 0;
    virtual auto keepaliveData( size_t count, float lastTime ) -> void = 0;

protected:
    float _frameDuration{};

    algebra::vector3f _cameraPos{};
    algebra::vector2f _cameraAngles{};
    algebra::vector3f _eyeVector{};

    size_t _keepaliveCount{};
    float _keepaliveLastTime{};
};

}  // namespace tire
