// ============================================================================
//  W3dMcp.cpp -- el MCP de Whisk3D: un servidor del Model Context Protocol por la entrada y la salida estandar.
//
//  "whisk3d --mcp" abre el editor como siempre, con su ventana, y ademas atiende pedidos JSON-RPC 2.0 (uno por linea)
//  por stdin; las respuestas salen por stdout. El cliente MCP lanza el proceso y usa
//  el mismo editor que se ve en la pantalla, y lo que hace queda en el Ctrl+Z como si lo hubiera hecho una persona.
//  Las herramientas son el editor mismo: las acciones de los menus (agregar, importar, abrir, guardar), unas propias
//  (ver la escena, sacar una captura, seleccionar, transformar) y, para todo lo demas, los comandos del harness de
//  pruebas (W3dRunCommand, en W3dScript.cpp).
//
//  Solo en las PC: W3D_MCP lo define el CMakeLists de escritorio. Symbian, Dreamcast, 3DS, Android y la web no
//  compilan nada de esto. En la PC, sin --mcp, cuesta una comparacion por cuadro.
//
//  Los pedidos los lee un hilo (stdin bloquea) y los ejecuta el hilo principal entre cuadros: el contexto de OpenGL y
//  el editor son suyos. Lo que los comandos imprimen con printf iria a stdout y romperia el protocolo: stdout se
//  redirige a un archivo temporal, de donde se lee lo que imprimio cada comando, y el protocolo sale por una copia del
//  stdout original.
// ============================================================================
#ifdef W3D_MCP

#include "test/W3dMcp.h"
#include "test/W3dScript.h"
#include "io/JsonW3d.h"            // JVal (el arbol del JSON)
#include "io/lectura-escritura.h"  // ImportModelByExtension
#include "objects/Armature.h"
#include "animation/Animation.h"
#include "animation/SkeletalAnimation.h"
#include "base/W3dHost.h"
#include "base/W3dInteractionState.h"
#include "io/ProjectChanges.h"
#include "ViewPorts/PopUp/PopUpBase.h"
#include <algorithm>
#include <cmath>
#include <sstream>
#include "ViewPorts/ViewPorts.h"
#include "ViewPorts/ViewPort3D.h"
#include "ViewPorts/LayoutInput.h"
#include "WhiskUI/widgets/PopupMenu.h"   // MenuScreenW
#include "undo/Undo.h"
#include "w3dGraphics.h"
#include "w3dVersion.h"
#include <SDL2/SDL.h>
#include <string>
#include <deque>
#include <vector>
#include <cstdio>
#include <cstring>
#ifdef _WIN32
    #include <io.h>
    #include <fcntl.h>
    #define W3D_DUP    _dup
    #define W3D_DUP2   _dup2
    #define W3D_FILENO _fileno
    #define W3D_FDOPEN _fdopen
    #define W3D_LSEEK  _lseek
    #define W3D_READ   _read
    #define W3D_TRUNC  _chsize
#else
    #include <unistd.h>
    #define W3D_DUP    dup
    #define W3D_DUP2   dup2
    #define W3D_FILENO fileno
    #define W3D_FDOPEN fdopen
    #define W3D_LSEEK  lseek
    #define W3D_READ   read
    #define W3D_TRUNC  ftruncate
#endif

extern bool g_redraw;
extern int W3dScreenHeight;
void AddCube(); void AddPlane(); void AddCircle(); void AddUVSphere(); void AddCone(); void AddCylinder();
void AddVertex(); void AddEmpty(); void AddCamera(); void AddLight();

// ============================================================================
//  La entrada y la salida
// ============================================================================
static bool  gActive = false;
static FILE* gProto = NULL;        // el stdout original: por aca sale el protocolo
static int   gFdCapture  = -1;     // lo que queda de stdout: un archivo temporal con lo que imprimen los comandos
static SDL_mutex* gQueue = NULL;
static std::deque<std::string> gRequests;
static SDL_atomic_t gClosed;     // stdin se cerro: el cliente se fue
static SDL_atomic_t gEventType;  // el evento que despierta al loop (que en reposo duerme esperando eventos)

static void Wake() {
    const int t = SDL_AtomicGet(&gEventType);
    if (t <= 0) return;
    SDL_Event e;
    SDL_zero(e);
    e.type = (Uint32)t;
    SDL_PushEvent(&e);
}
static void Enqueue(std::string& line) {
    while (!line.empty() && (line[line.size() - 1] == '\n' || line[line.size() - 1] == '\r')) line.erase(line.size() - 1);
    if (line.empty()) return;
    SDL_LockMutex(gQueue);
    gRequests.push_back(line);
    SDL_UnlockMutex(gQueue);
    line.clear();
    Wake();
}
// el hilo lector: una linea por pedido (una linea larga llega en partes)
static int ReadRequests(void*) {
    std::string line;
    char buf[4096];
    while (fgets(buf, sizeof(buf), stdin)) {
        line += buf;
        if (!line.empty() && line[line.size() - 1] == '\n') Enqueue(line);
    }
    Enqueue(line);
    SDL_AtomicSet(&gClosed, 1);
    Wake();
    return 0;
}

bool W3dMcpActive() { return gActive; }

bool W3dMcpStart() {
    fflush(stdout);
    const int fdOut = W3D_FILENO(stdout);
    const int fdProto = W3D_DUP(fdOut);
    if (fdProto < 0) return false;
#ifdef _WIN32
    _setmode(fdProto, _O_BINARY);   // (sin "\r\n": el protocolo es una linea por mensaje)
    _setmode(_fileno(stdin), _O_BINARY);
#endif
    gProto = W3D_FDOPEN(fdProto, "wb");
    FILE* capture = tmpfile();
    if (!gProto || !capture) return false;
    gFdCapture = W3D_FILENO(capture);
    W3D_DUP2(gFdCapture, fdOut);
    gQueue = SDL_CreateMutex();
    SDL_Thread* thread = SDL_CreateThread(ReadRequests, "w3d_mcp", NULL);
    if (!gQueue || !thread) return false;
    SDL_DetachThread(thread);
    gActive = true;
    return true;
}

