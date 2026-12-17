#include "Helpers.h"
#include <filesystem>
#include "w3dFilesystem.h"
#include <cmath>
#include "objects/Objects.h"
#include "objects/Mesh.h"
#include "render/RenderOptions.h"
#include "ViewPorts/LayoutInput.h"
#include "ViewPorts/Properties.h"
#include "ViewPorts/ViewPort3D.h"
#include "io/W3dZip.h"
#include "io/W3dMeshBin.h"
#include <set>
#include "objects/ObjectMode.h"
#include "objects/Armature.h"
#include "Undo.h"
#include "variables.h"
#include <cstdio>

// malla "activa" del script: la de edicion si estamos en Edit Mode, sino el
// objeto activo si es una malla.

Mesh* ScriptActiveMesh() {
    if (g_editMesh) return (Mesh*)g_editMesh;
    if (ActiveObj && ActiveObj->getType() == ObjectType::mesh) return (Mesh*)ActiveObj;
    return NULL;
}

// TODOS los objetos del subarbol (incluido el raiz). Los tests que miran "que aparecio"
// tienen que recorrer el ARBOL ENTERO y no el top level de Scene Collection: en la escena
// POR DEFECTO lo que se importa/crea cuelga de CollectionActive, que es la "Coleccion"
// hija de Scene Collection. Mirar solo el top level es la suposicion que hizo que un test
// pasara en verde sobre una estructura distinta de la escena predeterminada (ver w3dmf2).
void W3dAllObjects(Object* o, std::vector<Object*>& out) {
    if (!o) return;
    out.push_back(o);
    for (size_t i = 0; i < o->Childrens.size(); i++) W3dAllObjects(o->Childrens[i], out);
}

// el material ACTIVO: el que edita la tarjeta Material (la capa elegida de la parte elegida); sin panel, el de la
// primera parte de la malla activa
Material* ScriptActiveMaterial() {
    extern Material* PropsEditedMaterial();
    if (Material* e = PropsEditedMaterial()) return e;
    Mesh* m = ScriptActiveMesh();
    if (!m || m->materialsGroup.empty()) return NULL;
    return m->materialsGroup[0].material;
}

// ===== helpers de los comandos de NOMBRES/BINDING (ver el bloque vgnew/bonerename mas abajo) =====
// el armature ACTIVO, o el primero de la escena (los tests arman el rig y despues activan la malla)
Armature* ScriptArmature() {
    if (ActiveObj && ActiveObj->getType() == ObjectType::armature) return (Armature*)ActiveObj;
    std::vector<Object*> stack; if (SceneCollection) stack.push_back(SceneCollection);
    while (!stack.empty()) {
        Object* o = stack.back(); stack.pop_back();
        if (o->getType() == ObjectType::armature) return (Armature*)o;
        for (size_t i = 0; i < o->Childrens.size(); i++) stack.push_back(o->Childrens[i]);
    }
    return NULL;
}
// el RESTO de la linea como nombre (los nombres pueden tener espacios: "UV Group")
std::string ScriptArgName(std::istringstream& ss) {
    std::string n, t; ss >> n;
    while (ss >> t) { n += " "; n += t; }
    return n;
}

// ---------------------------------------------------------------------------------------------------------------
//  Los dumps de depuracion (skelexport/skinexport/matexport) escriben donde se los mande. Con un nombre PELADO
//  ("w_f13.txt") eso es el CWD = la raiz del repo, y la ensucia. Un nombre sin separador se redirige a la carpeta
//  debug FUERA del repo (workspace/Whisk3Decosystem/debug); una ruta explicita se respeta. Solo-PC.
//  La ruta redirigida sale ABSOLUTA: era "../debug/<name>" (RELATIVA), y 'ziphard' la usa de prefijo para el caso
//  "carpeta HERMANA que empieza igual -> la ruta guardada tiene que quedar ABSOLUTA". Con un prefijo relativo el
//  .w3dui guardaba un string relativo que PathOnLoad volvia a absorber, y el test fallaba (rc=1) si no le pasabas
//  un prefijo a mano: papercut del harness, no del producto.
// ---------------------------------------------------------------------------------------------------------------
std::string W3dDebugFile(const std::string& name){
    if (name.find('/') != std::string::npos || name.find('\\') != std::string::npos) return name;
    try {
        std::filesystem::path dir = std::filesystem::path("..") / "debug";
        std::filesystem::create_directories(dir);
        return std::filesystem::weakly_canonical(std::filesystem::absolute(dir / name)).string();
    } catch (...) { return name; }
}

