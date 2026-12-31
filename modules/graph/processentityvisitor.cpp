module;

#include <cstddef>

#include <vulkan/vulkan.h>

export module graph : processentityvisitor;

import algebra;
import pipeline;
import models;

import : mdldrawable;
import : brushdrawable;
import : spritedrawable;
import : visitor;
import : matrixstack;
import : group;
import : stategroup;
import : transformgroup;
import : entity;

namespace tire {

// Traverse trough Entity nodes and upadte entity related data for
// correct rendering.

export struct ProcessEntityVisitor final : public Visitor {
public:
    ProcessEntityVisitor() = default;

    ProcessEntityVisitor( const ProcessEntityVisitor& other ) = delete;
    ProcessEntityVisitor( ProcessEntityVisitor&& other ) = delete;

    auto operator=( const ProcessEntityVisitor& other ) -> ProcessEntityVisitor& = delete;
    auto operator=( ProcessEntityVisitor&& other ) -> ProcessEntityVisitor& = delete;

    ~ProcessEntityVisitor() override = default;

    [[nodiscard]]
    auto totalEntitiesCount() const -> size_t {
        return _totalEntitiesCount;
    }

    [[nodiscard]]
    auto mdlEntitiesCount() const -> size_t {
        return _mdlEntitiesCount;
    }

    [[nodiscard]]
    auto bspEntitiesCount() const -> size_t {
        return _bspEntitiesCount;
    }

    [[nodiscard]]
    auto spriteEntitiesCount() const -> size_t {
        return _spriteEntitiesCount;
    }

    auto apply( Group& node ) -> void override {
        //
        node.traverse( *this );
    }

    auto apply( StateGroup& node ) -> void override {
        //
        node.traverse( *this );
    }

    auto apply( TransformGroup& node ) -> void override {
        //
        node.traverse( *this );
    }

    auto apply( Entity& node ) -> void override {
        ++_totalEntitiesCount;
        node.syncMatrixWithEntity();
        node.traverse( *this );
    }

    auto apply( Leaf& node ) -> void override {
        auto mdlNode = dynamic_cast<MdlDrawable*>( &node );
        if ( mdlNode != nullptr ) {
            ++_mdlEntitiesCount;
            return;
        }

        auto brushNode = dynamic_cast<BrushDrawable*>( &node );
        if ( brushNode != nullptr ) {
            ++_bspEntitiesCount;
            return;
        }

        auto spriteNode = dynamic_cast<SpriteDrawable*>( &node );
        if ( spriteNode != nullptr ) {
            ++_spriteEntitiesCount;
        }
    }

private:
    size_t _totalEntitiesCount{};
    size_t _mdlEntitiesCount{};
    size_t _bspEntitiesCount{};
    size_t _spriteEntitiesCount{};
};

}  // namespace tire
