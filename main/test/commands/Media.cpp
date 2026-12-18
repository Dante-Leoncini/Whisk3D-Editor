#include "Helpers.h"
#include "io/W3dMp4.h"
#include "io/W3dAac.h"
#include "io/W3dH264.h"
#include "io/StripMedia.h"
#include <cmath>
#include "audio/W3dAudio.h"
#include "audio/W3dSynth.h"
#include "objects/Objects.h"
#include "objects/Mesh.h"
#include "objects/Sound.h"
#include "render/RayTracer.h"
#include "render/RenderOptions.h"
#include "ViewPorts/LayoutInput.h"
#include "ViewPorts/Timeline.h"
#include "ViewPorts/Properties.h"
#include "ViewPorts/ViewPort3D.h"
#include "base/W3dConfig.h"
#include "WhiskUI/io/UI2DFormat.h"
#include "script/BindsGame.h"
extern "C" {
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"
}
#include "objects/ObjectMode.h"
#include "Undo.h"
#include "variables.h"
#include <cstdio>
#include <cstring>
#include <algorithm>
#include <SDL2/SDL.h>

bool ScriptMediaCmd(const std::string& cmd, std::istringstream& ss, std::string& err, bool& handled) {
    handled = true;
    if (cmd == "stripcache") {
        std::string op;
        ss >> op;
        if (op == "key") {
            std::string object;
            int channel, frame;
            float value;
            if (ss >> object >> channel >> frame >> value)
                for (AnimationObject& track : AnimationObjects) {
                    if (!track.obj || track.obj != FindObjectByName(SceneCollection, object)) continue;
                    for (AnimProperty& curve : track.Properties) {
                        if (curve.Property != AnimElement2D || curve.component != channel) continue;
                        for (size_t i = 0; i < curve.keyframes.size(); ++i) {
                            if (curve.keyframes.Frame(i) != frame) continue;
                            curve.keyframes[i].value = value;
                            W3dAnimCurvesInvalidate();
                            ApplyAnimationObjects();
                            return true;
                        }
                    }
                }
            err = "stripcache key: keyframe not found";
            return false;
        }
        if (op == "draw") {
            for (int attempt = 0; attempt < 200; ++attempt) {
                W3dStripDrawComposite(0, 0, 160, 160, NULL);
                std::vector<int> cached;
                W3dStripPreviewCachedFrames(cached);
                if (std::binary_search(cached.begin(), cached.end(), CurrentFrame)) return true;
                SDL_Delay(10);
            }
            err = "stripcache draw: timed out waiting for frame";
            return false;
        }
        int frame;
        if ((op == "has" || op == "missing") && (ss >> frame)) {
            std::vector<int> cached;
            W3dStripPreviewCachedFrames(cached);
            if (std::binary_search(cached.begin(), cached.end(), frame) == (op == "has")) return true;
            err = "stripcache: unexpected cache state at frame " + std::to_string(frame);
            return false;
        }
        err = "stripcache: expected draw, has, missing, or key";
        return false;
    }
    // ---- reflectionprobe <x> <y> <z> <res> [archivo.png] : una SONDA DE REFLEJO ahi (Z arriba, como el panel), horneada; con
    //      archivo.png su imagen 360 queda escrita ahi ----
    // ---- mp4build <entrada> <h264|mpeg4> <ancho> <alto> <fps> <salida.mp4> : el CONTENEDOR MP4 (io/W3dMp4.h) con un
    //      video ya codificado en crudo (H.264 Annex B o MPEG-4 parte 2, como los da un codificador cuadro a cuadro). Se
    //      parte en cuadros como llegarian del codificador y se arma el .mp4 ----
    if (cmd == "mp4build") {
        std::string ent, cod, sal, aud; int w = 0, h = 0, fps = 0;
        ss >> ent >> cod >> w >> h >> fps >> sal >> aud;   // (aud: un .m4a / .mp4 / .aac con el sonido AAC, opcional)
        FILE* f = fopen(ent.c_str(), "rb");
        if (!f) { err = "mp4build: no se pudo abrir " + ent; return false; }
        std::vector<unsigned char> d;
        { unsigned char b[65536]; size_t n; while ((n = fread(b, 1, sizeof(b), f)) > 0) d.insert(d.end(), b, b + n); }
        fclose(f);
        const bool h264 = (cod == "h264");
        W3dMp4Writer mp4;
        if (!mp4.Open(sal, h264 ? W3D_MP4_H264 : W3D_MP4_MPEG4, w, h, fps)) { err = "mp4Build: " + mp4.error; return false; }
        // los codigos de inicio
        std::vector<size_t> start;
        for (size_t i = 0; i + 3 < d.size(); i++) if (d[i] == 0 && d[i + 1] == 0 && d[i + 2] == 1) { start.push_back(i > 0 && d[i - 1] == 0 ? i - 1 : i); i += 2; }
        start.push_back(d.size());
        // los cortes de cuadro: H.264 = antes de cada NAL de imagen (1 / 5) junto con los de configuracion que lo
        // preceden; MPEG-4 = cada VOP (B6) con los encabezados que lo preceden
        size_t from = start.empty() ? 0 : start[0];
        int frames = 0;
        for (size_t k = 0; k + 1 < start.size(); k++) {
            size_t p = start[k]; while (p < d.size() && d[p] == 0) p++; p++;   // (despues del 01)
            if (p >= d.size()) break;
            const bool image = h264 ? (((d[p] & 0x1F) == 1) || ((d[p] & 0x1F) == 5)) : (d[p] == 0xB6);
            if (!image) continue;
            const size_t until = start[k + 1];
            if (!mp4.Frame(&d[from], until - from)) { err = "mp4Build: " + mp4.error; return false; }
            frames++;
            from = until;
        }
        if (!aud.empty()) {
            FILE* fa = fopen(aud.c_str(), "rb");
            if (!fa) { err = "mp4build: no se pudo abrir " + aud; return false; }
            std::vector<unsigned char> ab; { unsigned char b[65536]; size_t n; while ((n = fread(b, 1, sizeof(b), fa)) > 0) ab.insert(ab.end(), b, b + n); }
            fclose(fa);
            std::vector<unsigned char> asc, ad; std::vector<unsigned int> at; int fr = 0, ch = 0; std::string e2;
            if (ab.size() > 12 && memcmp(&ab[8], "WAVE", 4) == 0) {   // (un WAV: con el codificador AAC propio)
                W3dAacEncoder cod;
                if (!W3dAacFromWav(ab, 128, cod, fr, ch)) { err = "mp4build: el audio: " + cod.error; return false; }
                printf("      [mp4armar] audio WAV -> AAC propio: %d cuadros, %d Hz, %d canales\n", (int)cod.sizes.size(), fr, ch);
                mp4.AudioAac(cod.asc, cod.data, cod.sizes, fr, ch, 128, cod.delay, cod.samples);
            } else {
                if (!W3dMp4ReadAac(ab, asc, ad, at, fr, ch, &e2) && !W3dAdtsReadAac(ab, asc, ad, at, fr, ch, &e2)) { err = "mp4build: el audio: " + e2; return false; }
                printf("      [mp4armar] audio AAC: %d cuadros, %d Hz, %d canales, config de %d bytes\n", (int)at.size(), fr, ch, (int)asc.size());
                mp4.AudioAac(asc, ad, at, fr, ch, 128);
            }
        }
        if (!mp4.Close()) { err = "mp4Build: " + mp4.error; return false; }
        printf("      [mp4armar] %d cuadros -> %s\n", frames, sal.c_str());
        return true;
    }
    // ---- aacencode <entrada.wav> <kbps> <salida.m4a> : el CODIFICADOR AAC propio (io/W3dAac.h) a un .m4a ----
    // ---- h264test <ancho> <alto> <cuadros> <kbps> <salida.mp4> [rec.yuv] : el CODIFICADOR H.264 propio (io/W3dH264.h)
    //      con cuadros de prueba (degradados, un circulo que se mueve, la imagen que se corre: hay movimiento de camara);
    //      rec.yuv = lo que reconstruye el codificador (recortado), para comparar bit a bit con un decodificador ----
    if (cmd == "h264test") {
        int w = 320, h = 240, n = 30, kbps = 2000; std::string sal, recSal;
        ss >> w >> h >> n >> kbps >> sal >> recSal;
        W3dH264Encoder cod;
        if (!cod.Open(w, h, 30, kbps, 30)) { err = "h264test: no abrio"; return false; }
        W3dMp4Writer mp4;
        if (!mp4.Open(sal, W3D_MP4_H264, w & ~1, h & ~1, 30)) { err = "h264Test: " + mp4.error; return false; }
        FILE* fr = recSal.empty() ? NULL : fopen(recSal.c_str(), "wb");
        std::vector<unsigned char> rgba((size_t)w * h * 4), nal;
        extern unsigned int w3dGetTicks();
        const unsigned t0 = w3dGetTicks();
        long total = 0;
        for (int f = 0; f < n; f++) {
            const int cx = w / 4 + (f * 5) % (w / 2), cy = h / 2 + (int)(h / 4 * sin(f * 0.2)), rad = h / 6;
            for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
                unsigned char* q = &rgba[((size_t)y * w + x) * 4];
                const int xs = x + f * 3;   // (todo se corre: movimiento de camara)
                q[0] = (unsigned char)((xs * 255 / (w + 1)) & 255); q[1] = (unsigned char)(y * 255 / h);
                q[2] = (unsigned char)(((xs / 16 + y / 16) & 1) ? 200 : 60); q[3] = 255;
                const int dx = x - cx, dy = y - cy;
                if (dx * dx + dy * dy < rad * rad) { q[0] = 250; q[1] = 240; q[2] = 30; }
            }
            if (!cod.Frame(&rgba[0], nal)) { err = "h264test: fallo un cuadro"; if (fr) fclose(fr); return false; }
            total += (long)nal.size();
            if (!mp4.Frame(&nal[0], nal.size())) { err = "h264test: el mp4: " + mp4.error; if (fr) fclose(fr); return false; }
            if (fr) {   // la reconstruccion recortada a w x h (Y, U, V)
                const std::vector<unsigned char>& r = cod.Rebuilt();
                const int PW = cod.FillWidth(), PH = cod.FillHeight(), ww = w & ~1, hh = h & ~1;
                for (int y = 0; y < hh; y++) fwrite(&r[(size_t)y * PW], 1, ww, fr);
                for (int c = 0; c < 2; c++) {
                    const size_t base = (size_t)PW * PH + (size_t)c * (PW / 2) * (PH / 2);
                    for (int y = 0; y < hh / 2; y++) fwrite(&r[base + (size_t)y * (PW / 2)], 1, ww / 2, fr);
                }
            }
        }
        if (fr) fclose(fr);
        if (!mp4.Close()) { err = "h264Test: " + mp4.error; return false; }
        const unsigned ms = w3dGetTicks() - t0;
        printf("      [h264prueba] %dx%d, %d cuadros, %ld bytes (%.0f kbps), QP final %d, %u ms (%.1f ms por cuadro) -> %s\n",
               w, h, n, total, total * 8.0 * 30 / n / 1000.0, cod.Qp(), ms, (double)ms / n, sal.c_str());
        return true;
    }
    if (cmd == "aacencode") {
        std::string ent, sal; int kbps = 128; ss >> ent >> kbps >> sal;
        FILE* f = fopen(ent.c_str(), "rb");
        if (!f) { err = "aacencode: no se pudo abrir " + ent; return false; }
        std::vector<unsigned char> d; { unsigned char b[65536]; size_t n; while ((n = fread(b, 1, sizeof(b), f)) > 0) d.insert(d.end(), b, b + n); }
        fclose(f);
        extern unsigned int w3dGetTicks();
        const unsigned t0 = w3dGetTicks();
        W3dAacEncoder cod; int fr = 0, ch = 0;
        if (!W3dAacFromWav(d, kbps, cod, fr, ch)) { err = "aaccodificar: " + cod.error; return false; }
        const unsigned ms = w3dGetTicks() - t0;
        W3dMp4Writer mp4;
        mp4.Open(sal, W3D_MP4_ONLY_AUDIO, 0, 0, 0);
        mp4.AudioAac(cod.asc, cod.data, cod.sizes, fr, ch, kbps, cod.delay, cod.samples);
        if (!mp4.Close()) { err = "aaccodificar: " + mp4.error; return false; }
        printf("      [aaccodificar] %ld muestras, %d Hz, %d canales -> %d cuadros, %d bytes (%.1f kbps) en %u ms -> %s\n",
               cod.samples, fr, ch, (int)cod.sizes.size(), (int)cod.data.size(),
               cod.samples > 0 ? cod.data.size() * 8.0 * fr / cod.samples / 1000.0 : 0.0, ms, sal.c_str());
        return true;
    }

    // ---- soundtest [<ruta.wav> [<rutaInexistente.wav>]] : ejercita el bind lua
    //      sound(ruta[,vol[,pitch]]) (BindsGame.cpp) sin GUI. Carga+cache+play one-shot;
    //      el mixer puede no haber abierto (headless) -> lo que se verifica es que NO ROMPE:
    //      ni con archivo real, ni cacheado, ni con pitch, ni faltante.
    //      Las rutas las pone el .w3s (se resuelven contra el proyecto): el harness no
    //      trae fixtures adentro, igual que lodelegido / cullactivo / partinfo / camriel. ----
    if (cmd == "soundtest") {
        std::string wav, missing;
        ss >> wav; ss >> missing;
        if (wav.empty())   wav   = "sounds/bip.wav";        // default: el tono sintetico del repo
        if (missing.empty()) missing = "sounds/no-existe.wav";
        struct LocQ { static std::string Quote(const std::string& s) {
            std::string o = "'";
            for (size_t i = 0; i < s.size(); i++) { if (s[i] == '\\' || s[i] == '\'') o += '\\'; o += s[i]; }
            return o + "'"; } };
        const std::string w = LocQ::Quote(wav), f = LocQ::Quote(missing);
        const std::string prog =
            "__h = sonido(" + w + ")\n"        // relativa al PROYECTO (carga y cachea); handle o nil
            "sonido(" + w + ", 0.5)\n"         // cacheada (no re-carga)
            "sonido(" + w + ", 0.3, 0.815)\n"  // pitch fraccional (paso en la voz)
            "sonido(" + f + ")\n"              // faltante: NULL cacheado, sin crash
            "sonido(" + f + ", 1.0, 2.0)\n";
        lua_State* L = luaL_newstate();
        luaL_openlibs(L);
        BindsGameRegister(L);
        bool ok = luaL_dostring(L, prog.c_str()) == 0;
        if (!ok) { err = std::string("sonidotest: ") + (lua_tostring(L, -1) ? lua_tostring(L, -1) : "?"); lua_close(L); return false; }
        // la VOZ del primer disparo: handle > 0 = el WAV cargo y el mixer la arranco;
        // nil = no sono (WAV no encontrado/ilegible, mixer cerrado o mute global)
        lua_getglobal(L, "__h");
        int voice = lua_isnumber(L, -1) ? (int)lua_tointeger(L, -1) : 0;
        lua_pop(L, 1);
        printf("      [sonidotest] voz del primer sonido(): %d (%s)\n", voice, voice > 0 ? "SONO" : "nil: no sono");
        lua_close(L);
        printf("      [sonidotest] sonido() x5 sobre '%s' (real/cache/pitch) y '%s' (faltante)"
               " sin romper; proyecto='%s'\n", wav.c_str(), missing.c_str(), g_w3dDirProject.c_str());
        return true;
    }

    // ---- audiorecord <seg> <salida.wav|-> <lua...> : GRABA lo que suena sin dispositivo. Pone el mixer en pausa (la
    //      salida no avanza nada), corre el lua (sound(), reverb()... con la carpeta del proyecto), mezcla <seg>
    //      segundos con W3dAudioRecord, corta todo y apaga la reverb. Imprime el RMS cada 100 ms y lo guarda para
    //      audionivel. Sin mixer abierto (sin dispositivo de audio) lo dice y no falla.
    // ---- audiolevel <desde_ms> <hasta_ms> <min> <max> : el RMS (0..1, el promedio de los dos canales) de esa ventana
    //      de la ultima grabacion tiene que estar entre min y max ----
    if (cmd == "audiorecord" || cmd == "audiolevel") {
        static std::vector<short> gGrab;   // la ultima grabacion (estereo)
        static int gGrabRate = 0;
        if (cmd == "audiolevel") {
            float a = 0, b = 0, mn = 0, mx = 1;
            ss >> a >> b >> mn >> mx;
            if (!gGrabRate) { printf("      [audionivel] sin grabacion (sin audio): salteado\n"); return true; }
            int i0 = (int)(a * 0.001f * gGrabRate), i1 = (int)(b * 0.001f * gGrabRate);
            const int n = (int)gGrab.size() / 2;
            if (i0 < 0) i0 = 0; if (i1 > n) i1 = n;
            double e = 0; int k = 0;
            for (int i = i0; i < i1; i++, k++) {
                const double v = ((double)gGrab[i * 2] + (double)gGrab[i * 2 + 1]) * 0.5 / 32768.0;
                e += v * v;
            }
            const float rms = k ? (float)sqrt(e / k) : 0.0f;
            printf("      [audionivel] %.0f..%.0f ms: rms %.4f (entre %.4f y %.4f)\n", a, b, rms, mn, mx);
            if (rms < mn || rms > mx) { err = "audiolevel: el nivel no es el esperado"; return false; }
            return true;
        }
        float seg = 1.0f; std::string output;
        ss >> seg >> output;
        std::string prog; std::getline(ss, prog);
        const int rate = w3dEngine::W3dAudioRate();
        if (!rate) { gGrabRate = 0; printf("      [audiograbar] SIN AUDIO (el mixer no abrio): salteado\n"); return true; }
        const bool pause = w3dEngine::W3dAudioPaused();
        w3dEngine::W3dAudioPause(true);
        lua_State* L = luaL_newstate();
        luaL_openlibs(L);
        BindsGameRegister(L);
        const bool ok = luaL_dostring(L, prog.c_str()) == 0;
        if (!ok) err = std::string("audiograbar: ") + (lua_tostring(L, -1) ? lua_tostring(L, -1) : "?");
        lua_close(L);
        const int frames = (int)(seg * rate);
        gGrab.assign((size_t)frames * 2, 0);
        for (int i = 0; ok && i < frames; i += 1024)
            w3dEngine::W3dAudioRecord(&gGrab[(size_t)i * 2], frames - i < 1024 ? frames - i : 1024);
        gGrabRate = rate;
        w3dEngine::W3dSoundStopAll();
        w3dEngine::W3dAudioReverb(0.5f, 0.5f, 0.0f);
        w3dEngine::W3dAudioPause(pause);
        if (!ok) return false;
        std::string lin;
        for (int v = 0; v * rate / 10 < frames; v++) {
            const int i0 = v * rate / 10, i1 = (v + 1) * rate / 10 < frames ? (v + 1) * rate / 10 : frames;
            double e = 0;
            for (int i = i0; i < i1; i++) { const double x = ((double)gGrab[i * 2] + gGrab[i * 2 + 1]) * 0.5 / 32768.0; e += x * x; }
            char b[16]; snprintf(b, sizeof b, " %.3f", i1 > i0 ? sqrt(e / (i1 - i0)) : 0.0);
            lin += b;
        }
        printf("      [audiograbar] %.2f s a %d Hz; rms cada 100 ms:%s\n", seg, rate, lin.c_str());
        if (!output.empty() && output != "-") {
            FILE* f = fopen(output.c_str(), "wb");
            if (!f) { err = "audiorecord: no pude escribir " + output; return false; }
            const Uint32 bytes = (Uint32)(gGrab.size() * sizeof(short));
            const Uint32 riffSize = SDL_SwapLE32(36 + bytes);
            const Uint32 sampleRate = SDL_SwapLE32((Uint32)rate);
            const Uint32 bytesPerSecond = SDL_SwapLE32((Uint32)rate * 4);
            const Uint32 dataSize = SDL_SwapLE32(bytes);
            unsigned char header[44] = { 'R','I','F','F', 0,0,0,0, 'W','A','V','E', 'f','m','t',' ', 16,0,0,0, 1,0, 2,0,
                                         0,0,0,0, 0,0,0,0, 4,0, 16,0, 'd','a','t','a', 0,0,0,0 };
            std::memcpy(header + 4, &riffSize, sizeof(riffSize));
            std::memcpy(header + 24, &sampleRate, sizeof(sampleRate));
            std::memcpy(header + 28, &bytesPerSecond, sizeof(bytesPerSecond));
            std::memcpy(header + 40, &dataSize, sizeof(dataSize));
            const bool wrote = fwrite(header, 1, sizeof(header), f) == sizeof(header) &&
                               fwrite(gGrab.data(), sizeof(short), gGrab.size(), f) == gGrab.size();
            const int closed = fclose(f);
            if (!wrote || closed != 0) { err = "audiorecord: no pude escribir " + output; return false; }
            printf("      [audiograbar] -> %s\n", output.c_str());
        }
        return true;
    }

    // ---- songwav <cancion.w3dsong> <banco.w3dbank | -> <salida.wav> [segundos] : la cancion tocada por el SINTETIZADOR
    //      (W3dSynth) a un WAV, sin el juego ni el dispositivo. Con un banco suena con sus instrumentos (la misma cancion
    //      "NES" o "Sega Genesis"); con "-", con los suyos. Sin segundos: una vuelta (sin costura, la cola del final
    //      suena al empezar). Escribe el WAV y dice su largo y su pico ----
    if (cmd == "songwav") {
        using namespace w3dEngine;
        std::string song, bank, out; float secs = 0.0f; ss >> song >> bank >> out >> secs;
        if (song.empty() || bank.empty() || out.empty()) { err = "songwav: <cancion> <banco|-> <salida.wav> [segundos]"; return false; }
        W3dSong* s = W3dSongLoad(song.c_str());
        if (!s) { err = "songwav: no pude cargar la cancion '" + song + "'"; return false; }
        W3dBank* b = 0;
        if (bank != "-") {
            b = W3dBankLoad(bank.c_str());
            if (!b) { W3dSongFree(s); err = "songwav: no pude cargar el banco '" + bank + "'"; return false; }
        }
        const bool ok = W3dSongRenderWav(s, b, out.c_str(), secs, 44100);
        W3dBankFree(b);
        W3dSongFree(s);
        if (!ok) { err = "songwav: no pude escribir '" + out + "'"; return false; }
        // el pico y el largo, para las pruebas (un WAV mudo o saturado se ve aca)
        FILE* f = fopen(out.c_str(), "rb");
        long frames = 0; int peak = 0;
        if (f) {
            fseek(f, 44, SEEK_SET);
            short buf[2048]; size_t n;
            while ((n = fread(buf, 2, 2048, f)) > 0) {
                for (size_t i = 0; i < n; i++) { const int a = buf[i] < 0 ? -buf[i] : buf[i]; if (a > peak) peak = a; }
                frames += (long)n / 2;
            }
            fclose(f);
        }
        printf("      [songwav] %s: %.1f s, pico %.2f\n", out.c_str(), frames / 44100.0, peak / 32767.0);
        if (peak == 0) { err = "songwav: el WAV salio MUDO"; return false; }
        return true;
    }

    // ---- childof <objeto> [clip frame]: el objeto con Child Of a un HUESO, en el clip/frame dados. Verifica que su
    //      mundo sea exactamente world(armature) * poseWorld(hueso) * inversa * local, e imprime su posicion de mundo
    //      (para comparar evaluadores). ----
    // ---- frame N: pone el playhead en N (el editor evalua la pose / las curvas en ese frame al dibujar) ----
    // ---- sound <sub>: el OBJETO SONIDO (objects/Sound.h). Subcomandos (los que comprueban ASERTAN):
    //        sonido nuevo <archivo> [x y z] crea uno (activo y seleccionado)
    //        sonido set <campo> <valor> inicio clipStart clipEnd volumen tono reverb paneo radio alcance
    //                                         (numeros) | bucle posicional activo (0/1) | archivo <ruta>
    //        sonido tick corre el tick del editor (el del main loop)
    //        sonido suena <0|1> ASERTA que su voz suena (1) o no (0)
    //        sonido pos <seg> [tol] ASERTA la posicion de su voz (segundos del archivo; tol 0.05)
    //        sonido dur <seg> [tol] ASERTA la duracion del tramo en la escena
    //        sonido onda ASERTA que hay forma de onda (la textura del timeline)
    //        sonido info informa
    if (cmd == "sound") {
        std::string sub; ss >> sub;
        if (sub == "new") {
            std::string a; float px = 0, py = 0, pz = 0; ss >> a >> px >> py >> pz;
            Sound* so = new Sound(NULL, Vector3(px, py, pz));
            so->file = a;
            DeselectAll(); so->Select();
            return true;
        }
        Sound* so = (ActiveObj && ActiveObj->getType() == ObjectType::sound) ? (Sound*)ActiveObj : NULL;
        if (!so) { err = "sound: el activo no es un Sonido"; return false; }
        extern float W3dSoundVoicePos(int);
        if (sub == "set") {
            std::string c; ss >> c;
            if (c == "file") { ss >> so->file; return true; }
            float v = 0; ss >> v;
            if (c == "start") so->start = v; else if (c == "clipStart") so->clipStart = v; else if (c == "clipEnd") so->clipEnd = v;
            else if (c == "volume") so->volume = v; else if (c == "pitch") so->tone = v; else if (c == "reverb") so->reverb = v;
            else if (c == "pan") so->pan = v; else if (c == "radius") so->radius = v; else if (c == "range") so->range = v;
            else if (c == "loop") so->loop = v != 0; else if (c == "positional") so->positional = v != 0; else if (c == "active") so->active = v != 0;
            else { err = "sound set: campo desconocido " + c; return false; }
            return true;
        }
        if (sub == "tick") { W3dSoundsTickEditor(); return true; }
        if (sub == "frame") {   // ASERTA el frame del timeline (el reloj del audio lo lleva): sonido frame <f> [tol]
            int e = 1, tol = 0; ss >> e >> tol;
            printf("      [sonido] frame=%d (esperado %d +-%d)\n", CurrentFrame, e, tol);
            if (CurrentFrame < e - tol || CurrentFrame > e + tol) { err = "sound: el timeline no va con el audio"; return false; }
            return true;
        }
        // 'sound cortar': la TIJERA del timeline en el frame actual sobre el sonido activo (quedan dos: el original termina
        // en el corte y la copia arranca ahi) + el Ctrl+Z, que tiene que dejar uno solo como estaba
        if (sub == "cut") {
            struct VK { static ViewportBase* Find(ViewportBase* n) { if (!n) return NULL; if (n->isLeaf()) return n->ViewportKind() == 5 ? n : NULL;
                            ViewportBase* a = Find(((ViewportColumn*)n)->childA); if (a) return a; return Find(((ViewportColumn*)n)->childB); } };
            Timeline* t = (Timeline*)VK::Find(rootViewport);
            if (!t) { err = "sound cortar: no hay timeline"; return false; }
            if (rootViewport) rootViewport->Render();
            t->BuildDopeRows();
            Sound* s0 = (ActiveObj && ActiveObj->getType() == ObjectType::sound) ? (Sound*)ActiveObj : NULL;
            if (!s0) { err = "sound cortar: el activo no es un sonido"; return false; }
            const float start0 = s0->start, ri0 = s0->clipStart, rf0 = s0->clipEnd, dur = s0->DurationFile();
            if (!t->StripCut()) { err = "sound cortar: la tijera no corto (el frame cae fuera del sonido?)"; return false; }
            Sound* c = (ActiveObj && ActiveObj->getType() == ObjectType::sound && ActiveObj != s0) ? (Sound*)ActiveObj : NULL;
            if (!c) { err = "sound cortar: no quedo la copia como activa"; return false; }
            printf("      [cortar] original: inicio %.3f tramo %.3f..%.3f | copia: inicio %.3f tramo %.3f..%.3f\n",
                   s0->start, s0->clipStart, dur - s0->clipEnd, c->start, c->clipStart, dur - c->clipEnd);
            const float endOrig = s0->start + (dur - s0->clipStart - s0->clipEnd);
            if (fabsf(endOrig - c->start) > 1e-3f || fabsf((dur - s0->clipEnd) - c->clipStart) > 1e-3f || fabsf(c->clipEnd - rf0) > 1e-4f) {
                err = "sound cortar: los dos pedazos no empalman"; return false; }
            UndoUndo();
            if (fabsf(s0->start - start0) > 1e-5f || fabsf(s0->clipStart - ri0) > 1e-5f || fabsf(s0->clipEnd - rf0) > 1e-5f) {
                err = "sound cortar: el Ctrl+Z no dejo el original como estaba"; return false; }
            printf("      [cortar] Ctrl+Z: el original vuelve a %.3f..%.3f\n", s0->clipStart, dur - s0->clipEnd);
            return true;
        }
        if (sub == "strip") {   // el MOUSE sobre la tira del primer timeline: hover de las puntas, recortar / mover con Ctrl, undo
            struct VK { static ViewportBase* Find(ViewportBase* n) { if (!n) return NULL; if (n->isLeaf()) return n->ViewportKind() == 5 ? n : NULL;
                            ViewportBase* a = Find(((ViewportColumn*)n)->childA); if (a) return a; return Find(((ViewportColumn*)n)->childB); } };
            Timeline* t = (Timeline*)VK::Find(rootViewport);
            if (!t) { err = "sound tira: no hay timeline"; return false; }
            if (rootViewport) rootViewport->Render();
            extern bool W3dScriptStripTest(Timeline*, std::string&);
            return W3dScriptStripTest(t, err);
        }
        if (sub == "panel") {   // TILDA / destilda "Posicional (3D)" como la casilla (su onChange) y ASERTA las filas del 3D
            Properties* P = ScriptProps();
            if (!P || !P->propSoundPos || !P->propSoundRange) { err = "sound panel: sin la tarjeta"; return false; }
            P->RefreshTargetProperties();
            so->positional = !so->positional;
            if (P->propSoundPos->onChange) P->propSoundPos->onChange();
            const bool rows = P->propSoundRange->value != NULL && P->propSoundRadius->value != NULL;
            printf("      [sonido] posicional=%d filas del 3D=%d paneo=%d\n", so->positional ? 1 : 0, rows ? 1 : 0, P->propSoundPan->value ? 1 : 0);
            if (rows != so->positional || (P->propSoundPan->value != NULL) == so->positional) { err = "sound panel: las filas no siguen al tilde"; return false; }
            return true;
        }
        if (sub == "view") {   // el ZOOM de los timelines del layout: sonido vista <px por frame> <frame a la izquierda>
            float z = 1.0f, f0 = 0.0f; ss >> z >> f0;
            struct VK { static void All(ViewportBase* n, std::vector<ViewportBase*>& o) { if (!n) return;
                            if (n->isLeaf()) { if (n->ViewportKind() == 5) o.push_back(n); return; }
                            All(((ViewportColumn*)n)->childA, o); All(((ViewportColumn*)n)->childB, o); } };
            std::vector<ViewportBase*> tl; VK::All(rootViewport, tl);
            for (size_t i = 0; i < tl.size(); i++) { Timeline* t = (Timeline*)tl[i]; t->ViewApply(z, f0, t->pxPerUnit, t->viewCenterV); }
            return true;
        }
        if (sub == "key") {   // un keyframe del VOLUMEN (el rombo de la tarjeta): sonido key <frame> <volumen>
            int f = 1; float v = 1.0f; ss >> f >> v;
            extern void AnimChannelToggle(Object*, int, int, int);
            CurrentFrame = f; so->volume = v;
            AnimChannelToggle(so, AnimSound, AnimX, f);
            return true;
        }
        if (sub == "lua") {   // los BINDS: un lua propio con los del Sonido y 'obj' = el activo
            std::string code; std::getline(ss, code);
            extern void (*W3dSoundLuaHook)(lua_State* L);
            if (!W3dSoundLuaHook) { err = "sound lua: sin binds"; return false; }
            lua_State* L = luaL_newstate(); luaL_openlibs(L);
            W3dSoundLuaHook(L);
            lua_pushlightuserdata(L, (Object*)so); lua_setglobal(L, "obj");
            const bool ok = luaL_dostring(L, code.c_str()) == 0;
            if (!ok) err = std::string("sound lua: ") + lua_tostring(L, -1);
            lua_close(L);
            return ok;
        }
        if (sub == "info") {
            printf("      [sonido] '%s' archivo=%s dur=%.3f tramo=%.3f inicio=%.3f rec=%.3f/%.3f bucle=%d voz=%d pos=%.3f\n",
                   so->name.c_str(), so->file.c_str(), so->DurationFile(), so->DurationInScene(), so->start,
                   so->clipStart, so->clipEnd, so->loop ? 1 : 0, so->voice, W3dSoundVoicePos(so->voice));
            return true;
        }
        if (sub == "plays") {
            int e = 0; ss >> e;
            const bool plays = so->voice > 0 && W3dSoundVoicePos(so->voice) >= 0.0f;
            printf("      [sonido] suena=%d\n", plays ? 1 : 0);
            if (plays != (e != 0)) { err = e ? "sound: no suena" : "sound: suena"; return false; }
            return true;
        }
        if (sub == "pos" || sub == "dur") {
            float e = 0, tol = 0.05f; ss >> e >> tol;
            const float v = (sub == "pos") ? W3dSoundVoicePos(so->voice) : so->DurationInScene();
            printf("      [sonido] %s=%.4f (esperado %.4f)\n", sub.c_str(), v, e);
            if (fabsf(v - e) > tol) { err = "sound: " + sub + " distinto"; return false; }
            return true;
        }
        if (sub == "wave") {
            const unsigned int t = W3dSoundWave(so->file);
            printf("      [sonido] onda tex=%u\n", t);
            if (!t) { err = "sound: sin forma de onda"; return false; }
            return true;
        }
        err = "sound: subcomando desconocido '" + sub + "'"; return false;
    }

    handled = false;
    return false;
}
