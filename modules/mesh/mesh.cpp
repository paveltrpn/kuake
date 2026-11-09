
module;

#include <cassert>
#include <cstddef>
#include <expected>
#include <map>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

export module mesh : mesh;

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

// ============================================================================
// ======================= IndexedMesh ========================================
// ============================================================================

export struct IndexedMesh : Mesh {
    // Precondition: validateObjMesh( source ) must return success before construction,
    // otherwise out of bounds read occurs when normals or texcoords are missing.
    IndexedMesh( OBJMesh&& source )
        : Mesh{ source.name() } {
        const auto& sourceVertices = source.vertices();
        const auto& sourceNormals = source.vnormals();
        const auto& sourceTexCoords = source.txcoords();

        auto unique = std::map<std::tuple<int, int, int>, int>{};

        for ( const auto& triangle : source.indices() ) {
            for ( size_t corner = 0; corner < 3; ++corner ) {
                const auto vertexId = triangle.vertexIndex[corner];
                const auto normalId = triangle.normalIndex[corner];
                const auto texCoordId = triangle.texCoordIndex[corner];

                assert( normalId != -1 );
                assert( texCoordId != -1 );

                const auto cornerKey = std::make_tuple( vertexId, normalId, texCoordId );
                const auto found = unique.find( cornerKey );

                if ( found != unique.end() ) {
                    _indices.push_back( found->second );
                } else {
                    const auto uniqueId = static_cast<int>( unique.size() );

                    unique.emplace( cornerKey, uniqueId );
                    _indices.push_back( uniqueId );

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

    [[nodiscard]] auto indices() const -> const std::vector<int>& {
        //
        return _indices;
    }

private:
    std::vector<float> _vertices{};
    std::vector<float> _vnormals{};
    std::vector<float> _txcoords{};
    std::vector<int> _indices{};
};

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
