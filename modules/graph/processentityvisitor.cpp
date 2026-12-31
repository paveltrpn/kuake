module;

#include <vulkan/vulkan.h>

export module graph : processentityvisitor;

import algebra;
import pipeline;
import models;

import : visitor;
import : matrixstack;

namespace tire {

// Traverse trough Entity nodes and upadte entity related data for
// correct rendering.

export struct ProcessEntityVisitor final : public Visitor {
public:
};

}  // namespace tire
