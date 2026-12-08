// ============================================================================
//  W3dFalloff: la curva de caida de una herramienta con radio. Ver W3dFalloff.h
//  para el contrato. C++03 (compila en Symbian).
// ============================================================================
#include "edit/W3dFalloff.h"
#include <math.h>   // sqrtf
#include <algorithm>

// nombres EN EL ORDEN del enum (claves de traduccion; T() les da el idioma)
static const char* kNames[FoTotal] = {
    "Custom", "Smooth", "Smoother", "Sphere", "Root",
    "Sharp", "Linear", "Sharper", "Inverse Square", "Constant"
};
// icono del skin por tipo. Tres COMPARTEN arte con su pariente porque la curva se dibuja
// igual a 10x10 px y un icono casi-identico se lee peor que uno repetido: Smooth usa el de
// Smoother, Sharper el de Sharp y Inverse Square el de Sphere (las dos son convexas, caen
// despacio y despues de golpe). "" = sin arte -> el item cae a texto solo.
// Agregar arte = tirar el png en res/Skins/Whisk3D/atlas/icons/ con este nombre,
// sumarlo al enum IconType (WhiskUI/draw/icons.h) y poner el nombre aca.
static const char* kIcons[FoTotal] = {
    "falloff_custom",   // Custom
    "falloff_smoother", // Smooth        (comparte con Smoother)
    "falloff_smoother", // Smoother
    "falloff_sphere",   // Sphere
    "falloff_root",     // Root
    "falloff_sharp",    // Sharp
    "falloff_linear",   // Linear
    "falloff_sharp",    // Sharper       (comparte con Sharp)
    "falloff_sphere",   // Inverse Square(comparte con Sphere)
    "falloff_constant"  // Constant
};

const char* W3dFalloffName(int type) {
    return (type >= 0 && type < FoTotal) ? kNames[type] : "";
}
const char* W3dFalloffIcon(int type) {
    return (type >= 0 && type < FoTotal) ? kIcons[type] : "";
}

W3dFalloff::W3dFalloff() : defaultSegment(CurveSegmentBezier), bezier(false) {
    type = FoSmooth;   // el que tenia clavado el pincel antes de que esto existiera
    CurveDefault();
}

void W3dFalloff::CurveDefault() {
    points.clear();
    points.push_back(W3dFalloffPoint(0.0f, 1.0f)); // centro: intensidad completa
    points.push_back(W3dFalloffPoint(1.0f, 0.0f)); // borde: cero
}

// ---------------------------------------------------------------------------
//  Evaluacion
// ---------------------------------------------------------------------------
// Todos los presets se escriben sobre s = 1 - t (s = 1 en el CENTRO), que es como
// se leen de corrido: "s" es cuanto queda de pincel. Son las curvas de caida
// clasicas (smoothstep, smootherstep, esfera, raiz, cuadratica, lineal, cuarta,
// cuadrado inverso, constante), con los nombres con que las conoce cualquiera
// que haya pintado pesos.
static float EvalPreset(int type, float t) {
    const float s = 1.0f - t;
    switch (type) {
        case FoSmooth:     return s * s * (3.0f - 2.0f * s);
        case FoSmoother:   return s * s * s * (s * (s * 6.0f - 15.0f) + 10.0f);
        case FoSphere:     return sqrtf(2.0f * s - s * s);
        case FoRoot:       return sqrtf(s);
        case FoSharp:      return s * s;
        case FoLinear:     return s;
        case FoSharper:    return s * s * s * s;
        case FoInvSquare:  return s * (2.0f - s);
        case FoConstant:   return 1.0f;   // sin caida: todo el radio a full
    }
    return s;
}

// curva custom: hermite entre los dos puntos que rodean a x, con las tangentes
// sacadas de los vecinos (Catmull-Rom). Da una curva suave que PASA por todos los
// puntos, que es lo que se espera al arrastrarlos. En los extremos la tangente se
// toma del unico lado que hay (sin inventar puntos fantasma afuera del 0..1).
static float EvalCurve(const std::vector<W3dFalloffPoint>& p, float x) {
    const int n = (int)p.size();
    if (n == 0) return 0.0f;
    if (n == 1) return p[0].y;
    if (x <= p[0].x) return p[0].y;                    // antes del primero: plano
    if (x >= p[n-1].x) return p[n-1].y;                // despues del ultimo: plano

    int i = 0;                                          // tramo [i, i+1] que contiene x
    while (i < n - 2 && x > p[i+1].x) i++;
    const float x0 = p[i].x, y0 = p[i].y;
    const float x1 = p[i+1].x, y1 = p[i+1].y;
    const float dx = x1 - x0;
    if (dx <= 1e-6f) return y1;                         // dos puntos pegados: sin tramo
    const float u = (x - x0) / dx;

    // tangentes (en unidades de y por tramo) de Catmull-Rom
    const float yPrev = (i > 0)     ? p[i-1].y : y0;
    const float yNext = (i+2 < n)   ? p[i+2].y : y1;
    const float m0 = 0.5f * (y1 - yPrev);
    const float m1 = 0.5f * (yNext - y0);

    const float u2 = u * u, u3 = u2 * u;
    float y = (2.0f*u3 - 3.0f*u2 + 1.0f) * y0
            + (u3 - 2.0f*u2 + u)         * m0
            + (-2.0f*u3 + 3.0f*u2)       * y1
            + (u3 - u2)                  * m1;
    return y;
}

