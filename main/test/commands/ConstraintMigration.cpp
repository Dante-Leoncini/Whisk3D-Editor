#include "Helpers.h"
#include "w3dFilesystem.h"
#include <cmath>
#include "objects/Objects.h"
#include "objects/Mesh.h"
#include "render/RenderOptions.h"
#include "ViewPorts/LayoutInput.h"
#include "objects/ObjectMode.h"
#include "variables.h"
#include <cstdio>
#include "ConstraintChecks.h"

// ---------------------------------------------------------------------------
//  HELPERS DE LA FAMILIA consmigra* (la BAJA del objeto Constraint viejo).
//
//  Los cuatro tests fabrican un .w3d con nodos "Constraint" -que ya no se pueden
//  crear desde el editor, porque la clase no existe mas- y verifican que al abrir
//  las propiedades hayan pasado AL OBJETO APUNTADO. Se escriben los dos formatos
//  que los llevan (TEXTO y JSON) porque sus DEFAULTS son distintos a proposito y
//  porque cada uno tiene su propia rama en el lector.
// ---------------------------------------------------------------------------

struct W3dMigTest {
    // .w3d de TEXTO (el formato autorado a mano): 'cuerpo' va adentro de Escena
    static bool OpenText(const std::string& path, const std::string& body, std::string& err) {
        FILE* f = fopen(path.c_str(), "w");
        if (!f) { err = "no pude escribir " + path; return false; }
        fputs("Whisk3D {\n    version: 20251127\n    Escena {\n", f);
        fputs(body.c_str(), f);
        fputs("    }\n}\n", f);
        fclose(f);
        OpenProjectNow(path);
        return true;
    }
    // .w3d JSON plano (v3): 'objetos' va adentro de escena.objects
    static bool OpenJson(const std::string& path, const std::string& objects, std::string& err) {
        FILE* f = fopen(path.c_str(), "w");
        if (!f) { err = "no pude escribir " + path; return false; }
        fputs("{\n  \"scene\": { \"objects\": [\n", f);
        fputs(objects.c_str(), f);
        fputs("  ] }\n}\n", f);
        fclose(f);
        OpenProjectNow(path);
        return true;
    }
    static Object* Find(const std::string& n) {
        return SceneCollection ? FindObjectByName(SceneCollection, n) : NULL;
    }
    static int Count(Object* o) { return o ? (int)o->constraints.size() : -1; }
    // influencia 100 EXACTA: el constraint viejo siempre aplicaba el efecto entero
    static bool Integer(const W3dConstraint* c) {
        return c->active && c->influence >= 99.999f && c->influence <= 100.001f;
    }
    static bool IsBillboard(Object* o, int i, bool yaw, bool pitch) {
        if (!o || i < 0 || i >= (int)o->constraints.size()) return false;
        const W3dConstraint* c = o->constraints[i];
        return c->type == W3dConstraintType::Billboard &&
               c->bbYaw == yaw && c->bbPitch == pitch && Integer(c);
    }
    // el copyPos viejo copiaba la posicion de la CAMARA DEL VIEWPORT, no la de un objeto
    static bool IsCopyLocView(Object* o, int i, bool x, bool y, bool z) {
        if (!o || i < 0 || i >= (int)o->constraints.size()) return false;
        const W3dConstraint* c = o->constraints[i];
        return c->type == W3dConstraintType::CopyLocation &&
               c->sourceType == W3dConstraintSource::View && c->sourceObj == NULL &&
               c->axisX == x && c->axisY == y && c->axisZ == z && Integer(c);
    }
    // cuantos constraints hay en TODA la escena (para probar que no se invento ninguno)
    static int TotalScene() {
        int n = 0;
        std::vector<Object*> stack; if (SceneCollection) stack.push_back(SceneCollection);
        while (!stack.empty()) { Object* o = stack.back(); stack.pop_back();
            n += (int)o->constraints.size();
            for (size_t i = 0; i < o->Childrens.size(); i++) stack.push_back(o->Childrens[i]); }
        return n;
    }
    static std::string Describe(Object* o) {
        if (!o) return "<no esta en la escena>";
        std::string s;
        for (size_t i = 0; i < o->constraints.size(); i++) {
            const W3dConstraint* c = o->constraints[i];
            if (!s.empty()) s += " + ";
            s += W3dConstraintTypeName(c->type);
            if (c->type == W3dConstraintType::Billboard) {
                s += c->bbYaw ? "(yaw" : "(-";
                s += c->bbPitch ? "+pitch)" : ")";
            } else {
                s += (c->sourceType == W3dConstraintSource::View) ? "(vista " : "(objeto ";
                s += c->axisX ? "X" : "-"; s += c->axisY ? "Y" : "-"; s += c->axisZ ? "Z" : "-";
                s += ")";
            }
        }
        return s.empty() ? "<sin constraints>" : s;
    }
};

// ---------------------------------------------------------------------------
//  HELPERS DE 'consreal' (la migracion contra un .w3d DE VERDAD, no fabricado).
//
//  consmigra* prueban la migracion con archivos que escribe el propio test: saben de
//  antemano que tiene adentro cada uno. Contra un archivo real no se sabe nada, asi
//  que hay que sacarlo del archivo: este bloque LEE el texto del .w3d, saca los nodos
//  "Constraint {" con sus campos, y ademas fabrica una COPIA SIN ESOS NODOS. Esa copia
//  es el "antes" honesto del censo de objetos: la abre el MISMO lector, con los mismos
//  assets, asi que cualquier objeto o subarbol que la migracion se lleve puesto sale
//  como una diferencia entre los dos censos y no como un numero que hay que creerle a
//  alguien.
// ---------------------------------------------------------------------------
struct W3dOldReadCons {
    std::string name, target;
    bool horizontal, pitch, copyX, copyY, copyZ;
    int  lineStart, lineEnd;      // rango de lineas del bloque (para poder recortarlo)
    W3dOldReadCons() : horizontal(false), pitch(true), copyX(false), copyY(false),
                          copyZ(false), lineStart(-1), lineEnd(-1) {}
};

// un objeto del censo: la RUTA en el arbol (padre/padre/getName) y sus campos crudos
struct W3dRealObjCensus {
    std::string path;
    Vector3 pos, rotE, esc;
    int cons;
};

struct W3dRealTest {
    // ---- el archivo entero, partido en lineas (sin el '\n') ----
    static bool Lines(const std::string& path, std::vector<std::string>& out) {
        out.clear();
        FILE* f = fopen(path.c_str(), "rb");
        if (!f) return false;
        std::string acc;
        int ch;
        while ((ch = fgetc(f)) != EOF) {
            if (ch == '\n') { out.push_back(acc); acc.clear(); }
            else if (ch != '\r') acc += (char)ch;
        }
        fclose(f);
        if (!acc.empty()) out.push_back(acc);
        return true;
    }
    // la linea SIN su comentario: un .w3d autorado a mano tiene parrafos enteros de '//' que
    // nombran a "Constraint" en prosa, y sin esto el escaner los tomaria por bloques
    static std::string NoComment(const std::string& l) {
        size_t p = l.find("//");
        return (p == std::string::npos) ? l : l.substr(0, p);
    }
    static std::string Trim(const std::string& s) {
        size_t a = s.find_first_not_of(" \t");
        if (a == std::string::npos) return std::string();
        size_t b = s.find_last_not_of(" \t");
        return s.substr(a, b - a + 1);
    }
    // "clave: valor" -> devuelve el valor crudo, o "" si la linea no es esa clave
    static std::string Field(const std::string& line, const char* key) {
        std::string l = Trim(NoComment(line));
        std::string k = std::string(key) + ":";
        if (l.compare(0, k.size(), k) != 0) return std::string();
        std::string v = Trim(l.substr(k.size()));
        if (v.size() >= 2 && v[0] == '"' && v[v.size()-1] == '"') v = v.substr(1, v.size()-2);
        return v;
    }
    static bool IsIf(const std::string& v) { return v == "true" || v == "1"; }