// (harness) 'simulatenocorpus 1': el corpus "no esta" aunque la carpeta exista, como en un clon
// limpio. Asi el camino de "salteo con aviso" se prueba tambien en la maquina que SI lo tiene.

bool g_simulateNoCorpus = false;
int  g_corpusSkips = 0;      // partes salteadas desde el ultimo 'simulatenocorpus 1'

// EL CORPUS DE ORO (Whisk3D/formato/corpus): archivos de VERSIONES HISTORICAS que ya no se
// pueden fabricar guardando con el editor de hoy (un .w3d con la geometria en GLB, por ejemplo).
// Sin corpus la retrocompatibilidad es una intencion; con corpus es un test que se pone rojo.
// La ruta se prueba desde varios lugares porque el binario se corre tanto desde Whisk3D/ como
// desde platform/linux/build/. "" = no esta (el test que lo pide falla y lo dice).
std::string W3dCorpusFile(const std::string& name) {
    if (g_simulateNoCorpus) return std::string();
    const char* bases[] = { "formato/corpus/", "../formato/corpus/", "../../formato/corpus/",
                            "../../../formato/corpus/", "../../../../formato/corpus/" };
    for (int i = 0; i < 5; i++) {
        std::string r = std::string(bases[i]) + name;
        if (w3dFileSystem::FileExists(r)) return r;
    }
    return std::string();
}

// El corpus esta GITIGNOREADO (/formato/ no va al repo): un clon limpio, o la otra PC sin la
// carpeta copiada, no lo tiene. Ahi la parte que lo usa se SALTEA con un aviso "SIN CORPUS:"
// (correr_todas.sh los cuenta y lo dice al final) en vez de dejar la suite en rojo y, de paso,
// cortar el resto del .w3s. Si la CARPETA esta pero falta un archivo, eso SI es una falla (el
// corpus esta roto). W3D_CORPUS_OBLIGATORIO=1 convierte la ausencia en falla (la maquina que SI
// tiene que tener el corpus no puede pasar en verde sin probarlo).
static bool W3dCorpusPresent() {
    if (g_simulateNoCorpus) return false;
    const char* bases[] = { "formato/corpus", "../formato/corpus", "../../formato/corpus",
                            "../../../formato/corpus", "../../../../formato/corpus" };
    for (int i = 0; i < 5; i++) {
        try { if (std::filesystem::is_directory(bases[i])) return true; } catch (...) {}
    }
    return false;
}
// true = SALTEAR la parte 'que' del test 'tag' (no hay corpus y no es obligatorio; ya avisa).
// false = correrla: con corpus, o sin corpus pero exigido (y ahi falla diciendo que archivo falta).
bool W3dSkipNoCorpus(const char* tag, const char* that) {
    if (W3dCorpusPresent()) return false;
    // exigido por el entorno -> no se saltea (y la parte falla diciendo que falta). El simulado
    // no: simular es pedir EXPLICITAMENTE el comportamiento del clon limpio.
    const char* obl = getenv("W3D_CORPUS_OBLIGATORIO");
    if (!g_simulateNoCorpus && obl && *obl && strcmp(obl, "0") != 0) return false;
    // el simulado se marca distinto: correr_todas.sh cuenta solo los "SIN CORPUS:" de verdad
    printf("      [%s] SIN CORPUS%s: salteo %s (formato/corpus no esta: es gitignoreado; "
           "W3D_CORPUS_OBLIGATORIO=1 lo exige)\n", tag, g_simulateNoCorpus ? " (simulado)" : "", that);
    g_corpusSkips++;
    return true;
}