// lo que imprimieron los comandos desde la ultima vez (y el archivo vuelve a cero)
static std::string ReadCapture(size_t limit = 4096, bool* truncated = NULL) {
    fflush(stdout);
    const auto end = W3D_LSEEK(gFdCapture, 0, SEEK_END);
    const size_t available = end > 0 ? (size_t)end : 0;
    std::string s;
    if (available && limit) {
        // Un byte extra distingue un corte en medio de un caracter UTF-8.
        const size_t count = limit < available ? limit + 1 : available;
        s.resize(count);
        W3D_LSEEK(gFdCapture, 0, SEEK_SET);
        size_t bytesRead = 0;
        while (bytesRead < count) {
            const unsigned chunk = (unsigned)std::min(count - bytesRead, (size_t)65536);
            const auto n = W3D_READ(gFdCapture, &s[bytesRead], chunk);
            if (n <= 0) break;
            bytesRead += (size_t)n;
        }
        if (bytesRead > limit) {
            bytesRead = limit;
            while (bytesRead && ((unsigned char)s[bytesRead] & 0xc0) == 0x80) --bytesRead;
        }
        s.resize(bytesRead);
    }
    if (truncated) *truncated = available > limit;
    else if (limit && available > limit) s += "\n[salida recortada]\n";
    if (W3D_TRUNC(gFdCapture, 0) == 0) W3D_LSEEK(gFdCapture, 0, SEEK_SET);
    return s;
}