    // ---- el escaner de bloques "Constraint { ... }" ----
    // 'defPitch' es el default del formato: en el TEXTO usePitch vale true si no esta
    static void Scan(const std::vector<std::string>& ls, std::vector<W3dOldReadCons>& out) {
        out.clear();
        for (size_t i = 0; i < ls.size(); i++) {
            std::string l = Trim(NoComment(ls[i]));
            if (l.compare(0, 10, "Constraint") != 0) continue;
            // tiene que ser el bloque, no la palabra: "Constraint" + espacios + '{'
            std::string rest = Trim(l.substr(10));
            if (rest.empty() || rest[0] != '{') continue;

            W3dOldReadCons c;
            c.lineStart = (int)i;
            int prof = 0;
            size_t j = i;
            for (; j < ls.size(); j++) {
                std::string cod = NoComment(ls[j]);
                if (j > i) {   // los campos van adentro, nunca en la linea de apertura
                    std::string v;
                    v = Field(ls[j], "name");          if (!v.empty()) c.name = v;
                    v = Field(ls[j], "target");        if (!v.empty()) c.target = v;
                    v = Field(ls[j], "useHorizontal"); if (!v.empty()) c.horizontal = IsIf(v);
                    v = Field(ls[j], "usePitch");      if (!v.empty()) c.pitch = IsIf(v);
                    v = Field(ls[j], "copyPosX");      if (!v.empty()) c.copyX = IsIf(v);
                    v = Field(ls[j], "copyPosY");      if (!v.empty()) c.copyY = IsIf(v);
                    v = Field(ls[j], "copyPosZ");      if (!v.empty()) c.copyZ = IsIf(v);
                }
                for (size_t k = 0; k < cod.size(); k++) {
                    if (cod[k] == '{') prof++;
                    else if (cod[k] == '}') prof--;
                }
                if (prof <= 0) break;
            }
            c.lineEnd = (int)((j < ls.size()) ? j : ls.size() - 1);
            out.push_back(c);
            i = (size_t)c.lineEnd;
        }
    }
    // la copia SIN los nodos viejos: el "antes" del censo
    static bool WriteNoNodes(const std::string& destination, const std::vector<std::string>& ls,
                                 const std::vector<W3dOldReadCons>& nodes) {
        FILE* f = fopen(destination.c_str(), "wb");
        if (!f) return false;
        for (size_t i = 0; i < ls.size(); i++) {
            bool inside = false;
            for (size_t n = 0; n < nodes.size(); n++)
                if ((int)i >= nodes[n].lineStart && (int)i <= nodes[n].lineEnd) inside = true;
            if (!inside) { fputs(ls[i].c_str(), f); fputc('\n', f); }
        }
        fclose(f);
        return true;
    }

    // ---- el censo de la escena viva ----
    static void Count(std::vector<W3dRealObjCensus>& out) {
        out.clear();
        if (!SceneCollection) return;
        // preorden con la ruta armada: dos objetos con el mismo nombre en ramas distintas
        // no se pisan, y si un nodo desaparece cambia la ruta de todo lo que colgaba de el
        struct Node { Object* o; std::string path; };
        std::vector<Node> stack;
        for (size_t i = SceneCollection->Childrens.size(); i > 0; i--) {
            Node n; n.o = SceneCollection->Childrens[i-1]; n.path = "/" + n.o->name;
            stack.push_back(n);
        }
        while (!stack.empty()) {
            Node n = stack.back(); stack.pop_back();
            W3dRealObjCensus e;
            e.path = n.path; e.pos = n.o->pos; e.rotE = n.o->rotEuler; e.esc = n.o->scale;
            e.cons = (int)n.o->constraints.size();
            out.push_back(e);
            for (size_t i = n.o->Childrens.size(); i > 0; i--) {
                Node h; h.o = n.o->Childrens[i-1]; h.path = n.path + "/" + h.o->name;
                stack.push_back(h);
            }
        }
    }
    static const W3dRealObjCensus* Find(const std::vector<W3dRealObjCensus>& c, const std::string& path) {
        for (size_t i = 0; i < c.size(); i++) if (c[i].path == path) return &c[i];
        return NULL;
    }
    static bool V3Equal(const Vector3& a, const Vector3& b) {   // BIT A BIT: son los mismos floats del archivo
        return a.x == b.x && a.y == b.y && a.z == b.z;
    }
    static std::string V3Str(const Vector3& v) {
        char b[96]; snprintf(b, sizeof(b), "(%.4f,%.4f,%.4f)", v.x, v.y, v.z); return std::string(b);
    }
    // q y -q son la MISMA rotacion: comparar componente a componente inventa diferencias
    static bool QuatEqual(const Quaternion& a, const Quaternion& b, float tol) {
        float d = a.w*b.w + a.x*b.x + a.y*b.y + a.z*b.z;
        if (d < 0) d = -d;
        return d >= 1.0f - tol;
    }
    // el quaternion de MUNDO que sale del evaluador nuevo (lo unico observable de un constraint)
    static bool QuatWorld(Object* o, Quaternion& q) {
        Matrix4 W; o->GetWorldMatrix(W);
        return W3dMatrixQuat(W, q);
    }
    static Vector3 PosWorld(Object* o) { Matrix4 W; o->GetWorldMatrix(W); return Vector3(W.m[12], W.m[13], W.m[14]); }
    static Vector3 PosWorldBase(Object* o) { Matrix4 W; o->GetWorldMatrixBase(W); return Vector3(W.m[12], W.m[13], W.m[14]); }
    // la rotacion de mundo del PADRE: el objeto viejo escribia target->rot (LOCAL) y el
    // nuevo fija la orientacion de MUNDO. Con el padre en identidad son lo mismo; si algun
    // dia un archivo trae un padre rotado, esto lo pone en pantalla en vez de taparlo.
    static bool QuatParent(Object* o, Quaternion& q) {
        if (!o->Parent) { q = Quaternion(1,0,0,0); return true; }
        Matrix4 W; o->Parent->GetWorldMatrix(W);
        return W3dMatrixQuat(W, q);
    }
};

