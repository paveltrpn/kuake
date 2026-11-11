module;

#include <cassert>
#include <cstddef>
#include <vector>

export module mesh : arraysmesh;

import : mesh;
import : objmesh;

namespace tire {

// ============================================================================
// ======================= ArraysMesh =========================================
// ============================================================================

export struct ArraysMesh : Mesh {
    // Precondition: validateObjMesh( source ) must return success before construction,
    // otherwise out of bounds read occurs when normals or texcoords are missing.
    ArraysMesh( OBJMesh&& source )
        : Mesh{ source.name() } {
        const auto& sourceVertices = source.vertices();
        const auto& sourceNormals = source.vnormals();
        const auto& sourceTexCoords = source.txcoords();

        for ( const auto& triangle : source.indices() ) {
            for ( size_t corner = 0; corner < 3; ++corner ) {
                const auto vertexId = triangle.vertexIndex[corner];
                const auto normalId = triangle.normalIndex[corner];
                const auto texCoordId = triangle.texCoordIndex[corner];

                assert( normalId != -1 );
                assert( texCoordId != -1 );

                const auto vertexBase = static_cast<size_t>( vertexId * 3 );
                const auto normalBase = static_cast<size_t>( normalId * 3 );
                const auto texCoordBase = static_cast<size_t>( texCoordId * 2 );

                _vertices.push_back( sourceVertices[vertexBase + 0] );
                _vertices.push_back( sourceVertices[vertexBase + 1] );
                _vertices.push_back( sourceVertices[vertexBase + 2] );

                _vnormals.push_back( sourceNormals[normalBase + 0] );
                _vnormals.push_back( sourceNormals[normalBase + 1] );
                _vnormals.push_back( sourceNormals[normalBase + 2] );

                _txcoords.push_back( sourceTexCoords[texCoordBase + 0] );
                _txcoords.push_back( sourceTexCoords[texCoordBase + 1] );
            }
        }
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

private:
    std::vector<float> _vertices{};
    std::vector<float> _vnormals{};
    std::vector<float> _txcoords{};
};

}  // namespace tire
