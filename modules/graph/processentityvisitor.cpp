module;

#include <vulkan/vulkan.h>

export module graph : processentityvisitor;

import algebra;
import pipeline;
import models;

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
        node.syncMatrixWithEntity();
        node.traverse( *this );
    }
};

}  // namespace tire
