#include "test/W3dScript.h"
#include "test/W3dTestsResources.h"
#include "commands/Helpers.h"
#include <cstdio>
#include <filesystem>
#include <fstream>

bool gScriptFinishOk = false;

// Cada modulo lee argumentos solo si reconoce el comando. En ese caso su resultado
// es definitivo, incluso si el comando fallo. Los proyectos Lua usan Whisk3DCore.
using ScriptHandler = bool(const std::string&, std::istringstream&, std::string&, bool&);
ScriptHandler ScriptObjectsCmd;
ScriptHandler ScriptRiggingCmd;
ScriptHandler ScriptVertexAnimationCmd;
ScriptHandler ScriptCurvesCmd;
ScriptHandler ScriptUVCmd;
ScriptHandler ScriptMaterialsCmd;
ScriptHandler ScriptPaintingCmd;
ScriptHandler ScriptProjectsCmd;
ScriptHandler ScriptPerformanceCmd;
ScriptHandler ScriptViewportsCmd;
ScriptHandler ScriptMediaCmd;
ScriptHandler ScriptModelingCmd;
ScriptHandler ScriptGameplayCmd;
ScriptHandler ScriptPathsCmd;
ScriptHandler ScriptInterfaceCmd;
ScriptHandler ScriptSerializationCmd;
ScriptHandler ScriptAnimationCmd;
ScriptHandler ScriptTextEditorCmd;
ScriptHandler ScriptNamesCmd;
ScriptHandler ScriptHierarchyCmd;
ScriptHandler ScriptConstraintsCmd;
ScriptHandler ScriptConstraintToolsCmd;
ScriptHandler ScriptConstraintMigrationCmd;
ScriptHandler ScriptBoneConstraintsCmd;
ScriptHandler ScriptUndoCmd;
ScriptHandler ScriptTimelineCmd;
ScriptHandler ScriptRig2DCmd;
ScriptHandler ScriptTopologyCmd;
ScriptHandler ScriptInputCmd;
ScriptHandler ScriptCachesCmd;
ScriptHandler ScriptTexturesCmd;
ScriptHandler ScriptRenderCmd;
ScriptHandler ScriptContainerCmd;
ScriptHandler ScriptMeshFormatCmd;
ScriptHandler ScriptMeshChangesCmd;

bool W3dRunCommand(const std::string& line, std::string& err) {
    std::istringstream ss(line);
    std::string cmd; ss >> cmd;
    if (cmd.empty()) return true;

    static ScriptHandler* const handlers[] = {
        W3dTestsResourcesCmd, // incluye las comprobaciones que se hacen antes de cada comando
        ScriptObjectsCmd,
        ScriptRiggingCmd,
        ScriptVertexAnimationCmd,
        ScriptCurvesCmd,
        ScriptUVCmd,
        ScriptMaterialsCmd,
        ScriptPaintingCmd,
        ScriptProjectsCmd,
        ScriptPerformanceCmd,
        ScriptViewportsCmd,
        ScriptMediaCmd,
        ScriptModelingCmd,
        ScriptGameplayCmd,
        ScriptPathsCmd,
        ScriptInterfaceCmd,
        ScriptSerializationCmd,
        ScriptAnimationCmd,
        ScriptTextEditorCmd,
        ScriptNamesCmd,
        ScriptHierarchyCmd,
        ScriptConstraintsCmd,
        ScriptConstraintToolsCmd,
        ScriptConstraintMigrationCmd,
        ScriptBoneConstraintsCmd,
        ScriptUndoCmd,
        ScriptTimelineCmd,
        ScriptRig2DCmd,
        ScriptTopologyCmd,
        ScriptInputCmd,
        ScriptCachesCmd,
        ScriptTexturesCmd,
        ScriptRenderCmd,
        ScriptContainerCmd,
        ScriptMeshFormatCmd,
        ScriptMeshChangesCmd,
    };
    for (auto handler : handlers) {
        bool handled = false;
        const bool result = handler(cmd, ss, err, handled);
        if (handled) return result;
    }

    err = "comando desconocido: '" + cmd + "'";
    return false;
}

// ============================================================================
//  Runner: corre el archivo entero, corta al primer fallo
// ============================================================================
bool W3dRunScript(const std::string& path) {
    gScriptFinishOk = false;
    std::ifstream f(path.c_str());
    if (!f) { printf("FALLO: no se pudo abrir el script '%s'\n", path.c_str()); return false; }
    printf("=== W3dScript: %s ===\n", path.c_str()); fflush(stdout);
    // las PREFERENCIAS del usuario (config.start) no tienen que cambiar lo que mide una prueba: con el Auto Key prendido
    // un objmove ya keyeaba y el keychan siguiente BORRABA esa clave (las pruebas de movimiento fallaban en la PC del
    // que lo tenia prendido). Las que lo necesitan lo prenden ellas
    { extern bool AutoKeyOn; AutoKeyOn = false; }
    // EL SCRIPT CORRE PARADO EN SU CARPETA: sus entradas (geometria, texturas) viven al lado del .w3s y lo que fabrica
    // con un nombre pelado (los *_v4.w3d / *_rt*.w3d, ver tools/pruebas/.gitignore) queda ahi, ignorado. Corrido
    // desde otro lado (la raiz del repo) no encontraba sus entradas y dejaba las salidas tiradas en la raiz
    try {
        const std::filesystem::path dir = std::filesystem::path(path).parent_path();
        if (!dir.empty()) std::filesystem::current_path(dir);
    } catch (...) {}
    std::string line; int nLine = 0, nOk = 0;
    while (std::getline(f, line)) {
        nLine++;
        size_t a = line.find_first_not_of(" \t\r\n");
        if (a == std::string::npos) continue;          // linea vacia
        std::string t = line.substr(a);
        if (t[0] == '#') continue;                      // comentario
        size_t b = t.find_last_not_of(" \t\r\n");       // saca el CR de Windows
        t = t.substr(0, b + 1);
        std::string err;
        printf("...   [%2d] %s\n", nLine, t.c_str()); fflush(stdout); // ANTES (por si crashea)
        if (W3dRunCommand(t, err)) {
            printf("OK    [%2d] %s\n", nLine, t.c_str()); fflush(stdout);
            nOk++;
            if (gScriptFinishOk) break;
        } else {
            printf("FALLO [%2d] %s\n           -> %s\n", nLine, t.c_str(), err.c_str()); fflush(stdout);
            return false;                               // corta al primer fallo
        }
    }
    printf("=== TEST OK: %d comandos ===\n", nOk); fflush(stdout);
    return true;
}
