#pragma once

// Orden de capas de VertexAnimDeleteLayer.
enum MeshKeyLayer { MeshKeyPositions, MeshKeyUV, MeshKeyNormals, MeshKeyAll };
enum MeshKeyOperation { MeshKeyInsert, MeshKeyDelete, MeshKeyClear };

void EditMeshKeyframes(MeshKeyOperation operation, MeshKeyLayer layer);
