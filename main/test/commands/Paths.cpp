#include "Helpers.h"
#include "WhiskUI/widgets/PopupMenu.h"
#include "test/W3dScript.h"
#include "W3dLang.h"
#include <cmath>
#include "objects/Objects.h"
#include "objects/Mesh.h"
#include "render/RenderOptions.h"
#include "objects/EditMesh.h"
#include "ViewPorts/LayoutInput.h"
#include "ViewPorts/ViewPort3D.h"
#include "objects/Curve.h"
#include "objects/Camera.h"
#include <SDL2/SDL.h>
#include "objects/ObjectMode.h"
#include "Undo.h"
#include "variables.h"
#include <sstream>
#include <cstdio>

bool ScriptPathsCmd(const std::string& cmd, std::istringstream& ss, std::string& err, bool& handled) {
    handled = true;
    // ======================================================================
    //  CURVAS BEZIER / POLY (objects/Curve.h; la edicion con manijas en LayoutInput.cpp). Todo el bloque:
    //    beztess                     la teselacion contra la Bezier cubica ANALITICA + Evaluate/Length +
    //                                las manijas Auto / Vector / Aligned (los valores de referencia)
    //    bezadd <bezier|circle|path> Add > Curve > ... (la misma funcion del menu, con su undo)
    //    bezinfo                     imprime las splines de la curva activa (puntos, manijas, tipos, seleccion)
    //    bezsel <s> <p> <left|point|right> [add]   elige un vertice del proxy de edicion, como el click
    //    bezop <extrude|subdivide|delverts|delsegs|cyclic|switch|segment|duplicate|handle <auto|vector|aligned|free|toggle>|
    //          type <poly|bezier>>   una op de Edit Mode por la misma puerta que el menu Curve / las teclas
    //    bezshape <bevelDepth> <bevelRes> <extrude> <caps 0|1>   la forma de la curva activa (tubo / cinta)
    //    bezclick <s> <p> <left|point|right> [shift]   CLICK DE VERDAD (eventos SDL) sobre ese vertice en la vista
    //    bezdrag <dx> <dy>           mueve el mouse (evento SDL) dx,dy pixeles desde el ultimo bezclick/bezdrag
    //    bezsnap                     guarda las splines de la curva activa (para 'bezexpect same|differs')
    //    bezexpect <selcount n | points s n | splines n | cyclic s 0|1 | type s p left|right auto|vector|aligned|free |
    //               aligned s p | pos s p left|point|right x y z [tol] | same | differs | menu "<titulo>">   ASSERTS
    //    bezedit / bezops / bezsave / bezmesh / bezrail: escenarios completos (asserts adentro)
    // ======================================================================
    if (cmd == "beztess" || cmd == "bezadd" || cmd == "bezinfo" || cmd == "bezsel" || cmd == "bezop" || cmd == "bezshape" ||
        cmd == "bezclick" || cmd == "bezdrag" || cmd == "bezsnap" || cmd == "bezexpect" ||
        cmd == "bezedit" || cmd == "bezops" || cmd == "bezsave" || cmd == "bezmesh" || cmd == "bezrail") {
        // (las puertas del editor que se ejercitan: LayoutInput.cpp)
        extern Curve* LayoutCurveInEdit(); extern bool LayoutCurveBezSync(); extern void LayoutCurveOp(int);
        extern void AddBezierCurve(); extern void AddBezierCircle(); extern void AddPath(); extern Curve* AddBezierCurveObj();
        extern bool LayoutConvertCurveToMesh(); extern Object* W3dActiveCurveProxy();
        struct BZ {
            static Curve* Active() { return (ActiveObj && ActiveObj->getType() == ObjectType::curve) ? (Curve*)ActiveObj : NULL; }
            static bool Near(const Vector3& a, const Vector3& b, float tol) { return (a - b).Length() <= tol; }
            static std::string V(const Vector3& v) { char b[96]; snprintf(b, sizeof(b), "(%.4f, %.4f, %.4f)", v.x, v.y, v.z); return b; }
            // de Casteljau: la cuenta INDEPENDIENTE de Curve::BezierPoint (otra formula, mismo resultado)
            static Vector3 Cast(const Vector3& p0, const Vector3& p1, const Vector3& p2, const Vector3& p3, float t) {
                const Vector3 a = p0 + (p1 - p0) * t, b = p1 + (p2 - p1) * t, c = p2 + (p3 - p2) * t;
                const Vector3 d = a + (b - a) * t, e = b + (c - b) * t;
                return d + (e - d) * t;
            }
            // un punto de spline suelto (para armar curvas a mano)
            static CurvePoint P(float x, float y, float z, int tl = W3dHandleFree, int tr = W3dHandleFree) {
                CurvePoint q; q.co = Vector3(x, y, z); q.left = q.co; q.right = q.co; q.typeL = (unsigned char)tl; q.typeR = (unsigned char)tr; return q;
            }
            static Curve* NewCurve(const char* name) {
                Curve* cv = new Curve(NULL); cv->SetNameObj(name); cv->signZ = 1.0f; return cv;
            }
            static void Free(Curve* cv) {   // (sacarla del arbol y liberarla: los escenarios no dejan basura)
                if (!cv) return;
                if (cv->Parent) { std::vector<Object*>& ch = cv->Parent->Childrens;
                    for (size_t i = 0; i < ch.size(); i++) if (ch[i] == cv) { ch.erase(ch.begin() + (long)i); break; } cv->Parent = NULL; }
                if (ActiveObj == (Object*)cv) ActiveObj = NULL;
                delete cv;
            }
            static int ProxyIdx(int s, int p, int role) { extern int LayoutCurveProxyIndex(int, int, int); return LayoutCurveProxyIndex(s, p, role); }
            static bool Sel(int s, int p, int role, bool add) {
                Curve* cv = Active(); if (!cv || !cv->edit) return false;
                const int k = ProxyIdx(s, p, role); if (k < 0) return false;
                cv->edit->EnsureEdit(); if (!cv->edit->edit) return false;
                UndoCaptureSelectionEdit(cv->edit);
                cv->edit->edit->ToggleVert(k, !add);
                LayoutCurveBezSync();
                return true;
            }
            static int NSel() {
                Curve* cv = Active(); if (!cv || !cv->edit || !cv->edit->edit) return -1;
                int n = 0; for (size_t k = 0; k < cv->edit->edit->vertSel.size(); k++) if (cv->edit->edit->vertSel[k]) n++; return n;
            }
            static bool SameSplines(const std::vector<CurveSpline>& a, const std::vector<CurveSpline>& b, float tol) {
                if (a.size() != b.size()) return false;
                for (size_t s = 0; s < a.size(); s++) {
                    if (a[s].type != b[s].type || a[s].cyclic != b[s].cyclic || a[s].points.size() != b[s].points.size()) return false;
                    const bool bez = (a[s].type == W3dSplineBezier);   // (una poly no tiene manijas: no se comparan)
                    for (size_t i = 0; i < a[s].points.size(); i++) {
                        const CurvePoint& p = a[s].points[i]; const CurvePoint& q = b[s].points[i];
                        if (!Near(p.co, q.co, tol) || fabsf(p.radius - q.radius) > tol || fabsf(p.tilt - q.tilt) > tol) return false;
                        if (bez && (!Near(p.left, q.left, tol) || !Near(p.right, q.right, tol) || p.typeL != q.typeL || p.typeR != q.typeR)) return false;
                    }
                }
                return true;
            }
            static void Info(Curve* cv) {
                static const char* kT[4] = { "free", "aligned", "vector", "auto" };
                printf("      [bezinfo] '%s': %d spline(s), %d vertices teselados, %d aristas%s\n", cv->name.c_str(),
                       (int)cv->splines.size(), cv->vertexSize, (int)cv->edges.size() / 2, cv->geom ? ", con geometria" : "");
                for (size_t s = 0; s < cv->splines.size(); s++) {
                    const CurveSpline& sp = cv->splines[s];
                    printf("        spline %d: %s%s res=%d, %d puntos\n", (int)s, sp.type == W3dSplineBezier ? "bezier" : "poly",
                           sp.cyclic ? " cerrada" : "", sp.resolution, (int)sp.points.size());
                    for (size_t i = 0; i < sp.points.size(); i++) {
                        const CurvePoint& q = sp.points[i];
                        printf("          %d: %s izq %s %s der %s %s sel=%d r=%.3f tilt=%.3f\n", (int)i, V(q.co).c_str(), V(q.left).c_str(),
                               kT[q.typeL & 3], V(q.right).c_str(), kT[q.typeR & 3], (int)q.sel, q.radius, q.tilt);
                    }
                }
            }
        };
        bool ok = true;
        // ---- primitivas ----
        if (cmd == "bezadd") {
            std::string what; ss >> what;
            if (what == "bezier") AddBezierCurve(); else if (what == "circle") AddBezierCircle(); else if (what == "path") AddPath();
            else { err = "bezadd bezier|circle|path"; return false; }
            Curve* cv = BZ::Active();
            if (!cv) { err = "bezadd: no quedo una curva activa"; return false; }
            printf("      [bezadd] '%s' (%d splines, %d vertices)\n", cv->name.c_str(), (int)cv->splines.size(), cv->vertexSize);
            return true;
        }
        if (cmd == "bezinfo") {
            Curve* cv = BZ::Active(); if (!cv) { err = "bezinfo: la activa no es una curva"; return false; }
            LayoutCurveBezSync();
            BZ::Info(cv); return true;
        }
        if (cmd == "bezsel") {
            int s = 0, p = 0; std::string role, add; ss >> s >> p >> role >> add;
            const int r = role == "left" ? 0 : role == "right" ? 2 : 1;
            if (!BZ::Sel(s, p, r, add == "add")) { err = "bezsel: no hay una curva de splines en Edit Mode (o el punto no existe)"; return false; }
            printf("      [bezsel] spline %d punto %d %s -> %d vertices elegidos\n", s, p, role.c_str(), BZ::NSel());
            return true;
        }
        // ---- entrada REAL: el click y el mouse pasan por InputUserSDL3 como los de SDL ----
        static int bzMouseX = 0, bzMouseY = 0;
        static std::vector<CurveSpline> bzSnap;
        if (cmd == "bezclick") {
            int s = 0, p = 0; std::string role, mod; ss >> s >> p >> role >> mod;
            const int r = role == "left" ? 0 : role == "right" ? 2 : 1;
            Curve* cv = BZ::Active();
            const int k = BZ::ProxyIdx(s, p, r);
            if (!cv || !cv->edit || k < 0) { err = "bezclick: no hay una curva de splines en Edit Mode (o el punto no existe)"; return false; }
            if (!rootViewport) { err = "bezclick: sin layout"; return false; }
            rootViewport->Render();
            extern Viewport3D* Viewport3DActive;
            Viewport3D* vp = Viewport3DActive;
            cv->edit->EnsureEdit();
            if (!vp || !cv->edit->edit) { err = "bezclick: sin viewport 3D"; return false; }
            const std::vector<GLfloat>& P = cv->edit->edit->pos;
            float px = 0, py = 0;
            if (!vp->ProjectPoint(cv->edit->LocalToWorld(Vector3(P[k*3], P[k*3+1], P[k*3+2])), px, py)) { err = "bezclick: el vertice no se ve"; return false; }
            bzMouseX = vp->x + (int)(px + 0.5f); bzMouseY = vp->y + (int)(py + 0.5f);
            extern void InputUserSDL3(SDL_Event&);
            SDL_Event ev; memset(&ev, 0, sizeof(ev));
            if (mod == "shift") { ev.type = SDL_KEYDOWN; ev.key.keysym.sym = SDLK_LSHIFT; ev.key.keysym.mod = KMOD_LSHIFT; ev.key.state = SDL_PRESSED; InputUserSDL3(ev); }
            memset(&ev, 0, sizeof(ev)); ev.type = SDL_MOUSEMOTION; ev.motion.x = bzMouseX; ev.motion.y = bzMouseY; InputUserSDL3(ev);
            memset(&ev, 0, sizeof(ev)); ev.type = SDL_MOUSEBUTTONDOWN; ev.button.button = SDL_BUTTON_LEFT; ev.button.x = bzMouseX; ev.button.y = bzMouseY;
            ev.button.clicks = 1; ev.button.state = SDL_PRESSED; InputUserSDL3(ev);
            ev.type = SDL_MOUSEBUTTONUP; ev.button.state = SDL_RELEASED; InputUserSDL3(ev);
            if (mod == "shift") { memset(&ev, 0, sizeof(ev)); ev.type = SDL_KEYUP; ev.key.keysym.sym = SDLK_LSHIFT; ev.key.state = SDL_RELEASED; InputUserSDL3(ev); }
            rootViewport->Render();
            LayoutCurveBezSync();
            printf("      [bezclick] spline %d punto %d %s en (%d, %d): %d vertice(s) elegido(s)\n", s, p, role.c_str(), bzMouseX, bzMouseY, BZ::NSel());
            return true;
        }
        if (cmd == "bezdrag") {
            int dx = 0, dy = 0; ss >> dx >> dy;
            bzMouseX += dx; bzMouseY += dy;
            extern void InputUserSDL3(SDL_Event&);
            SDL_Event ev; memset(&ev, 0, sizeof(ev)); ev.type = SDL_MOUSEMOTION; ev.motion.x = bzMouseX; ev.motion.y = bzMouseY;
            ev.motion.xrel = dx; ev.motion.yrel = dy;
            InputUserSDL3(ev);
            if (rootViewport) rootViewport->Render();
            LayoutCurveBezSync();
            return true;
        }
        if (cmd == "bezsnap") {
            Curve* cv = BZ::Active(); if (!cv) { err = "bezsnap: la activa no es una curva"; return false; }
            LayoutCurveBezSync();
            bzSnap = cv->splines;
            return true;
        }
        if (cmd == "bezexpect") {
            std::string what; ss >> what;
            Curve* cv = BZ::Active(); if (!cv) { err = "bezexpect: la activa no es una curva"; return false; }
            LayoutCurveBezSync();
            static const char* kT[4] = { "free", "aligned", "vector", "auto" };
            bool good = false; std::string got;
            char b[160];
            if (what == "selcount") { int n = 0; ss >> n; good = BZ::NSel() == n; snprintf(b, sizeof(b), "%d", BZ::NSel()); got = b; }
            else if (what == "splines") { int n = 0; ss >> n; good = (int)cv->splines.size() == n; snprintf(b, sizeof(b), "%d", (int)cv->splines.size()); got = b; }
            else if (what == "geometry") {
                int expectedSamples = 0, expectedTriangles = 0;
                ss >> expectedSamples >> expectedTriangles;
                const Mesh* geometry = cv->Geometry(false);
                const int samples = cv->vertexSize;
                const int triangles = geometry ? geometry->facesSize / 3 : 0;
                good = samples == expectedSamples && triangles == expectedTriangles;
                snprintf(b, sizeof(b), "%d muestras, %d triángulos", samples, triangles);
                got = b;
            }
            else if (what == "points" || what == "cyclic" || what == "type" || what == "aligned" || what == "pos") {
                int s = 0; ss >> s;
                if (s < 0 || s >= (int)cv->splines.size()) { err = "bezexpect: no hay spline " + what; return false; }
                const CurveSpline& sp = cv->splines[s];
                if (what == "points") { int n = 0; ss >> n; good = (int)sp.points.size() == n; snprintf(b, sizeof(b), "%d", (int)sp.points.size()); got = b; }
                else if (what == "cyclic") { int c = 0; ss >> c; good = sp.cyclic == (c != 0); got = sp.cyclic ? "1" : "0"; }
                else {
                    int p = 0; ss >> p;
                    if (p < 0 || p >= (int)sp.points.size()) { err = "bezexpect: no hay ese punto"; return false; }
                    const CurvePoint& q = sp.points[p];
                    if (what == "type") { std::string side, t; ss >> side >> t; const int ty = side == "left" ? q.typeL : q.typeR; got = kT[ty & 3]; good = (got == t); }
                    else if (what == "aligned") {
                        const Vector3 a = (q.left - q.co).Normalized(), c = (q.right - q.co).Normalized();
                        good = BZ::Near(a, -c, 1e-3f); got = BZ::V(q.left) + " / " + BZ::V(q.right);
                    } else {
                        std::string role; float x = 0, y = 0, z = 0, tol = 1e-4f; ss >> role >> x >> y >> z; if (!(ss >> tol)) tol = 1e-4f;
                        const Vector3 v = role == "left" ? q.left : role == "right" ? q.right : q.co;
                        good = BZ::Near(v, Vector3(x, y, z), tol); got = BZ::V(v);
                    }
                }
            }
            else if (what == "same" || what == "differs") {
                const bool same = BZ::SameSplines(cv->splines, bzSnap, 1e-6f);
                good = (what == "same") == same; got = same ? "iguales" : "distintas";
            }
            else if (what == "menu") {
                std::string title; std::getline(ss, title);
                while (!title.empty() && (title[0] == ' ' || title[0] == '"')) title.erase(0, 1);
                while (!title.empty() && (title[title.size() - 1] == '"' || title[title.size() - 1] == ' ')) title.erase(title.size() - 1);
                got = (OpenMenu && OpenMenu->open) ? OpenMenu->title : std::string("(ninguno)");
                good = (got == T(title.c_str()));
            }
            else { err = "bezexpect: que? '" + what + "'"; return false; }
            printf("      [bezexpect] %s -> %s (%s)\n", what.c_str(), got.c_str(), good ? "OK" : "MAL");
            if (!good) { BZ::Info(cv); err = "bezexpect " + what + ": no da (" + got + ")"; return false; }
            return true;
        }
        if (cmd == "bezshape") {
            Curve* cv = BZ::Active(); if (!cv) { err = "bezshape: la activa no es una curva"; return false; }
            float d = 0.0f, r = 4.0f, e = 0.0f; int caps = 0; ss >> d >> r >> e >> caps;
            cv->bevelDepth = d; cv->bevelResolution = r; cv->extrude = e; cv->fillCaps = (caps != 0);
            cv->UpdateGeometry();
            printf("      [bezshape] '%s': geometria %d vertices, %d caras\n", cv->name.c_str(), cv->geom ? cv->geom->vertexSize : 0, cv->geom ? (int)cv->geom->faces3d.size() : 0);
            return true;
        }
        if (cmd == "bezop") {
            std::string op, arg; ss >> op >> arg;
            int id = -1;
            if (op == "extrude") id = 1; else if (op == "subdivide") id = 2; else if (op == "delverts") id = 3;
            else if (op == "delsegs") id = 4; else if (op == "cyclic") id = 5; else if (op == "switch") id = 6;
            else if (op == "segment") id = 7; else if (op == "duplicate") id = 8;
            else if (op == "handle") id = arg == "auto" ? 10 : arg == "vector" ? 11 : arg == "aligned" ? 12 : arg == "free" ? 13 : 14;
            else if (op == "type") id = (arg == "poly") ? 20 : 21;
            if (id < 0) { err = "bezop: op desconocida '" + op + "'"; return false; }
            LayoutCurveOp(id);
            if ((id == 1 || id == 8) && EditXformActive()) EditXformConfirm();   // (extrude/duplicate dejan el move abierto: queda donde nacio)
            return true;
        }
        // ---- beztess: la matematica, sin UI ----
        if (cmd == "beztess") {
            Curve* cv = BZ::NewCurve("BezTess");
            // (1) UN tramo con manijas libres arbitrarias: la teselacion ES la cubica analitica en t = j/8
            CurveSpline sp; sp.resolution = 8;
            CurvePoint a = BZ::P(0, 0, 0), b = BZ::P(4, 0, 1);
            a.right = Vector3(1, 2, 0); b.left = Vector3(3, 2, 1);
            a.left = Vector3(-1, -2, 0); b.right = Vector3(5, -2, 1);
            sp.points.push_back(a); sp.points.push_back(b);
            cv->splines.push_back(sp);
            cv->Tessellate(true);
            float maxErr = 0.0f;
            for (int j = 0; j <= 8; j++) {
                const Vector3 want = BZ::Cast(a.co, a.right, b.left, b.co, (float)j / 8.0f);
                const float e = (cv->GetPoint(j) - want).Length(); if (e > maxErr) maxErr = e;
            }
            { const bool good = cv->vertexSize == 9 && cv->edges.empty() && maxErr < 1e-5f;
              printf("      [beztess] 1 tramo res 8: %d vertices (esp 9), aristas %d (esp 0: polilinea implicita), error max vs de Casteljau %.2g -> %s\n",
                     cv->vertexSize, (int)cv->edges.size(), maxErr, good ? "OK" : "MAL"); if (!good) ok = false; }
            // (2) Evaluate / EvalSegment: punto y tangente exactos (la tangente contra la diferencia finita)
            { Vector3 p, t; cv->Evaluate(0.37f, &p, &t);
              const Vector3 want = BZ::Cast(a.co, a.right, b.left, b.co, 0.37f);
              const Vector3 fd = (BZ::Cast(a.co, a.right, b.left, b.co, 0.3701f) - BZ::Cast(a.co, a.right, b.left, b.co, 0.3699f)).Normalized();
              const bool good = BZ::Near(p, want, 1e-5f) && BZ::Near(t, fd, 1e-3f);
              printf("      [beztess] Evaluate(0.37) = %s tangente %s (esp %s / %s) -> %s\n", BZ::V(p).c_str(), BZ::V(t).c_str(), BZ::V(want).c_str(), BZ::V(fd).c_str(), good ? "OK" : "MAL");
              if (!good) ok = false; }
            // (3) Length: con resolucion alta, el largo de la teselacion ~ la integral del arco
            { cv->splines[0].resolution = 64; cv->Tessellate(true);
              double L = 0; Vector3 prev = a.co;
              for (int i = 1; i <= 20000; i++) { const Vector3 q = BZ::Cast(a.co, a.right, b.left, b.co, (float)i / 20000.0f); L += (q - prev).Length(); prev = q; }
              const float got = cv->Length(), rel = fabsf(got - (float)L) / (float)L;
              Vector3 p0, p1, pm; cv->EvaluateAtLength(0.0f, &p0, NULL); cv->EvaluateAtLength(got, &p1, NULL); cv->EvaluateAtLength(got * 0.5f, &pm, NULL);
              // el punto del medio por LARGO: la mitad del recorrido de la polilinea queda de cada lado
              float half = 0; int k = 0; for (k = 0; k + 1 < cv->vertexSize; k++) { const float l = (cv->GetPoint(k + 1) - cv->GetPoint(k)).Length(); if (half + l >= got * 0.5f) break; half += l; }
              const float side = half + (pm - cv->GetPoint(k)).Length();
              const bool good = rel < 0.002f && BZ::Near(p0, a.co, 1e-5f) && BZ::Near(p1, b.co, 1e-4f) && fabsf(side - got * 0.5f) < 1e-3f;
              printf("      [beztess] Length %.5f vs integral %.5f (rel %.2g), EvaluateAtLength 0/L/L2 -> %s\n", got, (float)L, rel, good ? "OK" : "MAL");
              if (!good) ok = false; }
            // (4) AUTO: tres puntos en linea a 1 m -> manijas a 1/2.5614 = 0.39041 m (el factor de las manijas automaticas), las
            //     puntas reflejadas igual; y una esquina en angulo recto
            { CurveSpline s2; s2.points.push_back(BZ::P(0,0,0, W3dHandleAuto, W3dHandleAuto)); s2.points.push_back(BZ::P(1,0,0, W3dHandleAuto, W3dHandleAuto));
              s2.points.push_back(BZ::P(2,0,0, W3dHandleAuto, W3dHandleAuto));
              cv->splines.clear(); cv->splines.push_back(s2); cv->CalcHandles();
              const CurveSpline& r = cv->splines[0]; const float h = 1.0f / 2.5614f;
              const bool good = BZ::Near(r.points[1].left, Vector3(1 - h, 0, 0), 1e-5f) && BZ::Near(r.points[1].right, Vector3(1 + h, 0, 0), 1e-5f) &&
                                BZ::Near(r.points[0].right, Vector3(h, 0, 0), 1e-5f) && BZ::Near(r.points[0].left, Vector3(-h, 0, 0), 1e-5f) &&
                                BZ::Near(r.points[2].left, Vector3(2 - h, 0, 0), 1e-5f);
              printf("      [beztess] Auto en linea: medio izq %s der %s, punta %s (esp +-0.39041) -> %s\n", BZ::V(r.points[1].left).c_str(),
                     BZ::V(r.points[1].right).c_str(), BZ::V(r.points[0].right).c_str(), good ? "OK" : "MAL"); if (!good) ok = false; }
            { CurveSpline s3; s3.points.push_back(BZ::P(0,0,0, W3dHandleAuto, W3dHandleAuto)); s3.points.push_back(BZ::P(1,0,0, W3dHandleAuto, W3dHandleAuto));
              s3.points.push_back(BZ::P(1,0,1, W3dHandleAuto, W3dHandleAuto));
              cv->splines.clear(); cv->splines.push_back(s3); cv->CalcHandles();
              // tvec = (1,0,0) + (0,0,1); largo = |tvec| * 2.5614 = 3.62238 -> izq = (1,0,0) - tvec/3.62238
              const float f = 1.0f / (sqrtf(2.0f) * 2.5614f);
              const CurvePoint& m = cv->splines[0].points[1];
              const bool good = BZ::Near(m.left, Vector3(1 - f, 0, -f), 1e-5f) && BZ::Near(m.right, Vector3(1 + f, 0, f), 1e-5f);
              printf("      [beztess] Auto en la esquina: izq %s der %s (esp (%.5f,0,%.5f) / (%.5f,0,%.5f)) -> %s\n", BZ::V(m.left).c_str(), BZ::V(m.right).c_str(),
                     1 - f, -f, 1 + f, f, good ? "OK" : "MAL"); if (!good) ok = false; }
            // (5) VECTOR: a un tercio del vecino; ALIGNED con la otra Free no se toca; Aligned+Aligned: la derecha
            //     queda opuesta a la izquierda con SU largo
            { CurveSpline s4; s4.points.push_back(BZ::P(0,0,0)); CurvePoint m = BZ::P(3,0,0, W3dHandleVector, W3dHandleVector); s4.points.push_back(m);
              s4.points.push_back(BZ::P(3,0,3));
              cv->splines.clear(); cv->splines.push_back(s4); cv->CalcHandles();
              const CurvePoint& r = cv->splines[0].points[1];
              bool good = BZ::Near(r.left, Vector3(2, 0, 0), 1e-5f) && BZ::Near(r.right, Vector3(3, 0, 1), 1e-5f);
              CurvePoint& al = cv->splines[0].points[1];
              al.typeL = al.typeR = W3dHandleAligned; al.left = Vector3(3, 1, 0); al.right = Vector3(5, 0, 0); al.sel = W3dCurveSelL;
              cv->CalcHandles();
              good = good && BZ::Near(al.left, Vector3(3, 1, 0), 1e-5f) && BZ::Near(al.right, Vector3(3, -2, 0), 1e-5f);
              printf("      [beztess] Vector izq %s der %s (esp (2,0,0)/(3,0,1)); Aligned: la der opuesta a la izq elegida, largo 2 -> %s %s\n",
                     BZ::V(r.left).c_str(), BZ::V(r.right).c_str(), BZ::V(al.right).c_str(), good ? "OK" : "MAL"); if (!good) ok = false; }
            // (6) CERRADA + varias splines: aristas explicitas, cada spline su rango, ramas = splines
            { CurveSpline c; c.cyclic = true; c.resolution = 4;
              for (int i = 0; i < 4; i++) { const float an = 1.5707963f * i; c.points.push_back(BZ::P(cosf(an), 0, sinf(an), W3dHandleAuto, W3dHandleAuto)); }
              CurveSpline pl; pl.type = W3dSplinePoly; pl.points.push_back(BZ::P(5,0,0)); pl.points.push_back(BZ::P(6,0,0)); pl.points.push_back(BZ::P(6,1,0));
              cv->splines.clear(); cv->splines.push_back(c); cv->splines.push_back(pl); cv->CalcHandles(); cv->Tessellate(true);
              const bool good = cv->vertexSize == 16 + 3 && cv->splineFirst[1] == 16 && cv->splineCount[1] == 3 &&
                                (int)cv->edges.size() == 2 * (16 + 2) && cv->nBranches == 2 && cv->FindNearest(Vector3(6.1f, 1.2f, 0)) == 18;
              printf("      [beztess] cerrada res 4 (16) + poly (3): %d vertices, %d aristas (esp 18), %d ramas (esp 2), nearest (6,1,0) = %d (esp 18) -> %s\n",
                     cv->vertexSize, (int)cv->edges.size() / 2, cv->nBranches, cv->FindNearest(Vector3(6.1f, 1.2f, 0)), good ? "OK" : "MAL");
              if (!good) ok = false; }
            BZ::Free(cv);
            if (!ok) { err = "beztess: ver los MAL de arriba"; return false; }
            return true;
        }
        // ---- bezedit: mover manijas por la maquinaria de Edit Mode de verdad ----
        if (cmd == "bezedit") {
            std::string e2;
            AddBezierCurve();
            Curve* cv = BZ::Active();
            if (!cv || !cv->HasSplines()) { err = "bezedit: Add > Bezier no dejo una curva de splines activa"; return false; }
            if (!W3dRunCommand("mode edit", e2)) { err = "bezedit: " + e2; return false; }
            { const bool good = LayoutCurveInEdit() == cv && cv->edit && cv->edit->vertexSize == 6 && cv->editing;
              printf("      [bezedit] Edit Mode: proxy de %d vertices (esp 6: 2 puntos x [izq, punto, der]) -> %s\n", cv->edit ? cv->edit->vertexSize : -1, good ? "OK" : "MAL");
              if (!good) { err = "bezedit: no entro a editar la curva"; return false; } }
            std::vector<GLfloat> tess0(cv->vertex, cv->vertex + cv->vertexSize * 3);
            const CurvePoint p0 = cv->splines[0].points[0];
            // (a) SOLO la manija derecha del punto 0: el G la mueve y la izquierda (Aligned) la sigue opuesta, con su largo
            BZ::Sel(0, 0, 2, false);
            { const bool good = BZ::NSel() == 1; printf("      [bezedit] elegida la manija der del punto 0: %d vertice(s) (esp 1) -> %s\n", BZ::NSel(), good ? "OK" : "MAL"); if (!good) ok = false; }
            if (!W3dRunCommand("move 0.5", e2)) { err = "bezedit: " + e2; return false; }
            LayoutCurveBezSync();
            { const CurvePoint& q = cv->splines[0].points[0];
              const Vector3 dl = (q.left - q.co), dr = (q.right - q.co);
              const float lenL0 = (p0.left - p0.co).Length();
              const bool opp = BZ::Near(dl.Normalized(), -dr.Normalized(), 1e-4f);
              bool changed = false; for (int i = 0; i < cv->vertexSize * 3 && i < (int)tess0.size(); i++) if (fabsf(cv->vertex[i] - tess0[i]) > 1e-6f) changed = true;
              const bool good = BZ::Near(q.right, p0.right + Vector3(0.5f, 0, 0), 1e-4f) && BZ::Near(q.co, p0.co, 1e-6f) && opp &&
                                fabsf(dl.Length() - lenL0) < 1e-4f && changed && q.typeL == W3dHandleAligned && q.typeR == W3dHandleAligned;
              printf("      [bezedit] manija der %s (esp %s); la izq %s queda OPUESTA=%s con su largo %.4f (esp %.4f); la curva cambio=%s -> %s\n",
                     BZ::V(q.right).c_str(), BZ::V(p0.right + Vector3(0.5f, 0, 0)).c_str(), BZ::V(q.left).c_str(), opp ? "si" : "no", dl.Length(), lenL0,
                     changed ? "si" : "no", good ? "OK" : "MAL"); if (!good) ok = false; }
            // (b) Ctrl+Z: las dos manijas vuelven EXACTAS
            W3dRunCommand("undo", e2); LayoutCurveBezSync();
            { const CurvePoint& q = cv->splines[0].points[0];
              const bool good = BZ::Near(q.left, p0.left, 1e-6f) && BZ::Near(q.right, p0.right, 1e-6f) &&
                                BZ::Near(cv->edit->edit ? Vector3(cv->edit->edit->pos[6], cv->edit->edit->pos[7], cv->edit->edit->pos[8]) : Vector3(99,99,99), p0.right, 1e-6f);
              printf("      [bezedit] undo: izq %s der %s (esp las de antes, tambien en el proxy) -> %s\n", BZ::V(q.left).c_str(), BZ::V(q.right).c_str(), good ? "OK" : "MAL"); if (!good) ok = false; }
            // (c) el PUNTO 1 a Auto: elegir el punto se lleva sus manijas (3 vertices) y V > Automatic las recalcula
            //     (punta de la spline: la manija refleja al vecino, a 1/2.5614 del tramo)
            BZ::Sel(0, 1, 1, false);
            { const bool good = BZ::NSel() == 3; printf("      [bezedit] click en el punto 1: %d vertices elegidos (esp 3: el punto y sus manijas) -> %s\n", BZ::NSel(), good ? "OK" : "MAL"); if (!good) ok = false; }
            W3dRunCommand("bezop handle auto", e2);
            { const CurvePoint& q = cv->splines[0].points[1]; const CurvePoint& o = cv->splines[0].points[0];
              const Vector3 d = (q.co - o.co) * (1.0f / 2.5614f);
              const bool good = q.typeL == W3dHandleAuto && q.typeR == W3dHandleAuto && BZ::Near(q.left, q.co - d, 1e-4f) && BZ::Near(q.right, q.co + d, 1e-4f);
              printf("      [bezedit] V > Automatic: izq %s der %s (esp %s / %s) -> %s\n", BZ::V(q.left).c_str(), BZ::V(q.right).c_str(), BZ::V(q.co - d).c_str(), BZ::V(q.co + d).c_str(), good ? "OK" : "MAL");
              if (!good) ok = false; }
            // mover el punto ENTERO (con sus manijas elegidas): siguen Auto y se recalculan
            W3dRunCommand("move 0.25", e2); LayoutCurveBezSync();
            { const CurvePoint& q = cv->splines[0].points[1];
              const bool good = q.typeL == W3dHandleAuto && q.typeR == W3dHandleAuto && BZ::Near(q.co, Vector3(1.25f, 0, 0), 1e-4f);
              printf("      [bezedit] mover el punto Auto entero: sigue Auto/Auto=%s, punto %s -> %s\n", (q.typeL == W3dHandleAuto && q.typeR == W3dHandleAuto) ? "si" : "no", BZ::V(q.co).c_str(), good ? "OK" : "MAL");
              if (!good) ok = false; }
            // SOLO su manija izquierda: la seleccion parcial la pasa a Aligned (las dos) y la derecha queda opuesta
            BZ::Sel(0, 1, 0, false);
            W3dRunCommand("move -0.3", e2); LayoutCurveBezSync();
            { const CurvePoint& q = cv->splines[0].points[1];
              const bool opp = BZ::Near((q.left - q.co).Normalized(), -(q.right - q.co).Normalized(), 1e-4f);
              const bool good = q.typeL == W3dHandleAligned && q.typeR == W3dHandleAligned && opp;
              printf("      [bezedit] mover solo la manija Auto: tipos %d/%d (esp 1/1 = Aligned), der opuesta=%s -> %s\n", q.typeL, q.typeR, opp ? "si" : "no", good ? "OK" : "MAL");
              if (!good) ok = false; }
            // (d) SOLO el punto 0 (sin sus manijas): moverlo las arrastra igual (el offset no cambia)
            BZ::Sel(0, 0, 1, false); BZ::Sel(0, 0, 0, true); BZ::Sel(0, 0, 2, true);   // (click en el punto, shift-click saca cada manija)
            { const CurvePoint q0 = cv->splines[0].points[0];
              const bool selOk = BZ::NSel() == 1;
              W3dRunCommand("move 1", e2); LayoutCurveBezSync();
              const CurvePoint& q = cv->splines[0].points[0];
              const bool good = selOk && BZ::Near(q.co, q0.co + Vector3(1, 0, 0), 1e-5f) && BZ::Near(q.left - q.co, q0.left - q0.co, 1e-5f) && BZ::Near(q.right - q.co, q0.right - q0.co, 1e-5f);
              printf("      [bezedit] solo el punto (%d elegido, esp 1): punto %s, las manijas lo acompanian -> %s\n", BZ::NSel(), BZ::V(q.co).c_str(), good ? "OK" : "MAL");
              if (!good) ok = false; }
            // (e) un G CANCELADO (Esc) deja TODO como estaba (tambien lo que la regla movio sin estar elegido)
            BZ::Sel(0, 1, 2, false);
            { const std::vector<CurveSpline> before = cv->splines;
              EditXformStart(translation, X); EditXformNumValue(2.0f); LayoutCurveBezSync();
              const bool moved = !BZ::SameSplines(before, cv->splines, 1e-6f);
              EditXformCancel(); LayoutCurveBezSync();
              const bool good = moved && BZ::SameSplines(before, cv->splines, 1e-6f);
              printf("      [bezedit] G cancelado: durante el arrastre cambio=%s, despues identico=%s -> %s\n", moved ? "si" : "no", good ? "si" : "no", good ? "OK" : "MAL");
              if (!good) ok = false; }
            // (f) salir de Edit: la curva se queda con su forma (teselacion completa), sin proxy
            if (!W3dRunCommand("mode object", e2)) { err = "bezedit: " + e2; return false; }
            { const bool good = !cv->editing && W3dActiveCurveProxy() == NULL && cv->vertexSize == 13 && cv->kdRoot != NULL;
              printf("      [bezedit] Modo Objeto: editando=%s, proxy=%s, %d vertices (esp 13 = 12 por tramo + 1) -> %s\n", cv->editing ? "si" : "no",
                     W3dActiveCurveProxy() ? "si" : "no", cv->vertexSize, good ? "OK" : "MAL"); if (!good) ok = false; }
            if (!ok) { err = "bezedit: ver los MAL de arriba"; return false; }
            return true;
        }
        // ---- bezops: extrude / subdivide / borrar / cerrar / invertir / tipos / el path de nodos ----
        if (cmd == "bezops") {
            std::string e2;
            AddBezierCurve();
            Curve* cv = BZ::Active();
            if (!cv || !W3dRunCommand("mode edit", e2)) { err = "bezops: no entro a editar"; return false; }
            // SUBDIVIDE: la forma NO cambia (el tramo nuevo 0 = la primera mitad del viejo, el 1 = la segunda)
            const std::vector<CurveSpline> s0 = cv->splines;
            BZ::Sel(0, 0, 1, false); BZ::Sel(0, 1, 1, true);
            W3dRunCommand("bezop subdivide", e2);
            { const CurvePoint& a = s0[0].points[0]; const CurvePoint& b = s0[0].points[1];
              float maxE = 0.0f;
              for (int i = 0; i <= 10; i++) {
                  const float u = i / 10.0f; Vector3 p0, p1;
                  cv->EvalSegment(0, 0, u, &p0, NULL); cv->EvalSegment(0, 1, u, &p1, NULL);
                  const float e0 = (p0 - BZ::Cast(a.co, a.right, b.left, b.co, u * 0.5f)).Length(), e1 = (p1 - BZ::Cast(a.co, a.right, b.left, b.co, 0.5f + u * 0.5f)).Length();
                  if (e0 > maxE) maxE = e0; if (e1 > maxE) maxE = e1;
              }
              const bool good = cv->splines[0].points.size() == 3 && maxE < 1e-5f && (cv->splines[0].points[1].sel & W3dCurveSelP);
              printf("      [bezops] subdivide: %d puntos (esp 3), error de forma %.2g (esp 0) -> %s\n", (int)cv->splines[0].points.size(), maxE, good ? "OK" : "MAL"); if (!good) ok = false; }
            W3dRunCommand("undo", e2);
            { const bool good = BZ::SameSplines(cv->splines, s0, 1e-6f); printf("      [bezops] undo del subdivide: identica=%s -> %s\n", good ? "si" : "no", good ? "OK" : "MAL"); if (!good) ok = false; }
            // EXTRUDE desde la punta: un punto nuevo, elegido, encima de la punta; el G lo lleva
            BZ::Sel(0, 1, 1, false);
            W3dRunCommand("bezop extrude", e2);
            { const CurveSpline& sp = cv->splines[0];
              const bool good = sp.points.size() == 3 && BZ::Near(sp.points[2].co, sp.points[1].co, 1e-6f) && (sp.points[2].sel & W3dCurveSelP) && !(sp.points[1].sel & W3dCurveSelP);
              printf("      [bezops] extrude: %d puntos (esp 3), el nuevo elegido y encima de la punta -> %s\n", (int)sp.points.size(), good ? "OK" : "MAL"); if (!good) ok = false; }
            W3dRunCommand("move 2", e2); LayoutCurveBezSync();
            { const CurveSpline& sp = cv->splines[0];
              const bool good = BZ::Near(sp.points[2].co, sp.points[1].co + Vector3(2, 0, 0), 1e-5f) && cv->vertexSize == 2 * 12 + 1;
              printf("      [bezops] el punto extruido se mueve: %s, %d vertices (esp 25) -> %s\n", BZ::V(sp.points[2].co).c_str(), cv->vertexSize, good ? "OK" : "MAL"); if (!good) ok = false; }
            // CYCLIC (Alt+C): cerrada -> aristas explicitas y un tramo mas
            W3dRunCommand("bezop cyclic", e2);
            { const bool good = cv->splines[0].cyclic && cv->vertexSize == 3 * 12 && (int)cv->edges.size() == 2 * 36;
              printf("      [bezops] cyclic: cerrada=%s, %d vertices (esp 36), %d aristas (esp 36) -> %s\n", cv->splines[0].cyclic ? "si" : "no", cv->vertexSize, (int)cv->edges.size() / 2, good ? "OK" : "MAL"); if (!good) ok = false; }
            W3dRunCommand("bezop cyclic", e2);
            // SWITCH DIRECTION: el orden se invierte y cada manija cambia de lado
            { const std::vector<CurveSpline> b = cv->splines;
              W3dRunCommand("bezop switch", e2);
              const CurveSpline& sp = cv->splines[0]; const size_t n = sp.points.size();
              bool good = n == b[0].points.size();
              for (size_t i = 0; good && i < n; i++) {
                  const CurvePoint& p = sp.points[i]; const CurvePoint& q = b[0].points[n - 1 - i];
                  good = BZ::Near(p.co, q.co, 1e-6f) && BZ::Near(p.left, q.right, 1e-6f) && BZ::Near(p.right, q.left, 1e-6f) && p.typeL == q.typeR;
              }
              printf("      [bezops] switch direction: invertida con las manijas cruzadas -> %s\n", good ? "OK" : "MAL"); if (!good) ok = false; }
            // SPLINE TYPE: poly (la teselacion son los puntos) y de vuelta a Bezier (manijas Auto)
            W3dRunCommand("bezop type poly", e2);
            { const bool good = cv->splines[0].type == W3dSplinePoly && cv->vertexSize == 3;
              printf("      [bezops] a poly: %d vertices (esp 3) -> %s\n", cv->vertexSize, good ? "OK" : "MAL"); if (!good) ok = false; }
            W3dRunCommand("bezop type bezier", e2);
            { const bool good = cv->splines[0].type == W3dSplineBezier && cv->vertexSize == 25 && cv->splines[0].points[1].typeL == W3dHandleAuto && cv->edit->vertexSize == 9;
              printf("      [bezops] a Bezier: %d vertices (esp 25), Auto, proxy %d (esp 9) -> %s\n", cv->vertexSize, cv->edit->vertexSize, good ? "OK" : "MAL"); if (!good) ok = false; }
            // DELETE SEGMENTS: el tramo entre los puntos 0 y 1 se va -> queda [1, 2]
            BZ::Sel(0, 0, 1, false); BZ::Sel(0, 1, 1, true);
            { const Vector3 c1 = cv->splines[0].points[1].co;
              W3dRunCommand("bezop delsegs", e2);
              const bool good = cv->splines.size() == 1 && cv->splines[0].points.size() == 2 && BZ::Near(cv->splines[0].points[0].co, c1, 1e-6f);
              printf("      [bezops] delete segments: %d spline(s), %d puntos (esp 1, 2) -> %s\n", (int)cv->splines.size(), (int)cv->splines[0].points.size(), good ? "OK" : "MAL"); if (!good) ok = false; }
            // DELETE VERTICES: borrar uno de los dos
            BZ::Sel(0, 1, 1, false);
            W3dRunCommand("bezop delverts", e2);
            { const bool good = cv->splines.size() == 1 && cv->splines[0].points.size() == 1 && cv->vertexSize == 1;
              printf("      [bezops] delete vertices: %d punto(s) (esp 1), %d vertices -> %s\n", (int)cv->splines[0].points.size(), cv->vertexSize, good ? "OK" : "MAL"); if (!good) ok = false; }
            // ...y el undo vuelve atras en orden: el delete de vertices, el CLICK de antes (la seleccion tambien es un
            // paso) y el delete de tramos
            W3dRunCommand("undo", e2); W3dRunCommand("undo", e2); W3dRunCommand("undo", e2);
            { const bool good = cv->splines[0].points.size() == 3 && cv->edit->vertexSize == 9;
              printf("      [bezops] tres undo: %d puntos (esp 3), proxy %d (esp 9) -> %s\n", (int)cv->splines[0].points.size(), cv->edit->vertexSize, good ? "OK" : "MAL"); if (!good) ok = false; }
            // DUPLICATE (Shift+D): los puntos 1 y 2 como una spline nueva, elegida; MAKE SEGMENT (F) une las dos puntas
            BZ::Sel(0, 1, 1, false); BZ::Sel(0, 2, 1, true);
            W3dRunCommand("bezop duplicate", e2);
            { const bool good = cv->splines.size() == 2 && cv->splines[1].points.size() == 2 && (cv->splines[1].points[0].sel & W3dCurveSelP) &&
                                !(cv->splines[0].points[1].sel & W3dCurveSelP) && cv->nBranches == 2;
              printf("      [bezops] duplicate: %d splines (esp 2), la nueva de %d puntos elegida, %d ramas (esp 2) -> %s\n", (int)cv->splines.size(),
                     cv->splines.size() > 1 ? (int)cv->splines[1].points.size() : 0, cv->nBranches, good ? "OK" : "MAL"); if (!good) ok = false; }
            BZ::Sel(0, 2, 1, false); BZ::Sel(1, 1, 1, true);
            W3dRunCommand("bezop segment", e2);
            { const bool good = cv->splines.size() == 1 && cv->splines[0].points.size() == 5 && cv->edges.empty() &&
                                BZ::Near(cv->splines[0].points[3].co, cv->splines[0].points[2].co, 1e-6f);
              printf("      [bezops] make segment: %d spline(s), %d puntos (esp 1, 5: la copia unida al final, dada vuelta) -> %s\n", (int)cv->splines.size(),
                     (int)cv->splines[0].points.size(), good ? "OK" : "MAL"); if (!good) ok = false; }
            W3dRunCommand("mode object", e2);
            // EL PATH DE NODOS (Add > Path) se convierte en spline desde Edit Mode, y Ctrl+Z lo devuelve a nodos
            AddPath();
            Curve* pth = BZ::Active();
            { const bool inEdit = pth && LayoutCurveInEdit() == pth;
              W3dRunCommand("bezop type bezier", e2);
              const bool good = inEdit && pth->HasSplines() && pth->splines[0].points.size() == 2 && pth->vertexSize == 13 && pth->edit && pth->edit->vertexSize == 6;
              printf("      [bezops] path de nodos -> Bezier: splines=%d, %d puntos (esp 2), %d vertices (esp 13) -> %s\n", (int)pth->splines.size(),
                     pth->splines.empty() ? 0 : (int)pth->splines[0].points.size(), pth->vertexSize, good ? "OK" : "MAL"); if (!good) ok = false; }
            W3dRunCommand("undo", e2);
            { const bool good = !pth->HasSplines() && pth->vertexSize == 2 && pth->edit && pth->edit->vertexSize == 2;
              printf("      [bezops] undo: de vuelta a nodos (splines=%d, %d nodos, esp 0/2) -> %s\n", (int)pth->splines.size(), pth->vertexSize, good ? "OK" : "MAL"); if (!good) ok = false; }
            W3dRunCommand("mode object", e2);
            if (!ok) { err = "bezops: ver los MAL de arriba"; return false; }
            return true;
        }
        // ---- bezsave: ida y vuelta por el .w3d (todas las claves) + un riel de nodos al lado ----
        if (cmd == "bezsave") {
            std::string e2;
            Curve* cv = BZ::NewCurve("Cable");
            cv->pos = Vector3(1, 2, 3);
            CurveSpline a; a.cyclic = true; a.resolution = 6;
            CurvePoint q0 = BZ::P(0, 0, 0, W3dHandleFree, W3dHandleAligned); q0.left = Vector3(-0.5f, 0.25f, 0); q0.right = Vector3(0.5f, 0.125f, -0.25f); q0.radius = 0.5f; q0.tilt = 0.75f;
            CurvePoint q1 = BZ::P(2, 1, 0, W3dHandleVector, W3dHandleAuto);
            CurvePoint q2 = BZ::P(2, 0, 2, W3dHandleAuto, W3dHandleAuto); q2.radius = 2.0f;
            a.points.push_back(q0); a.points.push_back(q1); a.points.push_back(q2);
            CurveSpline b; b.type = W3dSplinePoly; b.points.push_back(BZ::P(5, 0, 0)); b.points.push_back(BZ::P(6, 0.5f, 0));
            cv->splines.push_back(a); cv->splines.push_back(b);
            cv->resolution = 10.0f; cv->bevelDepth = 0.05f; cv->bevelResolution = 2.0f; cv->extrude = 0.01f; cv->fillCaps = true;
            Material* mt = FactoryMaterial(new Material("CableMat")); mt->diffuse[0] = 0.25f;
            cv->material = mt;
            cv->CalcHandles(); cv->Tessellate(true);
            // un riel de NODOS al lado: tiene que volver exactamente como siempre (inline, sin splines)
            Curve* rail = BZ::NewCurve("RielNodos");
            rail->vertexSize = 3; rail->vertex = new GLfloat[9];
            const float rv[9] = { 0,0,0, 1,0,0, 2,1,0 }; for (int i = 0; i < 9; i++) rail->vertex[i] = rv[i];
            rail->indices = new GLushort[3]; for (int i = 0; i < 3; i++) rail->indices[i] = (GLushort)i;
            const std::vector<CurveSpline> want = cv->splines;
            const std::vector<GLfloat> tessWant(cv->vertex, cv->vertex + cv->vertexSize * 3);
            const int geomV = cv->geom ? cv->geom->vertexSize : -1;
            const std::string path = W3dDebugFile("bezsave.w3d");
            if (!W3dRunCommand("savew3d " + path, e2)) { err = "bezsave: " + e2; return false; }
            if (!W3dRunCommand("openw3d " + path, e2)) { err = "bezsave: " + e2; return false; }
            Object* o = SceneCollection ? FindObjectByName(SceneCollection, "Cable") : NULL;
            Object* r = SceneCollection ? FindObjectByName(SceneCollection, "RielNodos") : NULL;
            Curve* c2 = (o && o->getType() == ObjectType::curve) ? (Curve*)o : NULL;
            Curve* r2 = (r && r->getType() == ObjectType::curve) ? (Curve*)r : NULL;
            if (!c2 || !r2) { err = "bezsave: no volvieron las curvas"; return false; }
            bool tessSame = c2->vertexSize * 3 == (int)tessWant.size();
            for (int i = 0; tessSame && i < c2->vertexSize * 3; i++) if (fabsf(c2->vertex[i] - tessWant[i]) > 1e-6f) tessSame = false;
            const bool good = BZ::SameSplines(c2->splines, want, 0.0f) && c2->splines[0].resolution == 6 && tessSame &&
                              c2->resolution == 10.0f && c2->bevelDepth == 0.05f && c2->bevelResolution == 2.0f && c2->extrude == 0.01f && c2->fillCaps &&
                              c2->material && c2->material->name == "CableMat" && c2->material->diffuse[0] == 0.25f &&
                              c2->geom && c2->geom->vertexSize == geomV && BZ::Near(c2->pos, Vector3(1, 2, 3), 1e-6f);
            printf("      [bezsave] Cable: splines identicas=%s, teselacion identica=%s, forma/material=%s, geometria %d verts (esp %d) -> %s\n",
                   BZ::SameSplines(c2->splines, want, 0.0f) ? "si" : "no", tessSame ? "si" : "no", (c2->material && c2->fillCaps) ? "si" : "no",
                   c2->geom ? c2->geom->vertexSize : -1, geomV, good ? "OK" : "MAL");
            if (!good) { BZ::Info(c2); ok = false; }
            const bool goodR = !r2->HasSplines() && r2->vertexSize == 3 && r2->vertex[6] == 2.0f && r2->vertex[7] == 1.0f && !r2->geom;
            printf("      [bezsave] el riel de nodos vuelve igual (sin splines, 3 nodos) -> %s\n", goodR ? "OK" : "MAL"); if (!goodR) ok = false;
            if (!ok) { err = "bezsave: ver los MAL de arriba"; return false; }
            return true;
        }
        // ---- bezmesh: la geometria (tubo / cinta / tapas) y Convert to Mesh ----
        if (cmd == "bezmesh") {
            std::string e2;
            Curve* cv = BZ::NewCurve("Tubo");
            CurveSpline s; s.resolution = 4;
            s.points.push_back(BZ::P(0, 0, 0, W3dHandleVector, W3dHandleVector)); s.points.push_back(BZ::P(2, 0, 0, W3dHandleVector, W3dHandleVector));
            cv->splines.push_back(s); cv->CalcHandles();
            cv->bevelDepth = 0.1f; cv->bevelResolution = 2.0f; cv->fillCaps = true;   // (4 + 2*2 = 8 lados)
            cv->Tessellate(true);
            Mesh* g = cv->geom;
            // 5 anillos de 8 lados (+1 de costura) + 2 tapas de 8; caras: 4 x 8 + 2
            bool good = g && g->vertexSize == 5 * 9 + 16 && (int)g->faces3d.size() == 4 * 8 + 2;
            float maxR = 0.0f, minR = 1.0f; int inward = 0;
            if (g) {
                for (int i = 0; i < 45; i++) { const float rr = sqrtf(g->vertex[i*3+1] * g->vertex[i*3+1] + g->vertex[i*3+2] * g->vertex[i*3+2]); if (rr > maxR) maxR = rr; if (rr < minR) minR = rr; }
                for (size_t f = 0; f < g->faces3d.size(); f++) {
                    const std::vector<int>& id = g->faces3d[f].idx;
                    Vector3 n(0, 0, 0), c(0, 0, 0);
                    for (size_t k = 0; k < id.size(); k++) {
                        const float* p = &g->vertex[id[k]*3]; const float* q = &g->vertex[id[(k + 1) % id.size()]*3];
                        n.x += (p[1] - q[1]) * (p[2] + q[2]); n.y += (p[2] - q[2]) * (p[0] + q[0]); n.z += (p[0] - q[0]) * (p[1] + q[1]);
                        c += Vector3(p[0], p[1], p[2]);
                    }
                    c = c * (1.0f / id.size());
                    // afuera = lejos del eje X (los costados) o hacia afuera de las puntas (las tapas)
                    const Vector3 out = (id.size() == 8) ? Vector3(c.x < 1.0f ? -1.0f : 1.0f, 0, 0) : Vector3(0, c.y, c.z);
                    if (n.Dot(out) <= 0.0f) inward++;
                }
            }
            good = good && fabsf(maxR - 0.1f) < 1e-4f && fabsf(minR - 0.1f) < 1e-4f && inward == 0;
            printf("      [bezmesh] tubo: %d verts (esp 61), %d caras (esp 34), radio %.4f..%.4f (esp 0.1), caras hacia adentro %d (esp 0) -> %s\n",
                   g ? g->vertexSize : -1, g ? (int)g->faces3d.size() : -1, minR, maxR, inward, good ? "OK" : "MAL"); if (!good) ok = false;
            // CINTA (extrude sin bevel): una tira vertical de 2 vertices por anillo
            cv->bevelDepth = 0.0f; cv->extrude = 0.2f; cv->UpdateGeometry(); g = cv->geom;
            { bool ys = g != NULL; if (g) for (int i = 0; i < g->vertexSize; i++) if (fabsf(fabsf(g->vertex[i*3+1]) - 0.2f) > 1e-5f) ys = false;
              const bool gd = g && g->vertexSize == 10 && g->faces3d.size() == 4 && ys;
              printf("      [bezmesh] cinta: %d verts (esp 10), %d caras (esp 4), alto +-0.2=%s -> %s\n", g ? g->vertexSize : -1, g ? (int)g->faces3d.size() : -1, ys ? "si" : "no", gd ? "OK" : "MAL");
              if (!gd) ok = false; }
            // CONVERT TO MESH: la malla toma el lugar y el nombre de la curva; Ctrl+Z devuelve la curva
            cv->bevelDepth = 0.1f; cv->extrude = 0.0f;
            DeselectAll(); cv->Select();
            const bool conv = LayoutConvertCurveToMesh();
            Object* o = SceneCollection ? FindObjectByName(SceneCollection, "Tubo") : NULL;
            { const bool gd = conv && o && o->getType() == ObjectType::mesh && ((Mesh*)o)->vertexSize == 61 && ((Mesh*)o)->faces3d.size() == 34 && ActiveObj == o;
              printf("      [bezmesh] Convert to Mesh: '%s' es %s con %d verts (esp una malla de 61) -> %s\n", o ? o->name.c_str() : "?", (o && o->getType() == ObjectType::mesh) ? "malla" : "otra cosa",
                     (o && o->getType() == ObjectType::mesh) ? ((Mesh*)o)->vertexSize : -1, gd ? "OK" : "MAL"); if (!gd) ok = false; }
            W3dRunCommand("undo", e2);
            o = SceneCollection ? FindObjectByName(SceneCollection, "Tubo") : NULL;
            { const bool gd = o == (Object*)cv;
              printf("      [bezmesh] undo: 'Tubo' vuelve a ser la curva -> %s\n", gd ? "OK" : "MAL"); if (!gd) ok = false; }
            // SIN forma: la linea como aristas sueltas
            cv->bevelDepth = 0.0f; DeselectAll(); cv->Select();
            LayoutConvertCurveToMesh();
            o = SceneCollection ? FindObjectByName(SceneCollection, "Tubo") : NULL;
            { const bool gd = o && o->getType() == ObjectType::mesh && ((Mesh*)o)->vertexSize == 5 && ((Mesh*)o)->looseEdges.size() == 8;
              printf("      [bezmesh] Convert sin forma: aristas sueltas %d (esp 4) -> %s\n", (o && o->getType() == ObjectType::mesh) ? (int)((Mesh*)o)->looseEdges.size() / 2 : -1, gd ? "OK" : "MAL");
              if (!gd) ok = false; }
            if (!ok) { err = "bezmesh: ver los MAL de arriba"; return false; }
            return true;
        }
        // ---- bezrail: una Bezier como RIEL (la camara, Oclusion y el seguir-camino leen la TESELACION) ----
        if (cmd == "bezrail") {
            Curve* cv = AddBezierCurveObj();
            cv->SetNameObj("RielBezier");
            // el nodo mas cercano del arbol KD = el de la busqueda lineal, en varios puntos alrededor
            int bad = 0;
            for (int k = 0; k < 40; k++) {
                const Vector3 t((k % 8) * 0.4f - 1.6f, (k % 3) * 0.3f - 0.3f, (k / 8) * 0.3f - 0.6f);
                int best = -1; float bd = 1e30f;
                for (int i = 0; i < cv->vertexSize; i++) { const float d = (cv->GetPoint(i) - t).LengthSq(); if (d < bd) { bd = d; best = i; } }
                const int got = cv->FindNearest(t), filt = cv->FindNearestFiltered(t, NULL);
                if ((cv->GetPoint(got) - t).LengthSq() > bd + 1e-9f || (cv->GetPoint(filt) - t).LengthSq() > bd + 1e-9f) bad++;
            }
            Camera* cam = new Camera(NULL, Vector3(0, 1, 5), Vector3(0, 0, 0));
            const bool railOk = cam->SetRailObject(cv);
            const bool good = bad == 0 && railOk && cam->Rail == cv && cv->nBranches == 1 && cv->edges.empty();
            printf("      [bezrail] nearest KD/filtrado = lineal en 40 puntos (fallas %d), la camara toma el riel=%s, 1 rama -> %s\n",
                   bad, railOk ? "si" : "no", good ? "OK" : "MAL");
            if (!good) { err = "bezrail: ver el MAL de arriba"; return false; }
            return true;
        }
    }
    // ---- camrail [sub] : EL RIEL DE LA CAMARA ACTIVA (binds lua setRail/setRailNode/getRail).
    //      Sin subcomando solo informa. Subcomandos (todos ASERTAN: devuelven error si no da):
    //        camriel riel <nombre>              el riel actual se llama asi
    //        camriel pos <x> <y> <z> [tol]      la camara quedo ahi (tol default 0.05 unidades)
    //        camriel set <nombreCurva> [offset] cambia el riel (la MISMA puerta que setRail de lua)
    //        camriel suelto                     suelta el riel (setRail(cam, nil))
    //        camriel nodo <indice>              planta el nodo manual (-1 = volver a seguir)
    //      El cambio de riel reposiciona en el acto, asi que "set" y "pos" se encadenan en la
    //      misma corrida sin necesidad de dibujar un frame.
    if (cmd == "camrail") {
        if (!CameraActive) { err = "camrail: no hay camara activa"; return false; }
        Camera* cam = CameraActive;
        // los nombres de riel LLEVAN ESPACIOS ("Riel de Bonus"): se leen entrecomillados
        // y lo que sobra de la linea sigue siendo argumentos. Sin comillas, un token pelado.
        struct LocalN {
            static std::string Name(std::istream& s, std::string* rest) {
                std::string line; std::getline(s, line);
                size_t a = line.find_first_not_of(" \t");
                if (a == std::string::npos) { if (rest) rest->clear(); return std::string(); }
                if (line[a] == '"') {
                    size_t b = line.find('"', a + 1);
                    if (b == std::string::npos) { if (rest) rest->clear(); return line.substr(a + 1); }
                    if (rest) *rest = line.substr(b + 1);
                    return line.substr(a + 1, b - a - 1);
                }
                size_t b = line.find_first_of(" \t", a);
                if (rest) *rest = (b == std::string::npos) ? std::string() : line.substr(b);
                return line.substr(a, (b == std::string::npos) ? std::string::npos : b - a);
            }
        };
        std::string sub; ss >> sub;
        if (sub == "set" || sub == "loose") {
            Curve* cv = NULL;
            if (sub == "set") {
                std::string rest;
                std::string name = LocalN::Name(ss, &rest);
                if (name.empty()) { err = "camrail set: falta el nombre de la Curve"; return false; }
                Object* o = FindObjectByName(SceneCollection, name);
                cv = (o && o->getType() == ObjectType::curve) ? (Curve*)o : NULL;
                if (!cv) { err = "camrail: no hay una Curve llamada '" + name + "'"; return false; }
                std::stringstream so(rest);
                int off = 0; if (so >> off) cam->offsetRail = off;
            }
            if (!cam->SetRailObject(cv)) { err = "camrail: el motor rechazo el riel"; return false; }
        } else if (sub == "node") {
            float n = -1.0f; ss >> n;
            cam->railNode = (n < 0.0f) ? -1.0f : n;
            cam->UpdatePosition();
        } else if (sub == "look") {
            // camriel mirada riel|target [es riel|target]
            // El MODO DE MIRADA: "riel" toma el yaw/pitch autoral del nodo, "target" es el
            // look-at de siempre. Con "es <modo>" ademas se asserta cual quedo EFECTIVO
            // (pedir "riel" con un .cap sin canal 'r' NO cambia nada: sigue el look-at).
            std::string mode; ss >> mode;
            if (mode != "rail" && mode != "target") { err = "camrail mirada: riel|target"; return false; }
            cam->useRailRotation = (mode == "rail");
            cam->UpdatePosition();
            cam->UpdateLookAt();
            std::string that; ss >> that;
            if (that == "es") {
                std::string esp; ss >> esp;
                const char* real = cam->LookHandlesRail() ? "rail" : "target";
                if (esp != real) {
                    err = "camrail mirada: la mirada EFECTIVA es '" + std::string(real) +
                          "' (esperaba '" + esp + "')";
                    return false;
                }
                printf("      [camriel] mirada efectiva '%s' OK\n", real);
            }
        }
        // las MISMAS dos cuentas que hace el dibujo (Viewport3D::UpdateViewOrbit) antes
        // de informar: headless nadie dibujo, y sin esto la pos seria la del .w3d (0,0,0)
        // y la direccion de mirada la del ultimo guardado.
        cam->UpdatePosition();
        cam->UpdateLookAt();
        const Vector3& F = cam->forwardVector;
        printf("      [camriel] riel='%s' nodos=%d offsetRiel=%d nodo=%.2f indice=%.2f pos(%.3f,%.3f,%.3f) mira(%.3f,%.3f,%.3f)"
               " mirada=%s rot=%s fov=%.3f\n",
               cam->Rail ? cam->Rail->name.c_str() : "(ninguno)",
               cam->Rail ? cam->Rail->vertexSize : 0,
               cam->offsetRail, cam->railNode, cam->railIndex, cam->pos.x, cam->pos.y, cam->pos.z,
               F.x, F.y, F.z,
               cam->LookHandlesRail() ? "rail" : "target",
               (cam->Rail && cam->Rail->HasRotation()) ? "si" : "no", cam->fov);
        if (sub == "rail") {
            std::string name = LocalN::Name(ss, NULL);   // "" = asertar que NO hay riel
            std::string act  = cam->Rail ? cam->Rail->name : std::string();
            if (act != name) {
                err = "camrail: el riel es '" + act + "' (esperaba '" + name + "')";
                return false;
            }
            printf("      [camriel] riel '%s' OK\n", name.empty() ? "(ninguno)" : name.c_str());
        } else if (sub == "pos") {
            float x=0, y=0, z=0, tol=0.05f; ss >> x >> y >> z; ss >> tol;
            float dx = cam->pos.x - x, dy = cam->pos.y - y, dz = cam->pos.z - z;
            float d = sqrtf(dx*dx + dy*dy + dz*dz);
            if (d > tol) {
                char b[200]; snprintf(b, sizeof(b), "camrail: la camara esta a %.3f de (%.3f,%.3f,%.3f) (tol %.3f)", d, x, y, z, tol);
                err = b; return false;
            }
            printf("      [camriel] pos a %.4f del esperado (tol %.3f) OK\n", d, tol);
        } else if (sub == "fov") {
            // el LENTE efectivo. Con la mirada del riel y un .cap con lineas 'f', el fov
            // sale del nodo (interpolado), no del que trae la camara en el .w3d.
            float f = 0, tol = 0.01f; ss >> f; ss >> tol;
            if (fabsf(cam->fov - f) > tol) {
                char b[160]; snprintf(b, sizeof(b), "camrail: el fov es %.4f (esperaba %.4f, tol %.3f)",
                                      cam->fov, f, tol);
                err = b; return false;
            }
            printf("      [camriel] fov %.4f OK\n", cam->fov);
        } else if (sub == "index") {
            // el INDICE FRACCIONARIO donde la camara quedo parada (railIndex: lo que
            // getRail() le da a lua y lo que muestrea la mirada del riel / VisZone).
            // CLAMPEADO al riel: al principio del recorrido, offsetRail podia dejarlo
            // NEGATIVO con la camara parada en el nodo 0 y el lua del juego apagaba su
            // formula de mirada ("sin indice") -> la camara giraba de mas (bug del
            // nivel real). Esta es la prueba de ese clamp.
            float esp = 0, tol = 0.01f; ss >> esp; ss >> tol;
            float d = cam->railIndex - esp; if (d < 0) d = -d;
            if (d > tol) {
                char b[160]; snprintf(b, sizeof(b), "camrail: indice=%.3f (esperaba %.3f, tol %.3f)",
                                      cam->railIndex, esp, tol);
                err = b; return false;
            }
            printf("      [camriel] indice %.3f OK (tol %.3f)\n", cam->railIndex, tol);
        } else if (sub == "looks") {
            // el EJE DE MIRADA (normalizado). Con esto se verifica el encuadre LATERAL 2D
            // del bonus sin sacar una foto: una camara lateral mira a lo largo de UN eje,
            // asi que su forward tiene ~0 en el eje que corre el corredor.
            float x=0, y=0, z=0, tol=0.15f; ss >> x >> y >> z; ss >> tol;
            float dx = F.x - x, dy = F.y - y, dz = F.z - z;
            float d = sqrtf(dx*dx + dy*dy + dz*dz);
            if (d > tol) {
                char b[220]; snprintf(b, sizeof(b), "camrail: mira (%.3f,%.3f,%.3f), a %.3f de (%.3f,%.3f,%.3f) (tol %.3f)",
                                      F.x, F.y, F.z, d, x, y, z, tol);
                err = b; return false;
            }
            printf("      [camriel] eje de mirada a %.4f del esperado (tol %.3f) OK\n", d, tol);
        }
        return true;
    }

    handled = false;
    return false;
}
