# Vértices, UV e materiais

| Função | O que faz |
|---|---|
| `vertexCount(m)`, `vertexPos(m, i)`, `setVertexPos(m, i, x, y, z)` | Ler e mover vértices um por um. |
| `setVertices(m, {i, x, y, z, ...})` | Mover muitos vértices de uma vez (muito mais rápido). |
| `vertexGroup(m, "grupo") → {índices}` | Os vértices de um grupo (chame-a uma única vez, em `start`). |
| `setVertexColor`, `setVerticesColor` | Pintar vértices por código. |
| `setVertexUV`, `scrollUV(m, du, dv)`, `copyUV` | Mover as UV (água, esteiras transportadoras…). |
| `setTextureB`, `setTextureMix`, `getTextureMix` | Misturar duas texturas em um material. |
| `setMaterial(mat, prop, valor)`, `getMaterial(mat, prop)` | Os números e caixas de seleção de um material: `ior`, `transmission`, `alphaTest`, `roughness`, `metallic`, `alpha`, `emissionStrength`, `lineWidth`; caixas `lighting`, `indirectLight`, `vertexColor`, `filtering`, `repeat`, `reflection`, `lines`, `culling`, `ssr` (true/false). Os mesmos que a linha do tempo anima. |