// ---------------------------------------------------------------------------
//  helpers de 'deltarget' / 'deltargetuaf' (refs por puntero a objetos borrados)
//  El .w3d de hoy es JSON plano; las versiones viejas lo empaquetaban en un ZIP
//  con la escena en "scene.json". Se aguantan las dos (el test mira el CONTENIDO,
//  no el envase).
// ---------------------------------------------------------------------------
bool DtSceneJson(const std::string& path, std::string& out) {
    std::vector<unsigned char> b;
    if (!w3dFileSystem::ReadFileBytes(path, b) || b.empty()) return false;
    if (b.size() > 2 && b[0] == 'P' && b[1] == 'K') {          // envase zip
        // "project.json" = CONTENEDOR v4 (lo que escribe el editor hoy);
        // "scene.json" = el zip v2 viejo, que se sigue leyendo
        std::vector<W3dZipEntry> ents;
        if (!W3dZipRead(path, &ents)) return false;
        for (int pass = 0; pass < 2; pass++) {
            const char* want = pass ? "scene.json" : "project.json";
            for (size_t i = 0; i < ents.size(); i++)
                if (ents[i].name == want) {
                    out.assign(ents[i].data.empty() ? "" : (const char*)&ents[i].data[0], ents[i].data.size());
                    return true;
                }
        }
        return false;
    }
    out.assign((const char*)&b[0], b.size());
    return true;
}
// SOLO el bloque "escena" del project.json. Los que llaman buscan NOMBRES DE OBJETO con un
// escaneo de strings, y desde que los materiales viajan en el JSON (bloque raiz "materiales",
// hermano de "escena") esos nombres tambien matcheaban: un material contaba como un objeto mas.
// Se recorta por llaves balanceadas, que es lo unico que no depende del formateo.
void DtOnlyScene(std::string& js) {
    size_t p = js.find("\"scene\":");
    if (p == std::string::npos) return;
    size_t ab = js.find('{', p);
    if (ab == std::string::npos) return;
    int prof = 0; size_t q = ab;
    for (; q < js.size(); q++) { if (js[q] == '{') prof++; else if (js[q] == '}') { prof--; if (!prof) break; } }
    if (q >= js.size()) return;
    js = js.substr(ab, q + 1 - ab);
}
// junta los valores de todas las apariciones de "<clave>": "<valor>"
void DtValues(const std::string& js, const char* key, std::vector<std::string>& out) {
    const std::string pat = std::string("\"") + key + "\": \"";
    size_t p = 0;
    while ((p = js.find(pat, p)) != std::string::npos) {
        const size_t a = p + pat.size();
        const size_t b = js.find('"', a);
        if (b == std::string::npos) break;
        out.push_back(js.substr(a, b - a));
        p = b;
    }
}
// TODO vinculo por nombre del .w3d ("target" / "riel") tiene que apuntar a un objeto que
// ESTE en el archivo. Si no, el guardado quedo con un fantasma: al reabrir el vinculo se
// pierde mudo. Devuelve false y deja en 'malo' el primer nombre huerfano.
bool DtRefsSane(const std::string& js, std::string& bad) {
    std::vector<std::string> names, refs;
    DtValues(js, "name", names);
    DtValues(js, "target", refs);
    DtValues(js, "rail", refs);
    for (size_t i = 0; i < refs.size(); i++) {
        bool has = false;
        for (size_t k = 0; k < names.size() && !has; k++) if (names[k] == refs[i]) has = true;
        if (!has) { bad = refs[i]; return false; }
    }
    return true;
}
// borra el objeto 'o' por el camino REAL del editor (seleccion + Eliminar -> DeleteUndo)
void DtDelete(Object* o) {
    DeselectAll(); ObjSelects.clear(); ActiveObj = NULL;
    if (!o) return;
    o->Select(); ActiveObj = o;
    Remove(false);
}

