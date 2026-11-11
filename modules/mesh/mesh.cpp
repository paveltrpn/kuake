module;

#include <string>

export module mesh : mesh;

namespace tire {

// ============================================================================
// ======================= Mesh ===============================================
// ============================================================================

export struct Mesh {
    Mesh( const std::string& name )
        : _name{ name } {
    }

    Mesh( const Mesh& other ) = delete;
    Mesh( Mesh&& other ) = delete;
    auto operator=( const Mesh& other ) -> Mesh& = delete;
    auto operator=( Mesh&& other ) -> Mesh& = delete;

    virtual ~Mesh() = 0;

    [[nodiscard]] auto name() -> std::string {
        //
        return _name;
    }

protected:
    std::string _name{};
};

// Defaulted pure virtual destructor enforce make this class abstract.
Mesh::~Mesh() = default;

}  // namespace tire
