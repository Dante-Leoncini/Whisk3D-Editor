#include "GeometryUI.h"
#include "w3dGraphics.h"
#include "objects/Textures.h"
#include "WhiskUI/theme/colors.h"
#include "WhiskUI/core/UI.h"

// Sprites y primitivas de UI

const GLshort pointVertex[3] = {0, 0, 0};

const int LineLightVertexSize = 2 * 3;
const int LineEdgeSize = 1 * 2;

GLfloat LineLightVertex[LineLightVertexSize] = {
    0.0f, 0.0f, 0.0f,
    0.0f, -3.0f, 0.0f,
};

GLfloat lineUV[4] = {
    0.0f,  0.0f,
    0.0f,  0.0f
};

const GLushort LineEdge[2] = {
    0, 1
};

const int Cursor3DVertexSize = 12 * 3;
const int Cursor3DEdgesSize = 6 * 2;

const GLfloat Cursor3DVertices[Cursor3DVertexSize] = {
    0.0f,  0.0f, -0.75f/2,
    0.0f,  0.0f, -0.225f/2,
    0.0f,  0.0f,  0.75f/2,
    0.0f,  0.0f,  0.225f/2,
    0.0f, -0.75f/2,  0.0f,
    0.0f, -0.225f/2, 0.0f,
    0.0f,  0.75f/2,  0.0f,
    0.0f,  0.225f/2, 0.0f,
    -0.75f/2,  0.0f, 0.0f,
    -0.225f/2, 0.0f, 0.0f,
    0.75f/2,  0.0f, 0.0f,
    0.225f/2, 0.0f, 0.0f,
};

const GLushort Cursor3DEdges[Cursor3DEdgesSize] = {
    0, 1,
    2, 3,
    4, 5,
    6, 7,
    8, 9,
    10,11
};

// El mismo sprite, tamano y color se usan en las tres vistas.
void W3dDrawCursorSprite() {
    if (Textures.size() <= 2 || !Textures[2]) return;
    namespace gfx = w3dEngine;
    gfx::Enable(gfx::Texture2D);
    gfx::Enable(gfx::Blend);
    gfx::Enable(gfx::PointSprite);
    gfx::PointSize(16 * GlobalScale);
    gfx::VertexPointer3s(0, pointVertex);
    gfx::BindTexture(Textures[2]->iID);
#ifndef W3D_SYMBIAN
    gfx::TexFilter(false);
#endif
    gfx::PointSpriteCoordReplace(true);
    SetColorID(ColorID::accent);
    gfx::DrawPoints(1);
    gfx::PointSpriteCoordReplace(false);
    gfx::Disable(gfx::PointSprite);
    gfx::Disable(gfx::Texture2D);
    gfx::Disable(gfx::Blend);
}

void W3dDrawCursor2D(float x, float y) {
    namespace gfx = w3dEngine;
    gfx::PushMatrix();
    gfx::Translatef(x, y, 0.0f);
    const bool blend = gfx::IsEnabled(gfx::Blend);
    W3dDrawCursorSprite();
    if (blend) gfx::Enable(gfx::Blend);
    else gfx::Disable(gfx::Blend);
    const float outer = 15.0f * GlobalScale, inner = 5.0f * GlobalScale;
    const float lines[] = {
        -outer, 0, -inner, 0, inner, 0, outer, 0,
        0, -outer, 0, -inner, 0, inner, 0, outer
    };
    gfx::LineWidth(2.0f);
    SetColorID(ColorID::grayUI);
    gfx::VertexPointer2f(0, lines);
    gfx::DrawLines(8);
    gfx::PopMatrix();
}
