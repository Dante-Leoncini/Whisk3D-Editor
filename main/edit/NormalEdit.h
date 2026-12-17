#pragma once
#include "math/Vector3.h"
#include <vector>

class Mesh;
struct Quaternion;

// Herramienta de Edit Mode. Comparte la seleccion y el transform de malla.
enum { NormalEditModeItem = 1001, NormalEditInvertItem, NormalEditAverageItem };
extern float normalEditLength;
bool NormalEditActive();
void NormalEditSet(bool enabled);
void NormalEditSync();
bool NormalEditBegin();
bool NormalEditRotating();
bool NormalEditPreviewing();
void NormalEditRotate(const Quaternion& worldRotation);
void NormalEditFinish(bool accept);

enum NormalOperation { NormalRecalculate, NormalInvert, NormalAverage };
void NormalEditApply(NormalOperation operation);
bool NormalEditCopy(Vector3& direction);
void NormalEditPaste(const Vector3& direction);
bool NormalEditAngles(Vector3& degrees, bool* cancelled = NULL);
void NormalEditSetAngles(const Vector3& degrees, bool gesture);
void NormalEditReleaseAngles();
struct NormalGuide {
    Vector3 start, end;
    int element, face; // face == -1 para la normal promedio del elemento
    bool selected;
};
class Viewport3D;
void NormalEditGuides(std::vector<NormalGuide>& guides);
bool NormalEditCenter(Vector3& worldCenter);
bool NormalGuideAt(Viewport3D* vp, int mx, int my, NormalGuide& hit);
void NormalGuideSelect(const NormalGuide& guide, bool extend);
void NormalGuideReset();
// Parte por esquina de un paso de seleccion de la jaula. Solo se guarda en este modo.
struct NormalGuideHistory {
    int mode;
    std::vector<std::size_t> scope, chosen;
    std::vector<int> averages;
    NormalGuideHistory();
    void Exchange(Mesh* mesh);
};
void NormalEditDraw();
