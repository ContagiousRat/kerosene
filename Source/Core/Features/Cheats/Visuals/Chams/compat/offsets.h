#pragma once

#include "Engine/Offsets/Offsets.h"

// Gelato mesh readers use MeshData::* aliases over FileMeshData.
namespace Offsets {
	namespace MeshData {
		inline const auto& VertexStart = FileMeshData::Vertices;
		inline const auto& VertexEnd = FileMeshData::VerticesEnd;
		inline const auto& FaceStart = FileMeshData::Faces;
		inline const auto& FaceEnd = FileMeshData::FacesEnd;
	}
}
