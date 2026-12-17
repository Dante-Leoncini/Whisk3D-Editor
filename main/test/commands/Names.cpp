#include "Helpers.h"
#include "W3dNames.h"
#include "script/W3dScript.h"
#include <filesystem>
#include <cmath>
#include "objects/Objects.h"
#include "objects/Mesh.h"
#include "edit/Modifier.h"
#include "edit/MeshEdit.h"
#include "edit/WeightPaint.h"
#include "edit/BoneEdit.h"
#include "render/RenderOptions.h"
#include "objects/EditMesh.h"
#include "ViewPorts/LayoutInput.h"
#include "ViewPorts/UVEditor.h"
#include "ViewPorts/Outliner.h"
#include "importers/import_obj.h"
#include "WhiskUI/objects/UI.h"
#include "WhiskUI/objects/Image2D.h"
#include "io/W3dZip.h"
#include "objects/Camera.h"
#include "W3dPalettes.h"
#include "WhiskUI/objects/Rect2D.h"
#include "objects/Empty.h"
#include "objects/ObjectMode.h"
#include "objects/Armature.h"
#include "animation/SkeletalAnimation.h"
#include "animation/Armature2DAnimation.h"
#include "Undo.h"
#include "variables.h"
#include <cstdio>

bool ScriptNamesCmd(const std::string& cmd, std::istringstream& ss, std::string& err, bool& handled) {
    handled = true;
    // ---- dopecovers : el ownerKey de una fila PADRE no puede cubrir al de otro hueso solo por ser prefijo de su
    //      nombre ("arm:rig/b3" es prefijo de "arm:rig/b30"). Al borrar, eso se llevaba puesta animacion ajena. ----
    // ============================================================================
    //  NOMBRES UNICOS - la suite. Un comando por ESPACIO DE NOMBRES + uno por RIESGO.
    //  Regla (base/W3dNames.h): si el nombre pedido existe se prueba .001, .002...;
    //  si ya termina en .NNN se INCREMENTA ese numero (jamas "X.001.001"); .999 -> .1000;
    //  vacio/solo-espacios cae al nombre por defecto; la comparacion es SENSIBLE a
    //  mayusculas ("Cubo" y "cubo" son dos nombres distintos y legales a la vez).
    // ============================================================================

    // ---- nameunique : los helpers PUROS (sin escena). Reroot, .999, vacio, ".1" que no es sufijo. ----
    if (cmd == "nameunique") {
        bool ok = true;
        // 1) separar/formatear: round-trip exacto de los sufijos validos
        struct S { const char* n; const char* root; int num; };
        const S cs[] = {
            { "Cubo",          "Cubo",         0 },   // sin sufijo
            { "Cubo.001",      "Cubo",         1 },
            { "Cubo.007",      "Cubo",         7 },
            { "Cubo.999",      "Cubo",       999 },
            { "Cubo.1000",     "Cubo",      1000 },   // >3 digitos sin cero inicial: SI es sufijo
            { "Cubo.12345",    "Cubo",     12345 },
            { "Cubo.1",        "Cubo.1",       0 },   // 1 digito: NO es sufijo
            { "Cubo.01",       "Cubo.01",      0 },   // 2 digitos: NO
            { "Cubo.0001",     "Cubo.0001",    0 },   // 4 digitos con cero inicial: NO (romperia el round-trip)
            { "Cubo.abc",      "Cubo.abc",     0 },
            { ".001",          ".001",         0 },   // el punto inicial no cuenta
        };
        for (int i = 0; i < 11; i++) {
            std::string r; int n = -1;
            W3dNameSeparateSuffix(cs[i].n, r, n);
            bool good = (r == cs[i].root && n == cs[i].num);
            if (!good) { ok = false;
                printf("      [nombreunico] separar '%s' -> ('%s',%d) esperado ('%s',%d) <-- MAL\n",
                       cs[i].n, r.c_str(), n, cs[i].root, cs[i].num); }
        }
        // formato: 3 digitos con ceros hasta 999, sin ceros de 1000 para arriba
        bool fmt = (W3dNameWithSuffix("X", 1)    == "X.001") &&
                   (W3dNameWithSuffix("X", 7)    == "X.007") &&
                   (W3dNameWithSuffix("X", 999)  == "X.999") &&
                   (W3dNameWithSuffix("X", 1000) == "X.1000");
        if (!fmt) ok = false;
        printf("      [nombreunico] formato .001/.007/.999/.1000 %s\n", fmt ? "OK" : "MAL");
        // 2) normalizar: trim + fallback (el nombre vacio NO existe)
        bool nor = (W3dNameNormalize("  Cubo \t", "Objeto") == "Cubo") &&
                   (W3dNameNormalize("", "Objeto")          == "Objeto") &&
                   (W3dNameNormalize("   ", "Objeto")       == "Objeto") &&
                   (W3dNameNormalize("\n\r", "Group")       == "Group");
        if (!nor) ok = false;
        printf("      [nombreunico] normalizar (trim + vacio -> por defecto) %s\n", nor ? "OK" : "MAL");
        // 3) LA funcion, contra una lista de ocupados
        std::vector<std::string> ocu;
        ocu.push_back("Cubo"); ocu.push_back("Cubo.001"); ocu.push_back("Cubo.002");
        ocu.push_back("Pieza.003"); ocu.push_back("Tope.999"); ocu.push_back("cube");
        std::vector<std::string*> pl; for (size_t i = 0; i < ocu.size(); i++) pl.push_back(&ocu[i]);
        struct C { const char* requests; const char* wait; const char* because; };
        const C cases[] = {
            { "Cubo",      "Cubo.003",  "el primer .NNN libre" },
            { "Cubo.001",  "Cubo.003",  "REROOT: incrementa el sufijo, no encadena (nada de Cubo.001.001)" },
            { "Pieza.003", "Pieza.004", "termina en .003 y choca -> .004 (RIESGO del scout)" },
            { "Tope.999",  "Tope.1000", "sin tope: .999 -> .1000 (Blender frena, aca no)" },
            { "Libre",     "Libre",     "libre: se respeta tal cual" },
            { "Cubo.007",  "Cubo.007",  "libre aunque termine en .NNN: se respeta" },
            { "CUBO",      "CUBO",      "case-SENSITIVE: 'CUBO' no choca con 'Cubo'" },
            { "",          "Objeto",    "vacio -> el nombre por defecto" },
            { "   ",       "Objeto",    "solo espacios -> el nombre por defecto" },
        };
        for (int i = 0; i < 9; i++) {
            std::string r = W3dUniqueNameInList(cases[i].requests, "Objeto", pl, NULL);
            bool good = (r == cases[i].wait);
            if (!good) ok = false;
            printf("      [nombreunico] '%s' -> '%s' (esperado '%s') %s  // %s\n",
                   cases[i].requests, r.c_str(), cases[i].wait, good ? "OK" : "<-- MAL", cases[i].because);
        }
        // 4) 'excluir': renombrar algo AL MISMO valor no debe devolver .001
        std::string r = W3dUniqueNameInList("Cubo", "Objeto", pl, &ocu[0]);
        bool exc = (r == "Cubo");
        if (!exc) ok = false;
        printf("      [nombreunico] renombrar al MISMO nombre -> '%s' %s\n", r.c_str(), exc ? "OK" : "MAL");
        if (!ok) { err = "nameunique: la regla del sufijo no cumple"; return false; }
        return true;
    }

    // ============================================================================
    //  nombrescadena : la regla 3 promete "NUNCA se encadena otro sufijo" y hasta
    //  ahora MENTIA. La lectura canonica del sufijo (3 digitos, o mas de 3 sin
    //  cero inicial) existe para que Formatear(Separar(x)) == x, pero se usaba
    //  TAMBIEN para elegir la raiz: "Cubo.0000" no era canonico, asi que la raiz
    //  quedaba entera y salia "Cubo.0000.001" - dos sufijos pegados. Ahora la
    //  raiz se elige con la lectura LAXA (cualquier corrida de digitos) y lo
    //  canonico se usa solo para saber que candidatos estan ocupados.
    // ============================================================================
    if (cmd == "nameschain") {
        bool ok = true;
        struct C { const char* busy; const char* requests; const char* wait; const char* because; };
        const C cases[] = {
            { "Cubo.0000", "Cubo.0000", "Cubo.001",     "4 digitos CON cero inicial: reroot (antes 'Cubo.0000.001')" },
            { "Cubo.1",    "Cubo.1",    "Cubo.002",     "1 digito: reroot al numero leido (antes 'Cubo.1.001')" },
            { "Cubo.01",   "Cubo.01",   "Cubo.002",     "2 digitos: idem (antes 'Cubo.01.001')" },
            { "Cubo.abc",  "Cubo.abc",  "Cubo.abc.001", "no hay digitos: no es sufijo, se agrega el primero" },
            { ".",         ".",         "..001",        "'.' pelado: el punto inicial no es sufijo de nada" },
        };
        for (int i = 0; i < 5; i++) {
            std::vector<std::string> ocu; ocu.push_back(cases[i].busy);
            std::string r = W3dUniqueNameInValues(cases[i].requests, "Objeto", ocu, -1);
            bool good = (r == cases[i].wait);
            if (!good) ok = false;
            printf("      [nombrescadena] '%s' ocupado -> '%s' (esperado '%s') %s  // %s\n",
                   cases[i].requests, r.c_str(), cases[i].wait, good ? "OK" : "<-- MAL", cases[i].because);
        }
        // lo que sale SIEMPRE es canonico, asi que la segunda vuelta INCREMENTA
        std::vector<std::string> ocu2;
        ocu2.push_back("Cubo.0000"); ocu2.push_back("Cubo.001");
        std::string r2 = W3dUniqueNameInValues("Cubo.0000", "Objeto", ocu2, -1);
        bool seg = (r2 == "Cubo.002");
        if (!seg) ok = false;
        printf("      [nombrescadena] segunda vuelta: 'Cubo.0000' + 'Cubo.001' -> '%s' (esperado Cubo.002) %s\n",
               r2.c_str(), seg ? "OK" : "MAL");
        if (!ok) { err = "nameschain: se encadeno un segundo sufijo"; return false; }
        return true;
    }

    // ============================================================================
    //  nombresovf : el acumulador de digitos del sufijo es un long y en
    //  RVCT/Symbian long mide 32 BITS. El tope se chequeaba DESPUES de multiplicar
    //  ("v = v*10 + d" y recien ahi "v > 1000000000"), asi que un sufijo de 10+
    //  cifras desbordaba con signo = UB en C++03 (y en PC, con long de 64 bits,
    //  ".1000000000" pasaba el filtro y se metia un numero de 10 cifras en un int).
    //  Ahora se descarta por CANTIDAD DE DIGITOS antes de multiplicar: con 9 o
    //  menos el maximo es 999.999.999 y no hay forma de desbordar.
    // ============================================================================
    if (cmd == "namesovf") {
        bool ok = true;
        struct S { const char* n; const char* root; int num; const char* because; };
        const S cs[] = {
            { "Cubo.999999999",     "Cubo",                 999999999, "9 digitos: el maximo que entra seguro" },
            { "Cubo.1000000000",    "Cubo.1000000000",              0, "10 digitos: absurdo, es parte del nombre" },
            { "Cubo.2147483648",    "Cubo.2147483648",              0, "2^31: desbordaria el long de 32 bits" },
            { "Cubo.99999999999999","Cubo.99999999999999",          0, "14 digitos: idem" },
        };
        for (int i = 0; i < 4; i++) {
            std::string r; int n = -1;
            W3dNameSeparateSuffix(cs[i].n, r, n);
            bool good = (r == cs[i].root && n == cs[i].num);
            if (!good) ok = false;
            printf("      [nombresovf] separar '%s' -> ('%s',%d) esperado ('%s',%d) %s  // %s\n",
                   cs[i].n, r.c_str(), n, cs[i].root, cs[i].num, good ? "OK" : "<-- MAL", cs[i].because);
        }
        // el numero absurdo tampoco puede encadenar ni escupir un .1000000001
        std::vector<std::string> ocu; ocu.push_back("Cubo.1000000000");
        std::string r = W3dUniqueNameInValues("Cubo.1000000000", "Objeto", ocu, -1);
        bool sin = (r == "Cubo.001");
        if (!sin) ok = false;
        printf("      [nombresovf] 'Cubo.1000000000' ocupado -> '%s' (esperado Cubo.001) %s\n",
               r.c_str(), sin ? "OK" : "MAL");
        if (!ok) { err = "namesovf: el sufijo absurdo no se filtra antes de multiplicar"; return false; }
        return true;
    }

    // ============================================================================
    //  nombresperf : COTA DE TIEMPO para que la regresion CUBICA no vuelva.
    //  La busqueda vieja preguntaba "existe?" candidato por candidato y cada
    //  pregunta recorria TODO el scope: N objetos homonimos = O(N^3) para armar
    //  la escena. Medido con "add vertex" xN (tiempo total del proceso):
    //  N=800 0.60s, N=1600 2.90s, N=3000 18.98s. Con el indice de W3dNames.h:
    //  N=800 0.24s, N=1600 0.26s, N=3000 0.42s.
    //  Aca se crean 2000 objetos con el MISMO nombre (el peor caso: cada uno
    //  choca con todos los anteriores) y se mide SOLO eso. El tope es 1 segundo
    //  de CPU: con el indice tarda centesimas (0.066 s medido), con la busqueda
    //  vieja son varios segundos. Ademas se comprueba que los nombres son los correctos (el test
    //  no pasa "por rapido" si encima resuelve mal).
    // ============================================================================
    if (cmd == "namesperf") {
        if (!SceneCollection) { err = "namesperf: no hay escena"; return false; }
        const int N = 2000;
        std::vector<Object*> created;
        created.reserve(N);
        clock_t t0 = clock();
        for (int i = 0; i < N; i++) created.push_back(new Object(NULL, "Perf"));
        double seg = (double)(clock() - t0) / (double)CLOCKS_PER_SEC;
        const double limit = 1.0;
        bool fast = (seg <= limit);
        printf("      [nombresperf] %d objetos homonimos en %.3f s (tope %.1f s) %s\n",
               N, seg, limit, fast ? "OK" : "<-- MAL (volvio el O(N^3))");
        // correctitud: Perf, Perf.001, Perf.002 ... Perf.1999, todos distintos
        bool good = (created[0]->name == "Perf" &&
                     created[1]->name == "Perf.001" &&
                     created[999]->name == "Perf.999" &&
                     created[1000]->name == "Perf.1000" &&
                     created[N-1]->name == "Perf.1999");
        printf("      [nombresperf] nombres: '%s','%s',...,'%s','%s',...,'%s' %s\n",
               created[0]->name.c_str(), created[1]->name.c_str(), created[999]->name.c_str(),
               created[1000]->name.c_str(), created[N-1]->name.c_str(), good ? "OK" : "<-- MAL");
        if (!fast || !good) { err = "namesperf: la busqueda de nombre libre no cumple la cota"; return false; }
        return true;
    }

    // ============================================================================
    //  copiaasset : "guardar como" a OTRA carpeta tiene que dejar la copia
    //  AUTOCONTENIDA, tambien para los assets de las escenas 2D (.w3dui).
    //
    //  Quien los copia es W3dCopiarAssetAlProyecto, y vive en SaveW3D.cpp, que
    //  es codigo de EDITOR. UI2DFormat.cpp en cambio lo compila TAMBIEN el
    //  runtime de los 3 juegos, asi que llamarla directo no linkeaba
    //  ("referencia a W3dCopiarAssetAlProyecto sin definir" en whiskpaddle,
    //  calculadora y consola). Ahora va por el HOOK g_w3dCopiarAsset, que el
    //  editor instala mientras dura la copia y el runtime deja en NULL.
    //  Este test cuida las DOS puntas: que el hook siga instalado (si no,
    //  guardar-como vuelve a escribir rutas ABSOLUTAS al proyecto ORIGINAL y
    //  editar la copia edita el original) y que el asset viaje de verdad.
    // ============================================================================
    if (cmd == "copyasset") {
        extern std::string w3dPath;
        extern bool SaveW3D(const std::string&);
        extern void RestartScene();
        std::string base = W3dDebugFile("copyasset");
        std::string dirA = base + "_origin", dirB = base + "_destination";
        try {
            std::filesystem::remove_all(dirA); std::filesystem::remove_all(dirB);
            std::filesystem::create_directories(dirA + "/assets");
            std::filesystem::create_directories(dirB);
        } catch (...) { err = "copyasset: no pude preparar las carpetas"; return false; }
        // un "asset" cualquiera (el copiador mueve BYTES, no le importa el formato)
        std::string asset = dirA + "/assets/textura.png";
        { FILE* fp = fopen(asset.c_str(), "wb");
          if (!fp) { err = "copyasset: no pude escribir el asset"; return false; }
          fputs("PNG-DE-MENTIRA", fp); fclose(fp); }

        RestartScene();
        PlayAnimation = false;
        UI* u = new UI(NULL);
        W3dRenameObject(u, "Pantalla", false);
        Image2D* img = new Image2D(u);
        img->texture = asset;                       // ABSOLUTA al proyecto viejo
        DeselectAll(); ActiveObj = NULL;

        // 1) guardado NORMAL (misma carpeta): no se copia nada
        w3dPath = "";
        if (!SaveW3D(dirA + "/proy.w3d")) { err = "copyasset: fallo el guardado en el origen"; return false; }
        // 2) GUARDAR COMO a otra carpeta: aca tiene que entrar el hook
        w3dPath = dirA + "/proy.w3d";
        if (!SaveW3D(dirB + "/proy.w3d")) { err = "copyasset: fallo el guardar-como"; return false; }
        w3dPath = "";

        bool ok = true;
        // v4: la copia autocontenida es GRATIS, el asset esta ADENTRO del .w3d
        // destino. Y NADA de lo que hay adentro puede nombrar al proyecto ORIGEN
        // (si lo nombrara, editar la copia editaria los assets del original).
        std::vector<W3dZipEntry> zb;
        bool isZip = W3dZipRead(dirB + "/proy.w3d", &zb);
        std::string copied;
        int absolute = 0;
        for (size_t i = 0; i < zb.size(); i++) {
            const std::string& n = zb[i].name;
            if (n.size() >= 11 && n.compare(n.size() - 11, 11, "textura.png") == 0) copied = n;
            std::string txt(zb[i].data.begin(), zb[i].data.end());
            if (txt.find(dirA) != std::string::npos) absolute++;
        }
        bool has = isZip && !copied.empty();
        if (!has) ok = false;
        printf("      [copiaasset] el asset viajo ADENTRO del .w3d copia: %s %s\n",
               has ? copied.c_str() : "(NO ESTA)", has ? "OK" : "<-- MAL (el asset no entro al contenedor)");
        // ...y el destino no puede quedar con NINGUN archivo suelto al lado
        int loose = 0;
        try {
            for (std::filesystem::recursive_directory_iterator it(dirB), end; it != end; ++it)
                if (!it->is_directory() && it->path().filename() != "proy.w3d") loose++;
        } catch (...) {}
        if (loose != 0) ok = false;
        printf("      [copiaasset] archivos sueltos al lado de la copia: %d (esperado 0: UN SOLO ARCHIVO) %s\n",
               loose, loose == 0 ? "OK" : "<-- MAL");
        if (absolute != 0) ok = false;
        printf("      [copiaasset] entradas del destino que nombran al ORIGEN: %d (esperado 0) %s\n",
               absolute, absolute == 0 ? "OK" : "<-- MAL");
        if (!ok) { err = "copyasset: la copia no queda autocontenida"; return false; }
        return true;
    }

    // ---- objnameraw <nombre> : escribe el nombre CRUDO (sin uniquificar). SOLO tests: sirve
    //      para FABRICAR duplicados y verificar que la carga los repara. ----
    if (cmd == "objnameraw") {
        if (!ActiveObj) { err = "no hay objeto activo"; return false; }
        std::string nm; ss >> nm;
        ActiveObj->SetRawName(nm); return true;
    }

    // ================= BINDING POR NOMBRE: comandos SUELTOS (argumentos libres) =================
    //  Hasta aca no habia forma de llegar a VertexGroupRename / UVGroupRename / BoneRename /
    //  Bone2DRename desde un script: sus fallos solo se podian encontrar LEYENDO el codigo (y asi
    //  se encontro el de la "otra punta", que escribia el hueso/grupo homonimo SIN uniquificar y
    //  dejaba DOS con el mismo nombre). Ahora se arma el fixture y se renombra a mano, y el resultado
    //  se audita con 'names' (duplicados en todos los espacios) o con 'expect vgname|bonename|...'.

    // ---- vgnew <nombre> : vertex group con nombre CRUDO (sin uniquificar) en la malla activa ----
    if (cmd == "vgnew") {
        Mesh* m = ScriptActiveMesh(); if (!m) { err = "vgnew: no hay malla activa"; return false; }
        std::string nm = ScriptArgName(ss); if (nm.empty()) { err = "vgnew: falta el nombre"; return false; }
        m->vertexGroups.push_back(new VertexGroup(nm));
        m->activeGroup = (int)m->vertexGroups.size() - 1;
        return true;
    }
    // ---- vgrename <idx> <nombre> : LA puerta del rename de vertex group (arrastra el hueso homonimo) ----
    if (cmd == "vgrename") {
        Mesh* m = ScriptActiveMesh(); if (!m) { err = "vgrename: no hay malla activa"; return false; }
        int idx = -1; ss >> idx; std::string nm = ScriptArgName(ss);
        if (idx < 0 || idx >= (int)m->vertexGroups.size()) { err = "vgrename: indice fuera de rango"; return false; }
        std::string old      = m->vertexGroups[idx]->name;
        std::string remained = VertexGroupRename(m, idx, nm);
        printf("      [vgrename] %d '%s' -> '%s'\n", idx, old.c_str(), remained.c_str());
        return true;
    }
    // ---- uvgnew <nombre> / uvgrename <idx> <nombre> : idem para los UV groups (rig 2D) ----
    if (cmd == "uvgnew") {
        Mesh* m = ScriptActiveMesh(); if (!m) { err = "uvgnew: no hay malla activa"; return false; }
        std::string nm = ScriptArgName(ss); if (nm.empty()) { err = "uvgnew: falta el nombre"; return false; }
        m->uvGroups.push_back(new UVGroup(nm));
        m->uvActiveGroup = (int)m->uvGroups.size() - 1;
        return true;
    }
    if (cmd == "uvgrename") {
        Mesh* m = ScriptActiveMesh(); if (!m) { err = "uvgrename: no hay malla activa"; return false; }
        int idx = -1; ss >> idx; std::string nm = ScriptArgName(ss);
        if (idx < 0 || idx >= (int)m->uvGroups.size()) { err = "uvgrename: indice fuera de rango"; return false; }
        std::string old      = m->uvGroups[idx]->name;
        std::string remained = UVGroupRename(m, idx, nm);
        printf("      [uvgrename] %d '%s' -> '%s'\n", idx, old.c_str(), remained.c_str());
        return true;
    }
    // ---- bonenew <nombre> : hueso 3D con nombre CRUDO en el armature activo (o el primero de la escena) ----
    if (cmd == "bonenew") {
        Armature* a = ScriptArmature(); if (!a) { err = "bonenew: no hay armature"; return false; }
        std::string nm = ScriptArgName(ss); if (nm.empty()) { err = "bonenew: falta el nombre"; return false; }
        W3dBone b; b.name = nm; b.parent = -1;
        b.head = Vector3(0, (float)a->bones.size(), 0); b.tail = Vector3(0, (float)a->bones.size() + 0.5f, 0);
        a->bones.push_back(b);
        return true;
    }
    // ---- bonerename <idx> <nombre> : LA puerta del rename de hueso (arrastra el vertex group homonimo) ----
    if (cmd == "bonerename") {
        Armature* a = ScriptArmature(); if (!a) { err = "bonerename: no hay armature"; return false; }
        int idx = -1; ss >> idx; std::string nm = ScriptArgName(ss);
        if (idx < 0 || idx >= (int)a->bones.size()) { err = "bonerename: indice fuera de rango"; return false; }
        std::string old = a->bones[idx].name;
        BoneRename(a, idx, nm);
        printf("      [bonerename] %d '%s' -> '%s'\n", idx, old.c_str(), a->bones[idx].name.c_str());
        return true;
    }
    // ---- bone2dnew <nombre> / bone2drename <idx> <nombre> : huesos del armature 2D de la malla activa ----
    if (cmd == "bone2dnew") {
        Mesh* m = ScriptActiveMesh(); if (!m) { err = "bone2dnew: no hay malla activa"; return false; }
        std::string nm = ScriptArgName(ss); if (nm.empty()) { err = "bone2dnew: falta el nombre"; return false; }
        m->Arm2DEnsure();
        W3dBone2D b; b.name = nm; b.parent = -1;
        b.headU = 0.1f; b.headV = 0.1f; b.tailU = 0.4f; b.tailV = 0.4f;
        m->Arm2DBones().push_back(b);
        return true;
    }
    if (cmd == "bone2drename") {
        Mesh* m = ScriptActiveMesh(); if (!m) { err = "bone2drename: no hay malla activa"; return false; }
        int idx = -1; ss >> idx; std::string nm = ScriptArgName(ss);
        if (idx < 0 || idx >= (int)m->Arm2DBones().size()) { err = "bone2drename: indice fuera de rango"; return false; }
        std::string old = m->Arm2DBones()[idx].name;
        Bone2DRename(m, idx, nm);
        printf("      [bone2drename] %d '%s' -> '%s'\n", idx, old.c_str(), m->Arm2DBones()[idx].name.c_str());
        return true;
    }
    // ---- bindskin : liga la malla activa al armature de la escena (skinArmature = la otra punta del binding) ----
    if (cmd == "bindskin") {
        Mesh* m = ScriptActiveMesh(); if (!m) { err = "bindskin: no hay malla activa"; return false; }
        Armature* a = ScriptArmature(); if (!a) { err = "bindskin: no hay armature"; return false; }
        m->skinArmature = a; m->lastSkinFrame = -999999;
        return true;
    }
    // ---- binddump : las DOS puntas de cada binding de la malla activa (grupos/huesos, uvgroups/huesos 2D) ----
    if (cmd == "binddump") {
        Mesh* m = ScriptActiveMesh(); if (!m) { err = "binddump: no hay malla activa"; return false; }
        std::string s = "vgroups:";
        for (size_t i = 0; i < m->vertexGroups.size(); i++) { s += " '"; s += m->vertexGroups[i]->name; s += "'"; }
        s += " | huesos:";
        if (Armature* a = ScriptArmature()) for (size_t i = 0; i < a->bones.size(); i++) { s += " '"; s += a->bones[i].name; s += "'"; }
        printf("      [binddump] %s\n", s.c_str());
        s = "uvgroups:";
        for (size_t i = 0; i < m->uvGroups.size(); i++) { s += " '"; s += m->uvGroups[i]->name; s += "'"; }
        s += " | huesos2D:";
        for (size_t a = 0; a < m->armatures2d.size(); a++) if (m->armatures2d[a])
            for (size_t i = 0; i < m->armatures2d[a]->bones.size(); i++) { s += " '"; s += m->armatures2d[a]->bones[i].name; s += "'"; }
        printf("      [binddump] %s\n", s.c_str());
        s = "parts:";
        for (size_t i = 0; i < m->materialsGroup.size(); i++) { s += " '"; s += m->materialsGroup[i].name; s += "'"; }
        printf("      [binddump] %s\n", s.c_str());
        return true;
    }

    // ---- names : AUDITORIA. Cuenta repetidos en TODOS los espacios de nombres. Falla si hay uno. ----
    if (cmd == "names") {
        int rep = 0;
        // objetos: por SCOPE (escena UI o toda la escena), que es la regla real
        {
            std::vector<Object*> stack; if (SceneCollection) stack.push_back(SceneCollection);
            std::vector<Object*> all;
            while (!stack.empty()) { Object* n2 = stack.back(); stack.pop_back();
                all.push_back(n2);
                for (size_t i = 0; i < n2->Childrens.size(); i++) stack.push_back(n2->Childrens[i]); }
            for (size_t i = 0; i < all.size(); i++) {
                if (all[i] == SceneCollection) continue;
                Object* root = W3dScopeNameOf(all[i]);
                for (size_t j = i + 1; j < all.size(); j++) {
                    if (all[j] == SceneCollection) continue;
                    if (all[j]->name != all[i]->name) continue;
                    if (W3dScopeNameOf(all[j]) != root) continue;   // otra escena: legal
                    printf("      [names] OBJETO repetido en el mismo scope: '%s'\n", all[i]->name.c_str());
                    rep++;
                }
            }
        }
        // materiales (global de proyecto)
        for (size_t i = 0; i < Materials.size(); i++)
            for (size_t j = i + 1; j < Materials.size(); j++)
                if (Materials[i]->name == Materials[j]->name) {
                    printf("      [names] MATERIAL repetido: '%s'\n", Materials[i]->name.c_str()); rep++; }
        // paletas + colores de paleta (global de proyecto)
        { std::vector<Palette>& ps = W3dPalettes();
          for (size_t i = 0; i < ps.size(); i++)
              for (size_t j = i + 1; j < ps.size(); j++)
                  if (ps[i].name == ps[j].name) {
                      printf("      [names] PALETA repetida: '%s'\n", ps[i].name.c_str()); rep++; }
          if (!ps.empty())
              for (size_t i = 0; i < ps[0].colors.size(); i++)
                  for (size_t j = i + 1; j < ps[0].colors.size(); j++)
                      if (ps[0].colors[i].name == ps[0].colors[j].name) {
                          printf("      [names] COLOR de paleta repetido: '%s'\n", ps[0].colors[i].name.c_str()); rep++; } }
        // animaciones de escena (global de proyecto)
        InitSceneAnimations();
        for (size_t i = 0; i < SceneAnimations.size(); i++)
            for (size_t j = i + 1; j < SceneAnimations.size(); j++)
                if (SceneAnimations[i] && SceneAnimations[j] && SceneAnimations[i]->name == SceneAnimations[j]->name) {
                    printf("      [names] ESCENA de animacion repetida: '%s'\n", SceneAnimations[i]->name.c_str()); rep++; }
        // por MALLA y por ARMATURE
        {
            std::vector<Object*> stack; if (SceneCollection) stack.push_back(SceneCollection);
            while (!stack.empty()) {
                Object* n2 = stack.back(); stack.pop_back();
                for (size_t i = 0; i < n2->Childrens.size(); i++) stack.push_back(n2->Childrens[i]);
                if (n2->getType() == ObjectType::mesh) {
                    Mesh* m = (Mesh*)n2;
                    #define W3D_DUPS(list, field, label) \
                        for (size_t i = 0; i < list.size(); i++) for (size_t j = i + 1; j < list.size(); j++) \
                            if (list[i] && list[j] && list[i]->field == list[j]->field) { \
                                printf("      [names] %s repetido en '%s': '%s'\n", label, m->name.c_str(), list[i]->field.c_str()); rep++; }
                    W3D_DUPS(m->vertexGroups, name, "VERTEX GROUP")
                    W3D_DUPS(m->uvGroups,     name, "UV GROUP")
                    W3D_DUPS(m->uvMaps,       name, "UV MAP")
                    W3D_DUPS(m->colorLayers,  name, "COLOR LAYER")
                    W3D_DUPS(m->animations,   name,   "VERTEX ANIM")
                    W3D_DUPS(m->armatures2d,  name, "ARMATURE 2D")
                    W3D_DUPS(m->modifiers, name, "MODIFICADOR")
                    #undef W3D_DUPS
                    for (size_t i = 0; i < m->materialsGroup.size(); i++)
                        for (size_t j = i + 1; j < m->materialsGroup.size(); j++)
                            if (m->materialsGroup[i].name == m->materialsGroup[j].name) {
                                printf("      [names] MESH PART repetido en '%s': '%s'\n",
                                       m->name.c_str(), m->materialsGroup[i].name.c_str()); rep++; }
                    // huesos 2D: el espacio es la MALLA ENTERA (todos sus rigs 2D)
                    { std::vector<std::string> hs;
                      for (size_t a = 0; a < m->armatures2d.size(); a++) if (m->armatures2d[a])
                          for (size_t b = 0; b < m->armatures2d[a]->bones.size(); b++)
                              hs.push_back(m->armatures2d[a]->bones[b].name);
                      for (size_t i = 0; i < hs.size(); i++) for (size_t j = i + 1; j < hs.size(); j++)
                          if (hs[i] == hs[j]) { printf("      [names] HUESO 2D repetido en '%s': '%s'\n",
                                                       m->name.c_str(), hs[i].c_str()); rep++; } }
                    // clips 2D: por armature 2D
                    for (size_t a = 0; a < m->armatures2d.size(); a++) if (m->armatures2d[a])
                        for (size_t i = 0; i < m->armatures2d[a]->anims.size(); i++)
                            for (size_t j = i + 1; j < m->armatures2d[a]->anims.size(); j++)
                                if (m->armatures2d[a]->anims[i] && m->armatures2d[a]->anims[j] &&
                                    m->armatures2d[a]->anims[i]->name == m->armatures2d[a]->anims[j]->name) {
                                    printf("      [names] CLIP 2D repetido en '%s': '%s'\n",
                                           m->name.c_str(), m->armatures2d[a]->anims[i]->name.c_str()); rep++; }
                }
                if (n2->getType() == ObjectType::armature) {
                    Armature* a = (Armature*)n2;
                    for (size_t i = 0; i < a->bones.size(); i++)
                        for (size_t j = i + 1; j < a->bones.size(); j++)
                            if (a->bones[i].name == a->bones[j].name) {
                                printf("      [names] HUESO repetido en '%s': '%s'\n", a->name.c_str(), a->bones[i].name.c_str()); rep++; }
                    for (size_t i = 0; i < a->animations.size(); i++)
                        for (size_t j = i + 1; j < a->animations.size(); j++)
                            if (a->animations[i] && a->animations[j] && a->animations[i]->name == a->animations[j]->name) {
                                printf("      [names] CLIP repetido en '%s': '%s'\n", a->name.c_str(), a->animations[i]->name.c_str()); rep++; }
                }
            }
        }
        printf("      [names] %d nombre(s) repetidos\n", rep);
        if (rep) { err = "names: hay nombres repetidos"; return false; }
        return true;
    }

    // ---- namesobj : ESPACIO 1 (objetos de escena) + los riesgos del rename ----
    if (cmd == "namesobj") {
        bool ok = true;
        // 1) CREAR: tres cubos -> Cubo / Cubo.001 / Cubo.002 (antes daban tres "Cubo")
        Object* c1  = NewMesh(MeshType(MeshType::cube), NULL, false);
        Object* c2  = NewMesh(MeshType(MeshType::cube), NULL, false);
        Object* c3  = NewMesh(MeshType(MeshType::cube), NULL, false);
        bool create = (c1->name != c2->name && c2->name != c3->name && c1->name != c3->name);
        printf("      [nombresobj] crear x3: '%s','%s','%s' %s\n",
               c1->name.c_str(), c2->name.c_str(), c3->name.c_str(), create ? "OK" : "MAL");
        if (!create) ok = false;
        // 2) DUPLICAR (Shift+D) dos veces el MISMO objeto: antes daba dos "X.001"
        // DuplicatedObject solo corre en OBJECT MODE (y con estado de navegacion)
        InteractionMode = ObjectMode; state = editNavigation;
        DeselectAll(); c1->Select(); ActiveObj = c1;
        W3dRenameObject(c1, "Caja", false);
        DeselectAll(); c1->Select();
        DuplicatedObject();
        Object* d1 = ActiveObj;
        // DuplicatedObject deja el editor en el modal de MOVER (BeginTranslate): sin volver a
        // navegacion, el segundo Shift+D se ignoraria y el test no probaria nada.
        state = editNavigation;
        DeselectAll(); c1->Select(); ActiveObj = c1;
        DuplicatedObject();
        Object* d2 = ActiveObj;
        state = editNavigation;
        bool dup = (d1 && d2 && d1 != d2 && d1->name == "Caja.001" && d2->name == "Caja.002");
        printf("      [nombresobj] duplicar x2: '%s' y '%s' (esperado Caja.001 y Caja.002) %s\n",
               d1 ? d1->name.c_str() : "?", d2 ? d2->name.c_str() : "?", dup ? "OK" : "MAL");
        if (!dup) ok = false;
        // 3) RENOMBRAR A MANO a un nombre OCUPADO -> .001 (no se puede duplicar ni escribiendolo)
        std::string r = W3dRenameObject(c2, "Caja", false);
        bool row = (r != "Caja" && c2->name == r && r.compare(0, 5, "Caja.") == 0);
        printf("      [nombresobj] rename a un nombre ocupado: 'Caja' -> '%s' %s\n", r.c_str(), row ? "OK" : "MAL");
        if (!row) ok = false;
        // 4) RIESGO: un nombre que YA termina en .003 y choca -> .004, NO .003.001
        W3dRenameObject(c3, "Pieza.003", false);
        Object* c4 = NewMesh(MeshType(MeshType::cube), NULL, false);
        std::string r4 = W3dRenameObject(c4, "Pieza.003", false);
        bool reroot = (r4 == "Pieza.004");
        printf("      [nombresobj] reroot: 'Pieza.003' ocupado -> '%s' (esperado Pieza.004, NO Pieza.003.001) %s\n",
               r4.c_str(), reroot ? "OK" : "MAL");
        if (!reroot) ok = false;
        // 5) nombre VACIO: no se acepta (dos vacios chocarian igual que dos "Cubo")
        std::string r5 = W3dRenameObject(c4, "   ", false);
        bool vac = !r5.empty() && r5 != " " && r5 != "   ";
        printf("      [nombresobj] nombre vacio -> '%s' %s\n", r5.c_str(), vac ? "OK" : "MAL");
        if (!vac) ok = false;
        // 6) case-SENSITIVE: 'caja' NO choca con 'Caja' (politica declarada)
        Object* c5 = NewMesh(MeshType(MeshType::cube), NULL, false);
        std::string r6 = W3dRenameObject(c5, "box", false);
        bool cs = (r6 == "box");
        printf("      [nombresobj] case-sensitive: 'caja' con 'Caja' ocupado -> '%s' %s\n", r6.c_str(), cs ? "OK" : "MAL");
        if (!cs) ok = false;
        if (!ok) { err = "namesobj: los nombres de objeto no son unicos"; return false; }
        return true;
    }

    // ---- namesmesh : ESPACIOS 3..7 y 13/17 (por MALLA) ----
    if (cmd == "namesmesh") {
        Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        DeselectAll(); m->Select(); ActiveObj = m;
        bool ok = true;
        // VERTEX GROUPS: tres con la MISMA base -> Group / Group.001 / Group.002
        CreateVertexGroup(m); CreateVertexGroup(m); CreateVertexGroup(m);
        bool vg = (m->vertexGroups.size() == 3 &&
                   m->vertexGroups[0]->name != m->vertexGroups[1]->name &&
                   m->vertexGroups[1]->name != m->vertexGroups[2]->name &&
                   m->vertexGroups[0]->name != m->vertexGroups[2]->name);
        printf("      [nombresmalla] vertex groups x3: '%s','%s','%s' %s\n",
               m->vertexGroups[0]->name.c_str(), m->vertexGroups[1]->name.c_str(),
               m->vertexGroups[2]->name.c_str(), vg ? "OK" : "MAL");
        if (!vg) ok = false;
        // ...y renombrar el 3ro AL nombre del 1ro tiene que dar .00N (no se puede duplicar a mano)
        std::string rvg = VertexGroupRename(m, 2, m->vertexGroups[0]->name);
        bool vgr = (rvg != m->vertexGroups[0]->name);
        printf("      [nombresmalla] rename de vertex group a uno ocupado -> '%s' %s\n", rvg.c_str(), vgr ? "OK" : "MAL");
        if (!vgr) ok = false;
        // UV GROUPS (espacio SEPARADO: puede llamarse igual que un vertex group)
        CreateUVGroup(m, "Brazo"); CreateUVGroup(m, "Brazo"); CreateUVGroup(m, "Brazo");
        bool ug = (m->uvGroups.size() == 3 && m->uvGroups[0]->name == "Brazo" &&
                   m->uvGroups[1]->name == "Brazo.001" && m->uvGroups[2]->name == "Brazo.002");
        printf("      [nombresmalla] uv groups x3: '%s','%s','%s' %s\n",
               m->uvGroups[0]->name.c_str(), m->uvGroups[1]->name.c_str(),
               m->uvGroups[2]->name.c_str(), ug ? "OK" : "MAL");
        if (!ug) ok = false;
        // el espacio de UV groups es OTRO: un vertex group "Brazo" convive sin chocar
        CreateVertexGroup(m);
        m->vertexGroups[m->activeGroup]->name = m->FreeNameVGroup("Brazo", m->activeGroup);
        bool sep = (m->vertexGroups[m->activeGroup]->name == "Brazo");
        printf("      [nombresmalla] espacios SEPARADOS (vgroup 'Brazo' con uvgroup 'Brazo') %s\n", sep ? "OK" : "MAL");
        if (!sep) ok = false;
        // UV MAPS y COLOR LAYERS: duplicar dos veces no puede dar dos "UVMap.001"
        m->PopulateLayers();
        DuplicateActiveUVMap(m); DuplicateActiveUVMap(m);
        DuplicateActiveColorLayer(m); DuplicateActiveColorLayer(m);
        bool cap = true;
        for (size_t i = 0; i < m->uvMaps.size(); i++) for (size_t j = i + 1; j < m->uvMaps.size(); j++)
            if (m->uvMaps[i]->name == m->uvMaps[j]->name) cap = false;
        for (size_t i = 0; i < m->colorLayers.size(); i++) for (size_t j = i + 1; j < m->colorLayers.size(); j++)
            if (m->colorLayers[i]->name == m->colorLayers[j]->name) cap = false;
        printf("      [nombresmalla] duplicar UV map / color layer x2 (uv=%d col=%d) %s\n",
               (int)m->uvMaps.size(), (int)m->colorLayers.size(), cap ? "OK" : "MAL");
        if (!cap) ok = false;
        // MESH PARTS: dos partes nuevas no pueden llamarse las dos "Mesh"
        NewMeshPart(m); NewMeshPart(m);
        bool mp = true;
        for (size_t i = 0; i < m->materialsGroup.size(); i++) for (size_t j = i + 1; j < m->materialsGroup.size(); j++)
            if (m->materialsGroup[i].name == m->materialsGroup[j].name) mp = false;
        printf("      [nombresmalla] mesh parts x%d unicos %s\n", (int)m->materialsGroup.size(), mp ? "OK" : "MAL");
        if (!mp) ok = false;
        // MODIFICADORES: dos Mirror no pueden llamarse los dos "Mirror"
        m->AddModifier(ModifierType::Mirror);
        m->AddModifier(ModifierType::Mirror);
        bool md = (m->modifiers.size() == 2 && m->modifiers[0]->name != m->modifiers[1]->name);
        printf("      [nombresmalla] modificadores: '%s','%s' %s\n",
               m->modifiers[0]->name.c_str(), m->modifiers[1]->name.c_str(), md ? "OK" : "MAL");
        if (!md) ok = false;
        if (!ok) { err = "namesmesh: los espacios por-malla admiten duplicados"; return false; }
        return true;
    }

    // ---- namesrig : ESPACIOS 8..12 (huesos 3D/2D, armatures 2D, clips) + el arrastre del binding ----
    if (cmd == "namesrig") {
        bool ok = true;
        // HUESOS 3D: extruir/duplicar nunca repiten
        Armature* a = new Armature(NULL, Vector3(0, 0, 0));
        a->SetNameObj("RigNombres");
        { W3dBone b; b.name = "Bone"; b.parent = -1; b.head = Vector3(0,0,0); b.tail = Vector3(0,0.5f,0); a->bones.push_back(b); }
        DeselectAll(); a->Select(); ActiveObj = (Object*)a;
        state = editNavigation; InteractionMode = EditMode;
        a->activeBone = 0; a->bones[0].select = true; a->bones[0].selTail = true;
        BoneEditExtrude(a); BoneEditExtrude(a);
        bool hb = true;
        for (size_t i = 0; i < a->bones.size(); i++) for (size_t j = i + 1; j < a->bones.size(); j++)
            if (a->bones[i].name == a->bones[j].name) hb = false;
        printf("      [nombresrig] huesos 3D x%d unicos %s\n", (int)a->bones.size(), hb ? "OK" : "MAL");
        if (!hb) ok = false;
        // ...y renombrar un hueso AL nombre de otro no puede duplicar
        BoneRename(a, 2, a->bones[0].name);
        bool hr = (a->bones[2].name != a->bones[0].name);
        printf("      [nombresrig] rename de hueso a uno ocupado -> '%s' %s\n", a->bones[2].name.c_str(), hr ? "OK" : "MAL");
        if (!hr) ok = false;
        // CLIPS 3D: crear x3 + duplicar x2 -> todos distintos
        CreateAnimation(a); CreateAnimation(a); CreateAnimation(a);
        DuplicateActiveAnimation(a); DuplicateActiveAnimation(a);
        bool cl = true;
        for (size_t i = 0; i < a->animations.size(); i++) for (size_t j = i + 1; j < a->animations.size(); j++)
            if (a->animations[i]->name == a->animations[j]->name) cl = false;
        printf("      [nombresrig] clips 3D x%d unicos %s\n", (int)a->animations.size(), cl ? "OK" : "MAL");
        if (!cl) ok = false;
        // ARMATURES 2D + HUESOS 2D + CLIPS 2D (por malla)
        InteractionMode = ObjectMode;
        Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::plane), NULL, false);
        DeselectAll(); m->Select(); ActiveObj = m;
        m->Arm2DAdd("Rig2D"); m->Arm2DAdd("Rig2D"); m->Arm2DAdd("Rig2D");
        bool a2 = (m->armatures2d.size() == 3 && m->armatures2d[0]->name == "Rig2D" &&
                   m->armatures2d[1]->name == "Rig2D.001" && m->armatures2d[2]->name == "Rig2D.002");
        printf("      [nombresrig] armatures 2D: '%s','%s','%s' %s\n",
               m->armatures2d[0]->name.c_str(), m->armatures2d[1]->name.c_str(),
               m->armatures2d[2]->name.c_str(), a2 ? "OK" : "MAL");
        if (!a2) ok = false;
        // huesos 2D: el espacio es la MALLA ENTERA (dos rigs distintos no pueden repetir)
        { W3dBone2D b; b.name = m->FreeNameBone2D("Bone", -1, -1); m->armatures2d[0]->bones.push_back(b); }
        { W3dBone2D b; b.name = m->FreeNameBone2D("Bone", -1, -1); m->armatures2d[1]->bones.push_back(b); }
        { W3dBone2D b; b.name = m->FreeNameBone2D("Bone", -1, -1); m->armatures2d[2]->bones.push_back(b); }
        bool h2 = (m->armatures2d[0]->bones[0].name == "Bone" &&
                   m->armatures2d[1]->bones[0].name == "Bone.001" &&
                   m->armatures2d[2]->bones[0].name == "Bone.002");
        printf("      [nombresrig] huesos 2D entre rigs distintos: '%s','%s','%s' %s\n",
               m->armatures2d[0]->bones[0].name.c_str(), m->armatures2d[1]->bones[0].name.c_str(),
               m->armatures2d[2]->bones[0].name.c_str(), h2 ? "OK" : "MAL");
        if (!h2) ok = false;
        // clips 2D: crear x3 + duplicar -> todos distintos
        m->armature2dActive = 0;
        Arm2DCreateAnimation(m); Arm2DCreateAnimation(m); Arm2DCreateAnimation(m);
        Arm2DDuplicateActiveAnimation(m); Arm2DDuplicateActiveAnimation(m);
        bool c2 = true;
        const std::vector<Armature2DAnimation*>& an2 = m->Arm2DAnims();
        for (size_t i = 0; i < an2.size(); i++) for (size_t j = i + 1; j < an2.size(); j++)
            if (an2[i]->name == an2[j]->name) c2 = false;
        printf("      [nombresrig] clips 2D x%d unicos %s\n", (int)an2.size(), c2 ? "OK" : "MAL");
        if (!c2) ok = false;
        if (!ok) { err = "namesrig: los espacios del rig admiten duplicados"; return false; }
        return true;
    }

    // ---- namesbind : el VINCULO por nombre no se rompe (hueso <-> vertex group) + UN paso de undo ----
    if (cmd == "namesbind") {
        bool ok = true;
        Armature* a = new Armature(NULL, Vector3(0, 0, 0));
        a->SetNameObj("RigBind");
        { W3dBone b; b.name = "Brazo"; b.parent = -1; b.head = Vector3(0,0,0); b.tail = Vector3(0,0.5f,0); a->bones.push_back(b); }
        Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        m->skinArmature = a;
        m->vertexGroups.push_back(new VertexGroup("Brazo"));
        m->activeGroup = 0;
        DeselectAll(); m->Select(); ActiveObj = m;
        UndoClear();
        // 1) renombrar el VERTEX GROUP arrastra el HUESO (la direccion que ANTES no estaba protegida)
        std::string r = VertexGroupRename(m, 0, "Antebrazo");
        bool bind = (r == "Antebrazo" && m->vertexGroups[0]->name == "Antebrazo" && a->bones[0].name == "Antebrazo");
        printf("      [nombresbind] rename de vertex group: grupo='%s' hueso='%s' %s\n",
               m->vertexGroups[0]->name.c_str(), a->bones[0].name.c_str(), bind ? "OK" : "MAL");
        if (!bind) ok = false;
        // 2) UN SOLO paso de undo: el Ctrl+Z devuelve LAS DOS puntas juntas (sin estado intermedio roto)
        UndoUndo();
        bool un = (m->vertexGroups[0]->name == "Brazo" && a->bones[0].name == "Brazo");
        printf("      [nombresbind] undo (1 paso): grupo='%s' hueso='%s' %s\n",
               m->vertexGroups[0]->name.c_str(), a->bones[0].name.c_str(), un ? "OK" : "MAL");
        if (!un) ok = false;
        // 3) REDO: vuelve el nombre que QUEDO (no el que se pidio)
        UndoRedo();
        bool re = (m->vertexGroups[0]->name == "Antebrazo" && a->bones[0].name == "Antebrazo");
        printf("      [nombresbind] redo: grupo='%s' hueso='%s' %s\n",
               m->vertexGroups[0]->name.c_str(), a->bones[0].name.c_str(), re ? "OK" : "MAL");
        if (!re) ok = false;
        // 4) UNDO DEL RENAME AUTOMATICO: pedir un nombre OCUPADO deja "X.001", y el undo tiene que
        //    devolver el nombre que HABIA (no el que se pidio) y el redo el que QUEDO.
        m->vertexGroups.push_back(new VertexGroup("Pierna"));
        UndoClear();
        std::string r2 = VertexGroupRename(m, 1, "Antebrazo");   // ocupado -> Antebrazo.001
        bool auto1 = (r2 == "Antebrazo.001" && m->vertexGroups[1]->name == "Antebrazo.001");
        UndoUndo();
        bool auto2 = (m->vertexGroups[1]->name == "Pierna");
        UndoRedo();
        bool auto3 = (m->vertexGroups[1]->name == "Antebrazo.001");
        printf("      [nombresbind] undo del rename AUTOMATICO: quedo='%s' undo='%s' redo='%s' %s\n",
               r2.c_str(), auto2 ? "Pierna" : m->vertexGroups[1]->name.c_str(),
               m->vertexGroups[1]->name.c_str(), (auto1 && auto2 && auto3) ? "OK" : "MAL");
        if (!(auto1 && auto2 && auto3)) ok = false;
        // 5) el rename de OBJETO arrastra las REFS de los scripts lua (bug vivo antes de esto)
        Object* ball = NewMesh(MeshType(MeshType::UVsphere), NULL, false);
        W3dRenameObject(ball, "Pelota", false);
        Object* ctrl = NewMesh(MeshType(MeshType::plane), NULL, false);
        W3dRenameObject(ctrl, "Control", false);
        ctrl->scriptData = new W3dScriptData();
        { W3dScriptEntry e; e.path = "juego.lua"; e.refs.push_back(std::make_pair(std::string("pelota"), std::string("Pelota")));
          ctrl->scriptData->scripts.push_back(e); }
        UndoClear();
        std::string rp = W3dRenameObject(ball, "Bola", false);
        bool refs = (rp == "Bola" && ctrl->scriptData->scripts[0].refs[0].second == "Bola");
        printf("      [nombresbind] rename de objeto arrastra la ref del script: '%s' %s\n",
               ctrl->scriptData->scripts[0].refs[0].second.c_str(), refs ? "OK" : "MAL");
        if (!refs) ok = false;
        // ...y vuelve JUNTO en UN SOLO Ctrl+Z
        UndoUndo();
        bool refsUn = (ball->name == "Pelota" && ctrl->scriptData->scripts[0].refs[0].second == "Pelota");
        printf("      [nombresbind] undo (1 paso) objeto + ref: '%s' / '%s' %s\n",
               ball->name.c_str(), ctrl->scriptData->scripts[0].refs[0].second.c_str(), refsUn ? "OK" : "MAL");
        if (!refsUn) ok = false;
        if (!ok) { err = "namesbind: el vinculo por nombre se rompe al renombrar"; return false; }
        return true;
    }

    // ---- namesbind2 : la OTRA PUNTA del binding. Los cuatro renames arrastran el hueso / el
    //      vertex group / el UV group homonimo, y ESA escritura no se uniquificaba: pedir el nombre
    //      de OTRO hueso dejaba DOS huesos iguales (y al reves, dos vertex groups iguales). Ahora el
    //      nombre se elige libre en LAS DOS PUNTAS a la vez, en UN solo paso de undo. ----
    if (cmd == "namesbind2") {
        bool ok = true;
        // ---------- 1) VERTEX GROUP -> HUESO (MeshEdit.cpp: VertexGroupRename) ----------
        // rig con 'G' y 'X'; malla con UN solo grupo 'G'. Renombrar el grupo a 'X' NO puede
        // dejar dos huesos 'X': el nombre tiene que esquivar tambien el espacio de los huesos.
        Armature* a1 = new Armature(NULL, Vector3(0,0,0)); a1->SetNameObj("RigB2");
        { W3dBone b; b.name="G"; b.parent=-1; b.head=Vector3(0,0,0); b.tail=Vector3(0,0.5f,0); a1->bones.push_back(b); }
        { W3dBone b; b.name="X"; b.parent=-1; b.head=Vector3(1,0,0); b.tail=Vector3(1,0.5f,0); a1->bones.push_back(b); }
        Mesh* m1 = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        m1->skinArmature = a1;
        m1->vertexGroups.push_back(new VertexGroup("G")); m1->activeGroup = 0;
        DeselectAll(); m1->Select(); ActiveObj = m1;
        UndoClear();
        std::string r1 = VertexGroupRename(m1, 0, "X");
        bool dupB = (a1->bones[0].name == a1->bones[1].name);
        bool vg = (!dupB && r1 == "X.001" && m1->vertexGroups[0]->name == r1 && a1->bones[0].name == r1);
        printf("      [nombresbind2] vgroup 'G'->'X' con hueso 'X' ocupado: grupo='%s' huesos='%s','%s' %s\n",
               m1->vertexGroups[0]->name.c_str(), a1->bones[0].name.c_str(), a1->bones[1].name.c_str(), vg ? "OK" : "MAL");
        if (!vg) ok = false;
        // ...y sigue siendo UN SOLO Ctrl+Z para las dos puntas
        UndoUndo();
        bool vgU = (m1->vertexGroups[0]->name == "G" && a1->bones[0].name == "G");
        printf("      [nombresbind2] undo (1 paso): grupo='%s' hueso='%s' %s\n",
               m1->vertexGroups[0]->name.c_str(), a1->bones[0].name.c_str(), vgU ? "OK" : "MAL");
        if (!vgU) ok = false;
        UndoRedo();
        // ---------- 2) HUESO -> VERTEX GROUP (BoneEdit.cpp: BoneRename) ----------
        // el simetrico: la malla tiene 'H' y 'Y'; el hueso 'H' se renombra a 'Y'.
        Armature* a2 = new Armature(NULL, Vector3(0,0,0)); a2->SetNameObj("RigB2b");
        { W3dBone b; b.name="H"; b.parent=-1; b.head=Vector3(0,0,0); b.tail=Vector3(0,0.5f,0); a2->bones.push_back(b); }
        Mesh* m2 = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        m2->skinArmature = a2;
        m2->vertexGroups.push_back(new VertexGroup("H"));
        m2->vertexGroups.push_back(new VertexGroup("Y"));
        DeselectAll(); m2->Select(); ActiveObj = m2;
        BoneRename(a2, 0, "Y");
        bool dupG = (m2->vertexGroups[0]->name == m2->vertexGroups[1]->name);
        bool hb = (!dupG && a2->bones[0].name == "Y.001" && m2->vertexGroups[0]->name == "Y.001");
        printf("      [nombresbind2] hueso 'H'->'Y' con vgroup 'Y' ocupado: hueso='%s' grupos='%s','%s' %s\n",
               a2->bones[0].name.c_str(), m2->vertexGroups[0]->name.c_str(), m2->vertexGroups[1]->name.c_str(), hb ? "OK" : "MAL");
        if (!hb) ok = false;
        // ---------- 3) UV GROUP -> HUESO 2D (MeshEdit.cpp: UVGroupRename) ----------
        Mesh* m3 = (Mesh*)NewMesh(MeshType(MeshType::plane), NULL, false);
        DeselectAll(); m3->Select(); ActiveObj = m3;
        m3->Arm2DEnsure();
        { W3dBone2D b; b.name="G2"; b.parent=-1; m3->Arm2DBones().push_back(b); }
        { W3dBone2D b; b.name="X2"; b.parent=-1; m3->Arm2DBones().push_back(b); }
        m3->uvGroups.push_back(new UVGroup("G2")); m3->uvActiveGroup = 0;
        std::string r3 = UVGroupRename(m3, 0, "X2");
        bool dup2 = (m3->Arm2DBones()[0].name == m3->Arm2DBones()[1].name);
        bool ug = (!dup2 && r3 == "X2.001" && m3->uvGroups[0]->name == r3 && m3->Arm2DBones()[0].name == r3);
        printf("      [nombresbind2] uvgroup 'G2'->'X2' con hueso 2D 'X2' ocupado: grupo='%s' huesos2D='%s','%s' %s\n",
               m3->uvGroups[0]->name.c_str(), m3->Arm2DBones()[0].name.c_str(),
               m3->Arm2DBones()[1].name.c_str(), ug ? "OK" : "MAL");
        if (!ug) ok = false;
        // ---------- 4) HUESO 2D -> UV GROUP (UVEditor.cpp: Bone2DRename) ----------
        Mesh* m4 = (Mesh*)NewMesh(MeshType(MeshType::plane), NULL, false);
        DeselectAll(); m4->Select(); ActiveObj = m4;
        m4->Arm2DEnsure();
        { W3dBone2D b; b.name="H2"; b.parent=-1; m4->Arm2DBones().push_back(b); }
        m4->uvGroups.push_back(new UVGroup("H2"));
        m4->uvGroups.push_back(new UVGroup("Y2"));
        Bone2DRename(m4, 0, "Y2");
        bool dupU = (m4->uvGroups[0]->name == m4->uvGroups[1]->name);
        bool h2 = (!dupU && m4->Arm2DBones()[0].name == "Y2.001" && m4->uvGroups[0]->name == "Y2.001");
        printf("      [nombresbind2] hueso 2D 'H2'->'Y2' con uvgroup 'Y2' ocupado: hueso='%s' grupos='%s','%s' %s\n",
               m4->Arm2DBones()[0].name.c_str(), m4->uvGroups[0]->name.c_str(),
               m4->uvGroups[1]->name.c_str(), h2 ? "OK" : "MAL");
        if (!h2) ok = false;
        // ---------- 5) SIN ARRASTRE el nombre del otro espacio SI se puede tomar ----------
        // (asi se LIGA un grupo a un hueso que ya existe: sufijarlo aca seria un estorbo)
        Armature* a5 = new Armature(NULL, Vector3(0,0,0)); a5->SetNameObj("RigB2c");
        { W3dBone b; b.name="Codo"; b.parent=-1; b.head=Vector3(0,0,0); b.tail=Vector3(0,0.5f,0); a5->bones.push_back(b); }
        Mesh* m5 = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        m5->skinArmature = a5;
        m5->vertexGroups.push_back(new VertexGroup("Suelto"));
        DeselectAll(); m5->Select(); ActiveObj = m5;
        std::string r5 = VertexGroupRename(m5, 0, "Codo");
        bool lig = (r5 == "Codo" && a5->bones[0].name == "Codo");
        printf("      [nombresbind2] sin hueso homonimo, 'Suelto'->'Codo' LIGA (no sufija): '%s' %s\n",
               r5.c_str(), lig ? "OK" : "MAL");
        if (!lig) ok = false;
        if (!ok) { err = "namesbind2: el arrastre del binding duplica nombres en la otra punta"; return false; }
        return true;
    }

    // ---- namesjoin : las MESH PARTS del Join (a) no pueden repetir nombre y (b) el nombre de
    //      cada parte tiene que SOBREVIVIR el round-trip por .glb (el glTF no tiene "name" por
    //      primitiva: va en sus "extras"). Antes el join pegaba las partes de la otra malla tal
    //      cual -dos 'Mesh'- y el reimport las rearmaba del MATERIAL, asi que dos partes del mismo
    //      material volvian homonimas y se perdian los nombres que puso el usuario. ----
    if (cmd == "namesjoin") {
        std::string pref; ss >> pref;
        if (pref.empty()) pref = W3dDebugFile("namesjoin");
        extern void RestartScene();
        extern bool ExportGLTF(const std::string&, bool, bool);
        extern bool ImportGLTF(const std::string&);
        bool ok = true;
        RestartScene();
        // ---------- (a) JOIN ----------
        Mesh* c1 = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        Mesh* c2 = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        InteractionMode = ObjectMode; state = editNavigation;
        DeselectAll(); c1->Select(); c2->Select(); ActiveObj = c1;
        JoinObjects();
        Mesh* j = (ActiveObj && ActiveObj->getType() == ObjectType::mesh) ? (Mesh*)ActiveObj : c1;
        bool jn = (j->materialsGroup.size() == 2 && j->materialsGroup[0].name != j->materialsGroup[1].name);
        printf("      [nombresjoin] join de 2 cubos -> partes: '%s','%s' (%d) %s\n",
               j->materialsGroup.size() > 0 ? j->materialsGroup[0].name.c_str() : "?",
               j->materialsGroup.size() > 1 ? j->materialsGroup[1].name.c_str() : "?",
               (int)j->materialsGroup.size(), jn ? "OK" : "MAL");
        if (!jn) ok = false;
        // ---------- (b) ROUND-TRIP por .glb ----------
        if (j->materialsGroup.size() == 2) {
            j->materialsGroup[0].name = "Cuerpo";
            j->materialsGroup[1].name = "Tapa";
        }
        std::string fg = pref + ".glb";
        if (!ExportGLTF(fg, false, true)) { err = "namesjoin: fallo el export a GLB"; return false; }
        RestartScene();
        if (!ImportGLTF(fg)) { err = "namesjoin: fallo el import del GLB"; return false; }
        Mesh* rj = NULL;
        { std::vector<Object*> stack; if (SceneCollection) stack.push_back(SceneCollection);
          while (!stack.empty() && !rj) { Object* o = stack.back(); stack.pop_back();
            if (o->getType() == ObjectType::mesh) rj = (Mesh*)o;
            for (size_t i = 0; i < o->Childrens.size(); i++) stack.push_back(o->Childrens[i]); } }
        bool rt = (rj && rj->materialsGroup.size() == 2 &&
                   rj->materialsGroup[0].name == "Cuerpo" && rj->materialsGroup[1].name == "Tapa");
        printf("      [nombresjoin] round-trip .glb -> partes: '%s','%s' (esperado Cuerpo/Tapa) %s\n",
               (rj && rj->materialsGroup.size() > 0) ? rj->materialsGroup[0].name.c_str() : "?",
               (rj && rj->materialsGroup.size() > 1) ? rj->materialsGroup[1].name.c_str() : "?", rt ? "OK" : "MAL");
        if (!rt) ok = false;
        if (!ok) { err = "namesjoin: las mesh parts repiten nombre o no sobreviven el .glb"; return false; }
        return true;
    }

    // ---- namesmatgltf: el import de .glb reusaba el material HOMONIMO a ciegas. Dos .glb con un
    //      material "Material" (el default de Blender) colapsaban: el segundo se quedaba con el
    //      color del primero, en silencio. Ahora se reusa SOLO si el contenido es el mismo. ----
    if (cmd == "namesmatgltf") {
        std::string pref; ss >> pref;
        if (pref.empty()) pref = W3dDebugFile("nombresmat");
        extern void RestartScene();
        extern bool ExportGLTF(const std::string&, bool, bool);
        extern bool ImportGLTF(const std::string&);
        bool ok = true;
        const std::string NOM = "PielTest";
        std::string fA = pref + "_a.glb", fB = pref + "_b.glb";
        // ---------- .glb A: material 'PielTest' ROJO ----------
        RestartScene();
        Material* mA = new Material(NOM);
        mA->diffuse[0]=1.0f; mA->diffuse[1]=0.0f; mA->diffuse[2]=0.0f; mA->diffuse[3]=1.0f;
        { Mesh* c = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
          if (!c->materialsGroup.empty()) { c->materialsGroup[0].material = mA; c->materialsGroup[0].name = NOM; } }
        if (!ExportGLTF(fA, false, true)) { err = "namesmatgltf: fallo el export A"; return false; }
        // ---------- .glb B: OTRO material con el MISMO nombre, AZUL ----------
        RestartScene();
        mA->SetName(NOM + "_saved");   // libera el nombre para el segundo
        Material* mB = new Material(NOM);
        mB->diffuse[0]=0.0f; mB->diffuse[1]=0.0f; mB->diffuse[2]=1.0f; mB->diffuse[3]=1.0f;
        { Mesh* c = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
          if (!c->materialsGroup.empty()) { c->materialsGroup[0].material = mB; c->materialsGroup[0].name = NOM; } }
        if (!ExportGLTF(fB, false, true)) { err = "namesmatgltf: fallo el export B"; return false; }
        // ---------- el escenario del bug: proyecto limpio, importar A y despues B ----------
        RestartScene();
        mB->SetName(NOM + "_saved2"); // los dos originales fuera del camino: el import parte de cero
        size_t before = Materials.size();
        if (!ImportGLTF(fA)) { err = "namesmatgltf: fallo el import A"; return false; }
        if (!ImportGLTF(fB)) { err = "namesmatgltf: fallo el import B"; return false; }
        // las dos mallas importadas, en orden
        std::vector<Mesh*> ms;
        { std::vector<Object*> stack; if (SceneCollection) for (size_t i = 0; i < SceneCollection->Childrens.size(); i++) stack.push_back(SceneCollection->Childrens[i]);
          for (size_t i = 0; i < stack.size(); i++) { if (stack[i]->getType() == ObjectType::mesh) ms.push_back((Mesh*)stack[i]);
            for (size_t k = 0; k < stack[i]->Childrens.size(); k++) stack.push_back(stack[i]->Childrens[k]); } }
        Material* iA = (ms.size() > 0 && !ms[0]->materialsGroup.empty()) ? ms[0]->materialsGroup[0].material : NULL;
        Material* iB = (ms.size() > 1 && !ms[1]->materialsGroup.empty()) ? ms[1]->materialsGroup[0].material : NULL;
        bool col = (iA && iB && iA != iB &&
                    iA->diffuse[0] > 0.9f && iA->diffuse[2] < 0.1f &&    // A sigue ROJO
                    iB->diffuse[2] > 0.9f && iB->diffuse[0] < 0.1f);     // B entro AZUL (antes: se comia el rojo de A)
        printf("      [nombresmatgltf] dos .glb con material '%s': A='%s' rgb(%.1f,%.1f,%.1f) B='%s' rgb(%.1f,%.1f,%.1f) %s\n",
               NOM.c_str(), iA?iA->name.c_str():"?", iA?iA->diffuse[0]:-1, iA?iA->diffuse[1]:-1, iA?iA->diffuse[2]:-1,
               iB?iB->name.c_str():"?", iB?iB->diffuse[0]:-1, iB?iB->diffuse[1]:-1, iB?iB->diffuse[2]:-1, col ? "OK" : "MAL");
        if (!col) ok = false;
        bool two = (Materials.size() == before + 2);
        printf("      [nombresmatgltf] materiales nuevos: %d (esperado 2) %s\n", (int)(Materials.size() - before), two ? "OK" : "MAL");
        if (!two) ok = false;
        // ...y el reuso que SI corresponde sigue vivo: reimportar A no crea otro material
        size_t prev2 = Materials.size();
        if (!ImportGLTF(fA)) { err = "namesmatgltf: fallo el reimport de A"; return false; }
        bool reuse = (Materials.size() == prev2);
        printf("      [nombresmatgltf] reimport de A (identico) reusa: %d material(es) nuevo(s) %s\n",
               (int)(Materials.size() - prev2), reuse ? "OK" : "MAL");
        if (!reuse) ok = false;
        if (!ok) { err = "namesmatgltf: el import colapsa materiales homonimos distintos"; return false; }
        return true;
    }

    // ---- namesproj : ESPACIOS 2, 14, 15, 16 (globales de proyecto) ----
    if (cmd == "namesproj") {
        bool ok = true;
        // MATERIALES (el ctor es el unico punto de alta -> uniquifica ahi)
        size_t base = Materials.size();
        Material* m1 = new Material("Piel");
        Material* m2 = new Material("Piel");
        Material* m3 = new Material("Piel");
        bool mat = (Materials.size() == base + 3 && m1->name == "Piel" &&
                    m2->name == "Piel.001" && m3->name == "Piel.002");
        printf("      [nombresproy] materiales: '%s','%s','%s' %s\n",
               m1->name.c_str(), m2->name.c_str(), m3->name.c_str(), mat ? "OK" : "MAL");
        if (!mat) ok = false;
        // ...y el rename tampoco puede duplicar
        m3->SetName("Piel");
        bool matr = (m3->name != "Piel" && m3->name != m2->name);
        printf("      [nombresproy] rename de material a uno ocupado -> '%s' %s\n", m3->name.c_str(), matr ? "OK" : "MAL");
        if (!matr) ok = false;
        // ANIMACIONES DE ESCENA (global): crear x3 + rename a uno ocupado
        InitSceneAnimations();
        NewScene(); NewScene(); NewScene();
        std::string prim = SceneAnimations[0]->name;
        RenameActiveScene(prim);
        bool esc = true;
        for (size_t i = 0; i < SceneAnimations.size(); i++) for (size_t j = i + 1; j < SceneAnimations.size(); j++)
            if (SceneAnimations[i]->name == SceneAnimations[j]->name) esc = false;
        printf("      [nombresproy] animaciones de escena x%d unicas (rename a '%s' -> '%s') %s\n",
               (int)SceneAnimations.size(), prim.c_str(), SceneAnimations[ActiveSceneAnim]->name.c_str(), esc ? "OK" : "MAL");
        if (!esc) ok = false;
        // PALETAS: antes RECHAZABAN el nombre tomado; ahora sufijan
        int p1 = W3dNewPalette("Tema", 0);
        int p2 = W3dNewPalette("Tema", 0);
        bool pal = (p1 >= 0 && p2 >= 0 && W3dPalettes()[p1].name != W3dPalettes()[p2].name);
        printf("      [nombresproy] paletas: '%s' y '%s' (antes la 2da se RECHAZABA) %s\n",
               p1 >= 0 ? W3dPalettes()[p1].name.c_str() : "?",
               p2 >= 0 ? W3dPalettes()[p2].name.c_str() : "?", pal ? "OK" : "MAL");
        if (!pal) ok = false;
        // ...y el rename de paleta a un nombre tomado SUFIJA (antes se descartaba en silencio)
        if (p2 >= 0) {
            W3dPaletteRename(p2, W3dPalettes()[p1].name);
            bool palr = (W3dPalettes()[p2].name != W3dPalettes()[p1].name);
            printf("      [nombresproy] rename de paleta a una ocupada -> '%s' %s\n",
                   W3dPalettes()[p2].name.c_str(), palr ? "OK" : "MAL");
            if (!palr) ok = false;
        }
        // COLORES de paleta (por indice, global): tres "Tono" -> Tono / Tono.001 / Tono.002
        float white[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
        W3dPaletteAddColor("Tono", white);
        W3dPaletteAddColor("Tono", white);
        W3dPaletteAddColor("Tono", white);
        bool col = true;
        { std::vector<Palette>& ps = W3dPalettes();
          if (!ps.empty())
              for (size_t i = 0; i < ps[0].colors.size(); i++) for (size_t j = i + 1; j < ps[0].colors.size(); j++)
                  if (ps[0].colors[i].name == ps[0].colors[j].name) col = false; }
        printf("      [nombresproy] colores de paleta unicos %s\n", col ? "OK" : "MAL");
        if (!col) ok = false;
        if (!ok) { err = "namesproj: los espacios globales admiten duplicados"; return false; }
        return true;
    }

    // ---- namesimport : importar un .obj cuyo objeto CHOCA con uno existente -> .001 ----
    if (cmd == "namesimport") {
        bool ok = true;
        Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        DeselectAll(); m->Select(); ActiveObj = m;
        W3dRenameObject(m, "PiezaObj", false);
        const std::string path = W3dDebugFile("nombres_PiezaObj.obj");
        if (!ExportOBJ(path, true, false, false)) { err = "namesimport: no pude exportar el .obj"; return false; }
        if (!ImportOBJ(path, false)) { err = "namesimport: no pude importar el .obj"; return false; }
        // el importado NO puede llamarse igual que el que ya estaba (el .obj entra dentro de
        // CollectionActive, asi que hay que mirar el ARBOL entero, no solo el top level)
        int sameNamed = 0; std::string newName;
        { std::vector<Object*> stack; if (SceneCollection) stack.push_back(SceneCollection);
          while (!stack.empty()) { Object* n2 = stack.back(); stack.pop_back();
            for (size_t i = 0; i < n2->Childrens.size(); i++) stack.push_back(n2->Childrens[i]);
            if (n2->name == "PiezaObj") sameNamed++;
            else if (n2->name.compare(0, 9, "PiezaObj.") == 0) newName = n2->name; } }
        bool imp = (sameNamed == 1 && !newName.empty());
        printf("      [nombresimport] import del mismo .obj: homonimos='PiezaObj'x%d, el importado quedo '%s' %s\n",
               sameNamed, newName.empty() ? "(ninguno)" : newName.c_str(), imp ? "OK" : "MAL");
        if (!imp) ok = false;
        if (!ok) { err = "namesimport: el importador mete homonimos"; return false; }
        return true;
    }

    // ---- namesload : un .w3d GUARDADO CON DUPLICADOS se repara al abrir, sin romper el rig ----
    if (cmd == "namesload") {
        bool ok = true;
        // 1) FABRICAR el proyecto roto: dos mallas homonimas (objnameraw = escritura cruda) con
        //    su rig, mas una ref de script que apunta al nombre repetido.
        Armature* a = new Armature(NULL, Vector3(0, 0, 0));
        a->SetRawName("Rig");
        { W3dBone b; b.name = "Brazo"; b.parent = -1; b.head = Vector3(0,0,0); b.tail = Vector3(0,0.5f,0); a->bones.push_back(b); }
        Mesh* m1 = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        m1->SetRawName("Pieza");
        m1->vertexGroups.push_back(new VertexGroup("Brazo"));   // binding POR NOMBRE con el hueso
        Mesh* m2 = (Mesh*)NewMesh(MeshType(MeshType::plane), NULL, false);
        m2->SetRawName("Pieza");     // <-- el DUPLICADO que trae el archivo viejo
        const std::string path = W3dDebugFile("nombres_dup.w3d");
        extern bool SaveW3D(const std::string&);
        if (!SaveW3D(path)) { err = "namesload: no pude guardar"; return false; }
        // 2) ABRIR: la reparacion tiene que dejar UN solo "Pieza" y renumerar el otro
        extern void OpenProjectNow(const std::string&);
        OpenProjectNow(path);
        int nPiece = 0, nRenum = 0;
        std::vector<Object*> stack; if (SceneCollection) stack.push_back(SceneCollection);
        Armature* arm = NULL; Mesh* withGroup = NULL;
        while (!stack.empty()) {
            Object* n2 = stack.back(); stack.pop_back();
            for (size_t i = 0; i < n2->Childrens.size(); i++) stack.push_back(n2->Childrens[i]);
            if (n2->name == "Pieza") nPiece++;
            else if (n2->name.compare(0, 6, "Pieza.") == 0) nRenum++;
            if (n2->getType() == ObjectType::armature) arm = (Armature*)n2;
            if (n2->getType() == ObjectType::mesh && !((Mesh*)n2)->vertexGroups.empty()) withGroup = (Mesh*)n2;
        }
        bool des = (nPiece == 1 && nRenum == 1);
        printf("      [nombrescarga] tras abrir: 'Pieza'x%d + renumerados x%d %s\n", nPiece, nRenum, des ? "OK" : "MAL");
        if (!des) ok = false;
        // 3) el VINCULO hueso <-> vertex group sigue intacto (el rename NO lo toco)
        bool rig = (arm && withGroup && !arm->bones.empty() &&
                    arm->bones[0].name == withGroup->vertexGroups[0]->name);
        printf("      [nombrescarga] binding hueso '%s' <-> vertex group '%s' %s\n",
               arm && !arm->bones.empty() ? arm->bones[0].name.c_str() : "?",
               withGroup && !withGroup->vertexGroups.empty() ? withGroup->vertexGroups[0]->name.c_str() : "?",
               rig ? "OK" : "MAL");
        if (!rig) ok = false;
        if (!ok) { err = "namesload: la carga no repara los duplicados"; return false; }
        return true;
    }

    // ---- namesscene : el SCOPE de los objetos es POR ESCENA (y las escenas UI, GLOBAL) ----
    //  Es la decision que salva a whiskpaddle: tiene 14 widgets homonimos entre sus 3 escenas
    //  (Op1/Op2/Sel/Titulo/...). Con scope GLOBAL, abrirlo renombraria medio proyecto y los
    //  object("op1") de lua devolverian nil, sin un solo mensaje.
    if (cmd == "namesscene") {
        bool ok = true;
        UI* ua = new UI(NULL, Vector3(0,0,0));
        UI* ub = new UI(NULL, Vector3(0,0,0));
        // 1) las ESCENAS son unicas GLOBALMENTE (su nombre es la clave de gScenes y el .w3dui)
        ua->SetNameObj("Menu"); ub->SetNameObj("Menu");
        bool esc = (ua->name == "Menu" && ub->name == "Menu.001");
        printf("      [nombresescena] escenas UI (global): '%s','%s' %s\n",
               ua->name.c_str(), ub->name.c_str(), esc ? "OK" : "MAL");
        if (!esc) ok = false;
        // 2) dentro de UNA escena, dos widgets NO pueden repetir
        Rect2D* r1 = new Rect2D(ua); r1->SetNameObj("Op1");
        Rect2D* r2 = new Rect2D(ua); r2->SetNameObj("Op1");
        bool den = (r1->name == "Op1" && r2->name == "Op1.001");
        printf("      [nombresescena] widgets de la MISMA escena: '%s','%s' %s\n",
               r1->name.c_str(), r2->name.c_str(), den ? "OK" : "MAL");
        if (!den) ok = false;
        // 3) ...pero entre escenas DISTINTAS el mismo nombre es LEGAL (es el scope de las refs)
        Rect2D* r3 = new Rect2D(ub); r3->SetNameObj("Op1");
        bool ent = (r3->name == "Op1");
        printf("      [nombresescena] widget homonimo en OTRA escena: '%s' (esperado Op1) %s\n",
               r3->name.c_str(), ent ? "OK" : "MAL");
        if (!ent) ok = false;
        // 4) un widget NO puede llamarse igual que SU PROPIA escena (FindByName arranca EN
        //    la raiz: seria ambiguo, es el caso real de hola.w3d)
        Rect2D* r4 = new Rect2D(ua); r4->SetNameObj("Menu");
        bool root = (r4->name != "Menu");
        printf("      [nombresescena] widget con el nombre de su escena -> '%s' %s\n",
               r4->name.c_str(), root ? "OK" : "MAL");
        if (!root) ok = false;
        if (!ok) { err = "namesscene: el scope por escena no se respeta"; return false; }
        return true;
    }

    // ---- nameslinks (F1) : la reparacion de CARGA no SECUESTRA los vinculos ----
    //  Un .w3d con DOS objetos "Pieza", una camara con target "Pieza" y un objeto con un
    //  CONSTRAINT cuya fuente es "Pieza" (los dos vinculos POR NOMBRE que hay en el modelo).
    //  FindObjectByName/FindByName devuelven el PRIMERO, o sea el que CONSERVA el
    //  nombre: despues de abrir, los dos TIENEN que seguir resolviendo a ESE objeto. La
    //  reparacion vieja reescribia todo target/ref cuyo valor fuera el nombre viejo -> los
    //  mudaba en silencio al SEGUNDO homonimo ("Pieza.001"), justo al reves de lo que
    //  promete su propio comentario.
    if (cmd == "nameslinks") {
        bool ok = true;
        extern void RestartScene();
        RestartScene();
        // 1) fabricar el proyecto roto (nombres CRUDOS: el editor no deja repetir a mano)
        Mesh* p1 = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);  p1->SetRawName("Pieza");
        Mesh* p2 = (Mesh*)NewMesh(MeshType(MeshType::plane), NULL, false); p2->SetRawName("Pieza");
        Camera* cam = new Camera(NULL, Vector3(0, 0, 5));
        cam->SetRawName("CamTest"); cam->SetTarget("Pieza");
        Empty* with = new Empty(NULL);
        with->SetRawName("ConTest");
        { W3dConstraint* c = new W3dConstraint(W3dConstraintType::CopyLocation);
          c->sourceName = "Pieza"; with->constraints.push_back(c); }
        // ...y una ref de script lua que tambien nombra a "Pieza"
        p1->scriptData = new W3dScriptData();
        { W3dScriptEntry e; e.path = "juego.lua";
          e.refs.push_back(std::make_pair(std::string("pieza"), std::string("Pieza")));
          p1->scriptData->scripts.push_back(e); }
        SearchLoop(); if (SceneCollection) SceneCollection->ReloadAll();  // resolver los punteros antes de guardar
        Object* before = FindObjectByName(SceneCollection, "Pieza");
        const std::string path = W3dDebugFile("nombres_f1.w3d");
        extern bool SaveW3D(const std::string&);
        if (!SaveW3D(path)) { err = "nameslinks: no pude guardar"; return false; }
        // 2) ABRIR
        extern void OpenProjectNow(const std::string&);
        OpenProjectNow(path);
        Object* first = FindObjectByName(SceneCollection, "Pieza");
        Object* cam2o  = FindObjectByName(SceneCollection, "CamTest");
        Object* with2o = FindObjectByName(SceneCollection, "ConTest");
        Camera* cam2 = (cam2o && cam2o->getType() == ObjectType::camera) ? (Camera*)cam2o : NULL;
        W3dConstraint* with2 = (with2o && with2o->constraints.size() == 1) ? with2o->constraints[0] : NULL;
        if (!first || !cam2 || !with2) { err = "nameslinks: no se recargo la escena"; return false; }
        // 3) los DOS vinculos siguen diciendo "Pieza" y resuelven al MISMO objeto (el primero)
        bool tgt = (cam2->targetName == "Pieza" && with2->sourceName == "Pieza" &&
                    cam2->target == first && with2->sourceObj == first);
        printf("      [nombresvinculos] vinculos tras abrir: camara='%s'%s constraint='%s'%s (esperado 'Pieza' en los dos, apuntando al primero) %s\n",
               cam2->targetName.c_str(), cam2->target == first ? "(1ro)" : "(OTRO)",
               with2->sourceName.c_str(), with2->sourceObj == first ? "(1ro)" : "(OTRO)", tgt ? "OK" : "MAL");
        if (!tgt) ok = false;
        // 4) la ref de lua tampoco se movio
        std::string refv;
        { std::vector<Object*> st; if (SceneCollection) st.push_back(SceneCollection);
          while (!st.empty()) { Object* o = st.back(); st.pop_back();
              if (o->scriptData && !o->scriptData->scripts.empty() && !o->scriptData->scripts[0].refs.empty())
                  refv = o->scriptData->scripts[0].refs[0].second;
              for (size_t i = 0; i < o->Childrens.size(); i++) st.push_back(o->Childrens[i]); } }
        bool refOk = (refv == "Pieza");
        printf("      [nombresvinculos] ref de script tras abrir: '%s' (esperado 'Pieza') %s\n",
               refv.c_str(), refOk ? "OK" : "MAL");
        if (!refOk) ok = false;
        // 5) ...y el duplicado SI se renumero (la reparacion hizo su trabajo)
        int nPiece = 0, nRenum = 0;
        { std::vector<Object*> st; if (SceneCollection) st.push_back(SceneCollection);
          while (!st.empty()) { Object* o = st.back(); st.pop_back();
              if (o->name == "Pieza") nPiece++;
              else if (o->name.size() > 6 && o->name.compare(0, 6, "Pieza.") == 0) nRenum++;
              for (size_t i = 0; i < o->Childrens.size(); i++) st.push_back(o->Childrens[i]); } }
        bool des = (nPiece == 1 && nRenum == 1);
        printf("      [nombresvinculos] duplicado renumerado: 'Pieza'x%d + 'Pieza.NNN'x%d %s (antes=%p)\n",
               nPiece, nRenum, des ? "OK" : "MAL", (void*)before);
        if (!des) ok = false;
        if (!ok) { err = "nameslinks: la reparacion de carga secuestra los vinculos"; return false; }
        return true;
    }

    // ---- namesundo (F2) : el Ctrl+Z no puede REINTRODUCIR un nombre ya tomado ----
    //  Los dos repros del reporte + el mismo fallo en un espacio que NO es el de objetos.
    if (cmd == "namesundo") {
        bool ok = true;
        extern void RestartScene();
        RestartScene();
        InteractionMode = ObjectMode; state = editNavigation;
        UndoClear();
        // --- REPRO A: "add cube / delete / add cube / undo" ---
        Object* a1 = NewMesh(MeshType(MeshType::cube), NULL, false);
        const std::string n1 = a1->name;
        DeselectAll(); a1->Select(); ActiveObj = a1;
        Remove(false);                       // borra (DeleteUndo se lo lleva detachado)
        Object* a2 = NewMesh(MeshType(MeshType::cube), NULL, false);
        const std::string n2 = a2->name;       // el nombre quedo libre -> lo reusa
        UndoUndo();                            // vuelve el borrado... con el nombre ocupado
        bool repA = (a1->name != a2->name);
        printf("      [nombresundo] A crear/borrar/crear/undo: '%s' vs '%s' (el borrado volvio como '%s') %s\n",
               n1.c_str(), n2.c_str(), a1->name.c_str(), repA ? "OK" : "MAL");
        if (!repA) ok = false;
        // --- REPRO B: "add cube / objname Zzz / add cube / undo" ---
        UndoClear();
        Object* b1 = NewMesh(MeshType(MeshType::cube), NULL, false);
        const std::string nb = b1->name;
        W3dRenameObject(b1, "Zzz", false);  // captura el RenameUndo con nb adentro
        Object* b2 = NewMesh(MeshType(MeshType::cube), NULL, false);
        const bool took = (b2->name == nb);    // el nombre viejo se lo llevo el nuevo
        UndoUndo();                            // b1 quiere volver a nb: OCUPADO
        bool repB = (b1->name != b2->name);
        printf("      [nombresundo] B crear/rename/crear/undo: '%s' lo tomo el nuevo=%d, el undo devolvio '%s' (vs '%s') %s\n",
               nb.c_str(), took ? 1 : 0, b1->name.c_str(), b2->name.c_str(), repB ? "OK" : "MAL");
        if (!repB) ok = false;
        // --- el mismo fallo en OTRO espacio: VERTEX GROUPS de una malla ---
        Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        DeselectAll(); m->Select(); ActiveObj = m;
        m->vertexGroups.push_back(new VertexGroup("Brazo"));
        UndoClear();
        VertexGroupRename(m, 0, "Pierna");                    // "Brazo" queda libre
        m->vertexGroups.push_back(new VertexGroup("Brazo"));  // ...y otro se lo lleva
        UndoUndo();                                           // el 1ro quiere volver a "Brazo"
        bool repVG = (m->vertexGroups[0]->name != m->vertexGroups[1]->name);
        printf("      [nombresundo] vertex group: undo devolvio '%s' con '%s' vivo %s\n",
               m->vertexGroups[0]->name.c_str(), m->vertexGroups[1]->name.c_str(), repVG ? "OK" : "MAL");
        if (!repVG) ok = false;
        // --- y el vinculo MULTI-PUNTA sigue entero: grupo + hueso homonimo vuelven IGUALES ---
        Armature* rig = new Armature(NULL, Vector3(0, 0, 0));
        rig->SetNameObj("RigUndo");
        { W3dBone b; b.name = "Mano"; b.parent = -1; b.head = Vector3(0,0,0); b.tail = Vector3(0,1,0); rig->bones.push_back(b); }
        Mesh* m2 = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        m2->skinArmature = rig;
        m2->vertexGroups.push_back(new VertexGroup("Mano"));
        DeselectAll(); m2->Select(); ActiveObj = m2;
        UndoClear();
        VertexGroupRename(m2, 0, "Dedo");                     // arrastra el hueso: "Mano" queda libre
        m2->vertexGroups.push_back(new VertexGroup("Mano"));  // otro grupo se lleva "Mano"
        UndoUndo();                                           // las DOS puntas tienen que volver JUNTAS
        bool bind = (m2->vertexGroups[0]->name == rig->bones[0].name &&
                     m2->vertexGroups[0]->name != m2->vertexGroups[1]->name);
        printf("      [nombresundo] vinculo multi-punta: grupo='%s' hueso='%s' (el otro grupo es '%s') %s\n",
               m2->vertexGroups[0]->name.c_str(), rig->bones[0].name.c_str(),
               m2->vertexGroups[1]->name.c_str(), bind ? "OK" : "MAL");
        if (!bind) ok = false;
        if (!ok) { err = "namesundo: el undo reintroduce nombres ya tomados"; return false; }
        return true;
    }

    // ============================================================================
    //  bind2dundo : el Ctrl+Z del rename de un HUESO 2D tiene que devolver LAS DOS
    //  PUNTAS del binding (el hueso Y los UV groups homonimos) en el MISMO paso.
    //
    //  El bug: UndoBone2DRenameCapture recibia los nombres de los UV groups como
    //  std::string* y armaba un destino 'Directo', que se resuelve con
    //  W3dPointerNameLive -> ese solo reconoce &Object::name y targetName/RailName,
    //  asi que un &UVGroup::nombre daba NULL SIEMPRE: el RenameUndo estaba MUERTO.
    //  Resultado: el undo devolvia el nombre del HUESO y dejaba el del GRUPO con el
    //  nuevo, o sea el binding roto -que es justo lo que este comando existe para
    //  evitar- y encima SIN arreglo (el nombre viejo del grupo se perdia: un segundo
    //  Ctrl+Z ya no lo traia).
    //  REPRO: add cube / uvgnew Bone / bone2dnew Bone / bone2drename 0 Nuevo / undo
    // ============================================================================
    if (cmd == "bind2dundo") {
        bool ok = true;
        extern void RestartScene();
        RestartScene();
        InteractionMode = ObjectMode; state = editNavigation;
        UndoClear();
        Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        DeselectAll(); m->Select(); ActiveObj = m;
        m->uvGroups.push_back(new UVGroup("Bone"));
        m->uvActiveGroup = 0;
        m->Arm2DEnsure();
        { W3dBone2D b; b.name = "Bone"; b.parent = -1;
          b.headU = 0.1f; b.headV = 0.1f; b.tailU = 0.4f; b.tailV = 0.4f;
          m->Arm2DBones().push_back(b); }
        UndoClear();

        Bone2DRename(m, 0, "Nuevo");
        bool row = (m->uvGroups[0]->name == "Nuevo" && m->Arm2DBones()[0].name == "Nuevo");
        printf("      [bind2dundo] rename: uvgroup='%s' hueso2D='%s' %s\n",
               m->uvGroups[0]->name.c_str(), m->Arm2DBones()[0].name.c_str(), row ? "OK" : "MAL");
        if (!row) ok = false;

        UndoUndo();   // UN solo Ctrl+Z: las DOS puntas vuelven JUNTAS a 'Bone'
        bool next    = (m->uvGroups[0]->name == m->Arm2DBones()[0].name);
        bool returns = (m->uvGroups[0]->name == "Bone" && m->Arm2DBones()[0].name == "Bone");
        printf("      [bind2dundo] undo:   uvgroup='%s' hueso2D='%s' %s\n",
               m->uvGroups[0]->name.c_str(), m->Arm2DBones()[0].name.c_str(),
               (next && returns) ? "OK" : "<-- MAL (binding roto: las dos puntas con nombres distintos)");
        if (!next || !returns) ok = false;

        UndoRedo();    // y el redo las vuelve a mover JUNTAS
        bool redoOk = (m->uvGroups[0]->name == m->Arm2DBones()[0].name &&
                       m->uvGroups[0]->name == "Nuevo");
        printf("      [bind2dundo] redo:   uvgroup='%s' hueso2D='%s' %s\n",
               m->uvGroups[0]->name.c_str(), m->Arm2DBones()[0].name.c_str(), redoOk ? "OK" : "MAL");
        if (!redoOk) ok = false;

        // y OTRO Ctrl+Z sigue trayendo el nombre viejo (el paso no se "gasto")
        UndoUndo();
        bool other = (m->uvGroups[0]->name == "Bone" && m->Arm2DBones()[0].name == "Bone");
        printf("      [bind2dundo] undo 2: uvgroup='%s' hueso2D='%s' %s\n",
               m->uvGroups[0]->name.c_str(), m->Arm2DBones()[0].name.c_str(), other ? "OK" : "MAL");
        if (!other) ok = false;

        if (!ok) { err = "bind2dundo: el undo del rename de hueso 2D no devuelve el UV group"; return false; }
        return true;
    }

    // ============================================================================
    //  nombreslargos : los AVISOS que llevan nombres NO pueden desbordar el buffer.
    //
    //  Ni el TextField (WhiskUI) ni el .w3d le ponen un largo maximo a un nombre, y
    //  habia 12 avisos armados con sprintf() sobre un char[] fijo (msg[160..300]).
    //  Con nombres LARGOS -pero de lo mas normales- eso escribia fuera de la pila:
    //  un .w3d con 4 objetos "BotonConfiguracionDeSonidoMenu" (30 chars) reventaba al
    //  abrirlo ("*** buffer overflow detected ***"), y lo mismo un reparent entre
    //  escenas, un rename de vertex/UV group o un rename de hueso.
    //  Este test recorre esos 4 caminos con nombres largos: SIN el arreglo termina en
    //  core (o en el aborto del stack protector); con el arreglo (W3dNotice.h: recorte
    //  legible + vsnprintf acotado) pasa y ademas los nombres quedan bien.
    // ============================================================================
    if (cmd == "nameslong") {
        bool ok = true;
        extern void RestartScene();
        RestartScene();
        InteractionMode = ObjectMode; state = editNavigation;
        UndoClear();

        // --- A: REPARACION DE CARGA (el aviso de "N nombres repetidos renumerados") ---
        // 4 objetos con el MISMO nombre de 30 chars, como los que trae cualquier .w3d de UI
        const std::string nameA = "BotonConfiguracionDeSonidoMenu";   // 30 chars
        for (int i = 0; i < 4; i++) { Object* o = new Object(NULL, "Tmp"); o->name = nameA; }
        const int repA = W3dNamesRepairScene(true);   // avisar=true: ES el que armaba el toast
        bool okA = (repA == 3);
        printf("      [nombreslargos] A carga: 4 objetos '%s' (%d chars) -> %d renumerados %s\n",
               nameA.c_str(), (int)nameA.size(), repA, okA ? "OK" : "MAL");
        if (!okA) ok = false;

        // --- B: REPARENT entre escenas (el aviso de "N nombres renumerados al cambiar de escena") ---
        const std::string L1(60, 'A'), L2(60, 'B'), L3(60, 'C');
        UI* ea = new UI(NULL, Vector3(0,0,0)); ea->SetNameObj("EscOrigen");
        UI* eb = new UI(NULL, Vector3(0,0,0)); eb->SetNameObj("EscDestino");
        Rect2D* a1 = new Rect2D(ea); a1->SetNameObj(L1);
        Rect2D* a2 = new Rect2D(a1); a2->SetNameObj(L2);   // el subarbol entero cambia de scope
        Rect2D* a3 = new Rect2D(a1); a3->SetNameObj(L3);
        Rect2D* b1 = new Rect2D(eb); b1->SetNameObj(L1);   // homonimos ESPERANDO en el destino
        (void)new Rect2D(eb); ((Rect2D*)eb->Childrens.back())->SetNameObj(L2);
        (void)new Rect2D(eb); ((Rect2D*)eb->Childrens.back())->SetNameObj(L3);
        ReparentSimple(a1, eb);                            // 3 renames -> 3 pares en UN aviso
        bool okB = (a1->name != b1->name && a1->name != L1 && a2->name != L2 && a3->name != L3);
        printf("      [nombreslargos] B reparent (3 nombres de %d chars): '%s...' -> '...%s' %s\n",
               (int)L1.size(), L1.substr(0, 8).c_str(),
               a1->name.substr(a1->name.size() > 8 ? a1->name.size() - 8 : 0).c_str(), okB ? "OK" : "MAL");
        if (!okB) ok = false;

        // --- C: rename de VERTEX GROUP y de UV GROUP (aviso "'X' ya existe -> 'X.001'") ---
        const std::string G(135, 'G');
        Mesh* mc = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        DeselectAll(); mc->Select(); ActiveObj = mc;
        mc->vertexGroups.push_back(new VertexGroup(G + "A"));
        mc->vertexGroups.push_back(new VertexGroup(G + "B"));
        const std::string qVG = VertexGroupRename(mc, 1, G + "A");   // choca con el 0
        mc->uvGroups.push_back(new UVGroup(G + "A"));
        mc->uvGroups.push_back(new UVGroup(G + "B"));
        const std::string qUV = UVGroupRename(mc, 1, G + "A");
        bool okC = (qVG != G + "A" && qVG.size() > G.size() &&
                    qUV != G + "A" && qUV.size() > G.size());
        printf("      [nombreslargos] C grupos de %d chars: vg -> '...%s', uvg -> '...%s' %s\n",
               (int)(G.size() + 1), qVG.substr(qVG.size() - 8).c_str(), qUV.substr(qUV.size() - 8).c_str(),
               okC ? "OK" : "MAL");
        if (!okC) ok = false;

        // --- D: rename de HUESO con vertex group homonimo (aviso "N vertex group(s) ...") ---
        const std::string Bv(100, 'H'), Bn(100, 'K');
        Armature* rigD = new Armature(NULL, Vector3(0,0,0)); rigD->SetNameObj("RigLargo");
        { W3dBone b; b.name = Bv; b.parent = -1; b.head = Vector3(0,0,0); b.tail = Vector3(0,1,0);
          rigD->bones.push_back(b); }
        Mesh* md = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        md->skinArmature = rigD;
        md->vertexGroups.push_back(new VertexGroup(Bv));
        DeselectAll(); md->Select(); ActiveObj = md;
        BoneRename(rigD, 0, Bn);                        // arrastra el grupo -> toast con 2 nombres de 100
        bool okD = (rigD->bones[0].name == md->vertexGroups[0]->name && rigD->bones[0].name == Bn);
        printf("      [nombreslargos] D hueso de %d chars: hueso='...%s' grupo='...%s' %s\n",
               (int)Bn.size(), rigD->bones[0].name.substr(92).c_str(),
               md->vertexGroups[0]->name.substr(92).c_str(), okD ? "OK" : "MAL");
        if (!okD) ok = false;

        // --- E: rename de OBJETO y de ESCENA (los otros dos avisos, msg[240]) ---
        const std::string Lo(200, 'O');
        Object* o1 = new Object(NULL, "objA"); W3dRenameObject(o1, Lo, true);
        Object* o2 = new Object(NULL, "objB");
        const std::string qO = W3dRenameObject(o2, Lo, true);       // "'X' ya existe -> 'X.001'"
        UI* esc = new UI(NULL, Vector3(0,0,0)); esc->SetNameObj("EscRen");
        const std::string qE = W3dRenameObject(esc, std::string(200, 'E'), true); // aviso de ESCENA (3 nombres)
        bool okE = (qO != Lo && o1->name == Lo && qE.size() >= 200);
        printf("      [nombreslargos] E objeto/escena de 200 chars: '...%s' / escena '...%s' %s\n",
               qO.substr(qO.size() - 8).c_str(), qE.substr(qE.size() - 8).c_str(), okE ? "OK" : "MAL");
        if (!okE) ok = false;

        if (!ok) { err = "nameslong: los avisos con nombres largos no quedaron bien"; return false; }
        return true;
    }

    // ============================================================================
    //  nombresrealloc : el UNDO de un rename NO puede guardar punteros crudos a
    //  nombres que viven DENTRO de un contenedor.
    //
    //  Los renames que arrastran la otra punta del binding (vertex group <-> hueso
    //  3D, UV group <-> hueso 2D) guardaban un std::string* al nombre del HUESO, y
    //  los huesos viven POR VALOR en un vector: el proximo hueso que se agrega
    //  REALOCA el vector y el paso de undo queda apuntando a memoria liberada.
    //  Sintomas reales: (A) corrupcion SILENCIOSA -el grupo volvia a su nombre y el
    //  hueso se quedaba con el nuevo, o sea el rig dejaba de deformar- y (B) crash
    //  duro (std::length_error) en el rig 2D.
    //  Con el arreglo (W3dRenameDest: dueno + indice, resuelto al aplicar) las dos
    //  puntas vuelven JUNTAS, y si el destino ya no existe el paso es un no-op.
    //  Con ASAN, sin el arreglo, esto es un heap-use-after-free en la cara.
    // ============================================================================
    if (cmd == "namesrealloc") {
        bool ok = true;
        extern void RestartScene();
        RestartScene();
        InteractionMode = ObjectMode; state = editNavigation;
        UndoClear();

        // --- A: vertex group + hueso 3D; 20 huesos nuevos realocan rig->bones ---
        Armature* rig = new Armature(NULL, Vector3(0,0,0)); rig->SetNameObj("RigRealloc");
        { W3dBone b; b.name = "A"; b.parent = -1; b.head = Vector3(0,0,0); b.tail = Vector3(0,1,0);
          rig->bones.push_back(b); }
        Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        m->skinArmature = rig;                      // bindskin
        m->vertexGroups.push_back(new VertexGroup("A"));
        DeselectAll(); m->Select(); ActiveObj = m;
        UndoClear();
        VertexGroupRename(m, 0, "Brazo");        // captura las DOS puntas del vinculo
        for (int i = 0; i < 20; i++) {           // ...y ahora el vector de huesos se muda
            W3dBone b; char nm[16]; snprintf(nm, sizeof(nm), "Z%d", i);
            b.name = nm; b.parent = -1; b.head = Vector3(0,(float)i,0); b.tail = Vector3(0,(float)i+0.5f,0);
            rig->bones.push_back(b);
        }
        UndoUndo();
        bool repA = (m->vertexGroups[0]->name == "A" && rig->bones[0].name == "A");
        printf("      [nombresrealloc] A vgrename + 20 huesos + undo: grupo='%s' hueso='%s' (esperado 'A'/'A') %s\n",
               m->vertexGroups[0]->name.c_str(), rig->bones[0].name.c_str(), repA ? "OK" : "MAL");
        if (!repA) ok = false;

        // --- B: UV group + hueso 2D; 8 huesos 2D nuevos realocan arm->bones ---
        Mesh* m2 = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        DeselectAll(); m2->Select(); ActiveObj = m2;
        m2->uvGroups.push_back(new UVGroup("A"));
        m2->Arm2DEnsure();
        { W3dBone2D b; b.name = "A"; b.parent = -1; m2->Arm2DBones().push_back(b); }
        UndoClear();
        UVGroupRename(m2, 0, "Mano");
        for (int i = 0; i < 8; i++) {
            W3dBone2D b; char nm[16]; snprintf(nm, sizeof(nm), "Z%d", i);
            b.name = nm; b.parent = -1; m2->Arm2DBones().push_back(b);
        }
        UndoUndo();
        bool repB = (m2->uvGroups[0]->name == "A" && m2->Arm2DBones()[0].name == "A");
        printf("      [nombresrealloc] B uvgrename + 8 huesos 2D + undo: grupo='%s' hueso2D='%s' (esperado 'A'/'A') %s\n",
               m2->uvGroups[0]->name.c_str(), m2->Arm2DBones()[0].name.c_str(), repB ? "OK" : "MAL");
        if (!repB) ok = false;

        // --- C: el destino DESAPARECE (el hueso ya no existe) -> no-op, no escribir en cualquier lado ---
        Armature* rig3 = new Armature(NULL, Vector3(0,0,0)); rig3->SetNameObj("RigVolatil");
        { W3dBone b; b.name = "Dedo"; b.parent = -1; b.head = Vector3(0,0,0); b.tail = Vector3(0,1,0);
          rig3->bones.push_back(b); }
        Mesh* m3 = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        m3->skinArmature = rig3;
        m3->vertexGroups.push_back(new VertexGroup("Dedo"));
        DeselectAll(); m3->Select(); ActiveObj = m3;
        UndoClear();
        VertexGroupRename(m3, 0, "Pulgar");
        rig3->bones.clear();                        // el hueso se fue (sin pasar por el undo)
        UndoUndo();                                 // no puede tocar memoria de nadie
        bool repC = (m3->vertexGroups[0]->name == "Dedo" && rig3->bones.empty());
        printf("      [nombresrealloc] C destino borrado: grupo='%s' huesos=%d %s\n",
               m3->vertexGroups[0]->name.c_str(), (int)rig3->bones.size(), repC ? "OK" : "MAL");
        if (!repC) ok = false;

        if (!ok) { err = "namesrealloc: el undo de renames escribe en punteros colgados"; return false; }
        return true;
    }

    // ============================================================================
    //  nombrescapas : el otro use-after-free del undo de renames. nombresrealloc
    //  cubre los nombres que viven POR VALOR en un vector (huesos: el vector se
    //  muda). ESTE cubre los que viven en un vector<T*>: el ELEMENTO se libera.
    //
    //  La premisa vieja era "VertexGroup*/UVGroup*/UVMap*/ColorLayer* son duenos
    //  del heap que no se mueven". Es FALSA: Mesh::FreeLayers los DESTRUYE y
    //  MeshGeoUndo::ApplyTo los rehace con new, o sea que CUALQUIER operacion de
    //  geometria (extrude/loopcut/delete/merge...) apilada ENCIMA de un rename de
    //  grupo/capa deja el destino colgado. Y el allocator RECICLA las direcciones,
    //  asi que el puntero viejo pasa a ser el nombre vivo de OTRA cosa: el repro de
    //  abajo escribia 'G0' encima de uvGroups[1], rompiendo el binding UV group <->
    //  hueso 2D SIN NINGUN AVISO (con ASAN: heap-use-after-free en la cara).
    //  Por eso estos destinos van por (malla, lista, indice) -> W3dDestLayerMesh.
    //
    //  SEGUNDA PUERTA: el boton "-" de las tarjetas (ActionGroupVert y compania)
    //  borraba la capa SIN capturar undo. Ahora los cuatro Borrar*Activo capturan la
    //  geo antes, asi que el "-" es deshacible y el rename previo vuelve al elemento
    //  correcto (el undo del borrado corre antes, por LIFO).
    // ============================================================================
    if (cmd == "nameslayers") {
        bool ok = true;
        extern void RestartScene();
        extern void LayoutExtrudeFaces();
        extern bool EditXformActive();
        extern void EditXformNumValue(float v);
        extern void EditXformConfirm();

        // hace UNA operacion de geometria REAL (extrude de la cara 0) sobre la malla activa:
        // es la que apila el MeshGeoUndo que despues libera y recrea TODAS las capas
        struct Local {
            static bool ExtrudeFace0(Mesh* m) {
                extern void LayoutExtrudeFaces();
                extern bool EditXformActive();
                extern void EditXformNumValue(float v);
                extern void EditXformConfirm();
                DeselectAll(); m->Select(); ActiveObj = m;
                if (InteractionMode != EditMode) LayoutToggleEditMode();
                if (InteractionMode != EditMode) return false;
                EditSelectMode = SelFace;
                m->EnsureEdit(); if (!m->edit) return false;
                UndoCaptureSelectionEdit(m);
                m->edit->ToggleFace(0, true);
                LayoutExtrudeFaces();
                if (!EditXformActive()) return false;
                EditXformNumValue(1.0f);
                EditXformConfirm();
                if (InteractionMode == EditMode) LayoutToggleEditMode();
                return true;
            }
            static std::string List(const std::vector<std::string>& v) {
                std::string s;
                for (size_t i = 0; i < v.size(); i++) { if (i) s += " "; s += "'" + v[i] + "'"; }
                return s;
            }
            static std::vector<std::string> VG(Mesh* m) {
                std::vector<std::string> v;
                for (size_t i = 0; i < m->vertexGroups.size(); i++) v.push_back(m->vertexGroups[i]->name);
                return v;
            }
            static std::vector<std::string> UVG(Mesh* m) {
                std::vector<std::string> v;
                for (size_t i = 0; i < m->uvGroups.size(); i++) v.push_back(m->uvGroups[i]->name);
                return v;
            }
        };

        // --- A: EL REPRO. vgrename + extrude + undo x4 (el extrude deja 4 pasos: seleccion
        //     de object/edit + geo). Se deshace TODO y los dos espacios tienen que quedar
        //     como al principio: 'G0','G1','G2' | 'U0','U1'. Sin el arreglo salia
        //     'RENOMBRADO','G1','G2' | 'U0','G0'. ---
        {
            RestartScene();
            InteractionMode = ObjectMode; state = editNavigation;
            Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            DeselectAll(); m->Select(); ActiveObj = m;
            m->vertexGroups.push_back(new VertexGroup("G0"));
            m->vertexGroups.push_back(new VertexGroup("G1"));
            m->vertexGroups.push_back(new VertexGroup("G2"));
            m->uvGroups.push_back(new UVGroup("U0"));
            m->uvGroups.push_back(new UVGroup("U1"));
            UndoClear();
            VertexGroupRename(m, 0, "RENOMBRADO");
            if (!Local::ExtrudeFace0(m)) { err = "nameslayers: no se pudo extruir"; return false; }
            for (int i = 0; i < 8; i++) UndoUndo();   // de sobra: los pasos extra son no-ops
            std::vector<std::string> vg = Local::VG(m), uv = Local::UVG(m);
            bool repA = (vg.size() == 3 && vg[0] == "G0" && vg[1] == "G1" && vg[2] == "G2" &&
                         uv.size() == 2 && uv[0] == "U0" && uv[1] == "U1");
            printf("      [nombrescapas] A vgrename + extrude + undo: vgroups %s | uvgroups %s "
                   "(esperado 'G0' 'G1' 'G2' | 'U0' 'U1') %s\n",
                   Local::List(vg).c_str(), Local::List(uv).c_str(), repA ? "OK" : "MAL");
            if (!repA) ok = false;
        }

        // --- B: el mismo repro por el lado del UV group (uvgrename + extrude + undo) ---
        {
            RestartScene();
            InteractionMode = ObjectMode; state = editNavigation;
            Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            DeselectAll(); m->Select(); ActiveObj = m;
            m->vertexGroups.push_back(new VertexGroup("G0"));
            m->uvGroups.push_back(new UVGroup("U0"));
            m->uvGroups.push_back(new UVGroup("U1"));
            UndoClear();
            UVGroupRename(m, 0, "RENOMBRADO");
            if (!Local::ExtrudeFace0(m)) { err = "nameslayers: no se pudo extruir (B)"; return false; }
            for (int i = 0; i < 8; i++) UndoUndo();
            std::vector<std::string> vg = Local::VG(m), uv = Local::UVG(m);
            bool repB = (uv.size() == 2 && uv[0] == "U0" && uv[1] == "U1" &&
                         vg.size() == 1 && vg[0] == "G0");
            printf("      [nombrescapas] B uvgrename + extrude + undo: uvgroups %s | vgroups %s "
                   "(esperado 'U0' 'U1' | 'G0') %s\n",
                   Local::List(uv).c_str(), Local::List(vg).c_str(), repB ? "OK" : "MAL");
            if (!repB) ok = false;
        }

        // --- C: SEGUNDA PUERTA. Renombrar un vertex group y BORRARLO con el boton "-"
        //     (DeleteActiveVertexGroup, el que llama ActionGroupVert): el rename queda
        //     apuntando a un VertexGroup* liberado. Ctrl+Z x2 tiene que (1) devolver el grupo
        //     y (2) devolverle el nombre viejo, sin escribir en ningun colgado. ---
        {
            RestartScene();
            InteractionMode = ObjectMode; state = editNavigation;
            Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            DeselectAll(); m->Select(); ActiveObj = m;
            m->vertexGroups.push_back(new VertexGroup("A"));
            m->vertexGroups.push_back(new VertexGroup("B"));
            m->uvGroups.push_back(new UVGroup("U0"));
            UndoClear();
            VertexGroupRename(m, 0, "X");
            m->activeGroup = 0;
            DeleteActiveVertexGroup(m);              // el boton "-" LIBERA el VertexGroup*
            UndoUndo();                              // vuelve el grupo (con el nombre 'X')
            std::vector<std::string> after1 = Local::VG(m);
            UndoUndo();                          // vuelve el nombre viejo
            std::vector<std::string> vg = Local::VG(m), uv = Local::UVG(m);
            bool repC = (after1.size() == 2 && after1[0] == "X" &&
                         vg.size() == 2 && vg[0] == "A" && vg[1] == "B" &&
                         uv.size() == 1 && uv[0] == "U0");
            printf("      [nombrescapas] C boton '-' de vertex group + undo x2: tras el 1o %s, "
                   "tras el 2o %s | uvgroups %s (esperado 'X' 'B' / 'A' 'B' / 'U0') %s\n",
                   Local::List(after1).c_str(), Local::List(vg).c_str(), Local::List(uv).c_str(),
                   repC ? "OK" : "MAL");
            if (!repC) ok = false;
        }

        // --- D: la misma segunda puerta por el lado del UV group ---
        {
            RestartScene();
            InteractionMode = ObjectMode; state = editNavigation;
            Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            DeselectAll(); m->Select(); ActiveObj = m;
            m->uvGroups.push_back(new UVGroup("A"));
            m->uvGroups.push_back(new UVGroup("B"));
            UndoClear();
            UVGroupRename(m, 0, "X");
            m->uvActiveGroup = 0;
            DeleteActiveUVGroup(m);
            UndoUndo();
            UndoUndo();
            std::vector<std::string> uv = Local::UVG(m);
            bool repD = (uv.size() == 2 && uv[0] == "A" && uv[1] == "B");
            printf("      [nombrescapas] D boton '-' de UV group + undo x2: uvgroups %s "
                   "(esperado 'A' 'B') %s\n", Local::List(uv).c_str(), repD ? "OK" : "MAL");
            if (!repD) ok = false;
        }

        // --- E: UV MAP y CAPA DE COLOR (los otros dos duenos de la misma familia). Se
        //     renombran por el destino tipado, se hace un op de geometria (que las libera y
        //     las recrea) y el undo tiene que devolver el nombre a la capa CORRECTA. ---
        {
            RestartScene();
            InteractionMode = ObjectMode; state = editNavigation;
            Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            DeselectAll(); m->Select(); ActiveObj = m;
            DuplicateActiveUVMap(m);          // 2 UV maps
            DuplicateActiveColorLayer(m);     // 2 capas de color
            const std::string uv0 = m->uvMaps[0]->name, uv1 = m->uvMaps[1]->name;
            const std::string c0  = m->colorLayers[0]->name, c1 = m->colorLayers[1]->name;
            UndoClear();
            UndoCaptureRename(W3dDestLayerMesh(m, W3dRenameDest::UVMap, 0));
            m->uvMaps[0]->name = "UVRen";
            UndoCaptureRename(W3dDestLayerMesh(m, W3dRenameDest::ColorLayer, 0));
            m->colorLayers[0]->name = "ColRen";
            if (!Local::ExtrudeFace0(m)) { err = "nameslayers: no se pudo extruir (E)"; return false; }
            for (int i = 0; i < 8; i++) UndoUndo();
            bool repE = (m->uvMaps.size() == 2 && m->uvMaps[0]->name == uv0 && m->uvMaps[1]->name == uv1 &&
                         m->colorLayers.size() == 2 && m->colorLayers[0]->name == c0 &&
                         m->colorLayers[1]->name == c1);
            printf("      [nombrescapas] E uvmap/color + extrude + undo: uvmaps '%s' '%s' | colores '%s' '%s' "
                   "(esperado '%s' '%s' | '%s' '%s') %s\n",
                   m->uvMaps[0]->name.c_str(), m->uvMaps.size() > 1 ? m->uvMaps[1]->name.c_str() : "-",
                   m->colorLayers[0]->name.c_str(), m->colorLayers.size() > 1 ? m->colorLayers[1]->name.c_str() : "-",
                   uv0.c_str(), uv1.c_str(), c0.c_str(), c1.c_str(), repE ? "OK" : "MAL");
            if (!repE) ok = false;
        }

        // --- F: CLIP 3D borrado (Armature::animations es vector<T*>: el "-" de la tarjeta
        //     Animation lo libera). El rename pendiente tiene que ser un NO-OP, no un write
        //     al clip muerto (ni al que se mudo a ese indice). ---
        {
            RestartScene();
            InteractionMode = ObjectMode; state = editNavigation;
            Armature* a = new Armature(NULL, Vector3(0,0,0)); a->SetNameObj("RigClips");
            CreateAnimation(a); CreateAnimation(a);          // 2 clips
            a->animations[0]->name = "Caminar";
            a->animations[1]->name = "Correr";
            UndoClear();
            UndoCaptureRename(W3dDestClipArm(a, 1));      // rename del clip 1
            a->animations[1]->name = "Trotar";
            a->activeAnim = 1;
            UndoDeleteClipArm(a);                          // el "-" libera el clip 1
            UndoUndo();                                    // no puede escribir en el clip liberado
            bool repF = (a->animations.size() == 1 && a->animations[0]->name == "Caminar");
            printf("      [nombrescapas] F clip 3D borrado + undo: clips=%d nombre[0]='%s' "
                   "(esperado 1 / 'Caminar') %s\n",
                   (int)a->animations.size(), a->animations.empty() ? "-" : a->animations[0]->name.c_str(),
                   repF ? "OK" : "MAL");
            if (!repF) ok = false;
        }

        // --- G: ARMATURE 2D borrado (Mesh::armatures2d es vector<T*>): idem, no-op seguro ---
        {
            RestartScene();
            InteractionMode = ObjectMode; state = editNavigation;
            Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            DeselectAll(); m->Select(); ActiveObj = m;
            m->Arm2DAdd("Rig2D_A");
            m->Arm2DAdd("Rig2D_B");
            UndoClear();
            UndoCaptureRename(W3dDestLayerMesh(m, W3dRenameDest::Arm2D, 1));
            m->armatures2d[1]->name = "Renombrado";
            delete m->armatures2d[1];                      // se va el dueno del nombre
            m->armatures2d.erase(m->armatures2d.begin() + 1);
            m->armature2dActive = 0;
            UndoUndo();
            bool repG = (m->armatures2d.size() == 1 && m->armatures2d[0]->name == "Rig2D_A");
            printf("      [nombrescapas] G armature 2D borrado + undo: rigs=%d nombre[0]='%s' "
                   "(esperado 1 / 'Rig2D_A') %s\n",
                   (int)m->armatures2d.size(),
                   m->armatures2d.empty() ? "-" : m->armatures2d[0]->name.c_str(), repG ? "OK" : "MAL");
            if (!repG) ok = false;
        }

        // --- H: el caso 'Directo' que QUEDA (Object::name): el objeto se LIBERA de verdad.
        //     W3dPointerNameLive no lo encuentra en la escena -> no-op. ---
        {
            RestartScene();
            InteractionMode = ObjectMode; state = editNavigation;
            Empty* e1 = new Empty(NULL, Vector3(0,0,0)); e1->SetNameObj("Testigo");
            Empty* e2 = new Empty(NULL, Vector3(0,0,0)); e2->SetNameObj("Volatil");
            UndoClear();
            W3dRenameObject(e2, "Renombrado", false);
            DeselectAll(); ActiveObj = NULL;
            // DESADJUNTAR + liberar (lo que hace el borrado real cuando el paso se cae del stack).
            // OJO: un objeto creado con parent NULL cuelga de SceneCollection pero deja Parent en
            // NULL (ver Object::Object), asi que el padre real es 'Parent ? Parent : SceneCollection'
            // (el mismo idiom que el reparent). Sacarlo mal deja un puntero colgado EN EL ARBOL y
            // el crash pasa a ser del recorrido, no del undo.
            Object* p = e2->Parent ? e2->Parent : SceneCollection;
            if (p)
                for (size_t k = 0; k < p->Childrens.size(); k++)
                    if (p->Childrens[k] == (Object*)e2) { p->Childrens.erase(p->Childrens.begin() + k); break; }
            delete e2;
            UndoUndo();                                // no puede escribir en el Object liberado
            bool repH = (e1->name == "Testigo");
            printf("      [nombrescapas] H objeto liberado + undo: testigo='%s' (esperado 'Testigo') %s\n",
                   e1->name.c_str(), repH ? "OK" : "MAL");
            if (!repH) ok = false;
        }

        if (!ok) { err = "nameslayers: el undo de renames escribe en capas/clips liberados"; return false; }
        return true;
    }

    // ---- namesreparent (F3) : mudar un objeto de ESCENA re-uniquifica (el scope cambio) ----
    if (cmd == "namesreparent") {
        bool ok = true;
        extern void RestartScene();
        RestartScene();
        UI* ea = new UI(NULL, Vector3(0,0,0)); ea->SetNameObj("EscA");
        UI* eb = new UI(NULL, Vector3(0,0,0)); eb->SetNameObj("EscB");
        Rect2D* wa  = new Rect2D(ea);  wa->SetNameObj("Btn");
        Rect2D* wah = new Rect2D(wa);  wah->SetNameObj("Icono");   // HIJO: tambien cambia de scope
        Rect2D* wb  = new Rect2D(eb);  wb->SetNameObj("Btn");      // homonimo LEGAL (otra escena)
        Rect2D* wbh = new Rect2D(eb);  wbh->SetNameObj("Icono");
        // 1) ReparentSimple (Ctrl+P / tarjeta Parent / editor 2D) cruzando escenas
        ReparentSimple(wa, eb);
        bool uni = (wa->name != wb->name && wah->name != wbh->name);
        printf("      [nombresreparent] mudanza A->B: '%s' vs '%s' / hijo '%s' vs '%s' %s\n",
               wa->name.c_str(), wb->name.c_str(), wah->name.c_str(), wbh->name.c_str(), uni ? "OK" : "MAL");
        if (!uni) ok = false;
        // 2) MoveNextTo (drag&drop del outliner) cruzando escenas
        Rect2D* wc = new Rect2D(ea); wc->SetNameObj("Btn");        // en A vuelve a estar libre
        MoveNextTo(wc, wb, true);
        bool uni2 = (wc->name != wb->name && wc->name != wa->name && wc->Parent == (Object*)eb);
        printf("      [nombresreparent] MoverJuntoA A->B: '%s' (con '%s' y '%s' vivos en B) %s\n",
               wc->name.c_str(), wb->name.c_str(), wa->name.c_str(), uni2 ? "OK" : "MAL");
        if (!uni2) ok = false;
        // 3) REORDENAR dentro de la MISMA escena no toca nada (el scope no cambio)
        const std::string before = wb->name;
        MoveNextTo(wb, wc, false);
        bool stable = (wb->name == before);
        printf("      [nombresreparent] reordenar en la misma escena: '%s' -> '%s' %s\n",
               before.c_str(), wb->name.c_str(), stable ? "OK" : "MAL");
        if (!stable) ok = false;
        // 4) UN Ctrl+Z DEVUELVE ARBOL Y NOMBRES JUNTOS (conducta NUEVA de la ronda 14).
        //    *** CAMBIO DELIBERADO ***: hasta la ronda 13 este paso fijaba TEXTUALMENTE lo
        //    contrario ("reparentar en si NO es undoable... con el objeto ya de vuelta en su
        //    escena, si vuelve el nombre") y hacia UN solo UndoUndo esperando que volviera
        //    el NOMBRE. El reparentado se puede deshacer -es la RAIZ del fallo A,
        //    ver el test 'reparentundo'-, asi que ahora ese Ctrl+Z deshace la MUDANZA... y como
        //    el paso del arbol y el de la renumeracion viajan FUNDIDOS en un solo comando (y en
        //    ese orden: primero el arbol, despues los nombres), el objeto vuelve a su escena Y
        //    con su nombre original en el MISMO Ctrl+Z. Si el orden estuviera al reves, el
        //    nombre se restauraria con el objeto todavia en la escena destino, "Btn" estaria
        //    tomado y volveria uniquificado ("Btn.001"): por eso se chequea el nombre EXACTO.
        UndoClear();
        Rect2D* wd = new Rect2D(ea); wd->SetNameObj("Btn");   // en A no hay otro "Btn" (todos se fueron)
        const std::string nd = wd->name;
        ReparentKeepTransform(wd, eb);                        // a B: "Btn" ocupado -> renumera
        const std::string ndNew = wd->name;
        const bool hasStep = UndoHasSomething();
        UndoUndo();                                       // UN solo Ctrl+Z: arbol + nombre
        bool undoOk = (ndNew != nd && hasStep && wd->name == nd &&
                       wd->Parent == (Object*)ea && !UndoHasSomething());
        printf("      [nombresreparent] undo de la mudanza: '%s' -> '%s' (en B) -> 1 Ctrl+Z: nombre '%s' "
               "escena '%s' (esperado '%s' en EscA) | el historial queda vacio (fue UN paso) %s %s\n",
               nd.c_str(), ndNew.c_str(), wd->name.c_str(),
               wd->Parent ? wd->Parent->name.c_str() : "NULL", nd.c_str(),
               UndoHasSomething() ? "NO" : "si", undoOk ? "OK" : "MAL");
        if (!undoOk) ok = false;
        // 5) y el REDO lo vuelve a llevar, tambien con el nombre renumerado (el mismo comando
        //    aplicado al reves: arbol y nombres no se pueden separar)
        UndoRedo();
        bool redoOk = (wd->Parent == (Object*)eb && wd->name == ndNew);
        printf("      [nombresreparent] redo: nombre '%s' escena '%s' (esperado '%s' en EscB) %s\n",
               wd->name.c_str(), wd->Parent ? wd->Parent->name.c_str() : "NULL",
               ndNew.c_str(), redoOk ? "OK" : "MAL");
        if (!redoOk) ok = false;
        if (!ok) { err = "namesreparent: reparentar entre escenas fabrica homonimos"; return false; }
        return true;
    }

    // ---- namesspaces (F5) : la reparacion de carga cubre TODOS los espacios ----
    //  Un .w3d con duplicados en varios espacios a la vez (vertex groups, uv groups, huesos
    //  3D, clips, mesh parts) tiene que abrir SIN repetidos... y el rig tiene que SEGUIR
    //  DEFORMANDO: el criterio es que el PRIMERO de cada espacio conserva el nombre pelado,
    //  asi que el binding hueso<->vertex group (que es POR NOMBRE) no se mueve.
    if (cmd == "namesspaces") {
        bool ok = true;
        extern void RestartScene();
        RestartScene();
        PlayAnimation = false;
        Armature* a = new Armature(NULL, Vector3(0,0,0)); a->SetNameObj("Rig");
        { W3dBone r; r.name = "root";   r.parent = -1; r.head = Vector3(0,0,0);        r.tail = Vector3(0,1,0);     a->bones.push_back(r); }
        { W3dBone c; c.name = "child";  c.parent = 0;  c.head = Vector3(0,1,0);        c.tail = Vector3(0,2,0);     a->bones.push_back(c); }
        { W3dBone s; s.name = "suelto"; s.parent = -1; s.head = Vector3(0.5f,0.25f,0); s.tail = Vector3(1,0.25f,0); a->bones.push_back(s); }
        // DUPLICADO de HUESO: un 4to hueso homonimo de "suelto" (a proposito uno SIN vertex
        // group, para poder afirmar que el rig no se entera de la renumeracion)
        { W3dBone s2; s2.name = "suelto"; s2.parent = -1; s2.head = Vector3(-0.5f,0.25f,0); s2.tail = Vector3(-1,0.25f,0); a->bones.push_back(s2); }
        CreateAnimation(a); CreateAnimation(a);
        a->animations[1]->name = a->animations[0]->name;   // DUPLICADO de CLIP 3D
        PrepareAuthoredSkin(a);
        Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        m->SetNameObj("Cuerpo");
        m->GenerateRender();
        WeightPaintEnsureMap(m);
        VertexGroup* vgr = new VertexGroup("root");
        VertexGroup* vgc = new VertexGroup("child");
        { std::vector<char> done(m->vertexSize, 0);
          for (int i = 0; i < m->vertexSize; i++) {
              int cp = (i < (int)m->vertCtrlPoint.size()) ? m->vertCtrlPoint[i] : -1;
              if (cp < 0 || cp >= (int)done.size() || done[cp]) continue;
              done[cp] = 1;
              if (m->vertex[i*3+1] > 0.0f) { vgc->verts.push_back(cp); vgc->weights.push_back(1.0f); }
              else                          { vgr->verts.push_back(cp); vgr->weights.push_back(1.0f); }
          } }
        m->vertexGroups.push_back(vgr); m->vertexGroups.push_back(vgc);
        m->vertexGroups.push_back(new VertexGroup("child"));   // DUPLICADO de VERTEX GROUP (vacio)
        CreateUVGroup(m, "Mano"); CreateUVGroup(m, "Mano");
        m->uvGroups[1]->name = "Mano";                       // DUPLICADO de UV GROUP
        m->skinArmature = a;
        { Modifier* md = new Modifier(ModifierType::Armature, ModifierTypeName(ModifierType::Armature));
          md->target = (Object*)a; m->modifiers.push_back(md); }
        DeselectAll(); ActiveObj = NULL;
        const std::string path = W3dDebugFile("nombres_f5.w3d");
        extern bool SaveW3D(const std::string&);
        if (!SaveW3D(path)) { err = "namesspaces: no pude guardar"; return false; }
        extern void OpenProjectNow(const std::string&);
        OpenProjectNow(path);
        // --- verificar ---
        Armature* a2 = NULL; Mesh* m2 = NULL;
        { std::vector<Object*> st; if (SceneCollection) st.push_back(SceneCollection);
          while (!st.empty()) { Object* o = st.back(); st.pop_back();
              if (o->getType() == ObjectType::armature) a2 = (Armature*)o;
              if (o->getType() == ObjectType::mesh && o->name == "Cuerpo") m2 = (Mesh*)o;
              for (size_t i = 0; i < o->Childrens.size(); i++) st.push_back(o->Childrens[i]); } }
        if (!a2 || !m2) { err = "namesspaces: no se recargo la escena"; return false; }
        // 1) NINGUN espacio con repetidos (se prueba con la misma lista que usa la reparacion)
        std::vector<W3dNamespace> esp;
        W3dNamesCollectSpaces(esp);
        int reps = 0;
        for (size_t e = 0; e < esp.size(); e++)
            for (size_t i = 0; i < esp[e].names.size(); i++)
                for (size_t j = i + 1; j < esp[e].names.size(); j++)
                    if (*esp[e].names[i] == *esp[e].names[j]) {
                        printf("      [nombresespacios] REPETIDO en %s: '%s'\n", esp[e].label, esp[e].names[i]->c_str());
                        reps++;
                    }
        printf("      [nombresespacios] %d espacio(s) revisados, %d repetido(s) %s\n",
               (int)esp.size(), reps, reps == 0 ? "OK" : "MAL");
        if (reps) ok = false;
        // 2) el PRIMERO de cada espacio conservo el nombre pelado (por eso no se movio nada).
        //    (los UV GROUPS ya NO los mergea el loader: llegan separados y los renumera la
        //    reparacion como al resto. Ver el test 'namesuvdup'.)
        bool bBones = (a2->bones.size() == 4 && a2->bones[2].name == "suelto" && a2->bones[3].name != "suelto");
        bool bVG    = (m2->vertexGroups.size() == 3 && m2->vertexGroups[1]->name == "child" &&
                        m2->vertexGroups[2]->name != "child");
        bool bClips  = (a2->animations.size() == 2 && a2->animations[0]->name != a2->animations[1]->name);
        printf("      [nombresespacios] primero-gana: huesos '%s'/'%s' %s | vgroups '%s'/'%s' %s | clips '%s'/'%s' %s\n",
               a2->bones.size() > 3 ? a2->bones[2].name.c_str() : "?", a2->bones.size() > 3 ? a2->bones[3].name.c_str() : "?", bBones?"OK":"MAL",
               m2->vertexGroups.size() > 2 ? m2->vertexGroups[1]->name.c_str() : "?",
               m2->vertexGroups.size() > 2 ? m2->vertexGroups[2]->name.c_str() : "?", bVG?"OK":"MAL",
               a2->animations.size() > 1 ? a2->animations[0]->name.c_str() : "?",
               a2->animations.size() > 1 ? a2->animations[1]->name.c_str() : "?", bClips?"OK":"MAL");
        if (!bBones || !bVG || !bClips) ok = false;
        { bool two = ((int)m2->uvGroups.size() == 2);
          printf("      [nombresespacios] uv groups tras abrir: %d (esperado 2: el loader ya NO mergea los homonimos) %s\n",
                 (int)m2->uvGroups.size(), two ? "OK" : "MAL");
          if (!two) ok = false; }
        // 3) EL RIG SIGUE DEFORMANDO (el binding hueso<->vertex group es por nombre)
        CurrentFrame = 1; m2->lastSkinFrame = -999999; a2->lastPoseFrame = -999999;
        SkinMesh(m2);
        EvaluatePoseSkeleton(a2, CurrentFrame);
        int bChild = -1;
        for (size_t b = 0; b < a2->bones.size(); b++) if (a2->bones[b].name == "child") bChild = (int)b;
        if (bChild < 0) { err = "namesspaces: se perdio el hueso 'child'"; return false; }
        a2->bones[bChild].poseR = Vector3(0, 0, 90); a2->poseDirty = true; m2->lastSkinFrame = -999999;
        SkinMesh(m2);
        float maxDef = 0;
        if (m2->skinVertex) for (int i = 0; i < m2->vertexSize*3; i++) {
            float d = fabsf(m2->skinVertex[i] - m2->vertex[i]); if (d > maxDef) maxDef = d; }
        bool deforms = (maxDef > 0.5f);
        printf("      [nombresespacios] el rig deforma tras abrir: maxDelta=%.3f (esperado > 0.5) %s\n",
               maxDef, deforms ? "OK" : "MAL");
        if (!deforms) ok = false;

        // 4) LOS ESPACIOS QUE NO SOBREVIVEN AL ARCHIVO (o que el loader ya dedup-lica por su
        //    cuenta) se prueban EN MEMORIA: se fabrican duplicados y se llama a la reparacion
        //    tal cual la llama la carga. Cubre mesh parts, uv maps, color layers, modificadores,
        //    materiales, rig 2D (armatures/huesos/clips) y los globales de proyecto.
        if (!m2->materialsGroup.empty()) m2->materialsGroup.push_back(m2->materialsGroup[0]);
        m2->uvMaps.push_back(new UVMap("Tex"));      m2->uvMaps.push_back(new UVMap("Tex"));
        m2->colorLayers.push_back(new ColorLayer("Capa")); m2->colorLayers.push_back(new ColorLayer("Capa"));
        { Modifier* d1 = new Modifier(ModifierType::Mirror, "Espejo");
          Modifier* d2 = new Modifier(ModifierType::Mirror, "Espejo");
          d1->name = "Espejo"; d2->name = "Espejo";
          m2->modifiers.push_back(d1); m2->modifiers.push_back(d2); }
        { Material* x1 = new Material("Piel"); Material* x2 = new Material("Piel");
          x2->name = x1->name; }                     // DUPLICADO de MATERIAL (a la fuerza)
        { Armature2D* r1 = new Armature2D("Rig2D");  Armature2D* r2 = new Armature2D("Rig2D");
          { W3dBone2D b; b.name = "H2"; b.parent = -1; r1->bones.push_back(b); }
          { W3dBone2D b; b.name = "H2"; b.parent = -1; r2->bones.push_back(b); }  // huesos 2D: espacio = la MALLA
          r1->anims.push_back(new Armature2DAnimation()); r1->anims.push_back(new Armature2DAnimation());
          r1->anims[0]->name = "Clip2D"; r1->anims[1]->name = "Clip2D";
          m2->armatures2d.push_back(r1); m2->armatures2d.push_back(r2); }
        { InitSceneAnimations();
          if (!SceneAnimations.empty()) { NewScene(); SceneAnimations.back()->name = SceneAnimations[0]->name; } }
        { float white[4] = { 1,1,1,1 };
          W3dNewPalette("Tema", 0);
          std::vector<Palette>& ps = W3dPalettes();
          if (ps.size() > 1) ps[1].name = ps[0].name;                       // DUPLICADO de PALETA
          W3dPaletteAddColor("Tono", white); W3dPaletteAddColor("Tono", white);
          if (!ps.empty() && ps[0].colors.size() > 1)
              ps[0].colors.back().name = ps[0].colors[ps[0].colors.size()-2].name; } // DUPLICADO de COLOR
        // (auditoria ANTES: tiene que haber duplicados, si no el test no prueba nada)
        int prevDup = 0;
        { std::vector<W3dNamespace> e0; W3dNamesCollectSpaces(e0);
          for (size_t e = 0; e < e0.size(); e++)
              for (size_t i = 0; i < e0[e].names.size(); i++)
                  for (size_t j = i + 1; j < e0[e].names.size(); j++)
                      if (*e0[e].names[i] == *e0[e].names[j]) prevDup++; }
        const int repaired = W3dNamesRepairScene(false);
        int afterDup = 0;
        { std::vector<W3dNamespace> e1; W3dNamesCollectSpaces(e1);
          for (size_t e = 0; e < e1.size(); e++)
              for (size_t i = 0; i < e1[e].names.size(); i++)
                  for (size_t j = i + 1; j < e1[e].names.size(); j++)
                      if (*e1[e].names[i] == *e1[e].names[j]) {
                          printf("      [nombresespacios] QUEDO REPETIDO en %s: '%s'\n", e1[e].label, e1[e].names[i]->c_str());
                          afterDup++; } }
        bool memOk = (prevDup >= 8 && afterDup == 0 && repaired > 0);
        printf("      [nombresespacios] en memoria: %d duplicado(s) fabricados -> reparados %d -> quedan %d %s\n",
               prevDup, repaired, afterDup, memOk ? "OK" : "MAL");
        if (!memOk) ok = false;
        // el INVARIANTE de las paletas sigue en pie: el color 'i' se llama igual en todas
        bool inv = true;
        { std::vector<Palette>& ps = W3dPalettes();
          for (size_t i = 0; !ps.empty() && i < ps[0].colors.size(); i++)
              for (size_t j = 1; j < ps.size(); j++)
                  if (i < ps[j].colors.size() && ps[j].colors[i].name != ps[0].colors[i].name) inv = false; }
        printf("      [nombresespacios] invariante de paletas (mismo nombre por indice) %s\n", inv ? "OK" : "MAL");
        if (!inv) ok = false;
        if (!ok) { err = "namesspaces: la reparacion de carga no cubre todos los espacios"; return false; }
        return true;
    }

    // ---- namesuvdup (F5, PERDIDA DE DATOS) : el loader NO mergea uv groups homonimos ----
    //  El .w3d guarda un bloque "uvgroups" por grupo. El loader buscaba un uvGroup con el MISMO
    //  NOMBRE y, si lo encontraba, le cargaba los corners ENCIMA: un archivo con dos "Mano" abria
    //  con UNO SOLO, con los pesos de los dos mezclados, y ese espacio nunca llegaba a la
    //  reparacion de nombres. Ahora cada bloque es un grupo SEPARADO y la reparacion los renumera
    //  (primero-gana, igual que el resto de los espacios).
    //  El UNICO merge que era intencional -completar el UV group que fabrica la MIGRACION de los
    //  corners viejos de "vgroups"- se conserva y se prueba en la parte (B).
    if (cmd == "namesuvdup") {
        bool ok = true;
        extern void RestartScene();
        extern bool SaveW3D(const std::string&);
        extern void OpenProjectNow(const std::string&);
        // ---------- (A) DOS uv groups homonimos con pesos DISTINTOS ----------
        RestartScene();
        PlayAnimation = false;
        Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        m->SetNameObj("Cuerpo");
        m->GenerateRender();
        WeightPaintEnsureMap(m);
        m->uv2dRest.clear(); m->Armature2DRestCapture();
        // grupo 1 "Mano": los corners de ARRIBA con peso 1.0 | grupo 2 "Mano": los de ABAJO con 0.25
        CreateUVGroup(m, "Mano"); CreateUVGroup(m, "Mano");
        if (m->uvGroups.size() < 2) { err = "namesuvdup: no se crearon los dos uv groups"; return false; }
        m->uvGroups[1]->name = "Mano";   // a la fuerza: el editor no deja repetir
        int nUp = 0, nDown = 0;
        for (int i = 0; i < m->vertexSize; i++) {
            if (m->vertex[i*3+1] > 0.0f) { m->uvGroups[0]->verts.push_back(i); m->uvGroups[0]->weights.push_back(1.0f);  nUp++; }
            else                         { m->uvGroups[1]->verts.push_back(i); m->uvGroups[1]->weights.push_back(0.25f); nDown++; }
        }
        DeselectAll(); ActiveObj = NULL;
        const std::string pathA = W3dDebugFile("nombres_uvdup.w3d");
        if (!SaveW3D(pathA)) { err = "namesuvdup: no pude guardar (A)"; return false; }
        OpenProjectNow(pathA);
        Mesh* m2 = NULL;
        { std::vector<Object*> st; if (SceneCollection) st.push_back(SceneCollection);
          while (!st.empty()) { Object* o = st.back(); st.pop_back();
              if (o->getType() == ObjectType::mesh && o->name == "Cuerpo") m2 = (Mesh*)o;
              for (size_t i = 0; i < o->Childrens.size(); i++) st.push_back(o->Childrens[i]); } }
        if (!m2) { err = "namesuvdup: no se recargo la malla"; return false; }
        // 1) DOS grupos, renumerados por la reparacion (el primero conserva el nombre pelado)
        bool two = ((int)m2->uvGroups.size() == 2);
        bool names = two && m2->uvGroups[0]->name == "Mano" && m2->uvGroups[1]->name == "Mano.001";
        printf("      [nombresuvdup] uv groups tras abrir: %d (esperado 2) | nombres '%s','%s' (esperado Mano/Mano.001) %s\n",
               (int)m2->uvGroups.size(),
               m2->uvGroups.size() > 0 ? m2->uvGroups[0]->name.c_str() : "?",
               m2->uvGroups.size() > 1 ? m2->uvGroups[1]->name.c_str() : "?",
               (two && names) ? "OK" : "MAL");
        if (!two || !names) ok = false;
        // 2) los PESOS de cada uno intactos y SIN mezclar (grupo 0 = arriba a 1.0, grupo 1 = abajo a 0.25)
        if (two) {
            int badArr = 0, badBottom = 0, empty = 0;
            for (size_t g = 0; g < 2; g++) {
                UVGroup* ug = m2->uvGroups[g];
                if (ug->verts.empty()) empty++;
                const float wEsp = (g == 0) ? 1.0f : 0.25f;
                for (size_t k = 0; k < ug->verts.size() && k < ug->weights.size(); k++) {
                    int rv = ug->verts[k];
                    if (rv < 0 || rv >= m2->vertexSize) continue;
                    const bool up = (m2->vertex[rv*3+1] > 0.0f);
                    if (fabsf(ug->weights[k] - wEsp) > 1e-4f || up != (g == 0)) {
                        if (g == 0) badArr++; else badBottom++;
                    }
                }
            }
            bool weights = (badArr == 0 && badBottom == 0 && empty == 0);
            printf("      [nombresuvdup] pesos: grupo 'Mano' (%d corners, esp 1.00) mal=%d | 'Mano.001' (%d corners, esp 0.25) mal=%d | vacios=%d %s\n",
                   (int)m2->uvGroups[0]->verts.size(), badArr,
                   (int)m2->uvGroups[1]->verts.size(), badBottom, empty, weights ? "OK" : "MAL");
            if (!weights) ok = false;
        }
        printf("      [nombresuvdup] (origen: %d corners arriba a peso 1.00, %d abajo a peso 0.25)\n", nUp, nDown);

        // ---------- (B) EL .w3dm LE GANA AL BLOQUE VIEJO DEL JSON ----------
        //  Formato de UN DIA: los pesos por corner venian DENTRO del "vgroups" del JSON (y despues
        //  en un "uvgroups" propio), siempre por CLAVE GEOMETRICA, porque el GLB re-splitteaba los
        //  vertices. Hoy viven en el .w3dm por INDICE de esquina. Un archivo con LOS DOS no lo
        //  puede escribir el editor, pero si puede aparecer editado a mano: la regla es que gana
        //  la geometria (es la version nueva) y el bloque viejo se ignora CON AVISO, nunca se
        //  duplica el grupo. Se fabrica inyectando el "vgroups" viejo -con su "corners" adentro,
        //  con una clave que no matchea nada- en el JSON de un proyecto ya guardado.
        RestartScene();
        Mesh* mb = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        mb->SetNameObj("Cuerpo");
        mb->GenerateRender();
        WeightPaintEnsureMap(mb);
        mb->uv2dRest.clear(); mb->Armature2DRestCapture();
        CreateUVGroup(mb, "Mano");
        mb->vertexGroups.push_back(new VertexGroup("Mano"));   // el homonimo que dispara la migracion
        int nB = 0;
        for (int i = 0; i < mb->vertexSize; i++)
            if (mb->vertex[i*3+1] > 0.0f) { mb->uvGroups[0]->verts.push_back(i); mb->uvGroups[0]->weights.push_back(0.75f); nB++; }
        { std::vector<char> done((size_t)mb->vertexSize, 0);   // el vgroup necesita puntos para que se escriba
          for (int i = 0; i < mb->vertexSize && i < (int)mb->vertCtrlPoint.size(); i++) {
              int cp = mb->vertCtrlPoint[i];
              if (cp < 0 || cp >= (int)done.size() || done[cp]) continue;
              done[cp] = 1;
              mb->vertexGroups[0]->verts.push_back(cp); mb->vertexGroups[0]->weights.push_back(0.5f);
          } }
        DeselectAll(); ActiveObj = NULL;
        const std::string pathB = W3dDebugFile("nombres_uvmig.w3d");
        if (!SaveW3D(pathB)) { err = "namesuvdup: no pude guardar (B)"; return false; }
        bool patch = false;
        { std::string txt;
          // el .w3d es un CONTENEDOR: se edita SU project.json y se reescribe el zip
          // con el resto de las entradas intactas
          if (QsReadText(pathB, txt) && !txt.empty()) {
              const std::string mark = "\"geometry\": ";
              size_t p = txt.find(mark);
              if (p != std::string::npos) {
                  txt.insert(p, "\"vgroups\": [{ \"name\": \"Mano\", "
                                "\"corners\": [[999,999,999,0,0,0,0,1,0.9]], "
                                "\"points\": [[0,0,0,0.5]] }],\n        ");
                  patch = QsWriteText(pathB, txt);
              }
          } }
        if (!patch) { err = "namesuvdup: no pude inyectar el 'corners' viejo"; return false; }
        OpenProjectNow(pathB);
        Mesh* mb2 = NULL;
        { std::vector<Object*> st; if (SceneCollection) st.push_back(SceneCollection);
          while (!st.empty()) { Object* o = st.back(); st.pop_back();
              if (o->getType() == ObjectType::mesh && o->name == "Cuerpo") mb2 = (Mesh*)o;
              for (size_t i = 0; i < o->Childrens.size(); i++) st.push_back(o->Childrens[i]); } }
        if (!mb2) { err = "namesuvdup: no se recargo la malla (B)"; return false; }
        int badB = 0;
        if (mb2->uvGroups.size() == 1)
            for (size_t k = 0; k < mb2->uvGroups[0]->weights.size(); k++)
                if (fabsf(mb2->uvGroups[0]->weights[k] - 0.75f) > 1e-4f) badB++;
        bool migOk = (mb2->uvGroups.size() == 1 && !mb2->uvGroups[0]->verts.empty() && badB == 0 &&
                      mb2->uvGroups[0]->name == "Mano");
        printf("      [nombresuvdup] .w3dm vs bloque viejo del JSON: %d uv group(s) (esperado 1) '%s' con %d corners a 0.75 (mal=%d) %s\n",
               (int)mb2->uvGroups.size(),
               mb2->uvGroups.empty() ? "?" : mb2->uvGroups[0]->name.c_str(),
               mb2->uvGroups.empty() ? 0 : (int)mb2->uvGroups[0]->verts.size(), badB, migOk ? "OK" : "MAL");
        if (!migOk) ok = false;
        if (!ok) { err = "namesuvdup: el loader pierde uv groups homonimos"; return false; }
        return true;
    }

    // ---- namesmove : cancelar el modo MOVER del outliner deja el historial LIMPIO ----
    //  Cada paso que cruzaba de escena renumeraba el subarbol y empujaba un MultiRenameUndo;
    //  el cancel restauraba los nombres a mano pero esos pasos QUEDABAN en el stack como no-ops.
    //  Ahora el modal no renumera (ni captura undo) y todo se resuelve al CONFIRMAR, en 1 paso.
    if (cmd == "namesmove") {
        bool ok = true;
        extern void RestartScene();
        RestartScene();
        PlayAnimation = false;
        // SceneCollection: [ UI "Menu" (con un hijo "Ok"), Empty "Ok" ]
        UI* menu = new UI(NULL, Vector3(0,0,0)); menu->SetNameObj("Menu");
        Rect2D* inside = new Rect2D(menu); inside->SetNameObj("Ok");
        Empty* outside = new Empty(NULL, Vector3(0,0,0)); outside->SetNameObj("Ok"); // scope global: legal
        if (inside->name != "Ok" || outside->name != "Ok") {
            err = "namesmove: el escenario de partida ya salio renombrado"; return false;
        }
        Outliner ol; ol.x = 0; ol.y = 0; ol.Resize(320, 600);
        // --- CANCELAR: el objeto vuelve, el nombre vuelve y el historial queda vacio ---
        DeselectAll(); outside->Select(); ActiveObj = outside;
        UndoClear();
        ol.MoveStart();
        ol.MoveStep(3);              // ADENTRO: pasa a ser hijo del hermano anterior (la UI "Menu")
        ol.MoveCancel();
        bool returned = (outside->Parent == SceneCollection && outside->name == "Ok");
        bool clean    = !UndoHasSomething();
        printf("      [nombresmover] cancelar: padre=%s name='%s' (esperado raiz/'Ok') %s | pasos de undo en el historial: %s (esperado ninguno) %s\n",
               (outside->Parent == SceneCollection) ? "root" : "?", outside->name.c_str(), returned ? "OK" : "MAL",
               clean ? "none" : "remained", clean ? "OK" : "MAL");
        if (!returned || !clean) ok = false;
        // --- CONFIRMAR: SI renumera, y en UN SOLO paso de undo ---
        DeselectAll(); outside->Select(); ActiveObj = outside;
        UndoClear();
        ol.MoveStart();
        ol.MoveStep(3);
        ol.MoveConfirm();
        bool rename = (outside->Parent == menu && outside->name == "Ok.001");
        // EXACTAMENTE un paso: hay algo, y con UN Ctrl+Z el stack queda vacio. (El nombre NO
        // vuelve a "Ok": el reparent no es undoable, asi que el objeto sigue DENTRO de "Menu",
        // donde "Ok" esta tomado de verdad, y el undo re-chequea eso al restaurar -ver el fallo
        // F2 y W3dFreeNameFor-. Lo que se prueba aca es el CONTEO de pasos.)
        bool had = UndoHasSomething();
        UndoUndo();
        bool step = (had && !UndoHasSomething());
        printf("      [nombresmover] confirmar: padre=%s name='%s' (esperado Menu/'Ok.001') %s | el historial tiene EXACTAMENTE 1 paso %s\n",
               (outside->Parent == menu) ? "Menu" : "?", outside->name.c_str(), rename ? "OK" : "MAL",
               step ? "OK" : "MAL");
        if (!rename || !step) ok = false;
        if (!ok) { err = "namesmove: el modo mover ensucia el historial"; return false; }
        return true;
    }

    // ---- namesscope : Object::FreeName reparte con LA MISMA particion que la reparacion ----
    //  FreeName indexaba el SUBARBOL ENTERO desde la raiz del scope, incluidos los widgets de
    //  las UIs ANIDADAS, mientras que la reparacion reparte por W3dScopeNameOf. No fabricaba
    //  duplicados, pero renombraba DE MAS al mudar un objeto al scope global.
    if (cmd == "namesscope") {
        bool ok = true;
        extern void RestartScene();
        RestartScene();
        PlayAnimation = false;
        // SceneCollection > UI "Menu" > [ Rect "Widget", UI "Sub" > Rect "Anidado" ]
        //                 > UI "Otra" > Empty "Widget"
        UI* menu = new UI(NULL, Vector3(0,0,0)); menu->SetNameObj("Menu");
        Rect2D* wMenu = new Rect2D(menu); wMenu->SetNameObj("Widget");
        UI* sub = new UI(menu, Vector3(0,0,0)); sub->SetNameObj("Sub");
        Rect2D* wSub = new Rect2D(sub); wSub->SetNameObj("Anidado");
        UI* other = new UI(NULL, Vector3(0,0,0)); other->SetNameObj("Otra");
        Empty* mute = new Empty(other, Vector3(0,0,0)); mute->SetNameObj("Widget");
        if (wMenu->name != "Widget" || mute->name != "Widget" || wSub->name != "Anidado") {
            err = "namesscope: el escenario de partida ya salio renombrado"; return false;
        }
        // 1) un objeto del scope GLOBAL no ve los widgets de adentro de una UI
        Empty* free = new Empty(NULL, Vector3(0,0,0)); free->SetNameObj("Suelto");
        std::string nGlobal = free->FreeName("Widget");
        bool g1 = (nGlobal == "Widget");
        printf("      [nombresscope] scope global pide 'Widget' (solo existe dentro de UIs) -> '%s' (esperado 'Widget') %s\n",
               nGlobal.c_str(), g1 ? "OK" : "MAL");
        if (!g1) ok = false;
        // 2) un objeto del scope de "Menu" no ve los widgets de la UI ANIDADA "Sub"
        std::string nMenu = wMenu->FreeName("Anidado");
        bool g2 = (nMenu == "Anidado");
        printf("      [nombresscope] scope 'Menu' pide 'Anidado' (existe dentro de la UI anidada 'Sub') -> '%s' (esperado 'Anidado') %s\n",
               nMenu.c_str(), g2 ? "OK" : "MAL");
        if (!g2) ok = false;
        // 3) ...pero DENTRO del mismo scope sigue chocando (no se aflojo la regla)
        std::string nSame   = free->FreeName("Otra");         // "Otra" es una raiz UI: scope global
        Rect2D* otherInMenu = new Rect2D(menu); otherInMenu->SetNameObj("Widget");
        bool g3 = (nSame != "Otra" && otherInMenu->name == "Widget.001");
        printf("      [nombresscope] mismo scope: 'Otra' (raiz UI, global) -> '%s' | otro 'Widget' en Menu -> '%s' %s\n",
               nSame.c_str(), otherInMenu->name.c_str(), g3 ? "OK" : "MAL");
        if (!g3) ok = false;
        // 4) MUDAR de verdad al scope global no renombra de mas...
        ReparentKeepTransform(mute, SceneCollection);
        bool g4 = (mute->name == "Widget");
        printf("      [nombresscope] mudar 'Widget' de la UI 'Otra' al scope global -> '%s' (esperado 'Widget') %s\n",
               mute->name.c_str(), g4 ? "OK" : "MAL");
        if (!g4) ok = false;
        // 5) ...y NO fabrica duplicados: la reparacion (que reparte por W3dScopeNameOf) no toca nada
        const int rep = W3dNamesRepairScene(false);
        bool g5 = (rep == 0);
        printf("      [nombresscope] la reparacion no encuentra nada que arreglar: %d cambio(s) (esperado 0) %s\n",
               rep, g5 ? "OK" : "MAL");
        if (!g5) ok = false;
        if (!ok) { err = "namesscope: NombreLibre y la reparacion no reparten igual"; return false; }
        return true;
    }

    handled = false;
    return false;
}