// cuantos objetos del arbol VIVO se llaman asi (la regla de nombres unicos dice: 1)
int DlCountName(const std::string& name) {
    int n = 0;
    std::vector<Object*> stack; if (SceneCollection) stack.push_back(SceneCollection);
    while (!stack.empty()) { Object* o = stack.back(); stack.pop_back();
        if (o != SceneCollection && o->name == name) n++;
        for (size_t i = 0; i < o->Childrens.size(); i++) stack.push_back(o->Childrens[i]); }
    return n;
}

// ---------------------------------------------------------------------------
//  helpers de 'quadsave' (QUADS/NGONS en el .w3d)
// ---------------------------------------------------------------------------

// ---------------------------------------------------------------------------
//  LA MALLA CON TODO ADENTRO (la usan 'w3dm' y 'quadsave').
//
//  Un cubo que el usuario ya trabajo: quads + un triangulo + un ngon, DOS capas UV, DOS capas
//  de color, normales por corner propias, una costura, un borde marcado, geometria SUELTA (una
//  arista y un vertice flotando), dos mesh parts, un vertex group y un UV group, mas el
//  uv2dRest del skinning 2D. O sea: TODO lo que el guardado por GLB perdia.
//
//  Vive en una funcion sola a proposito: 'w3dm' la usa para el round-trip del FORMATO (sin
//  pasar por el editor) y 'quadsave' para el round-trip del FLUJO REAL (guardar el .w3d y
//  reabrirlo). Si algun dia se le agrega una capa mas, los dos tests la cubren de una.
// ---------------------------------------------------------------------------
Mesh* W3dmMeshWithAll() {
        extern void RestartScene();
        RestartScene();
        PlayAnimation = false;
        Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        m->name = "W3dmCubo";
        m->GenerateRender();
        DeselectAll(); ActiveObj = NULL;

        // --- quads + smooth GLOBAL + smooth POR CARA (override)
        m->meshSmooth = true;
        if (m->faces3d.size() >= 4) { m->faces3d[2].smooth = 1; m->faces3d[3].smooth = 0; }
        // --- mesh part extra (el nombre del part hoy viaja de prestado en un extras del GLB)
        { MaterialGroup mg; mg.name = "Tapa"; m->materialsGroup.push_back(mg); }
        if (m->faces3d.size() >= 2) m->faces3d[1].mat = 1;
        // --- NGON: fusiono dos quads en una cara de 6 lados no se puede sin re-topo,
        //     asi que agrego un TRIANGULO y un NGON de 5 usando puntos que ya existen.
        //     Lo importante es que el bloque F guarde caras de N lados NATIVAS.
        {
            MeshFace tri;  tri.idx.push_back(0); tri.idx.push_back(1); tri.idx.push_back(2); tri.mat = 0;
            MeshFace ngon; for (int i = 0; i < 5; i++) ngon.idx.push_back(i); ngon.mat = 1; ngon.smooth = 1;
            m->faces3d.push_back(tri);
            m->faces3d.push_back(ngon);
        }
        // --- capa UV EXTRA (hoy solo viaja la ACTIVA, dentro del GLB) con valores
        //     que obligan al escritor de floats a usar 7 y 8 cifras
        {
            int nC = 0; for (size_t f = 0; f < m->faces3d.size(); f++) nC += (int)m->faces3d[f].idx.size();
            if (m->uvMaps.empty()) m->PopulateLayers();
            UVMap* lm = new UVMap("Lightmap");
            lm->uv.resize((size_t)nC * 2);
            for (int i = 0; i < nC; i++) {
                lm->uv[(size_t)i*2]     = (i % 3 == 0) ? (1.0f/3.0f) : ((i % 3 == 1) ? (2.0f/3.0f) : 0.5f);
                lm->uv[(size_t)i*2 + 1] = (float)i * 0.01f;
            }
            m->uvMaps.push_back(lm);
            m->uvActiveMap = 0;
            // la capa ACTIVA tambien con valores "dificiles"
            if ((int)m->uvMaps[0]->uv.size() != nC*2) m->uvMaps[0]->uv.resize((size_t)nC*2, 0.0f);
            for (int i = 0; i < nC; i++) m->uvMaps[0]->uv[(size_t)i*2] = (i % 2) ? (1.0f/3.0f) : 0.25f;
            // --- COLORES POR VERTICE + una capa de color EXTRA (hoy se pierde TODO:
            //     el exportador GLB nunca emitio COLOR_0)
            if (m->colorLayers.empty()) { ColorLayer* c0 = new ColorLayer("Col"); c0->color.assign((size_t)nC*4, 255); m->colorLayers.push_back(c0); }
            if ((int)m->colorLayers[0]->color.size() != nC*4) m->colorLayers[0]->color.assign((size_t)nC*4, 255);
            for (int i = 0; i < nC; i++) {
                m->colorLayers[0]->color[(size_t)i*4]     = (unsigned char)((i * 7) & 255);
                m->colorLayers[0]->color[(size_t)i*4 + 1] = 40;
                m->colorLayers[0]->color[(size_t)i*4 + 2] = (unsigned char)((i * 3) & 255);
                m->colorLayers[0]->color[(size_t)i*4 + 3] = 255;
            }
            ColorLayer* c1 = new ColorLayer("Mascara");
            c1->perVertex  = true;   // el flag es una CLAVE del bloque, no un cambio de layout
            c1->color.assign((size_t)nC*4, 128);
            m->colorLayers.push_back(c1);
            m->activeColor = 0;
            // --- NORMALES POR CORNER del usuario (hoy se recalculan al reabrir)
            m->cornerNormal.resize((size_t)nC * 3);
            for (int i = 0; i < nC; i++) {
                m->cornerNormal[(size_t)i*3]     = (GLbyte)(((i * 11) % 255) - 127);
                m->cornerNormal[(size_t)i*3 + 1] = (GLbyte)127;
                m->cornerNormal[(size_t)i*3 + 2] = (GLbyte)(-((i * 5) % 128));
            }
        }
        // consolidar el render con las capas de arriba (re-split por la clave real)
        m->GenerateRender(false);

        // --- GEOMETRIA SUELTA (hoy se pierde entera): 2 verts de una arista + 1 vert solo.
        //     Van al FINAL del array de render con los MISMOS defaults que les da el
        //     lector (normal +Y, uv 0, color blanco), que es como los deja GenerateRender.
        {
            const int old      = m->vertexSize;
            const int newValue = old + 3;
            GLfloat* vp = new GLfloat[(size_t)newValue*3]; GLbyte*  vn = new GLbyte[(size_t)newValue*3];
            GLfloat* vu = new GLfloat[(size_t)newValue*2]; GLubyte* vc = new GLubyte[(size_t)newValue*4];
            for (int i = 0; i < old*3; i++) { vp[i] = m->vertex[i]; vn[i] = m->normals[i]; }
            for (int i = 0; i < old*2; i++) vu[i] = m->uv[i];
            for (int i = 0; i < old*4; i++) vc[i] = m->vertexColor[i];
            const float loose[9] = { -1.6f, 1.4f, -1.6f,  1.6f, 1.4f, -1.6f,  0.0f, 2.2f, 0.0f };
            for (int k = 0; k < 3; k++) {
                vp[(old+k)*3] = loose[k*3]; vp[(old+k)*3+1] = loose[k*3+1]; vp[(old+k)*3+2] = loose[k*3+2];
                vn[(old+k)*3] = 0; vn[(old+k)*3+1] = 127; vn[(old+k)*3+2] = 0;
                vu[(old+k)*2] = 0.0f; vu[(old+k)*2+1] = 0.0f;
                for (int c = 0; c < 4; c++) vc[(old+k)*4+c] = 255;
            }
            delete[] m->vertex; delete[] m->normals; delete[] m->uv; delete[] m->vertexColor;
            m->vertex = vp; m->normals = vn; m->uv = vu; m->vertexColor = vc; m->vertexSize = newValue;
            m->looseEdges.clear(); m->looseEdges.push_back(old); m->looseEdges.push_back(old+1);
            m->looseVerts.clear(); m->looseVerts.push_back(old+2);
        }

        // --- COSTURAS (seam) y BORDES MARCADOS (sharp): hoy NO se guardan
        m->sharpEdges.clear(); m->seamEdges.clear();
        if (m->faces3d.size() > 0 && m->faces3d[0].idx.size() >= 4) {
            int a = m->faces3d[0].idx[0], b = m->faces3d[0].idx[1], c = m->faces3d[0].idx[2];
            m->sharpEdges.insert(Mesh::SharpEdgeKey(&m->vertex[a*3], &m->vertex[b*3]));
            m->seamEdges.insert(Mesh::SharpEdgeKey(&m->vertex[b*3], &m->vertex[c*3]));
            m->seamEdges.insert(Mesh::SharpEdgeKey(&m->vertex[a*3], &m->vertex[c*3]));
        }

        // --- VERTEX GROUPS (3D, por punto) y UV GROUPS (2D, por render-vert)
        //     Los vertex groups van por CONTROL-POINT: en el archivo se guardan por PUNTO,
        //     asi que en memoria tienen que apuntar al REPRESENTANTE de cada posicion (el
        //     primer render-vert que la usa), que es exactamente lo que vale como
        //     control-point en una malla del editor (vertCtrlPoint = posRep).
        m->vertCtrlPoint.clear();
        {
            std::vector<int> rep((size_t)m->vertexSize, -1);
            for (int i = 0; i < m->vertexSize; i++) {
                for (int j = 0; j <= i; j++)
                    if (m->vertex[j*3] == m->vertex[i*3] && m->vertex[j*3+1] == m->vertex[i*3+1] &&
                        m->vertex[j*3+2] == m->vertex[i*3+2]) { rep[(size_t)i] = j; break; }
            }
            VertexGroup* vg = new VertexGroup("Costado");
            std::set<int> placed;
            for (int i = 0; i < m->vertexSize && (int)vg->verts.size() < 5; i += 3)
                if (placed.insert(rep[(size_t)i]).second) { vg->verts.push_back(rep[(size_t)i]); vg->weights.push_back(0.5f + 0.1f * (float)vg->verts.size()); }
            m->vertexGroups.push_back(vg);
            m->activeGroup = 0;

            UVGroup* ug = new UVGroup("Hueso2D");
            for (int i = 0; i < m->vertexSize && (int)ug->verts.size() < 6; i += 2) { ug->verts.push_back(i); ug->weights.push_back(1.0f/3.0f); }
            m->uvGroups.push_back(ug);
            m->uvActiveGroup = 0;
        }
        // --- uv2dRest (base del skinning 2D): hoy se salva con un swap manual de arrays
        m->uv2dRest.assign((size_t)m->vertexSize * 2, 0.0f);
        for (int i = 0; i < m->vertexSize - 3; i++) { m->uv2dRest[(size_t)i*2] = 2.0f/3.0f; m->uv2dRest[(size_t)i*2+1] = (float)i * 0.03125f; }
        // LIMITE CONOCIDO Y DOCUMENTADO: el UVREST viaja POR ESQUINA (es la unica
        // forma de que sobreviva al re-split del render), asi que un render-vert
        // SUELTO -que por definicion no tiene esquina- vuelve en (0,0). Es lo que
        // ya pasa en la practica: Armature2DRestCapture copia uv[], y el uv de un
        // vert suelto ES (0,0). Los 3 ultimos verts de esta malla son los sueltos.
    return m;
}

