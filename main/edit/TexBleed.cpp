// ============================================================================
//  TexBleed.cpp - el sangrado de la pintura de textura (ver TexBleed.h)
// ============================================================================
#include "edit/TexBleed.h"
#include "io/EditedTexture.h"
#include "objects/Objects.h"
#include "objects/Mesh.h"
#include "objects/Materials.h"
#include "objects/Textures.h"
#include "edit/WeightPaint.h"   // WeightPaintSelectedFaces: la misma seleccion del velo
#include <math.h>
#include <vector>

static std::vector<unsigned char> gCover;   // w*h: 1 = el texel esta adentro de alguna isla
static const TextureEditable* gCoverTex = 0;
static int gCoverW = 0, gCoverH = 0, gCoverN = 0;

int TexBleedMargin(const TextureEditable* te) {
    if (!te) return 0;
    const int side = te->w > te->h ? te->w : te->h;
    return 2 + side / 128;   // 64 -> 2, 256 -> 4, 1024 -> 10: lo que pide el ultimo mipmap que todavia se ve
}
int TexBleedCovered() { return gCoverN; }
const unsigned char* TexBleedCoverMask() { return gCover.empty() ? 0 : &gCover[0]; }

// las caras de las partes de 'm' que usan la textura 't', en el espacio de la textura
static void CoverMesh(Mesh* m, Texture* t, int w, int h) {
    if (!m || !m->uv || m->faces3d.empty()) return;
    for (size_t f = 0; f < m->faces3d.size(); f++) {
        const MeshFace& F = m->faces3d[f];
        const int n = (int)F.idx.size();
        if (n < 3 || F.mat < 0 || F.mat >= (int)m->materialsGroup.size()) continue;
        Material* mt = m->materialsGroup[(size_t)F.mat].material;
        if (!mt || mt->texture != t) continue;
        for (int k = 1; k + 1 < n; k++) {
            const int iv[3] = { F.idx[0], F.idx[(size_t)k], F.idx[(size_t)k + 1] };
            float U[3], V[3]; bool ok = true;
            for (int c = 0; c < 3; c++) {
                if (iv[c] < 0 || iv[c] >= m->vertexSize) { ok = false; break; }
                U[c] = m->uv[iv[c] * 2] * w; V[c] = m->uv[iv[c] * 2 + 1] * h;
            }
            if (!ok) continue;
            const float det = (U[1] - U[0]) * (V[2] - V[0]) - (U[2] - U[0]) * (V[1] - V[0]);
            if (fabsf(det) < 1e-9f) continue;
            int x0 = (int)floorf(fminf(U[0], fminf(U[1], U[2]))), x1 = (int)ceilf(fmaxf(U[0], fmaxf(U[1], U[2])));
            int y0 = (int)floorf(fminf(V[0], fminf(V[1], V[2]))), y1 = (int)ceilf(fmaxf(V[0], fmaxf(V[1], V[2])));
            if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x1 > w - 1) x1 = w - 1; if (y1 > h - 1) y1 = h - 1;
            for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) {
                const float px = x + 0.5f, py = y + 0.5f;
                const float b1 = ((px - U[0]) * (V[2] - V[0]) - (U[2] - U[0]) * (py - V[0])) / det;
                const float b2 = ((U[1] - U[0]) * (py - V[0]) - (px - U[0]) * (V[1] - V[0])) / det;
                if (b1 < -0.001f || b2 < -0.001f || b1 + b2 > 1.001f) continue;
                gCover[(size_t)y * w + x] = 1;
            }
        }
    }
}
static void CoverRec(Object* o, Texture* t, int w, int h, int depth) {
    if (!o || depth > 64) return;
    if (o->getType() == ObjectType::mesh) CoverMesh((Mesh*)o, t, w, h);
    for (size_t i = 0; i < o->Childrens.size(); i++) CoverRec(o->Childrens[i], t, w, h, depth + 1);
}

void TexBleedStrokeStart(TextureEditable* te) {
    gCoverTex = 0; gCoverN = 0;
    if (!te || !te->tex || te->w <= 0 || te->h <= 0) return;
    gCover.assign((size_t)te->w * te->h, 0);
    gCoverW = te->w; gCoverH = te->h;
    CoverRec(SceneCollection, te->tex, te->w, te->h, 0);
    for (size_t i = 0; i < gCover.size(); i++) gCoverN += gCover[i];
    if (gCoverN > 0) gCoverTex = te;   // (sin ninguna malla que la use: no hay islas, no hay sangrado)
}