// ============================================================================
//  JSON: el lector (completo: todos los escapes, \uXXXX a UTF-8) y lo poco que hace falta para escribir
// ============================================================================
struct ReaderJson {
    const char* p;
    const char* end;
    bool error;
    ReaderJson(const std::string& s) : p(s.data()), end(s.data() + s.size()), error(false) {}
    void Whitespace() { while (p < end && (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')) p++; }
    bool Eat(char c) { Whitespace(); if (p < end && *p == c) { p++; return true; } error = true; return false; }
    static void Utf8(std::string& s, unsigned c) {
        if (c < 0x80) s += (char)c;
        else if (c < 0x800) { s += (char)(0xC0 | (c >> 6)); s += (char)(0x80 | (c & 0x3F)); }
        else if (c < 0x10000) { s += (char)(0xE0 | (c >> 12)); s += (char)(0x80 | ((c >> 6) & 0x3F)); s += (char)(0x80 | (c & 0x3F)); }
        else { s += (char)(0xF0 | (c >> 18)); s += (char)(0x80 | ((c >> 12) & 0x3F)); s += (char)(0x80 | ((c >> 6) & 0x3F)); s += (char)(0x80 | (c & 0x3F)); }
    }
    unsigned Hex4() {
        unsigned v = 0;
        for (int i = 0; i < 4; i++) {
            if (p >= end) { error = true; return 0; }
            const char c = *p++;
            v <<= 4;
            if (c >= '0' && c <= '9') v |= (unsigned)(c - '0');
            else if (c >= 'a' && c <= 'f') v |= (unsigned)(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') v |= (unsigned)(c - 'A' + 10);
            else error = true;
        }
        return v;
    }
    std::string ReadString() {
        std::string s;
        if (!Eat('"')) return s;
        while (p < end && *p != '"') {
            if (*p != '\\') { s += *p++; continue; }
            if (++p >= end) break;
            const char c = *p++;
            switch (c) {
                case 'n': s += '\n'; break;
                case 't': s += '\t'; break;
                case 'r': s += '\r'; break;
                case 'b': s += '\b'; break;
                case 'f': s += '\f'; break;
                case 'u': {
                    unsigned u = Hex4();
                    if (u >= 0xD800 && u < 0xDC00 && end - p >= 6 && p[0] == '\\' && p[1] == 'u') {   // (par sustituto)
                        p += 2;
                        const unsigned lo = Hex4();
                        u = 0x10000 + ((u - 0xD800) << 10) + (lo - 0xDC00);
                    }
                    Utf8(s, u);
                    break;
                }
                default: s += c; break;   // \" \\ \/
            }
        }
        if (p < end) p++; else error = true;
        return s;
    }
    JVal* Value() {
        Whitespace();
        JVal* v = new JVal();
        if (p >= end) { error = true; return v; }
        if (*p == '{') {
            v->type = 4; p++;
            Whitespace();
            if (p < end && *p == '}') { p++; return v; }
            while (!error) {
                Whitespace();
                const std::string k = ReadString();
                if (!Eat(':')) break;
                JVal*& slot = v->obj[k];
                delete slot;
                slot = Value();
                Whitespace();
                if (p < end && *p == ',') { p++; continue; }
                Eat('}');
                break;
            }
        } else if (*p == '[') {
            v->type = 5; p++;
            Whitespace();
            if (p < end && *p == ']') { p++; return v; }
            while (!error) {
                v->list.push_back(Value());
                Whitespace();
                if (p < end && *p == ',') { p++; continue; }
                Eat(']');
                break;
            }
        } else if (*p == '"') {
            v->type = 2; v->str = ReadString();
        } else if (end - p >= 4 && !strncmp(p, "true", 4)) { v->type = 3; v->b = true; p += 4; }
        else if (end - p >= 5 && !strncmp(p, "false", 5)) { v->type = 3; v->b = false; p += 5; }
        else if (end - p >= 4 && !strncmp(p, "null", 4)) { p += 4; }
        else {
            char nbuf[64];
            size_t n = (size_t)(end - p); if (n > sizeof(nbuf) - 1) n = sizeof(nbuf) - 1;
            memcpy(nbuf, p, n); nbuf[n] = 0;
            char* after = NULL;
            v->num = strtod(nbuf, &after);
            if (after == nbuf) error = true;
            else { v->type = 1; p += after - nbuf; }
        }
        return v;
    }
};
static const JVal* Field(const JVal* o, const char* k) {
    if (!o || o->type != 4) return NULL;
    std::map<std::string, JVal*>::const_iterator it = o->obj.find(k);
    return it == o->obj.end() ? NULL : it->second;
}
static std::string Text(const JVal* v) { return (v && v->type == 2) ? v->str : std::string(); }
// Los primeros clientes usaron los nombres ingleses que aceptaba el servidor.
static const JVal* Argument(const JVal* args, const char* name, const char* legacy) {
    const JVal* value = Field(args, name);
    return value ? value : Field(args, legacy);
}
static bool Flag(const JVal* v) { return v && v->type == 3 && v->b; }
static int Integer(const JVal* v, int fallback, int low, int high) {
    if (!v || v->type != 1 || !std::isfinite(v->num)) return fallback;
    return (int)std::max((double)low, std::min((double)high, v->num));
}
static bool Three(const JVal* v, float out[3]) {
    if (!v || v->type != 5 || v->list.size() != 3) return false;
    for (int i = 0; i < 3; i++) { if (v->list[i]->type != 1) return false; out[i] = (float)v->list[i]->num; }
    return true;
}
static std::string Esc(const std::string& s) {
    std::string o = "\"";
    for (size_t i = 0; i < s.size(); i++) {
        const unsigned char c = (unsigned char)s[i];
        if (c == '"') o += "\\\""; else if (c == '\\') o += "\\\\";
        else if (c == '\n') o += "\\n"; else if (c == '\r') o += "\\r"; else if (c == '\t') o += "\\t";
        else if (c < 0x20) { char b[8]; snprintf(b, sizeof(b), "\\u%04x", c); o += b; }
        else o += (char)c;   // (UTF-8 tal cual: es JSON valido)
    }
    return o + "\"";
}
// el id del pedido, tal cual vino (numero o texto), para la respuesta
static std::string IdText(const JVal* id) {
    if (!id) return "null";
    if (id->type == 2) return Esc(id->str);
    if (id->type == 1) {
        char b[48];
        if (id->num == (double)(long long)id->num) snprintf(b, sizeof(b), "%lld", (long long)id->num);
        else snprintf(b, sizeof(b), "%.17g", id->num);
        return b;
    }
    return "null";
}
static std::string Base64(const std::string& d) {
    static const char* k = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string o;
    o.reserve((d.size() + 2) / 3 * 4);
    for (size_t i = 0; i < d.size(); i += 3) {
        const unsigned v = (unsigned)(unsigned char)d[i] << 16 | (i + 1 < d.size() ? (unsigned)(unsigned char)d[i + 1] << 8 : 0u) |
                           (i + 2 < d.size() ? (unsigned)(unsigned char)d[i + 2] : 0u);
        o += k[(v >> 18) & 63]; o += k[(v >> 12) & 63];
        o += i + 1 < d.size() ? k[(v >> 6) & 63] : '=';
        o += i + 2 < d.size() ? k[v & 63] : '=';
    }
    return o;
}
// ============================================================================
//  La captura en PNG COMPRIMIDO: el PNG del editor (EncodePNG) se guarda sin comprimir, y una captura de la ventana
//  pesaba 6 MB (mas un tercio en base64): demasiado para mandarle a una IA. Aca va achicada y comprimida con deflate
//  (los codigos fijos de Huffman, con busqueda de repeticiones): la interfaz tiene zonas lisas y queda en decenas de KB
// ============================================================================
struct Bits {
    std::string out;
    unsigned acc;
    int n;
    Bits() : acc(0), n(0) {}
    void Set(unsigned v, int count) {   // (el primer bit, el de abajo)
        acc |= v << n; n += count;
        while (n >= 8) { out += (char)(acc & 0xFF); acc >>= 8; n -= 8; }
    }
    void Huffman(unsigned code, int count) {   // (los codigos de Huffman van del bit de arriba)
        unsigned r = 0;
        for (int i = 0; i < count; i++) r |= ((code >> i) & 1u) << (count - 1 - i);
        Set(r, count);
    }
    void Close() { if (n > 0) { out += (char)(acc & 0xFF); acc = 0; n = 0; } }
};
static void Literal(Bits& b, unsigned v) {
    if (v < 144) b.Huffman(0x30 + v, 8);
    else if (v < 256) b.Huffman(0x190 + (v - 144), 9);
    else if (v < 280) b.Huffman(v - 256, 7);
    else b.Huffman(0xC0 + (v - 280), 8);
}
static void Repeat(Bits& b, int length, int dist) {
    static const int baseL[29] = { 3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258 };
    static const int extraL[29] = { 0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0 };
    static const int baseD[30] = { 1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577 };
    static const int extraD[30] = { 0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13 };
    int i = 28;
    while (baseL[i] > length) i--;
    Literal(b, (unsigned)(257 + i));
    if (extraL[i]) b.Set((unsigned)(length - baseL[i]), extraL[i]);
    int j = 29;
    while (baseD[j] > dist) j--;
    b.Huffman((unsigned)j, 5);
    if (extraD[j]) b.Set((unsigned)(dist - baseD[j]), extraD[j]);
}
static std::string Deflate(const std::string& d) {
    const int n = (int)d.size();
    const unsigned char* s = (const unsigned char*)d.data();
    const int kWindow = 32768, kHash = 1 << 15;
    std::vector<int> head(kHash, -1), previous(kWindow, -1);
    Bits b;
    b.Set(1, 1);   // ultimo bloque
    b.Set(1, 2);   // codigos fijos
    int i = 0;
    while (i < n) {
        int best = 0, bestD = 0;
        if (i + 3 <= n) {
            const unsigned h = ((unsigned)s[i] * 2654435761u ^ (unsigned)s[i + 1] * 40503u ^ (unsigned)s[i + 2]) & (kHash - 1);
            int c = head[h];
            for (int turns = 0; c >= 0 && i - c <= kWindow && turns < 32; turns++) {
                int l = 0;
                const int limit = (n - i < 258) ? n - i : 258;
                while (l < limit && s[c + l] == s[i + l]) l++;
                if (l > best) { best = l; bestD = i - c; if (l == limit) break; }
                c = previous[c % kWindow];
            }
            previous[i % kWindow] = head[h];
            head[h] = i;
        }
        if (best >= 3) {
            Repeat(b, best, bestD);
            for (int k = 1; k < best; k++) {   // (los saltados tambien entran a la busqueda)
                const int q = i + k;
                if (q + 3 > n) break;
                const unsigned h = ((unsigned)s[q] * 2654435761u ^ (unsigned)s[q + 1] * 40503u ^ (unsigned)s[q + 2]) & (kHash - 1);
                previous[q % kWindow] = head[h];
                head[h] = q;
            }
            i += best;
        } else Literal(b, s[i++]);
    }
    Literal(b, 256);   // fin del bloque
    b.Close();
    return b.out;
}
static unsigned Crc32(const std::string& d, unsigned crc = 0xFFFFFFFFu) {
    for (size_t i = 0; i < d.size(); i++) {
        crc ^= (unsigned char)d[i];
        for (int k = 0; k < 8; k++) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    return crc;
}
static void Be32(std::string& o, unsigned v) { o += (char)(v >> 24); o += (char)(v >> 16); o += (char)(v >> 8); o += (char)v; }
static void Chunk(std::string& png, const char* type, const std::string& data) {
    Be32(png, (unsigned)data.size());
    const std::string td = std::string(type, 4) + data;
    png += td;
    Be32(png, Crc32(td) ^ 0xFFFFFFFFu);
}
// RGB (filas de arriba hacia abajo) -> PNG. Cada fila con el filtro que deja menos (Sub o Up: la resta con el vecino
// convierte las zonas lisas en ceros, que el deflate junta)
static std::string CompressedPng(const std::vector<unsigned char>& rgb, int w, int h) {
    std::string raw;
    raw.reserve((size_t)(w * 3 + 1) * h);
    const int row = w * 3;
    std::string sub((size_t)row, 0), up((size_t)row, 0);
    for (int y = 0; y < h; y++) {
        const unsigned char* f = &rgb[(size_t)y * row];
        const unsigned char* a = y > 0 ? f - row : NULL;
        long costSub = 0, costUp = 0;
        for (int x = 0; x < row; x++) {
            const unsigned char vs = (unsigned char)(f[x] - (x >= 3 ? f[x - 3] : 0));
            const unsigned char vu = (unsigned char)(f[x] - (a ? a[x] : 0));
            sub[x] = (char)vs; up[x] = (char)vu;
            costSub += vs < 128 ? vs : 256 - vs;
            costUp += vu < 128 ? vu : 256 - vu;
        }
        if (costUp < costSub) { raw += (char)2; raw += up; } else { raw += (char)1; raw += sub; }
    }
    std::string z;
    z += (char)0x78; z += (char)0x01;   // (zlib: deflate, ventana de 32 KB)
    z += Deflate(raw);
    unsigned a1 = 1, b1 = 0;
    for (size_t i = 0; i < raw.size(); i++) { a1 = (a1 + (unsigned char)raw[i]) % 65521u; b1 = (b1 + a1) % 65521u; }
    Be32(z, (b1 << 16) | a1);
    std::string png("\x89PNG\r\n\x1a\n", 8), ihdr;
    Be32(ihdr, (unsigned)w); Be32(ihdr, (unsigned)h);
    ihdr += (char)8; ihdr += (char)2; ihdr += (char)0; ihdr += (char)0; ihdr += (char)0;   // 8 bits, RGB
    Chunk(png, "IHDR", ihdr);
    Chunk(png, "IDAT", z);
    Chunk(png, "IEND", std::string());
    return png;
}

static void Send(const std::string& json) {
    fputs(json.c_str(), gProto);
    fputc('\n', gProto);
    fflush(gProto);
}

// ============================================================================
//  Las herramientas
// ============================================================================
struct Result {
    std::string text;
    std::string imagePng;   // (la captura)
    bool error;
    Result() : error(false) {}
};

static Object* Find(Object* o, const std::string& name) {
    if (!o) return NULL;
    if (o != SceneCollection && o->name == name) return o;
    for (size_t i = 0; i < o->Childrens.size(); i++) if (Object* r = Find(o->Childrens[i], name)) return r;
    return NULL;
}
static Result Failure(const std::string& message) {
    Result r;
    r.error = true;
    r.text = message;
    return r;
}

struct Page {
    std::string search;
    int start, limit, matches;
    bool details;
    explicit Page(const JVal* args)
        : search(Text(Field(args, "buscar"))), start(Integer(Field(args, "desde"), 0, 0, 2147483647)),
          limit(Integer(Field(args, "limite"), 24, 1, 100)), matches(0), details(Flag(Field(args, "detalle"))) {}
    bool Include(const std::string& name) {
        if (name.find(search) == std::string::npos) return false;
        const int index = matches++;
        return index >= start && index - start < limit;
    }
    void Finish(std::ostream& out) const {
        out << "total=" << matches;
        if (matches > start && matches - start > limit) out << " siguiente=" << start + limit;
    }
};

static void ObjectRow(Object* o, bool details, std::ostream& out) {
    out << o->name << " (" << W3dTypeName(o->getType()) << ")";
    if (o == ActiveObj) out << " [activo]";
    else if (o->select) out << " [seleccionado]";
    if (!o->visible) out << " [oculto]";
    if (details) {
        const Vector3& p = o->pos; const Vector3& r = o->rotEuler; const Vector3& e = o->scale;
        out << " pos " << p.x << ' ' << p.z << ' ' << p.y << " | rot " << r.x << ' ' << r.y << ' ' << r.z
            << " | escala " << e.x << ' ' << e.y << ' ' << e.z;
    }
}
static void Tree(Object* o, int depth, Page& page, std::ostream& out) {
    if (page.Include(o->name)) {
        out << std::string(depth * 2, ' ');
        ObjectRow(o, page.details, out);
        if ((page.start || !page.search.empty()) && o->Parent && o->Parent != SceneCollection)
            out << " padre=" << o->Parent->name;
        out << '\n';
    }
    for (size_t i = 0; i < o->Childrens.size(); i++) Tree(o->Childrens[i], depth + 1, page, out);
}

static Result ToolScene(const JVal* args) {
    if (!SceneCollection) return Failure("no hay escena");
    Page page(args);
    std::ostringstream out;
    for (size_t i = 0; i < SceneCollection->Childrens.size(); i++) Tree(SceneCollection->Childrens[i], 0, page, out);
    page.Finish(out);
    Result r;
    r.text = out.str();
    return r;
}

static Result ToolState() {
    static const char* modes[] = {"objeto", "edicion", "pintura_vertices", "pintura_pesos", "pintura_texturas", "pose", "escultura"};
    std::ostringstream out;
    out << "proyecto=" << (w3dPath.empty() ? "(sin ruta)" : w3dPath)
        << " cambios=" << W3dChangesHasCache() << " modo="
        << (InteractionMode >= 0 && InteractionMode < (int)(sizeof(modes)/sizeof(modes[0])) ? modes[InteractionMode] : "?")
        << " frame=" << CurrentFrame << " reproduciendo=" << PlayAnimation
        << " seleccionados=" << ObjSelects.size() << " activo=" << (ActiveObj ? ActiveObj->name : "(ninguno)");
    if (ActiveObj && ActiveObj->getType() == ObjectType::armature) {
        Armature* arm = static_cast<Armature*>(ActiveObj);
        if (arm->activeBone >= 0 && arm->activeBone < (int)arm->bones.size()) out << " hueso=" << arm->bones[arm->activeBone].name;
    }
    if (PopUpActive) out << "\npopup=" << PopUpActive->name;
    for (PopupMenu* m = OpenMenu; m && m->open; m = m->openSubmenu) {
        out << "\nmenu=" << m->title;
        const int end = std::min((int)m->items.size(), m->scroll + m->VisibleRows());
        for (int i = m->scroll; i < end; ++i) out << " | " << m->items[i]->text;
    }
    Result r;
    r.text = out.str();
    return r;
}

static void BonePoint(std::ostream& out, const Vector3& point) {
    out << point.x << ',' << point.z << ',' << point.y;
}
static Result ToolBones(const JVal* args) {
    const std::string name = Text(Field(args, "armadura"));
    Object* obj = name.empty() ? ActiveObj : Find(SceneCollection, name);
    if (!obj || obj->getType() != ObjectType::armature) return Failure("Elegí una armadura con el parámetro armadura o activala en la escena.");
    Armature* arm = static_cast<Armature*>(obj);
    Page page(args);
    std::ostringstream out;
    const bool editing = InteractionMode == EditMode && obj == ActiveObj;
    bool poseReady = editing;
    for (size_t i = 0; i < arm->bones.size(); ++i) {
        const W3dBone& bone = arm->bones[i];
        if (!page.Include(bone.name)) continue;
        out << bone.name;
        if (bone.parent >= 0 && bone.parent < (int)arm->bones.size()) out << " padre=" << arm->bones[bone.parent].name;
        if ((int)i == arm->activeBone) out << " [activo]";
        if (bone.select) out << " [seleccionado]";
        else if (editing && (bone.selHead || bone.selTail)) {
            if (bone.selHead) out << " [cabeza seleccionada]";
            if (bone.selTail) out << " [punta seleccionada]";
        }
        if (!bone.visible) out << " [oculto]";
        if (page.details) {
            if (!poseReady) {
                EvaluatePoseSkeleton(arm, CurrentFrame);
                poseReady = true;
            }
            out << " cabeza="; BonePoint(out, arm->LocalToWorld(editing ? bone.head : bone.poseHead));
            out << " punta="; BonePoint(out, arm->LocalToWorld(editing ? bone.tail : bone.poseTail));
            if (bone.displayShape) out << " forma=" << bone.displayShape->name << " escala=" << bone.displayScale;
            for (size_t j = 0; j < bone.constraints.list.size(); ++j) {
                const W3dConstraint* c = bone.constraints.list[j];
                if (!c) continue;
                out << " | " << W3dConstraintTypeName(c->type);
                if (!c->active) out << " [desactivada]";
                if (c->sourceObj || !c->sourceName.empty()) out << " destino=" << (c->sourceObj ? c->sourceObj->name : c->sourceName);
                if (!c->bone.empty()) out << "/" << c->bone;
                if (c->poleObj || !c->poleName.empty()) out << " polo=" << (c->poleObj ? c->poleObj->name : c->poleName);
                if (!c->poleBone.empty()) out << "/" << c->poleBone;
                if (c->type == W3dConstraintType::Spring) out << " animado=" << c->spring.animated << " vista_previa=" << c->spring.preview;
            }
        }
        out << '\n';
    }
    page.Finish(out);
    Result r;
    r.text = out.str();
    return r;
}

// la pantalla tal como se ve (o solo la vista 3D activa) a PNG: el mismo dibujo que la captura del harness (uishot),
// achicada hasta widthMax promediando los pixeles de cada bloque y comprimida
static Result ToolCapture(std::string zone, int widthMax) {
    Result r;
    if (!rootViewport) { r.error = true; r.text = "no hay layout de viewports"; return r; }
    { extern void LoadPendingTextures(); LoadPendingTextures(); }
    const int W = MenuScreenW, H = W3dScreenHeight;
    if (W < 1 || H < 1) { r.error = true; r.text = "la ventana no tiene tamano"; return r; }
    rootViewport->Render();
    LayoutRenderMenu(W, H);   // (los menus y popups van aparte, encima de todo)
    w3dEngine::Finish();
    if (zone.empty()) zone = "vista3d";
    if (zone == "window") zone = "ventana";
    int x = 0, y = 0, w = W, h = H;
    if (zone == "vista3d") {
        Viewport3D* vp = Viewport3DActive;
        if (!vp) return Failure("no hay vista 3D activa");
        x = vp->x; y = vp->y; w = vp->width; h = vp->height;
    } else if (zone == "menu") {
        PopupMenu* menu = OpenMenu;
        if (!menu || !menu->open) return Failure("no hay menú abierto");
        while (menu->openSubmenu && menu->openSubmenu->open) menu = menu->openSubmenu;
        x = menu->x; y = menu->y; w = menu->width; h = menu->height;
    } else if (zone == "dialogo") {
        if (!PopUpActive || !PopUpActive->popUpWindow) return Failure("no hay diálogo abierto");
        x = PopUpActive->x; y = PopUpActive->y;
        w = PopUpActive->popUpWindow->width; h = PopUpActive->popUpWindow->height;
    } else if (zone != "ventana") return Failure("zona desconocida");
    const int rightEdge = std::min(W, x + w), bottomEdge = std::min(H, y + h);
    x = std::max(x, 0); y = std::max(y, 0);
    w = rightEdge - x; h = bottomEdge - y;
    if (w <= 0 || h <= 0) return Failure("la zona no es visible");
    std::vector<unsigned char> px((size_t)w * h * 4);
    w3dEngine::ReadPixelsRGBA(x, H - bottomEdge, w, h, &px[0]);
    const int ow = std::min(w, widthMax);
    const int oh = std::max(1, (int)((long long)h * ow / w));
    std::vector<unsigned char> rgb((size_t)ow * oh * 3);
    for (int y = 0; y < oh; ++y) {
        const int top = (long long)y * h / oh, bottom = (long long)(y + 1) * h / oh;
        for (int x = 0; x < ow; ++x) {
            const int left = (long long)x * w / ow, right = (long long)(x + 1) * w / ow;
            unsigned long long sum[3] = {};
            for (int j = top; j < bottom; ++j) {
                const unsigned char* src = &px[((size_t)(h - j - 1) * w + left) * 4];
                for (int i = left; i < right; ++i, src += 4) {
                    for (int c = 0; c < 3; ++c) sum[c] += src[c];
                }
            }
            for (int c = 0; c < 3; ++c)
                rgb[((size_t)y * ow + x) * 3 + c] = (unsigned char)(sum[c] / ((right - left) * (bottom - top)));
        }
    }
    r.imagePng = CompressedPng(rgb, ow, oh);
    char b[128];
    snprintf(b, sizeof(b), "%s: %dx%d (la ventana mide %dx%d)", zone.c_str(), ow, oh, W, H);
    r.text = b;
    return r;
}

// comandos del harness, uno por linea: corta en el primero que falla. Devuelve lo que imprimieron
static Result ToolCommands(const std::string& text, const std::string& output = "resultado") {
    if (output != "resultado" && output != "resumen" && output != "completa") return Failure("salida desconocida");
    const bool full = output == "completa";
    const size_t budget = 4096;
    bool truncated = false;
    Result r;
    ReadCapture(0);   // (lo que haya quedado de antes no es de estos comandos)
    size_t a = 0;
    int n = 0;
    while (a <= text.size()) {
        size_t b = text.find('\n', a);
        if (b == std::string::npos) b = text.size();
        std::string line = text.substr(a, b - a);
        a = b + 1;
        const size_t i0 = line.find_first_not_of(" \t\r");
        if (i0 == std::string::npos) continue;
        const size_t i1 = line.find_last_not_of(" \t\r");
        line = line.substr(i0, i1 - i0 + 1);
        if (line[0] == '#') continue;
        std::string err;
        const bool ok = W3dRunCommand(line, err);
        if (!ok) {
            const std::string printed = ReadCapture(full ? (size_t)-1 : budget);
            if (truncated) r.text += "\n[salida recortada]\n";
            r.text += "Falló el comando " + std::to_string(n + 1) + " (" + line + "): " + err + "\n" + printed;
            r.error = true;
            break;
        }
        if (full) r.text += "OK    " + line + "\n" + ReadCapture((size_t)-1);
        else if (output == "resumen") ReadCapture(0);
        else {
            // Un solo presupuesto para todo el lote. Se conserva la salida de consultas.
            bool cut;
            r.text += ReadCapture(budget - r.text.size(), &cut);
            truncated = truncated || cut;
        }
        ++n;
    }
    if (truncated && !r.error) r.text += "\n[salida recortada]\n";
    if (!n && !r.error) return Failure("sin comandos");
    if (!r.error && !full) r.text = "OK " + std::to_string(n) + (r.text.empty() ? "" : "\n" + r.text);
    g_redraw = true;
    return r;
}

static Result ToolAdd(const std::string& type) {
    Result r;
    struct { const char* name; void (*fn)(); } table[] = {
        { "cube", AddCube }, { "plane", AddPlane }, { "circle", AddCircle }, { "uvsphere", AddUVSphere },
        { "cone", AddCone }, { "cylinder", AddCylinder }, { "vertex", AddVertex }, { "empty", AddEmpty },
        { "camera", AddCamera }, { "light", AddLight },
    };
    for (size_t i = 0; i < sizeof(table) / sizeof(table[0]); i++) {
        if (type != table[i].name) continue;
        ReadCapture(0);
        table[i].fn();
        ReadCapture(0);
        g_redraw = true;
        r.text = std::string("added: ") + (ActiveObj ? ActiveObj->name : type);
        return r;
    }
    r.error = true;
    r.text  = "tipo desconocido: '" + type + "' (cube, plane, circle, uvsphere, cone, cylinder, vertex, empty, camera, light)";
    return r;
}

static Result ToolSelect(const std::string& name, bool add) {
    Result r;
    Object* o = name.empty() ? NULL : Find(SceneCollection, name);
    if (!name.empty() && !o) { r.error = true; r.text = "no hay ningun objeto llamado '" + name + "'"; return r; }
    UndoCaptureSelection();
    if (!add) DeselectAll();
    if (o) o->Select();
    g_redraw = true;
    r.text = o ? "selected: " + o->name + " (activo)" : std::string("nada seleccionado");
    return r;
}

static Result ToolTransform(const JVal* args) {
    Result r;
    const std::string name = Text(Argument(args, "nombre", "name"));
    Object* o = name.empty() ? ActiveObj : Find(SceneCollection, name);
    if (!o) { r.error = true; r.text = name.empty() ? "no hay objeto activo" : "no hay ningun objeto llamado '" + name + "'"; return r; }
    float p[3], rot[3], e[3];
    const bool hasP = Three(Argument(args, "posicion", "position"), p), hasR = Three(Argument(args, "rotacion", "rotation"), rot), hasE = Three(Argument(args, "escala", "scale"), e);
    if (!hasP && !hasR && !hasE) { r.error = true; r.text = "falta posicion, rotacion o escala (cada una, una lista de 3 numeros)"; return r; }
    UndoTransformStartObj(o);   // (queda en el Ctrl+Z como un transform hecho a mano)
    if (hasP) o->pos = Vector3(p[0], p[2], p[1]);   // (Z para arriba, como el panel: ver Arbol)
    if (hasR) o->SetRotEuler(Vector3(rot[0], rot[1], rot[2]));
    if (hasE) o->scale = Vector3(e[0], e[1], e[2]);
    UndoTransformConfirm();
    { extern bool g_objectsMoved; g_objectsMoved = true; }
    g_redraw = true;
    std::ostringstream out;
    ObjectRow(o, true, out);
    r.text = out.str();
    return r;
}

static Result ToolImport(const std::string& path) {
    Result r;
    if (path.empty()) { r.error = true; r.text = "falta la ruta"; return r; }
    ReadCapture(0);
    const bool ok = ImportModelByExtension(path);
    r.text = ReadCapture();
    r.text += ok ? "imported: " + path : "no se pudo importar: " + path;
    r.error = !ok;
    g_redraw = true;
    return r;
}

// ---- la lista de herramientas (tools/list) ----
static const char* kTools = R"JSON([
{"name":"estado","description":"Proyecto, cambios, modo, selección, fotograma y menú o diálogo abierto.","inputSchema":{"type":"object","properties":{}}},
{"name":"escena","description":"Árbol de objetos. buscar filtra nombres, siguiente indica el próximo desde. detalle añade transformaciones.","inputSchema":{"type":"object","properties":{"buscar":{"type":"string"},"desde":{"type":"integer","minimum":0},"limite":{"type":"integer","minimum":1,"maximum":100},"detalle":{"type":"boolean"}}}},
{"name":"huesos","description":"Huesos de la armadura indicada o activa. detalle incluye coordenadas mundiales (Z arriba), forma, restricciones, destino y polo IK.","inputSchema":{"type":"object","properties":{"armadura":{"type":"string"},"buscar":{"type":"string"},"desde":{"type":"integer","minimum":0},"limite":{"type":"integer","minimum":1,"maximum":100},"detalle":{"type":"boolean"}}}},
{"name":"captura","description":"PNG solo para comprobar apariencia. Vista 3D por defecto, ancho máximo 480 px.","inputSchema":{"type":"object","properties":{"zona":{"type":"string","enum":["vista3d","ventana","menu","dialogo"]},"ancho_max":{"type":"integer","minimum":64,"maximum":8192}}}},
{"name":"agregar_objeto","description":"Agrega en el cursor 3D y activa el objeto.","inputSchema":{"type":"object","properties":{"tipo":{"type":"string","enum":["cube","plane","circle","uvsphere","cone","cylinder","vertex","empty","camera","light"]}},"required":["tipo"]}},
{"name":"seleccionar","description":"Activa por nombre. agregar suma a la selección. Sin nombre, deselecciona.","inputSchema":{"type":"object","properties":{"nombre":{"type":"string"},"agregar":{"type":"boolean"}}}},
{"name":"transformar","description":"Modifica el objeto indicado o el activo. Z arriba, rotación Euler en grados.","inputSchema":{"type":"object","properties":{"nombre":{"type":"string"},"posicion":{"type":"array","items":{"type":"number"},"minItems":3,"maxItems":3},"rotacion":{"type":"array","items":{"type":"number"},"minItems":3,"maxItems":3},"escala":{"type":"array","items":{"type":"number"},"minItems":3,"maxItems":3}}}},
{"name":"borrar_seleccion","description":"Borra los objetos seleccionados (se deshace con Ctrl+Z).","inputSchema":{"type":"object","properties":{}}},
{"name":"deshacer","description":"Deshace la ultima accion (Ctrl+Z), o la rehace con rehacer=true.","inputSchema":{"type":"object","properties":{"rehacer":{"type":"boolean"}}}},
{"name":"abrir_proyecto","description":"Abre un proyecto .w3d (cierra el actual).","inputSchema":{"type":"object","properties":{"ruta":{"type":"string"}},"required":["ruta"]}},
{"name":"guardar_proyecto","description":"Guarda el proyecto en un .w3d.","inputSchema":{"type":"object","properties":{"ruta":{"type":"string"}},"required":["ruta"]}},
{"name":"importar_modelo","description":"Importa un modelo .obj, .fbx, .gltf o .glb, como el menu Add > Import.","inputSchema":{"type":"object","properties":{"ruta":{"type":"string"}},"required":["ruta"]}},
{"name":"comando","description":"Comandos del editor, uno por línea (frame N, capinfo, layoutdump, modemenu pose, etc.). salida: resultado (salida breve), resumen (solo cantidad) o completa (traza). Se detiene al fallar.","inputSchema":{"type":"object","properties":{"comandos":{"type":"string"},"salida":{"type":"string","enum":["resultado","resumen","completa"]}},"required":["comandos"]}}
])JSON";

static Result Call(const std::string& name, const JVal* args) {
    if (name == "estado") return ToolState();
    if (name == "escena") return ToolScene(args);
    if (name == "huesos") return ToolBones(args);
    if (name == "captura") {
        const std::string zone = Text(Argument(args, "zona", "zone"));
        return ToolCapture(zone, Integer(Argument(args, "ancho_max", "width_max"), 480, 64, 8192));
    }
    if (name == "agregar_objeto") return ToolAdd(Text(Argument(args, "tipo", "type")));
    if (name == "seleccionar") return ToolSelect(Text(Argument(args, "nombre", "name")), Flag(Argument(args, "agregar", "add")));
    if (name == "transformar") return ToolTransform(args);
    if (name == "borrar_seleccion") return ToolCommands("delete");
    if (name == "deshacer") return ToolCommands(Flag(Argument(args, "rehacer", "redo")) ? "redo" : "undo");
    if (name == "abrir_proyecto" || name == "guardar_proyecto" || name == "importar_modelo") {
        const std::string path = Text(Argument(args, "ruta", "path"));
        if (path.empty() || path.find_first_of("\r\n") != std::string::npos) return Failure("se requiere una ruta en una sola línea");
        if (name == "importar_modelo") return ToolImport(path);
        return ToolCommands((name == "abrir_proyecto" ? "openw3d " : "savew3d ") + path);
    }
    if (name == "comando") {
        const JVal* output = Field(args, "salida");
        return ToolCommands(Text(Argument(args, "comandos", "commands")), output ? Text(output) : "resultado");
    }
    return Failure("herramienta desconocida: " + name);
}

// ============================================================================
//  El protocolo
// ============================================================================
static void Handle(const std::string& line) {
    ReaderJson lj(line);
    JVal* msj = lj.Value();
    if (lj.error || msj->type != 4) {
        Send("{\"jsonrpc\":\"2.0\",\"id\":null,\"error\":{\"code\":-32700,\"message\":\"JSON invalido\"}}");
        delete msj;
        return;
    }
    const std::string method = Text(Field(msj, "method"));
    const JVal* idv = Field(msj, "id");
    const std::string id = IdText(idv);
    const JVal* params = Field(msj, "params");
    if (!idv) { delete msj; return; }   // una notificacion (notifications/initialized, cancelled...): sin respuesta
    std::string res;
    if (method == "initialize") {
        // la version que pide el cliente, si es una de estas; si no, la ultima
        std::string show = Text(Field(params, "protocolVersion"));
        if (show != "2024-11-05" && show != "2025-03-26" && show != "2025-06-18") show = "2025-06-18";
        res = "{\"protocolVersion\":" + Esc(show) + ",\"capabilities\":{\"tools\":{\"listChanged\":false}},"
              "\"serverInfo\":{\"name\":\"whisk3d\",\"version\":" + Esc(W3dVersion()) + "},"
              "\"instructions\":" + Esc("Consultá estado, escena o huesos para leer datos. Agrupá acciones con comando. Pedí captura solo para verificar apariencia.") + "}";
    } else if (method == "ping") {
        res = "{}";
    } else if (method == "tools/list") {
        // (la lista esta escrita en varias lineas para leerla aca; el protocolo es un mensaje por linea)
        std::string list;
        for (const char* c = kTools; *c; c++) if (*c != '\n' && *c != '\r') list += *c;
        res = "{\"tools\":" + list + "}";
    } else if (method == "tools/call") {
        const Result r = Call(Text(Field(params, "name")), Field(params, "arguments"));
        res = "{\"content\":[";
        if (!r.imagePng.empty()) res += "{\"type\":\"image\",\"data\":\"" + Base64(r.imagePng) + "\",\"mimeType\":\"image/png\"},";
        res += "{\"type\":\"text\",\"text\":" + Esc(r.text) + "}],\"isError\":" + (r.error ? "true" : "false") + "}";
    } else {
        Send("{\"jsonrpc\":\"2.0\",\"id\":" + id + ",\"error\":{\"code\":-32601,\"message\":" + Esc("metodo desconocido: " + method) + "}}");
        delete msj;
        return;
    }
    Send("{\"jsonrpc\":\"2.0\",\"id\":" + id + ",\"result\":" + res + "}");
    delete msj;
}

bool W3dMcpHandle() {
    if (!gActive) return true;
    if (SDL_AtomicGet(&gEventType) == 0) {
        const Uint32 t = SDL_RegisterEvents(1);
        SDL_AtomicSet(&gEventType, t == (Uint32)-1 ? -1 : (int)t);
    }
    for (;;) {
        std::string p;
        SDL_LockMutex(gQueue);
        if (!gRequests.empty()) { p = gRequests.front(); gRequests.pop_front(); }
        SDL_UnlockMutex(gQueue);
        if (p.empty()) break;
        Handle(p);
    }
    return SDL_AtomicGet(&gClosed) == 0;
}

#endif // W3D_MCP