Mesh* QsFindMesh(const std::string& name) {
    std::vector<Object*> st; if (SceneCollection) st.push_back(SceneCollection);
    while (!st.empty()) { Object* o = st.back(); st.pop_back();
        if (o->getType() == ObjectType::mesh && o->name == name) {
            // la malla de un RECURSO (objects/MeshResource.h) abre con la edicion (caras, capas,
            // marcas, aristas) PENDIENTE, en binario Y en texto: los tests miran la malla editable,
            // asi que se pide como la pediria el editor al tocarla
            Mesh* m = (Mesh*)o;
            if (m->mesh && !m->pendingEdit.empty()) W3dMeshBinMaterializeEdit(m);
            return m;
        }
        for (size_t i = 0; i < o->Childrens.size(); i++) st.push_back(o->Childrens[i]); }
    return NULL;
}
// El .w3d es un CONTENEDOR (zip): el "texto" del proyecto es su project.json.
// Estos dos helpers lo leen y lo REESCRIBEN dejando el resto de las entradas
// (scenes/, meshes/, textures/...) intactas, asi que todos los tests que editan
// el JSON A MANO y reabren (quadsave, w3dcotas, nombresuvdup, arm2dsave, ...)
// siguen probando exactamente lo mismo que probaban con el JSON plano.
// 'gQsOriginZip' recuerda de que .w3d salio el ultimo QsReadText: el patron de
// todos los call sites es "leer src -> editar -> escribir dst", y dst tiene que
// heredar las entradas de src.
static std::string gQsOriginZip;
bool QsReadText(const std::string& path, std::string& out) {
    gQsOriginZip.clear();
    std::vector<unsigned char> b;
    if (!w3dFileSystem::ReadFileBytes(path, b) || b.empty()) return false;
    if (b.size() > 2 && b[0] == 'P' && b[1] == 'K') {
        std::vector<W3dZipEntry> ents;
        if (!W3dZipRead(path, &ents)) return false;
        for (size_t i = 0; i < ents.size(); i++)
            if (ents[i].name == "project.json") {
                out.assign(ents[i].data.empty() ? "" : (const char*)&ents[i].data[0], ents[i].data.size());
                gQsOriginZip = path;
                return true;
            }
        return false;
    }
    out.assign((const char*)&b[0], b.size());
    return true;
}
bool QsWriteText(const std::string& path, const std::string& s) {
    if (!gQsOriginZip.empty()) {
        std::vector<W3dZipEntry> ents;
        if (!W3dZipRead(gQsOriginZip, &ents)) return false;
        W3dZipWriter w;
        // el mimetype va PRIMERO tambien en el zip re-armado a mano (si no, el
        // archivo que fabrica el test dejaria de ser un contenedor estilo ODF)
        for (size_t i = 0; i < ents.size(); i++)
            if (ents[i].name == "mimetype") w.Add(ents[i].name, ents[i].data);
        w.AddText("project.json", s);
        for (size_t i = 0; i < ents.size(); i++)
            if (ents[i].name != "project.json" && ents[i].name != "mimetype")
                w.Add(ents[i].name, ents[i].data);
        return w.Save(path);
    }
    FILE* f = fopen(path.c_str(), "wb"); if (!f) return false;
    fwrite(s.data(), 1, s.size(), f); fclose(f); return true;
}

