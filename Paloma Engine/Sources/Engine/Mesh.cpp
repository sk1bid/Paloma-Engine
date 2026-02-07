//
//  Mesh.cpp
//  Paloma Engine
//
//  Created by Artem on 19.01.2026.
//

#include "Mesh.hpp"

Submesh::Submesh(MTL::PrimitiveType primitiveType,
                 BufferView indexBuffer,
                 MTL::IndexType indexType,
                 NS::UInteger indexCount,
                 int materialIndex)
: primitiveType(primitiveType)
, indexBuffer(indexBuffer)
, indexType(indexType)
, indexCount(indexCount)
, materialIndex(materialIndex)
{}
