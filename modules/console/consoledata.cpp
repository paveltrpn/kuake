module;

#include <cstddef>
#include <cstdint>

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
    virtual auto entitiesData( size_t total, size_t mdl, size_t bsp, size_t sprite ) -> void = 0;
    virtual auto snapshotData( bool valid, uint32_t sequence, float serverTime,
                               algebra::vector3f origin, algebra::vector3f velocity,
                               algebra::vector3f viewAngles ) -> void = 0;

protected:
    float _frameDuration{};

    algebra::vector3f _cameraPos{};
    algebra::vector2f _cameraAngles{};
    algebra::vector3f _eyeVector{};

    size_t _keepaliveCount{};
    float _keepaliveLastTime{};

    size_t _totalEntitiesCount{};
    size_t _mdlEntitiesCount{};
    size_t _bspEntitiesCount{};
    size_t _spriteEntitiesCount{};

    bool _snapshotValid{};
    uint32_t _snapshotSequence{};
    float _snapshotServerTime{};

    algebra::vector3f _snapshotOrigin{};
    algebra::vector3f _snapshotVelocity{};
    algebra::vector3f _snapshotViewAngles{};
};

}  // namespace tire