// ---------------------------------------------------------------------------
//  ROUND-TRIP byte a byte de la MISMA escena guardada con DOS NOMBRES distintos.
//
//  Los assets que GENERA el guardado (los .glb de las mallas modeladas y los
//  .bin de las vertex anims) cuelgan de una carpeta con el NOMBRE DEL PROYECTO
//  ([content/]<proyecto>/models/*.glb) para que dos proyectos guardados en la
//  MISMA carpeta no se pisen los archivos (antes guardar b.w3d le cambiaba la
//  geometria a a.w3d, ver SaveW3D.h). O sea que guardar la misma escena como
//  "x1.w3d" y como "x2.w3d" difiere A PROPOSITO en esa ruta: los tests que
//  comparan los bytes la normalizan primero y exigen que TODO LO DEMAS salga
//  identico.
// ---------------------------------------------------------------------------
static std::string W3dProjOf(const std::string& path) {
    size_t s = path.find_last_of("/\\");
    std::string b = (s == std::string::npos) ? path : path.substr(s + 1);
    size_t p = b.find_last_of('.');
    return (p == std::string::npos) ? b : b.substr(0, p);
}
static void W3dReplaceAll(std::string& s, const std::string& of, const std::string& a) {
    if (of.empty() || of == a) return;
    for (size_t p = s.find(of); p != std::string::npos; p = s.find(of, p + a.size()))
        s.replace(p, of.size(), a);
}
void W3dNormalizeProj(std::vector<unsigned char>& d2, const std::string& r1, const std::string& r2) {
    std::string p1 = W3dProjOf(r1), p2 = W3dProjOf(r2);
    if (p1 == p2 || d2.empty()) return;
    std::string t((const char*)&d2[0], d2.size());
    W3dReplaceAll(t, p2 + "/models/", p1 + "/models/");
    W3dReplaceAll(t, p2 + "/vtxanim/", p1 + "/vtxanim/");
    d2.assign(t.begin(), t.end());
}
// Saca el bloque "sesion" (frame actual, activo, seleccion) de los bytes de un .w3d.
// Lo usan los tests que comparan DOS guardados byte a byte para probar que el guardado no
// hornea la pose del playhead: ese bloque guarda A PROPOSITO donde estaba trabajando el
// usuario, asi que guardar en el frame 1 y en el 50 tiene que dar archivos distintos EN ESE
// CAMPO y iguales en todo lo demas. Se le aplica a los DOS lados de la comparacion.
void W3dRemoveSession(std::vector<unsigned char>& d);
// Firma de CONTENIDO de un .w3d: cada entrada del zip con su nombre y sus bytes, y al
// project.json se le saca el bloque "sesion". Sirve para comparar DOS guardados sin
// depender del envoltorio zip: cuando el JSON cambia de largo (porque la sesion guarda el
// frame en el que estabas) cambian tambien el CRC y los tamanos de las cabeceras del zip,
// asi que comparar el ARCHIVO entero da distinto aunque el proyecto sea identico.
bool W3dSignatureContent(const std::string& path, std::string& out) {
    std::vector<W3dZipEntry> ents;
    if (!W3dZipRead(path, &ents)) return false;
    out.clear();
    for (size_t i = 0; i < ents.size(); i++) {
        std::vector<unsigned char> d = ents[i].data;
        if (ents[i].name == "project.json") W3dRemoveSession(d);
        out += ents[i].name; out += "\n";
        if (!d.empty()) out.append((const char*)&d[0], d.size());
        out += "\n--\n";
    }
    return true;
}
void W3dRemoveSession(std::vector<unsigned char>& d) {
    if (d.empty()) return;
    std::string s((const char*)&d[0], d.size());
    size_t p = s.find("\"session\"");
    if (p == std::string::npos) return;
    size_t ab = s.find('{', p); if (ab == std::string::npos) return;
    int prof = 0; size_t q = ab;
    for (; q < s.size(); q++) { if (s[q] == '{') prof++; else if (s[q] == '}') { prof--; if (prof == 0) break; } }
    if (q >= s.size()) return;
    size_t start = p;
    while (start > 0 && s[start-1] != ',') start--;   // atras hasta la coma que lo separa del campo anterior
    if (start > 0) start--;                          // ... y comersela
    s.erase(start, q + 1 - start);
    d.assign(s.begin(), s.end());
}

// el panel de propiedades del layout (PropsActive se setea al INTERACTUAR; el harness lo busca en el arbol)
Properties* ScriptProps() {
    if (PropsActive) return PropsActive;
    struct VK { static ViewportBase* Find(ViewportBase* n, int k) { if (!n) return NULL; if (n->isLeaf()) return n->ViewportKind() == k ? n : NULL;
                    ViewportBase* a = Find(((ViewportColumn*)n)->childA, k); if (a) return a; return Find(((ViewportColumn*)n)->childB, k); } };
    ViewportBase* v = VK::Find(rootViewport, 3);
    if (v) PropsActive = (Properties*)v;
    return PropsActive;
}