bool ScriptConstraintMigrationCmd(const std::string& cmd, std::istringstream& ss, std::string& err, bool& handled) {
    handled = true;
    // ============================================================================
    //  consmigra : LA INVERSION DE SEMANTICA (el corazon de la migracion).
    //
    //  En el modelo VIEJO el nodo Constraint apuntaba al objeto que MODIFICABA y la
    //  fuente era siempre la vista. En el NUEVO el constraint VIVE EN el objeto y el
    //  puntero es la FUENTE. O sea que las propiedades del nodo viejo van SOBRE EL
    //  OBJETO APUNTADO. Hacerlo al reves compila, abre, no tira un solo error... y la
    //  escena deja de verse bien: los billboards no miran a la camara y el domo de
    //  cielo se queda quieto. Este test es lo unico que lo atrapa.
    //
    //  Se corre en los DOS formatos que traen el nodo viejo, porque sus defaults NO se
    //  unifican a proposito (son parte del formato historico de cada uno):
    //      TEXTO: 'usePitch' default TRUE      JSON: 'pitch' default FALSE
    //  La fase A copia la forma exacta de un .w3d real (los 4 nodos: yaw
    //  solo, yaw+pitch, copyPos XYZ) y agrega el caso "sin usePitch" para fijar el
    //  default del texto. La fase C es el nodo que trae LAS DOS cosas: da DOS entradas
    //  en el stack del mismo objeto, posicion primero y rotacion despues.
    // ============================================================================
    if (cmd == "consmigrate") {
        bool ok = true;
        extern void RestartScene();
        RestartScene();
        PlayAnimation = false;

        // --- A: el formato TEXTO, con la forma de un .w3d autorado a mano ---
        {
            std::string body =
                "        Mesh { name: \"Arbol1\" }\n"
                "        Mesh { name: \"Fruta\" }\n"
                "        Mesh { name: \"Cielo\" }\n"
                "        Mesh { name: \"poste_lampara1\" }\n"
                "        Constraint {\n"
                "            name: \"Arbol1 a Camara\"\n"
                "            target: \"Arbol1\"\n"
                "            useHorizontal: true\n"
                "            usePitch: false\n"
                "        }\n"
                "        Constraint {\n"
                "            name: \"Fruta a Camara\"\n"
                "            target: \"Fruta\"\n"
                "            useHorizontal: true\n"
                "            usePitch: true\n"
                "        }\n"
                "        Constraint {\n"
                "            name: \"Cielo enganchado a vista\"\n"
                "            target: \"Cielo\"\n"
                "            useHorizontal: false\n"
                "            usePitch: false\n"
                "            copyPosX: true\n"
                "            copyPosY: true\n"
                "            copyPosZ: true\n"
                "        }\n"
                "        Constraint {\n"
                "            name: \"lampara1 a Camara\"\n"
                "            target: \"poste_lampara1\"\n"
                "            useHorizontal: true\n"
                "        }\n";   // SIN usePitch: en el TEXTO el default es true
            if (!W3dMigTest::OpenText(W3dDebugFile("consmigra_texto.w3d"), body, err)) {
                err = "consmigra: " + err; return false; }

            // 1) ninguno de los 4 nodos viejos quedo en la escena (no tenian hijos)
            const char* nodes[4] = { "Arbol1 a Camara", "Fruta a Camara",
                                     "Cielo enganchado a vista", "lampara1 a Camara" };
            std::string remained;
            for (int i = 0; i < 4; i++)
                if (DlCountName(nodes[i]) != 0) remained += std::string(" ") + nodes[i];
            printf("      [consmigra] A nodos viejos que quedaron en la escena:%s %s\n",
                   remained.empty() ? " ninguno" : remained.c_str(), remained.empty() ? "OK" : "<-- MAL");
            if (!remained.empty()) ok = false;

            // 2) LA INVERSION: las props estan sobre el objeto APUNTADO
            Object* tree  = W3dMigTest::Find("Arbol1");
            Object* fruit = W3dMigTest::Find("Fruta");
            Object* sky   = W3dMigTest::Find("Cielo");
            Object* post  = W3dMigTest::Find("post_lamp1");
            const bool a1 = (W3dMigTest::Count(tree) == 1) && W3dMigTest::IsBillboard(tree, 0, true, false);
            const bool a2 = (W3dMigTest::Count(fruit) == 1) && W3dMigTest::IsBillboard(fruit, 0, true, true);
            const bool a3 = (W3dMigTest::Count(sky) == 1) && W3dMigTest::IsCopyLocView(sky, 0, true, true, true);
            const bool a4 = (W3dMigTest::Count(post) == 1) && W3dMigTest::IsBillboard(post, 0, true, true);
            printf("      [consmigra] A 'Arbol1'            -> %s %s (esperado Billboard(yaw))\n",
                   W3dMigTest::Describe(tree).c_str(), a1 ? "OK" : "<-- MAL");
            printf("      [consmigra] A 'Fruta'             -> %s %s (esperado Billboard(yaw+pitch))\n",
                   W3dMigTest::Describe(fruit).c_str(), a2 ? "OK" : "<-- MAL");
            printf("      [consmigra] A 'Cielo'             -> %s %s (esperado Copy Location(vista XYZ))\n",
                   W3dMigTest::Describe(sky).c_str(), a3 ? "OK" : "<-- MAL");
            printf("      [consmigra] A 'poste_lampara1'    -> %s %s (esperado Billboard(yaw+pitch): TEXTO sin usePitch = true)\n",
                   W3dMigTest::Describe(post).c_str(), a4 ? "OK" : "<-- MAL");
            if (!a1 || !a2 || !a3 || !a4) ok = false;

            // 3) no se invento NINGUN constraint de mas (si la inversion se hace al reves,
            //    los constraints se crean sobre el nodo viejo y ahi se pierden: los 4 de
            //    arriba dan 0 y este total tambien)
            const int tot = W3dMigTest::TotalScene();
            printf("      [consmigra] A constraints en TODA la escena: %d (esperado 4) %s\n",
                   tot, tot == 4 ? "OK" : "<-- MAL");
            if (tot != 4) ok = false;
        }

        // --- B: el formato JSON, con SU default de 'pitch' (false, distinto al del texto) ---
        {
            std::string objs =
                "    { \"type\": \"object\", \"name\": \"Arbol1\" },\n"
                "    { \"type\": \"object\", \"name\": \"Cielo\" },\n"
                "    { \"type\": \"constraint\", \"name\": \"Arbol1 a Camara\",\n"
                "      \"target\": \"Arbol1\", \"horizontal\": true },\n"
                "    { \"type\": \"constraint\", \"name\": \"Cielo enganchado a vista\",\n"
                "      \"target\": \"Cielo\", \"horizontal\": false, \"pitch\": false,\n"
                "      \"copyPos\": [true, true, true] }\n";
            if (!W3dMigTest::OpenJson(W3dDebugFile("consmigra_json.w3d"), objs, err)) {
                err = "consmigra: " + err; return false; }
            Object* tree  = W3dMigTest::Find("Arbol1");
            Object* sky   = W3dMigTest::Find("Cielo");
            const bool b0 = (DlCountName("Arbol1 a Camara") == 0 &&
                             DlCountName("Cielo enganchado a vista") == 0);
            // SIN "pitch" en el JSON el default es FALSE -> billboard tipo arbol (en el
            // TEXTO el mismo nodo daba yaw+pitch). Los defaults NO se unifican.
            const bool b1 = (W3dMigTest::Count(tree) == 1) && W3dMigTest::IsBillboard(tree, 0, true, false);
            const bool b2 = (W3dMigTest::Count(sky) == 1) && W3dMigTest::IsCopyLocView(sky, 0, true, true, true);
            printf("      [consmigra] B (JSON) nodos viejos fuera de la escena %s | 'Arbol1' -> %s %s "
                   "(esperado Billboard(yaw): JSON sin pitch = false) | 'Cielo' -> %s %s\n",
                   b0 ? "OK" : "<-- MAL", W3dMigTest::Describe(tree).c_str(), b1 ? "OK" : "<-- MAL",
                   W3dMigTest::Describe(sky).c_str(), b2 ? "OK" : "<-- MAL");
            if (!b0 || !b1 || !b2) ok = false;
        }

        // --- C: UN nodo con LAS DOS cosas -> DOS entradas, posicion primero ---
        {
            std::string body =
                "        Mesh { name: \"Doble\" }\n"
                "        Constraint {\n"
                "            name: \"Doble a Camara\"\n"
                "            target: \"Doble\"\n"
                "            useHorizontal: true\n"
                "            usePitch: false\n"
                "            copyPosX: false\n"
                "            copyPosY: true\n"
                "            copyPosZ: false\n"
                "        }\n";
            if (!W3dMigTest::OpenText(W3dDebugFile("consmigra_doble.w3d"), body, err)) {
                err = "consmigra: " + err; return false; }
            Object* d = W3dMigTest::Find("Doble");
            const bool c1 = (W3dMigTest::Count(d) == 2) &&
                            W3dMigTest::IsCopyLocView(d, 0, false, true, false) &&
                            W3dMigTest::IsBillboard(d, 1, true, false);
            printf("      [consmigra] C un nodo con posicion Y rotacion -> %s %s "
                   "(esperado Copy Location primero y Billboard despues)\n",
                   W3dMigTest::Describe(d).c_str(), c1 ? "OK" : "<-- MAL");
            if (!c1) ok = false;
        }

        if (!ok) { err = "consmigrate: la migracion del objeto Constraint viejo no da lo que daba el objeto viejo"; return false; }
        printf("      [consmigra] OK (texto y JSON: las props del nodo viejo van al objeto APUNTADO, con el default de pitch de cada formato)\n");
        return true;
    }

    // ============================================================================
    //  consmigrahijos : EL NODO VIEJO CON HIJOS NO PUEDE MOVER GEOMETRIA.
    //
    //  Los 7 nodos reales de los .w3d que lo destaparon no tienen hijos y por eso el nodo
    //  DESAPARECE. Pero el formato lo permite, y ahi la unica opcion segura es la de
    //  CERO MATEMATICA: el nodo queda como Empty con el MISMO nombre y la MISMA
    //  pos/rot/getScale. Si en cambio se borrara, los hijos entran por ~Object, que los
    //  sube al padre con "pos += pos del nodo": eso conserva la posicion de mundo SOLO
    //  si el nodo tenia rotacion identidad y escala 1. Con escala 2 y un yaw de 30
    //  grados -lo de este test- el hijo se MUEVE, en silencio y para siempre.
    // ============================================================================
    if (cmd == "consmigratechildren") {
        bool ok = true;
        extern void RestartScene();
        RestartScene();
        PlayAnimation = false;
        // OJO con el mapeo del formato de texto: y -> pos.z y z -> pos.y (ApplyCommonProps),
        // y 'rz' es el YAW. El nodo queda en pos (1,3,2), escala 2 y yaw 30.
        // El hijo esta en local (0,1,0) -el eje Y, que el yaw NO toca-, asi que su mundo es
        // (1,3,2) + 2*(0,1,0) = (1,5,2). Si el nodo se borrara y ~Object promoviera al hijo,
        // quedaria en (1,4,2): la escala se perderia y el objeto se movria un metro.
        std::string body =
            "        Mesh { name: \"Arbol1\" }\n"
            "        Constraint {\n"
            "            name: \"Nodo con hijo\"\n"
            "            target: \"Arbol1\"\n"
            "            useHorizontal: true\n"
            "            usePitch: false\n"
            "            x: 1\n"
            "            y: 2\n"
            "            z: 3\n"
            "            rz: 30\n"
            "            scale: 2\n"
            "            Mesh {\n"
            "                name: \"HijoDelNodo\"\n"
            "                x: 0\n"
            "                y: 0\n"
            "                z: 1\n"
            "            }\n"
            "        }\n";
        if (!W3dMigTest::OpenText(W3dDebugFile("consmigrahijos.w3d"), body, err)) {
            err = "consmigrahijos: " + err; return false; }

        // 1) la props igual pasaron al objeto apuntado (tener hijos no cambia eso)
        Object* tree = W3dMigTest::Find("Arbol1");
        const bool props = (W3dMigTest::Count(tree) == 1) && W3dMigTest::IsBillboard(tree, 0, true, false);
        printf("      [consmigrahijos] 'Arbol1' -> %s %s\n",
               W3dMigTest::Describe(tree).c_str(), props ? "OK" : "<-- MAL");
        if (!props) ok = false;

        // 2) el nodo SIGUE en la escena, como Empty, con el mismo nombre y la misma transform
        Object* node = W3dMigTest::Find("Nodo con hijo");
        const bool isEmpty = node && node->getType() == ObjectType::empty;
        const bool sameT = node &&
                            fabsf(node->pos.x - 1.0f) < 1e-4f && fabsf(node->pos.y - 3.0f) < 1e-4f &&
                            fabsf(node->pos.z - 2.0f) < 1e-4f &&
                            fabsf(node->scale.x - 2.0f) < 1e-4f && fabsf(node->scale.y - 2.0f) < 1e-4f &&
                            fabsf(node->scale.z - 2.0f) < 1e-4f &&
                            fabsf(node->rotEuler.y - 30.0f) < 1e-3f;
        printf("      [consmigrahijos] el nodo queda como Empty=%s | pos=(%.3f,%.3f,%.3f) escala=%.3f yaw=%.3f "
               "(esperado (1,3,2) esc 2 yaw 30) %s | sin constraints propios=%s\n",
               isEmpty ? "si" : "NO", node ? node->pos.x : 0.0f, node ? node->pos.y : 0.0f,
               node ? node->pos.z : 0.0f, node ? node->scale.x : 0.0f, node ? node->rotEuler.y : 0.0f,
               sameT ? "OK" : "<-- MAL", (node && node->constraints.empty()) ? "si" : "NO");
        if (!isEmpty || !sameT || !node->constraints.empty()) ok = false;

        // 3) el hijo sigue colgando de EL y EN LA MISMA POSICION DE MUNDO
        Object* child = W3dMigTest::Find("HijoDelNodo");
        const bool attached = child && child->Parent == node;
        Vector3 w = child ? child->GetGlobalPositionBase() : Vector3(0, 0, 0);
        const bool inSuPlace = child && fabsf(w.x - 1.0f) < 1e-3f && fabsf(w.y - 5.0f) < 1e-3f &&
                                       fabsf(w.z - 2.0f) < 1e-3f;
        printf("      [consmigrahijos] el hijo cuelga del nodo=%s | mundo=(%.3f,%.3f,%.3f) (esperado (1,5,2)) %s\n",
               attached ? "si" : "NO", w.x, w.y, w.z, inSuPlace ? "OK" : "<-- MAL (se movio geometria del usuario)");
        if (!attached || !inSuPlace) ok = false;

        if (!ok) { err = "consmigratechildren: el nodo viejo con hijos no se convierte en un Empty en su lugar"; return false; }
        printf("      [consmigrahijos] OK (con hijos el nodo queda como Empty, misma transform, cero matematica)\n");
        return true;
    }

    // ============================================================================
    //  consmigrasubarbol : EL FALLO MAS CARO Y MAS MUDO DE LOS DOS LECTORES.
    //
    //  BuildObjectRecursive (import_w3d.cpp) hace 'if (!obj) return;' antes de bajar a
    //  los hijos: si la rama del nodo viejo devuelve NULL -que es lo mas natural del
    //  mundo cuando se da de baja una clase- SE LLEVA PUESTO EL SUBARBOL ENTERO, sin
    //  un solo error. Por eso las dos ramas DEVUELVEN UN OBJETO VALIDO (el Empty) y por
    //  eso este test cuelga 3 niveles del nodo viejo y los cuenta uno por uno.
    // ============================================================================
    if (cmd == "consmigratesubtree") {
        bool ok = true;
        extern void RestartScene();
        RestartScene();
        PlayAnimation = false;
        std::string body =
            "        Mesh { name: \"Arbol1\" }\n"
            "        Constraint {\n"
            "            name: \"Nodo con subarbol\"\n"
            "            target: \"Arbol1\"\n"
            "            useHorizontal: true\n"
            "            usePitch: false\n"
            "            Mesh {\n"
            "                name: \"N1\"\n"
            "                Mesh {\n"
            "                    name: \"N2\"\n"
            "                    Mesh { name: \"N3\" }\n"
            "                }\n"
            "            }\n"
            "        }\n";
        if (!W3dMigTest::OpenText(W3dDebugFile("consmigrasubarbol.w3d"), body, err)) {
            err = "consmigrasubarbol: " + err; return false; }

        Object* node = W3dMigTest::Find("Nodo con subarbol");
        Object* n1 = W3dMigTest::Find("N1");
        Object* n2 = W3dMigTest::Find("N2");
        Object* n3 = W3dMigTest::Find("N3");
        const bool be = (n1 && n2 && n3);
        const bool chain = be && node && n1->Parent == node && n2->Parent == n1 && n3->Parent == n2;
        printf("      [consmigrasubarbol] N1=%s N2=%s N3=%s | la cadena nodo>N1>N2>N3 %s\n",
               n1 ? "is" : "PERDIDO", n2 ? "is" : "PERDIDO", n3 ? "is" : "PERDIDO",
               chain ? "OK" : "<-- MAL");
        if (!be || !chain) ok = false;

        Object* tree = W3dMigTest::Find("Arbol1");
        const bool props = (W3dMigTest::Count(tree) == 1) && W3dMigTest::IsBillboard(tree, 0, true, false);
        printf("      [consmigrasubarbol] y las props igual llegaron a 'Arbol1' -> %s %s\n",
               W3dMigTest::Describe(tree).c_str(), props ? "OK" : "<-- MAL");
        if (!props) ok = false;

        if (!ok) { err = "consmigratesubtree: el subarbol de un nodo constraint viejo se pierde al abrir"; return false; }
        printf("      [consmigrasubarbol] OK (el lector devuelve un objeto VALIDO: los 3 niveles sobreviven)\n");
        return true;
    }

    // ============================================================================
    //  consmigrasintarget: SIN TARGET EL CONSTRAINT VIEJO NO HACIA NADA.
    //
    //  RenderObject arrancaba con "if (!target) return". O sea que un nodo con el
    //  target vacio, o con un nombre que no esta en la escena, era decorado. La
    //  tentacion es inventarle algo (un billboard "suelto", o apuntar al padre): eso
    //  agrega un efecto que el archivo local NUNCA tuvo. Se avisa y no se migra
    //  nada; el subarbol, eso si, no se toca.
    // ============================================================================
    if (cmd == "consmigratenotarget") {
        bool ok = true;
        extern void RestartScene();
        RestartScene();
        PlayAnimation = false;
        std::string body =
            "        Mesh { name: \"Arbol1\" }\n"
            "        Constraint {\n"
            "            name: \"Sin target\"\n"
            "            useHorizontal: true\n"
            "            usePitch: true\n"
            "        }\n"
            "        Constraint {\n"
            "            name: \"Target fantasma\"\n"
            "            target: \"NoExisteEsteObjeto\"\n"
            "            useHorizontal: true\n"
            "            copyPosX: true\n"
            "            Mesh { name: \"HijoDelFantasma\" }\n"
            "        }\n";
        if (!W3dMigTest::OpenText(W3dDebugFile("consmigrasintarget.w3d"), body, err)) {
            err = "consmigrasintarget: " + err; return false; }

        // 1) no se invento NI UN constraint en toda la escena
        const int tot = W3dMigTest::TotalScene();
        printf("      [consmigrasintarget] constraints en TODA la escena: %d (esperado 0) %s\n",
               tot, tot == 0 ? "OK" : "<-- MAL (se invento un constraint que el archivo no tenia)");
        if (tot != 0) ok = false;

        // 2) el nodo SIN hijos desaparece igual (no hacia nada y no tiene nada colgado)
        const bool outside = (DlCountName("Sin target") == 0);
        printf("      [consmigrasintarget] el nodo sin target ni hijos sale de la escena: %s\n",
               outside ? "OK" : "<-- MAL");
        if (!outside) ok = false;

        // 3) pero el que TIENE hijos no se lleva a nadie puesto
        Object* ghost = W3dMigTest::Find("Target fantasma");
        Object* child = W3dMigTest::Find("HijoDelFantasma");
        const bool subOk = (ghost != NULL && child != NULL && child->Parent == ghost);
        printf("      [consmigrasintarget] el nodo con target fantasma conserva su hijo: %s\n",
               subOk ? "OK" : "<-- MAL (se perdio el subarbol)");
        if (!subOk) ok = false;

        // 4) y AVISA: sin aviso el usuario no tiene forma de enterarse de que su archivo
        //    traia un nodo que no hacia nada
        const int notices = W3dConstraintTest::LinesContaining("no esta en la escena: no hacia nada");
        printf("      [consmigrasintarget] avisos en el log: %d (esperado 2) %s\n",
               notices, notices == 2 ? "OK" : "<-- MAL");
        if (notices != 2) ok = false;

        if (!ok) { err = "consmigratenotarget: un nodo constraint viejo sin target no se trata como lo que era (nada)"; return false; }
        printf("      [consmigrasintarget] OK (sin target no se inventa nada, se avisa, y el subarbol queda intacto)\n");
        return true;
    }

    // ============================================================================
    //  consmigrachoque : UN NODO VIEJO CON EL MISMO NOMBRE QUE UN OBJETO REAL.
    //
    //  Los nodos Constraint viejos son objetos del arbol como cualquier otro, asi que entran
    //  a la reparacion de nombres unicos. Si un nodo se llama igual que una malla del usuario
    //  y GANA EL PREORDEN (viene antes en el archivo), el que se lleva el ".001" es LA MALLA
    //  -- y el nodo desaparece unas lineas despues. Queda entonces un "Cielo.001" solo, sin
    //  ningun "Cielo" al lado que lo explique, para siempre y en el archivo guardado; los
    //  object("Cielo") de lua dejan de encontrarlo. Es corrupcion SILENCIOSA: no hay ni un
    //  error, y el aviso de renombrado dice la verdad (habia dos "Cielo") sin que el usuario
    //  pueda saber que el segundo era un nodo que ya no existe.
    //
    //  El arreglo es de ORDEN: la migracion corre ANTES de W3dNamesRepairScene, o sea que
    //  los nodos que se van ya no estan cuando se cuentan los duplicados. Y como la reparacion
    //  nunca le cambia el nombre al PRIMER portador (que es justo el que devuelve el preorden
    //  de la busqueda por nombre), resolver el target antes no cambia a quien resuelve.
    //
    //  Fase B: el caso limite, el nodo llamado igual QUE SU PROPIO TARGET. Antes el preorden
    //  devolvia el nodo, el guardia 'dest == p.node' lo mandaba a "sin target" y el constraint
    //  se perdia igual. Ahora la busqueda saltea a los nodos que se van y encuentra la malla.
    // ============================================================================
    if (cmd == "consmigratecollision") {
        bool ok = true;
        extern void RestartScene();
        RestartScene();
        PlayAnimation = false;

        // --- A: el nodo se llama como OTRO objeto real, y viene ANTES en el archivo ---
        {
            std::string body =
                "        Constraint {\n"
                "            name: \"Cielo\"\n"
                "            target: \"Arbol1\"\n"
                "            useHorizontal: true\n"
                "            usePitch: false\n"
                "        }\n"
                "        Mesh { name: \"Arbol1\" }\n"
                "        Mesh { name: \"Cielo\" }\n";
            if (!W3dMigTest::OpenText(W3dDebugFile("consmigrachoque_a.w3d"), body, err)) {
                err = "consmigrachoque: " + err; return false; }

            // 1) LA MALLA DEL USUARIO CONSERVA SU NOMBRE. Sin el arreglo hay un "Cielo.001"
            //    y ningun "Cielo": eso es lo que rompe los object("Cielo") de lua.
            const int skies  = DlCountName("Cielo");
            const int rename = DlCountName("Cielo.001");
            printf("      [consmigrachoque] A 'Cielo' en la escena: %d (esperado 1) | 'Cielo.001': %d (esperado 0) %s\n",
                   skies, rename, (skies == 1 && rename == 0) ? "OK" : "<-- MAL (la reparacion renombro la MALLA)");
            if (skies != 1 || rename != 0) ok = false;

            // 2) y el que quedo es la MALLA, no el nodo (el nodo no tenia hijos: se fue)
            Object* sky = W3dMigTest::Find("Cielo");
            const bool isMesh = (sky != NULL && sky->getType() == ObjectType::mesh);
            printf("      [consmigrachoque] A el 'Cielo' que quedo es la malla: %s\n",
                   isMesh ? "OK" : "<-- MAL (quedo el nodo viejo)");
            if (!isMesh) ok = false;

            // 3) la migracion en si no se rompio: el billboard esta sobre 'Arbol1' y no hay
            //    ningun constraint de mas dando vueltas
            Object* tree = W3dMigTest::Find("Arbol1");
            const bool mig = (W3dMigTest::Count(tree) == 1) && W3dMigTest::IsBillboard(tree, 0, true, false);
            const int tot = W3dMigTest::TotalScene();
            printf("      [consmigrachoque] A 'Arbol1' -> %s | constraints en la escena: %d (esperado 1) %s\n",
                   W3dMigTest::Describe(tree).c_str(), tot, (mig && tot == 1) ? "OK" : "<-- MAL");
            if (!mig || tot != 1) ok = false;
        }

        // --- B: el nodo se llama IGUAL QUE SU PROPIO TARGET (y gana el preorden) ---
        {
            std::string body =
                "        Constraint {\n"
                "            name: \"Arbol1\"\n"
                "            target: \"Arbol1\"\n"
                "            useHorizontal: true\n"
                "            usePitch: true\n"
                "        }\n"
                "        Mesh { name: \"Arbol1\" }\n";
            if (!W3dMigTest::OpenText(W3dDebugFile("consmigrachoque_b.w3d"), body, err)) {
                err = "consmigrachoque: " + err; return false; }

            Object* tree = W3dMigTest::Find("Arbol1");
            const bool name = (DlCountName("Arbol1") == 1 && DlCountName("Arbol1.001") == 0);
            const bool isMesh = (tree != NULL && tree->getType() == ObjectType::mesh);
            // el constraint SI se migra: el target existe, era el nodo el que estorbaba
            const bool mig = (W3dMigTest::Count(tree) == 1) && W3dMigTest::IsBillboard(tree, 0, true, true);
            printf("      [consmigrachoque] B nodo homonimo de su target: 'Arbol1' unico %s | es la malla %s | -> %s %s\n",
                   name ? "OK" : "MAL", isMesh ? "OK" : "MAL",
                   W3dMigTest::Describe(tree).c_str(), mig ? "OK" : "<-- MAL");
            if (!name || !isMesh || !mig) ok = false;
        }

        if (!ok) { err = "consmigratecollision: un nodo constraint viejo homonimo de un objeto real corrompe los nombres"; return false; }
        printf("      [consmigrachoque] OK (los nodos que se van no entran a la reparacion de nombres: la malla conserva el suyo)\n");
        return true;
    }

    // ============================================================================
    //  consmigracadena : UN NODO VIEJO QUE APUNTA A OTRO NODO VIEJO.
    //
    //  El objeto Constraint viejo apuntaba a geometria, asi que esto no puede pasar en un
    //  archivo real -- pero el formato lo permite y un .w3d editado a mano lo trae. Empujar
    //  el constraint sobre el nodo apuntado "funciona" y compila: el nodo se borra unas
    //  iteraciones despues y se lleva el constraint con el, MUDO. Peor: como los nodos se
    //  procesan en el orden del archivo, que se pierda mudo o que avise dependia de cual de
    //  los dos venia primero.
    //
    //  Lo que se fija: el nodo que se va NO es un destino valido (venga en el orden que
    //  venga), no se inventa ni se pierde ningun constraint, y SE AVISA con un texto que
    //  dice lo que pasa de verdad -- no el generico "el target no esta en la escena", que
    //  seria mentira: el target estaba.
    // ============================================================================
    if (cmd == "consmigratechain") {
        bool ok = true;
        extern void RestartScene();
        RestartScene();
        PlayAnimation = false;

        // los dos ORDENES posibles: el nodo apuntado despues (A) y antes (B) del que apunta
        struct Case { const char* name; const char* body; };
        const Case cases[2] = {
            { "el apuntado viene DESPUES",
              "        Mesh { name: \"Arbol1\" }\n"
              "        Constraint {\n"
              "            name: \"NodoA\"\n"
              "            target: \"NodoB\"\n"
              "            useHorizontal: true\n"
              "            usePitch: false\n"
              "        }\n"
              "        Constraint {\n"
              "            name: \"NodoB\"\n"
              "            target: \"Arbol1\"\n"
              "            useHorizontal: true\n"
              "            usePitch: false\n"
              "        }\n" },
            { "el apuntado viene ANTES",
              "        Mesh { name: \"Arbol1\" }\n"
              "        Constraint {\n"
              "            name: \"NodoB\"\n"
              "            target: \"Arbol1\"\n"
              "            useHorizontal: true\n"
              "            usePitch: false\n"
              "        }\n"
              "        Constraint {\n"
              "            name: \"NodoA\"\n"
              "            target: \"NodoB\"\n"
              "            useHorizontal: true\n"
              "            usePitch: false\n"
              "        }\n" }
        };
        for (int k = 0; k < 2; k++) {
            std::string path = W3dDebugFile(k == 0 ? "consmigracadena_a.w3d" : "consmigracadena_b.w3d");
            // el log es un ring que sobrevive a la apertura: se cuenta el DELTA de esta vuelta
            const int noticesPrev = W3dConstraintTest::LinesContaining("es OTRO constraint viejo");
            if (!W3dMigTest::OpenText(path, cases[k].body, err)) {
                err = "consmigracadena: " + err; return false; }

            // 1) el unico constraint de toda la escena es el de NodoB sobre la malla: el de
            //    NodoA no se empujo sobre un Empty condenado (ahi se perderia mudo)
            Object* tree = W3dMigTest::Find("Arbol1");
            const bool mig = (W3dMigTest::Count(tree) == 1) && W3dMigTest::IsBillboard(tree, 0, true, false);
            const int tot = W3dMigTest::TotalScene();
            // 2) los dos nodos salieron de la escena (ninguno tenia hijos)
            const bool outside = (DlCountName("NodoA") == 0 && DlCountName("NodoB") == 0);
            // 3) *** EL AVISO ***: dice que el target era otro constraint viejo, no el generico
            const int notifies = W3dConstraintTest::LinesContaining("es OTRO constraint viejo") - noticesPrev;
            printf("      [consmigracadena] %-24s 'Arbol1' -> %s | total %d (esperado 1) %s | nodos fuera %s | aviso %d (esperado 1) %s\n",
                   cases[k].name, W3dMigTest::Describe(tree).c_str(), tot,
                   (mig && tot == 1) ? "OK" : "<-- MAL", outside ? "OK" : "<-- MAL",
                   notifies, notifies == 1 ? "OK" : "<-- MAL (se perdio MUDO)");
            if (!mig || tot != 1 || !outside || notifies != 1) ok = false;
        }

        if (!ok) { err = "consmigratechain: un nodo viejo que apunta a otro nodo viejo pierde su constraint sin avisar"; return false; }
        printf("      [consmigracadena] OK (un nodo condenado no es destino valido, y se avisa en los dos ordenes)\n");
        return true;
    }

    // ============================================================================
    //  consreal <ruta.w3d>: LA MIGRACION CONTRA UN ARCHIVO DE VERDAD.
    //
    //  Los consmigra* prueban la migracion con .w3d que fabrica el propio test: cuatro
    //  nodos pelados, sin mallas, sin materiales, sin instancias, sin espejos. Los
    //  los proyectos de prueba tienen 300 objetos, Instances que apuntan por nombre, un
    //  Mirror sobre una Coleccion entera y assets en disco: son el unico lugar donde se
    //  puede ver si la migracion, ademas de mover las propiedades bien, NO SE LLEVA
    //  PUESTO NADA. Este test se corre con una COPIA (los proyectos de prueba son solo
    //  lectura) y no depende de conocer el contenido: todo lo que espera lo saca del
    //  propio archivo.
    //
    //  El "antes" no se inventa: se fabrica una copia del .w3d SIN los bloques
    //  Constraint y se la abre con el MISMO lector. Ese es el censo de referencia. Si la
    //  migracion pierde un objeto, o cambia una posicion, o reparenta algo, sale como
    //  una diferencia entre dos censos y no como un numero que hay que creerle a nadie.
    //
    //  Fases:
    //    A. escanear el texto: que nodos viejos hay y que trae cada uno.
    //    B. censo de referencia (la copia sin nodos).
    //    C. abrir el archivo REAL: censo identico salvo los nodos viejos, que no estan.
    //    D. cada objeto apuntado tiene EXACTAMENTE el constraint que le corresponde.
    //    E. EL EFECTO ES EL MISMO QUE ANTES: con 5 camaras, la orientacion de mundo que
    //       da el evaluador nuevo contra la formula del objeto viejo (W3dConstraintTest::
    //       OldBillboard, copiada de Constraint.cpp:44-55), y la posicion del cielo
    //       contra la posicion de la camara eje por eje.
    //    F. DOS camaras distintas seguidas: dan resultados distintos (que es para lo que
    //       existe todo el diseno) y ningun campo del objeto cambia.
    //    G. guardar la copia migrada y REABRIRLA: los constraints siguen, y pos/rotEuler
    //       de todos los objetos son los del censo de referencia BIT A BIT (o sea que no
    //       quedo nada horneado).
    // ============================================================================
    if (cmd == "consreal") {
        std::string path; std::getline(ss, path);
        { size_t p = path.find_first_not_of(" \t"); path = (p == std::string::npos) ? std::string() : path.substr(p); }
        { size_t p = path.find_last_not_of(" \t"); if (p != std::string::npos) path = path.substr(0, p + 1); }
        if (path.empty()) { err = "consreal: falta la ruta del .w3d (usa una COPIA: los del dueno son solo lectura)"; return false; }
        if (!w3dFileSystem::FileExists(path)) { err = "consreal: no existe " + path; return false; }

        extern void RestartScene();
        extern bool SaveW3D(const std::string&);
        bool ok = true;
        PlayAnimation = false;

        // --- A: que trae el archivo ---
        std::vector<std::string> ls;
        if (!W3dRealTest::Lines(path, ls)) { err = "consreal: no pude leer " + path; return false; }
        std::vector<W3dOldReadCons> nodes;
        W3dRealTest::Scan(ls, nodes);
        printf("      [consreal] === %s : %d nodo(s) Constraint viejo(s) ===\n", path.c_str(), (int)nodes.size());
        if (nodes.empty()) { err = "consreal: " + path + " no tiene ningun nodo Constraint viejo (archivo equivocado?)"; return false; }
        for (size_t i = 0; i < nodes.size(); i++)
            printf("      [consreal] A  '%s' -> target '%s' | horizontal=%s pitch=%s | copyPos %s%s%s\n",
                   nodes[i].name.c_str(), nodes[i].target.c_str(),
                   nodes[i].horizontal ? "si" : "no", nodes[i].pitch ? "si" : "no",
                   nodes[i].copyX ? "X" : "-", nodes[i].copyY ? "Y" : "-", nodes[i].copyZ ? "Z" : "-");

        // --- B: el censo de REFERENCIA (la misma escena sin los nodos viejos) ---
        // la copia va AL LADO del original: las rutas de los .obj del archivo son
        // relativas a la carpeta del .w3d, asi que moverla de directorio la rompe
        std::string dir = path, base = path;
        { size_t p = path.find_last_of("/\\");
          if (p != std::string::npos) { dir = path.substr(0, p + 1); base = path.substr(p + 1); }
          else dir = ""; }
        const std::string fNoNodes  = dir + "consreal_sinnodos_" + base;
        const std::string fMigrated = dir + "consreal_migrated_"  + base;
        if (!W3dRealTest::WriteNoNodes(fNoNodes, ls, nodes)) {
            err = "consreal: no pude escribir la copia de referencia " + fNoNodes + " (la carpeta tiene que ser tuya, no la del dueno)"; return false; }

        RestartScene();
        OpenProjectNow(fNoNodes);
        std::vector<W3dRealObjCensus> ref;
        W3dRealTest::Count(ref);
        int consRef = 0; for (size_t i = 0; i < ref.size(); i++) consRef += ref[i].cons;
        printf("      [consreal] B  censo de referencia (sin los nodos viejos): %d objetos, %d constraints %s\n",
               (int)ref.size(), consRef, consRef == 0 ? "OK" : "<-- MAL (la referencia no puede traer constraints)");
        if (ref.empty()) { err = "consreal: la copia de referencia abrio vacia"; return false; }
        if (consRef != 0) ok = false;

        // --- C: el archivo REAL. Mismo censo, menos los nodos viejos ---
        RestartScene();
        OpenProjectNow(path);
        std::vector<W3dRealObjCensus> mig;
        W3dRealTest::Count(mig);

        // C.1 ninguno de los nodos viejos quedo (ninguno de los reales tiene hijos)
        {
            std::string remained;
            for (size_t i = 0; i < nodes.size(); i++)
                if (DlCountName(nodes[i].name) != 0) remained += " '" + nodes[i].name + "'";
            printf("      [consreal] C1 nodos viejos que siguen en la escena:%s %s\n",
                   remained.empty() ? " ninguno" : remained.c_str(), remained.empty() ? "OK" : "<-- MAL");
            if (!remained.empty()) ok = false;
        }
        // C2: OBJETO POR OBJETO contra la referencia. Es la prueba de que no se perdio
        //     ni un subarbol y de que nada se movio (los campos se comparan BIT A BIT).
        {
            int missing = 0, extra = 0, moved = 0;
            std::string detail;
            for (size_t i = 0; i < ref.size(); i++) {
                const W3dRealObjCensus* m = W3dRealTest::Find(mig, ref[i].path);
                if (!m) { missing++; if (missing <= 5) detail += " FALTA " + ref[i].path; continue; }
                if (!W3dRealTest::V3Equal(m->pos, ref[i].pos) ||
                    !W3dRealTest::V3Equal(m->rotE, ref[i].rotE) ||
                    !W3dRealTest::V3Equal(m->esc, ref[i].esc)) {
                    moved++;
                    if (moved <= 5) detail += " MOVIDO " + ref[i].path + " pos" +
                        W3dRealTest::V3Str(ref[i].pos) + "->" + W3dRealTest::V3Str(m->pos) +
                        " rot" + W3dRealTest::V3Str(ref[i].rotE) + "->" + W3dRealTest::V3Str(m->rotE);
                }
            }
            for (size_t i = 0; i < mig.size(); i++)
                if (!W3dRealTest::Find(ref, mig[i].path)) {
                    extra++; if (extra <= 5) detail += " SOBRA " + mig[i].path;
                }
            printf("      [consreal] C2 censo: referencia %d objetos / migrado %d | faltan %d | sobran %d | con pos-rot-escala cambiada %d %s%s\n",
                   (int)ref.size(), (int)mig.size(), missing, extra, moved,
                   (missing || extra || moved) ? "<-- MAL" : "OK", detail.c_str());
            if (missing || extra || moved) ok = false;
        }

        // --- D: cada objeto APUNTADO tiene lo que le corresponde ---
        int expected = 0;
        for (size_t i = 0; i < nodes.size(); i++) {
            const W3dOldReadCons& n = nodes[i];
            Object* t = W3dMigTest::Find(n.target);
            if (!t) { printf("      [consreal] D  '%s': el target '%s' no esta en la escena <-- MAL\n",
                             n.name.c_str(), n.target.c_str()); ok = false; continue; }
            const bool wantsRot = (n.horizontal || n.pitch);
            const bool wantsPos = (n.copyX || n.copyY || n.copyZ);
            int idx = 0; bool good = true;
            if (wantsPos) { good = good && W3dMigTest::IsCopyLocView(t, idx, n.copyX, n.copyY, n.copyZ); idx++; expected++; }
            if (wantsRot) { good = good && W3dMigTest::IsBillboard(t, idx, n.horizontal, n.pitch); idx++; expected++; }
            good = good && (W3dMigTest::Count(t) == idx);
            printf("      [consreal] D  '%s' -> %s %s (esperado %s%s%s)\n",
                   n.target.c_str(), W3dMigTest::Describe(t).c_str(), good ? "OK" : "<-- MAL",
                   wantsPos ? "Copy Location(vista)" : "", (wantsPos && wantsRot) ? " + " : "",
                   wantsRot ? (n.pitch ? "Billboard(yaw+pitch)" : "Billboard(yaw)") : "");
            if (!good) ok = false;
        }
        {
            const int tot = W3dMigTest::TotalScene();
            printf("      [consreal] D  constraints en TODA la escena: %d (esperado %d) %s\n",
                   tot, expected, tot == expected ? "OK" : "<-- MAL (se invento o se perdio alguno)");
            if (tot != expected) ok = false;
        }

        // --- E: EL EFECTO. La formula nueva contra la del objeto viejo, con 5 camaras ---
        // la ultima es la camara a plomo: el objeto viejo (Constraint.cpp:48) no clampeaba
        // el asinf y ahi es donde podia dar NaN, asi que se compara contra el mismo caso
        struct Cam { Vector3 pos; float pitch, yaw, roll; };
        static const Cam cams[5] = {
            { Vector3( 0.0f,  0.0f, 10.0f),   0.0f,    0.0f,  0.0f },
            { Vector3(10.0f,  2.0f,  0.0f), -10.0f,   90.0f,  0.0f },
            { Vector3(-5.0f,  8.0f, -5.0f), -45.0f,  200.0f,  0.0f },
            { Vector3( 3.0f, -4.0f,  7.0f),  30.0f, -130.0f, 15.0f },
            { Vector3( 0.0f, 25.0f,  0.0f), -90.0f,   37.0f,  0.0f }
        };
        for (size_t i = 0; i < nodes.size(); i++) {
            const W3dOldReadCons& n = nodes[i];
            Object* t = W3dMigTest::Find(n.target);
            if (!t) continue;
            const Vector3 posBase = W3dRealTest::PosWorldBase(t);
            for (int k = 0; k < 5; k++) {
                W3dConstraintTest::Bind(cams[k].pos, cams[k].pitch, cams[k].yaw, cams[k].roll);
                Matrix4 W; t->GetWorldMatrix(W);
                if (!W3dConstraintTest::MatFinite(W)) {
                    printf("      [consreal] E  '%s' camara %d: la matriz tiene NaN <-- MAL\n", n.target.c_str(), k);
                    ok = false; continue;
                }
                if (n.horizontal || n.pitch) {
                    Quaternion qNew, qParent;
                    const bool readable = W3dRealTest::QuatWorld(t, qNew) && W3dRealTest::QuatParent(t, qParent);
                    // el objeto viejo escribia el rot LOCAL; el nuevo fija la orientacion de
                    // MUNDO. Son lo mismo mientras el padre no rote, y eso se imprime aparte
                    const bool parentIdent = W3dRealTest::QuatEqual(qParent, Quaternion(1,0,0,0), 1e-5f);
                    // *** LA UNICA DIVERGENCIA DELIBERADA CON EL OBJETO VIEJO (Objects.cpp, y
                    //     fijada por el test consnan): con la camara A PLOMO el yaw del
                    //     billboard es INDETERMINADO. El viejo normalizaba el (0,0,0) del
                    //     forward aplastado en XZ -> Vector3::Normalized devuelve (0,0,0) ->
                    //     atan2f(0,0) = 0, o sea que el objeto pegaba un salto a mirar al +Z.
                    //     El nuevo deja el yaw como estaba. Con esta camara se comprueba ESA
                    //     regla y no la formula vieja: pedir la vieja seria pedir que vuelva
                    //     el salto. Se nota SOLO en objetos con yaw de base != 0 (por eso
                    //     'Arbol1', con rot 0, da igual con las dos y 'poste_lampara1' no). ***
                    const bool lead = n.horizontal &&
                                       W3dConstraintTest::Near(g_renderCamForward.x, 0.0f, 1e-5f) &&
                                       W3dConstraintTest::Near(g_renderCamForward.z, 0.0f, 1e-5f);
                    Quaternion qEsp;
                    if (lead) {
                        Matrix4 WB; t->GetWorldMatrixBase(WB);
                        Quaternion qb; W3dMatrixQuat(WB, qb);
                        float pitchObj = 0.0f;
                        if (n.pitch) {
                            float fy = g_renderCamForward.y;
                            if (fy >  1.0f) fy =  1.0f;
                            if (fy < -1.0f) fy = -1.0f;
                            pitchObj = asinf(fy) * (180.0f / M_PI);
                        }
                        qEsp = Quaternion::FromEulerYXZ(-pitchObj, qb.ToEulerYXZ().y, 0.0f);
                    } else {
                        qEsp = W3dConstraintTest::OldBillboard(g_renderCamForward, n.horizontal, n.pitch);
                    }
                    const bool equal = readable && W3dRealTest::QuatEqual(qNew, qEsp, 1e-4f);
                    printf("      [consreal] E  '%s' cam%d rot nueva vs %s: %s%s\n",
                           n.target.c_str(), k,
                           lead ? "el yaw que ya tenia (camara a plomo: el viejo saltaba a +Z)"
                                 : "formula vieja",
                           equal ? "IGUAL OK" : "DISTINTA <-- MAL",
                           parentIdent ? "" : "  (ojo: el padre esta rotado)");
                    if (!equal) ok = false;
                }
                if (n.copyX || n.copyY || n.copyZ) {
                    const Vector3 p = W3dRealTest::PosWorld(t);
                    Vector3 esp = posBase;
                    if (n.copyX) esp.x = g_renderCamPos.x;
                    if (n.copyY) esp.y = g_renderCamPos.y;
                    if (n.copyZ) esp.z = g_renderCamPos.z;
                    const bool equal = W3dConstraintTest::Near(p.x, esp.x, 1e-3f) &&
                                       W3dConstraintTest::Near(p.y, esp.y, 1e-3f) &&
                                       W3dConstraintTest::Near(p.z, esp.z, 1e-3f);
                    printf("      [consreal] E  '%s' cam%d pos de mundo %s (esperado %s) %s\n",
                           n.target.c_str(), k, W3dRealTest::V3Str(p).c_str(),
                           W3dRealTest::V3Str(esp).c_str(), equal ? "OK" : "<-- MAL");
                    if (!equal) ok = false;
                }
            }
        }

        // --- F: DOS camaras seguidas dan DOS resultados, y los campos no se enteran ---
        for (size_t i = 0; i < nodes.size(); i++) {
            Object* t = W3dMigTest::Find(nodes[i].target);
            if (!t) continue;
            const Vector3 p0 = t->pos, r0 = t->rotEuler, s0 = t->scale;
            W3dConstraintTest::Bind(Vector3(0, 0, 12), 0.0f, 0.0f, 0.0f);
            Matrix4 A; t->GetWorldMatrix(A);
            W3dConstraintTest::Bind(Vector3(12, 6, -4), -20.0f, 115.0f, 0.0f);
            Matrix4 B; t->GetWorldMatrix(B);
            const bool distinct = !W3dConstraintTest::MatNear(A, B, 1e-4f);
            const bool stillCount = W3dRealTest::V3Equal(t->pos, p0) &&
                                 W3dRealTest::V3Equal(t->rotEuler, r0) &&
                                 W3dRealTest::V3Equal(t->scale, s0);
            printf("      [consreal] F  '%s': dos vistas dan matrices distintas %s | los campos del objeto no cambiaron %s\n",
                   nodes[i].target.c_str(), distinct ? "OK" : "<-- MAL",
                   stillCount ? "OK" : "<-- MAL (se horneo la camara adentro del objeto)");
            if (!distinct || !stillCount) ok = false;
        }

        // --- G: guardar la copia migrada y REABRIRLA ---
        if (!SaveW3D(fMigrated)) { err = "consreal: fallo el guardado de " + fMigrated; return false; }
        RestartScene();
        OpenProjectNow(fMigrated);
        {
            std::vector<W3dRealObjCensus> re;
            W3dRealTest::Count(re);
            int missing = 0, moved = 0, tot = 0;
            std::string detail;
            for (size_t i = 0; i < re.size(); i++) tot += re[i].cons;
            for (size_t i = 0; i < ref.size(); i++) {
                const W3dRealObjCensus* m = W3dRealTest::Find(re, ref[i].path);
                if (!m) { missing++; if (missing <= 5) detail += " FALTA " + ref[i].path; continue; }
                // BIT A BIT contra el censo del archivo ORIGINAL: es la prueba de que
                // dibujar con una camara girada no dejo la rotacion horneada en el .w3d
                if (!W3dRealTest::V3Equal(m->pos, ref[i].pos) ||
                    !W3dRealTest::V3Equal(m->rotE, ref[i].rotE) ||
                    !W3dRealTest::V3Equal(m->esc, ref[i].esc)) {
                    moved++;
                    if (moved <= 5) detail += " HORNEADO " + ref[i].path + " rot" +
                        W3dRealTest::V3Str(ref[i].rotE) + "->" + W3dRealTest::V3Str(m->rotE);
                }
            }
            printf("      [consreal] G  guardado+reabierto: %d objetos | faltan %d | con pos-rot-escala horneada %d | constraints %d (esperado %d) %s%s\n",
                   (int)re.size(), missing, moved, tot, expected,
                   (missing || moved || tot != expected) ? "<-- MAL" : "OK", detail.c_str());
            if (missing || moved || tot != expected) ok = false;

            // y siguen siendo LOS MISMOS constraints, no cualquiera
            for (size_t i = 0; i < nodes.size(); i++) {
                const W3dOldReadCons& n = nodes[i];
                Object* t = W3dMigTest::Find(n.target);
                int idx = 0; bool good = (t != NULL);
                if (n.copyX || n.copyY || n.copyZ) { good = good && W3dMigTest::IsCopyLocView(t, idx, n.copyX, n.copyY, n.copyZ); idx++; }
                if (n.horizontal || n.pitch)       { good = good && W3dMigTest::IsBillboard(t, idx, n.horizontal, n.pitch); idx++; }
                good = good && (W3dMigTest::Count(t) == idx);
                printf("      [consreal] G  '%s' despues del round-trip -> %s %s\n",
                       n.target.c_str(), W3dMigTest::Describe(t).c_str(), good ? "OK" : "<-- MAL");
                if (!good) ok = false;
            }
        }

        RestartScene();
        if (!ok) { err = "consreal: la migracion no da lo mismo que el objeto viejo en " + path; return false; }
        printf("      [consreal] OK (%s: %d nodo(s) migrado(s), censo intacto, mismo efecto que la formula vieja con 5 camaras, y el round-trip no hornea nada)\n",
               base.c_str(), (int)nodes.size());
        return true;
    }

    handled = false;
    return false;
}
