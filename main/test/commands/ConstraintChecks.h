#pragma once

#include "objects/Objects.h"
#include "objects/CameraBase.h"
#include "w3dlog.h"
#include <cmath>

// ---------------------------------------------------------------------------
//  AYUDA COMPARTIDA DE LOS TESTS DE EVALUACION DE CONSTRAINTS (conseval .. consescala).
//
//  Un constraint NO escribe ningun campo del objeto: lo unico observable es la MATRIZ que
//  sale de GetMatrix / GetWorldMatrix. Por eso todos estos tests comparan matrices, y lo
//  hacen por partes: la 3x3 (la orientacion) y la traslacion aparte. Comparar quaternions a
//  mano se equivoca sola, porque q y -q son la MISMA rotacion y el que compara componente a
//  componente ve una diferencia que no existe.
// ---------------------------------------------------------------------------
struct W3dConstraintTest {
    static bool Near(float a, float b, float tol) { float d = a - b; return (d < 0 ? -d : d) <= tol; }
    static bool IsNan(float v) { return !(v == v); }          // sin isnan: el Core es C++03
    static bool MatFinite(const Matrix4& m) {
        for (int i = 0; i < 16; i++) if (IsNan(m.m[i])) return false;
        return true;
    }
    static bool EqualMatExact(const Matrix4& a, const Matrix4& b) {   // BIT A BIT, los 16 floats
        for (int i = 0; i < 16; i++) if (a.m[i] != b.m[i]) return false;
        return true;
    }
    static bool MatNear(const Matrix4& a, const Matrix4& b, float tol) {
        for (int i = 0; i < 16; i++) if (!Near(a.m[i], b.m[i], tol)) return false;
        return true;
    }
    // solo la parte lineal: la orientacion, sin la traslacion
    static bool Rot3x3Near(const Matrix4& a, const Matrix4& b, float tol) {
        static const int idx[9] = { 0,1,2, 4,5,6, 8,9,10 };
        for (int i = 0; i < 9; i++) if (!Near(a.m[idx[i]], b.m[idx[i]], tol)) return false;
        return true;
    }
    static Vector3 Translation(const Matrix4& m) { return Vector3(m.m[12], m.m[13], m.m[14]); }
    // bindea una vista: los tests no tienen viewport, asi que hacen lo MISMO que hace el
    // viewport antes de dibujar (una llamada a W3dViewBind y nada mas).
    static void Bind(const Vector3& pos, float pitch, float yaw, float roll) {
        CameraBase cam;
        cam.pos = pos;
        cam.rot = Quaternion::FromEulerYXZ(pitch, yaw, roll);
        W3dViewBind(cam);
    }
    // el euler YXZ (pitch, yaw, roll) de la orientacion de una matriz: son los MISMOS angulos
    // con los que se construye el billboard, o sea que se puede leer "cuanto giro" directo.
    static Vector3 EulerOf(const Matrix4& m) {
        Quaternion q;
        if (!W3dMatrixQuat(m, q)) return Vector3(0, 0, 0);
        return q.ToEulerYXZ();
    }
    // LA FORMULA VIEJA, copiada tal cual del RenderObject del objeto Constraint (ya dado de
    // baja; vivia en main/objects/Constraint.cpp). Es el contrato de la migracion: con influencia 100 el billboard nuevo tiene
    // que dar EXACTAMENTE esto, o los billboards y los coleccionables de la escena se ven distinto.
    static Quaternion OldBillboard(const Vector3& forward, bool useHorizontal, bool usePitch) {
        float pitchAngle = 0.0f, horizAngle = 0.0f;
        if (useHorizontal) {
            Vector3 forwardXZ = Vector3(forward.x, 0, forward.z).Normalized();
            horizAngle = atan2f(forwardXZ.x, forwardXZ.z) * (180.0f / M_PI);
        }
        if (usePitch) pitchAngle = asinf(forward.y) * (180.0f / M_PI);
        return Quaternion::FromEulerYXZ(-pitchAngle, horizAngle, 0.0f);
    }
    // los BYTES de un archivo. Los tests de la familia "hornea" (conshornea / consexport)
    // comparan ARCHIVOS y no campos, porque la unica prueba honesta de que la camara no se
    // metio adentro es que dos guardados hechos con VISTAS DISTINTAS den lo mismo. Se puede
    // comparar byte a byte porque el .w3d escribe fecha FIJA en el zip a proposito
    // (io/W3dZip.cpp:231) y ni el glTF ni el .obj llevan fecha.
    static bool Bytes(const std::string& path, std::vector<unsigned char>& out) {
        out.clear();
        FILE* f = fopen(path.c_str(), "rb");
        if (!f) return false;
        unsigned char buf[4096];
        size_t n;
        while ((n = fread(buf, 1, sizeof(buf), f)) > 0) out.insert(out.end(), buf, buf + n);
        fclose(f);
        return !out.empty();
    }
    // cuantas lineas del ring del log contienen 'aguja' (los avisos tienen que darse UNA vez,
    // no una por frame: el evaluador corre por objeto, por vista y por frame)
    static int LinesContaining(const char* needle) {
        int n = 0;
        for (int i = 0; i < w3dLogRingCount(); i++)
            if (std::string(w3dLogRingLine(i)).find(needle) != std::string::npos) n++;
        return n;
    }
};
