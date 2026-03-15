#pragma once
#include "BufferUtilites.hpp"
#include "Material.hpp"
#include <Foundation/Foundation.hpp>
#include <Metal/Metal.hpp>
#include <string>
#include <vector>

struct VertexFormat {
  uint32_t positionOffset = 0;
  uint32_t normalOffset = 16;
  uint32_t tangentOffset = 32;
  uint32_t texCoord0Offset = 48;
  uint32_t texCoord1Offset = UINT32_MAX;
  uint32_t colorsOffset = UINT32_MAX;
  uint32_t jointsOffset = UINT32_MAX;
  uint32_t weightsOffset = UINT32_MAX;
  uint32_t stride = 56;

  bool hasNormals() const { return normalOffset != UINT32_MAX; }
  bool hasTangents() const { return tangentOffset != UINT32_MAX; }
  bool hasTexCoords0() const { return texCoord0Offset != UINT32_MAX; }
  bool hasTexCoords1() const { return texCoord1Offset != UINT32_MAX; }
  bool hasColors() const { return colorsOffset != UINT32_MAX; }
  bool hasSkinning() const { return jointsOffset != UINT32_MAX; }
};

class Submesh {
public:
  Submesh(MTL::PrimitiveType primitiveType, BufferView indexBuffer,
          MTL::IndexType indexType, NS::UInteger indexCount, int materialIndex);

  const MTL::PrimitiveType primitiveType;
  const BufferView indexBuffer;
  const MTL::IndexType indexType;
  const NS::UInteger indexCount;
  int materialIndex;
};

class Mesh {
public:
  std::string name;
  std::vector<BufferView> vertexBuffers;
  NS::UInteger vertexCount = 0;
  VertexFormat vertexFormat;
  std::vector<Submesh> submeshes;
  std::vector<Paloma::MaterialHandle> materials;
  std::vector<simd_float4x4> inverseBindMatrices;
  std::vector<std::string> jointNames;
  std::vector<int>
      jointRemapping; // Maps glTF joint index to Ozz skeleton index
};
