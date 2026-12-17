#pragma once

#include <sstream>
#include <string>
#include <vector>

class Armature;
class Material;
class Mesh;
class Object;
class Properties;

extern bool gScriptFinishOk;
void OpenProjectNow(const std::string&);

Mesh* ScriptActiveMesh();
void W3dAllObjects(Object* o, std::vector<Object*>& out);
Material* ScriptActiveMaterial();
Armature* ScriptArmature();
std::string ScriptArgName(std::istringstream& ss);
std::string W3dDebugFile(const std::string& name);
extern bool g_simulateNoCorpus;
extern int  g_corpusSkips;
std::string W3dCorpusFile(const std::string& name);
bool W3dSkipNoCorpus(const char* tag, const char* that);
bool DtSceneJson(const std::string& path, std::string& out);
void DtOnlyScene(std::string& js);
void DtValues(const std::string& js, const char* key, std::vector<std::string>& out);
bool DtRefsSane(const std::string& js, std::string& bad);
void DtDelete(Object* o);
int DlCountName(const std::string& name);
Mesh* W3dmMeshWithAll();
Mesh* QsFindMesh(const std::string& name);
bool QsReadText(const std::string& path, std::string& out);
bool QsWriteText(const std::string& path, const std::string& s);
void W3dNormalizeProj(std::vector<unsigned char>& d2, const std::string& r1, const std::string& r2);
void W3dRemoveSession(std::vector<unsigned char>& d);
bool W3dSignatureContent(const std::string& path, std::string& out);
Properties* ScriptProps();
