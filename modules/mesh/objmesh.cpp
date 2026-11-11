module;

#include <expected>
#include <string>
#include <utility>
#include <vector>

export module mesh : objmesh;

import : mesh;

namespace tire {

// ============================================================================
// ======================= ObjFileTriangleIndices =============================
// ============================================================================

export struct ObjFileTriangleIndices {
    int vertexIndex[3];
    int normalIndex[3];
    int texCoordIndex[3];
};

// ============================================================================
// ======================= OBJMesh ============================================
// ============================================================================

export struct OBJMesh : Mesh {
    OBJMesh( std::string name, std::vector<float> vertices, std::vector<float> vnormals, std::vector<float> txcoords,
             std::vector<ObjFileTriangleIndices> indices )
        : Mesh( name )
        , _vertices{ std::move( vertices ) }
        , _vnormals{ std::move( vnormals ) }
        , _txcoords{ std::move( txcoords ) }
        , _indices{ std::move( indices ) } {
    }

    [[nodiscard]] auto vertices() const -> const std::vector<float>& {
        //
        return _vertices;
    }

    [[nodiscard]] auto vnormals() const -> const std::vector<float>& {
        //
        return _vnormals;
    }

    [[nodiscard]] auto txcoords() const -> const std::vector<float>& {
        //
        return _txcoords;
    }

    [[nodiscard]] auto indices() const -> const std::vector<ObjFileTriangleIndices>& {
        //
        return _indices;
    }

private:
    std::vector<float> _vertices{};
    std::vector<float> _vnormals{};
    std::vector<float> _txcoords{};
    std::vector<ObjFileTriangleIndices> _indices{};
};

export [[nodiscard]] auto validateObjMesh( const OBJMesh& source ) -> std::expected<void, std::string> {
    for ( const auto& triangle : source.indices() ) {
        for ( size_t corner = 0; corner < 3; ++corner ) {
            if ( triangle.normalIndex[corner] == -1 ) {
                return std::unexpected( "mesh: OBJMesh has no normals to expand" );
            }

            if ( triangle.texCoordIndex[corner] == -1 ) {
                return std::unexpected( "mesh: OBJMesh has no texcoords to expand" );
            }
        }
    }

    return {};
}

}  // namespace tire