static float Clamp(float v, float lo, float hi) { return (std::max)(lo, (std::min)(hi, v)); }

int W3dFalloff::SegmentMode(int i) const {
    return points[i].segment < 0 ? defaultSegment : points[i].segment;
}

bool W3dFalloff::HasHandle(int i, int side) const {
    const int seg = i - (side == 0 ? 1 : 0);
    return bezier && seg >= 0 && seg + 1 < (int)points.size() && SegmentMode(seg) == CurveSegmentBezier;
}

void W3dFalloff::SetHandleMode(int i, int mode) {
    W3dFalloffPoint& p = points[i];
    if (mode == p.handleMode) return;
    for (int side = 0; side < 2; ++side) {
        float x, y;
        HandlePosition(i, side, x, y);
        p.handles[side].dx = x - p.x;
        p.handles[side].dy = y - p.y;
        p.handles[side].manual = mode == CurveHandleFree || mode == CurveHandleAligned;
    }
    p.handleMode = mode;
    if (mode == CurveHandleAligned) {
        const int side = HasHandle(i, 1) ? 1 : 0;
        MoveHandle(i, side, p.x + p.handles[side].dx, p.y + p.handles[side].dy);
    }
}

void W3dFalloff::HandlePosition(int i, int side, float& x, float& y) const {
    const W3dFalloffPoint& p = points[i];
    const int next = i + (side == 0 ? -1 : 1);
    x = p.x;
    y = p.y;
    if (next < 0 || next >= (int)points.size()) return;
    const W3dFalloffPoint& q = points[next];
    const float lo = (std::min)(p.x, q.x), hi = (std::max)(p.x, q.x);
    const W3dCurveHandle& handle = p.handles[side];
    if (handle.manual) {
        x = Clamp(p.x + handle.dx, lo, hi);
        y = Clamp(p.y + handle.dy, 0, 1);
        return;
    }
    const float dx = (q.x - p.x) / 3.0f;
    float slope = q.x != p.x ? (q.y - p.y) / (q.x - p.x) : 0.0f;
    if (p.handleMode != CurveHandleVector && i > 0 && i + 1 < (int)points.size()) {
        const W3dFalloffPoint& l = points[i - 1];
        const W3dFalloffPoint& r = points[i + 1];
        const float left = p.x - l.x, right = r.x - p.x;
        slope = 0.0f;
        if (left > 0 && right > 0) {
            const float a = (p.y - l.y) / left, b = (r.y - p.y) / right;
            const float w1 = 2 * right + left, w2 = right + 2 * left;
            if (a * b > 0) slope = (w1 + w2) / (w1 / a + w2 / b);
        }
    }
    x = p.x + dx;
    y = Clamp(p.y + dx * slope, 0, 1);
}

void W3dFalloff::MoveHandle(int i, int side, float x, float y) {
    W3dFalloffPoint& p = points[i];
    const int next = i + (side == 0 ? -1 : 1);
    if (next < 0 || next >= (int)points.size()) return;
    const float other = points[next].x;
    W3dCurveHandle& handle = p.handles[side];
    handle.dx = Clamp(x, (std::min)(p.x, other), (std::max)(p.x, other)) - p.x;
    handle.dy = Clamp(y, 0, 1) - p.y;
    handle.manual = true;
    if (p.handleMode == CurveHandleAligned && HasHandle(i, 1 - side)) {
        W3dCurveHandle& opposite = p.handles[1 - side];
        const float length = sqrtf(handle.dx * handle.dx + handle.dy * handle.dy);
        if (length > 1e-6f) {
            const float scale = sqrtf(opposite.dx * opposite.dx + opposite.dy * opposite.dy) / length;
            opposite.dx = -handle.dx * scale;
            opposite.dy = -handle.dy * scale;
            opposite.manual = true;
        }
    } else if (p.handleMode != CurveHandleAligned) p.handleMode = CurveHandleFree;
}

static float Cubic(float a, float b, float c, float d, float t) {
    const float s = 1 - t;
    return s*s*(s*a + 3*t*b) + t*t*(3*s*c + t*d);
}

