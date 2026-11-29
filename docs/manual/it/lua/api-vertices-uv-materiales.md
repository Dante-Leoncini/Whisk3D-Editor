# Vertici, UV e materiali

| Funzione | Cosa fa |
|---|---|
| `vertexCount(m)`, `vertexPos(m, i)`, `setVertexPos(m, i, x, y, z)` | Leggere e spostare i vertici uno per uno. |
| `setVertices(m, {i, x, y, z, ...})` | Spostare molti vertici in una volta (molto più veloce). |
| `vertexGroup(m, "grupo") → {índices}` | I vertici di un gruppo (chiamala una sola volta, in `start`). |
| `setVertexColor`, `setVerticesColor` | Colorare i vertici da codice. |
| `setVertexUV`, `scrollUV(m, du, dv)`, `copyUV` | Spostare le UV (acqua, nastri trasportatori…). |
| `setTextureB`, `setTextureMix`, `getTextureMix` | Mescolare due texture in un materiale. |
| `setMaterial(mat, prop, valore)`, `getMaterial(mat, prop)` | I numeri e le caselle di un materiale: `ior`, `transmission`, `alphaTest`, `roughness`, `metallic`, `alpha`, `emissionStrength`, `lineWidth`; caselle `lighting`, `indirectLight`, `vertexColor`, `filtering`, `repeat`, `reflection`, `lines`, `culling`, `ssr` (true/false). Gli stessi che anima la timeline. |
