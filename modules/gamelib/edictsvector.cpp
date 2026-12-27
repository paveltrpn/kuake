module;

#include <concepts>
#include <cstddef>
#include <cstring>
#include <optional>

export module gamelib : edictsvector;

import : progs;

namespace tire {

// ============================================================================
// ============== EdictsVector ================================================
// ============================================================================

export template <typename T, size_t N>
requires std::same_as<T, edict_t> struct EdictsVector final {
public:
    using edict_type = T;

    EdictsVector( size_t numEntityFields )
        : _entityFieldOffset{ offsetof( edict_type, v ) }
        , _entityCapacity{ N } {
        //
        // NOTE: Calculate edict_t struct layout form progs.dat. Simplify it!
        //
        // Byte size of all entity fields declared in progs.dat.
        const auto fieldSize = numEntityFields * 4;

        // Byte size before alignment: edict header plus entity fields.
        const auto unalignedSize = _entityFieldOffset + fieldSize;
        const auto alignment = alignof( edict_type );

        _edictSize = ( ( unalignedSize + alignment - 1 ) / alignment ) * alignment;

        const auto maxAlignSize = sizeof( std::max_align_t );
        const auto storageSize = _entityCapacity * _edictSize;

        // Max-aligned allocation units covering the whole storage.
        const auto storageUnits = ( storageSize + maxAlignSize - 1 ) / maxAlignSize;

        _entityStorage = new std::byte[storageUnits * maxAlignSize];

        std::memset( _entityStorage, 0, storageUnits * maxAlignSize );
    }

    EdictsVector( const EdictsVector& rhs ) = delete;
    EdictsVector( EdictsVector&& rhs ) = delete;

    auto operator=( const EdictsVector& rhs ) -> EdictsVector& = delete;
    auto operator=( EdictsVector&& rhs ) -> EdictsVector& = delete;

    ~EdictsVector() {
        //
        delete[] _entityStorage;
    }

    [[nodiscard]]
    auto entityCapacity() const -> size_t {
        //
        return _entityCapacity;
    }

    [[nodiscard]]
    auto storageSize() const -> size_t {
        //
        return _entityCapacity * _edictSize;
    }

    [[nodiscard]]
    auto edictSize() const -> size_t {
        //
        return _edictSize;
    }

    [[nodiscard]]
    auto entityFieldOffset() const -> size_t {
        //
        return _entityFieldOffset;
    }

    [[nodiscard]]
    auto activeEntityCount() const -> size_t {
        //
        return _activeEntityCount;
    }

    [[nodiscard]]
    auto firstEmptySlot() const -> std::optional<size_t> {
        for ( size_t entityIndex{}; entityIndex < _entityCapacity; ++entityIndex ) {
            if ( entityAt( entityIndex )->free ) {
                return entityIndex;
            }
        }

        return std::nullopt;
    }

    auto setActiveEntityCount( size_t activeEntityCount ) -> void {
        //
        _activeEntityCount = activeEntityCount;
    }

    auto entityStorage() -> std::byte* {
        //
        return _entityStorage;
    }

    [[nodiscard]]
    auto entityStorage() const -> const std::byte* {
        //
        return _entityStorage;
    }

    auto bytesAt( size_t entityIndex ) -> std::byte* {
        //
        return _entityStorage + entityIndex * _edictSize;
    }

    [[nodiscard]]
    auto bytesAt( size_t entityIndex ) const -> const std::byte* {
        //
        return _entityStorage + entityIndex * _edictSize;
    }

    auto entityAt( size_t entityIndex ) -> edict_type* {
        //
        return reinterpret_cast<edict_type*>( _entityStorage + entityIndex * _edictSize );
    }

    [[nodiscard]]
    auto entityAt( size_t entityIndex ) const -> const edict_type* {
        //
        return reinterpret_cast<const edict_type*>( _entityStorage + entityIndex * _edictSize );
    }

    auto zeroSlot( size_t entityIndex ) -> void {
        if ( entityIndex >= _entityCapacity ) {
            return;
        }

        std::memset( bytesAt( entityIndex ), 0, _edictSize );
    }

    auto disableSlot( size_t entityIndex ) -> void {
        if ( entityIndex >= _entityCapacity ) {
            return;
        }

        auto en = entityAt( entityIndex );

        en->free = true;
    }

    auto operator[]( size_t entityIndex ) -> edict_type* {
        //
        return entityAt( entityIndex );
    }

    [[nodiscard]]
    auto operator[]( size_t entityIndex ) const -> const edict_type* {
        //
        return entityAt( entityIndex );
    }

    auto insert( size_t at, edict_type entity ) -> void {
        if ( _activeEntityCount >= _entityCapacity || at > _activeEntityCount ) {
            return;
        }

        std::memmove( bytesAt( at + 1 ), bytesAt( at ), ( _activeEntityCount - at ) * _edictSize );

        auto* const inserted = bytesAt( at );
        std::memcpy( inserted, &entity, sizeof( edict_type ) );
        std::memset( inserted + sizeof( edict_type ), 0, _edictSize - sizeof( edict_type ) );
        entityAt( at )->free = false;

        ++_activeEntityCount;
    }

    auto push_back( edict_type entity ) -> void {
        //
        insert( _activeEntityCount, entity );
    }

private:
    // Max-aligned raw storage for all entity slots.
    std::byte* _entityStorage{};

    // Byte size of an aligned edict slot,
    // including dynamic fields and padding.
    size_t _edictSize{};

    // Byte offset of the entity
    // fields within each storage slot.
    size_t _entityFieldOffset{};

    // Total entity slots.
    size_t _entityCapacity{};

    // Number of entity slots currently
    // considered active.
    size_t _activeEntityCount{};
};

}  // namespace tire