static float EvalBezier(const W3dFalloff& curve, float x) {
    const std::vector<W3dFalloffPoint>& points = curve.points;
    if (points.empty()) return x;
    if (x <= points.front().x) return points.front().y;
    if (x >= points.back().x) return points.back().y;
    size_t i = 0;
    while (i + 2 < points.size() && x >= points[i + 1].x) ++i;
    const W3dFalloffPoint& a = points[i];
    const W3dFalloffPoint& b = points[i + 1];
    if (b.x <= a.x) return b.y;
    const float linear = (x - a.x) / (b.x - a.x);
    const int mode = curve.SegmentMode((int)i);
    if (mode == CurveSegmentConstant) return a.y;
    if (mode == CurveSegmentLinear) return a.y + (b.y - a.y) * linear;
    if (mode == CurveSegmentCardinal || mode == CurveSegmentBSpline) {
        const float p = i ? points[i - 1].y : a.y;
        const float q = i + 2 < points.size() ? points[i + 2].y : b.y;
        const float t = linear, t2 = t * t, t3 = t2 * t;
        if (mode == CurveSegmentCardinal)
            return a.y + (b.y - a.y) * (3*t2 - 2*t3) +
                0.5f * ((b.y - p) * (t3 - 2*t2 + t) + (q - a.y) * (t3 - t2));
        return ((i ? p : 2*a.y - b.y) * (1 - 3*t + 3*t2 - t3) + a.y * (4 - 6*t2 + 3*t3) +
                b.y * (1 + 3*t + 3*t2 - 3*t3) + (i + 2 < points.size() ? q : 2*b.y - a.y) * t3) / 6;
    }
    float ax, ay, bx, by;
    curve.HandlePosition((int)i, 1, ax, ay);
    curve.HandlePosition((int)i + 1, 0, bx, by);
    float t = linear;
    if (a.handles[1].manual || b.handles[0].manual) {
        // Invert the Bezier's X coordinate. Both controls stay inside the interval.
        float lo = 0.0f, hi = 1.0f;
        for (int k = 0; k < 16; ++k) {
            t = (lo + hi) * 0.5f;
            if (Cubic(a.x, ax, bx, b.x, t) < x) lo = t; else hi = t;
        }
    }
    return Cubic(a.y, ay, by, b.y, t);
}

float W3dFalloff::Eval(float t) const {
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    float f = bezier ? EvalBezier(*this, t) : (type == FoCustom) ? EvalCurve(points, t) : EvalPreset(type, t);
    // el hermite puede pasarse de 0..1 entre puntos muy verticales: se clampea aca
    // (una sola vez) para que NINGUN caller tenga que desconfiar del resultado.
    if (f < 0.0f) f = 0.0f;
    if (f > 1.0f) f = 1.0f;
    return f;
}

// ---------------------------------------------------------------------------
//  Edicion de la curva custom (la usa el popup; tambien el harness de tests)
// ---------------------------------------------------------------------------
static float Clamp01(float v) { return (v < 0.0f) ? 0.0f : (v > 1.0f) ? 1.0f : v; }

int W3dFalloff::CurveAdd(float x, float y) {
    x = Clamp01(x); y = Clamp01(y);
    size_t i = 0;
    while (i < points.size() && points[i].x < x) i++;
    W3dFalloffPoint point(x, y);
    if (i && i < points.size()) point.segment = points[i - 1].segment;
    points.insert(points.begin() + i, point);
    return (int)i;
}

void W3dFalloff::CurveDelete(int i) {
    // con menos de 2 puntos no hay curva que evaluar, y borrar un EXTREMO deja la
    // curva sin arranque o sin final (plana a partir de ahi): se prohiben los dos.
    if (points.size() <= 2) return;
    if (i <= 0 || i >= (int)points.size() - 1) return;
    points.erase(points.begin() + i);
}

void W3dFalloff::CurveMove(int i, float x, float y) {
    if (i < 0 || i >= (int)points.size()) return;
    x = Clamp01(x); y = Clamp01(y);
    // los puntos no se pasan de sus vecinos: la curva SIEMPRE queda ordenada por x
    // (Eval asume eso). Los extremos quedan clavados en x=0 y x=1: si se pudieran
    // mover en x, la curva dejaria de cubrir todo el radio.
    if (i == 0) x = 0.0f;
    else if (i == (int)points.size() - 1) x = 1.0f;
    else {
        const float lo = points[i-1].x, hi = points[i+1].x;
        const float pad = (std::min)(0.001f, (hi - lo) * 0.5f);
        x = Clamp(x, lo + pad, hi - pad);
    }
    points[i].x = x;
    points[i].y = y;
}

int W3dFalloff::NearCurve(float x, float y, float radius) const {
    int best = -1;
    float bestD2 = radius * radius;
    for (size_t i = 0; i < points.size(); i++) {
        const float dx = points[i].x - x, dy = points[i].y - y;
        const float d2 = dx * dx + dy * dy;
        if (d2 <= bestD2) { bestD2 = d2; best = (int)i; }
    }
    return best;
}