void TexBleedAfterPass(TextureEditable* te, int* rect) {
    if (!te || te != gCoverTex || !rect || rect[0] < 0 || te->w != gCoverW || te->h != gCoverH) return;
    TexEditBleed(te, gCover, TexBleedMargin(te), rect);
}

// ---- "SOLO LO SELECCIONADO" ----
// marca en 'mask' los texels del triangulo UV (U, V en texels): su centro o alguna esquina adentro (el borde, entero)
static int MaskTriangle(std::vector<unsigned char>& mask, int w, int h, const float* U, const float* V) {
    const float det = (U[1] - U[0]) * (V[2] - V[0]) - (U[2] - U[0]) * (V[1] - V[0]);
    if (fabsf(det) < 1e-9f) return 0;
    int n = 0;
    int x0 = (int)floorf(fminf(U[0], fminf(U[1], U[2]))) - 1, x1 = (int)ceilf(fmaxf(U[0], fmaxf(U[1], U[2])));
    int y0 = (int)floorf(fminf(V[0], fminf(V[1], V[2]))) - 1, y1 = (int)ceilf(fmaxf(V[0], fmaxf(V[1], V[2])));
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > w - 1) x1 = w - 1;
    if (y1 > h - 1) y1 = h - 1;
    static const float kP[5][2] = { { 0.5f, 0.5f }, { 0.02f, 0.02f }, { 0.98f, 0.02f }, { 0.02f, 0.98f }, { 0.98f, 0.98f } };
    for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) {
        if (mask[(size_t)y * w + x]) continue;
        for (int q = 0; q < 5; q++) {
            const float px = x + kP[q][0], py = y + kP[q][1];
            const float b1 = ((px - U[0]) * (V[2] - V[0]) - (U[2] - U[0]) * (py - V[0])) / det;
            const float b2 = ((U[1] - U[0]) * (py - V[0]) - (px - U[0]) * (V[1] - V[0])) / det;
            if (b1 < -0.001f || b2 < -0.001f || b1 + b2 > 1.001f) continue;
            mask[(size_t)y * w + x] = 1; n++;
            break;
        }
    }
    return n;
}
int TexPaintSelectionMask(Mesh* m, const TextureEditable* te, std::vector<unsigned char>& mask) {
    if (!m || !te || te->w <= 0 || te->h <= 0) { mask.clear(); return 0; }
    const int w = te->w, h = te->h;
    mask.assign((size_t)w * h, 0);
    if (!m->uv) return 0;
    std::vector<char> sel; WeightPaintSelectedFaces(m, sel);
    int n = 0;
    for (size_t f = 0; f < m->faces3d.size() && f < sel.size(); f++) {
        if (!sel[f]) continue;
        const MeshFace& F = m->faces3d[f];
        const int nv = (int)F.idx.size();
        for (int k = 1; k + 1 < nv; k++) {
            const int iv[3] = { F.idx[0], F.idx[(size_t)k], F.idx[(size_t)k + 1] };
            float U[3], V[3]; bool ok = true;
            for (int c = 0; c < 3; c++) {
                if (iv[c] < 0 || iv[c] >= m->vertexSize) { ok = false; break; }
                U[c] = m->uv[iv[c] * 2] * w; V[c] = m->uv[iv[c] * 2 + 1] * h;
            }
            if (ok) n += MaskTriangle(mask, w, h, U, V);
        }
    }
    // LA MALLA GENERADA (el ESPEJO, la subdivision): sus triangulos de una cara seleccionada tambien (el espejo puede
    // llevar su propio UV). genTriSrc dice de que cara de la malla sale cada uno
    if (m->genValid && m->genFaces && m->genUV && (int)m->genTriSrc.size() * 3 == m->genFacesSize) {
        for (int k = 0; k + 2 < m->genFacesSize; k += 3) {
            const int src = m->genTriSrc[(size_t)(k / 3)];
            if (src < 0 || src >= (int)sel.size() || !sel[(size_t)src]) continue;
            float U[3], V[3]; bool ok = true;
            for (int c = 0; c < 3; c++) {
                const int v = (int)m->genFaces[k + c];
                if (v < 0 || v >= m->genVertexSize) { ok = false; break; }
                U[c] = m->genUV[v * 2] * w; V[c] = m->genUV[v * 2 + 1] * h;
            }
            if (ok) n += MaskTriangle(mask, w, h, U, V);
        }
    }
    return n;
}
