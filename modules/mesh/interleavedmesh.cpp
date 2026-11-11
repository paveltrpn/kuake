module;

#include <cassert>
#include <cstddef>
#include <vector>

export module mesh : interleavedmesh;

import : mesh;
import : objmesh;

namespace tire {

// ============================================================================
// ======================= InterleavedMesh ====================================
// ============================================================================

export struct InterleavedMesh : Mesh {
    // Precondition: validateObjMesh( source ) must return success before construction,
    // otherwise out of bounds read occurs when normals or texcoords are missing.
    InterleavedMesh( OBJMesh&& source )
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

                _mesh.push_back( sourceVertices[vertexBase + 0] );
                _mesh.push_back( sourceVertices[vertexBase + 1] );
                _mesh.push_back( sourceVertices[vertexBase + 2] );

                _mesh.push_back( sourceNormals[normalBase + 0] );
                _mesh.push_back( sourceNormals[normalBase + 1] );
                _mesh.push_back( sourceNormals[normalBase + 2] );

                _mesh.push_back( sourceTexCoords[texCoordBase + 0] );
                _mesh.push_back( sourceTexCoords[texCoordBase + 1] );
            }
        }
    }

    [[nodiscard]] auto mesh() const -> const std::vector<float>& {
        //
        return _mesh;
    }

private:
    std::vector<float> _mesh{};
};

}  // namespace tire
