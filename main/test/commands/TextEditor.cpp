#include "ViewPorts/TextEdit.h"
#include "ViewPorts/PopUp/NumPad.h"
#include "ViewPorts/Editor2D.h"
#include "WhiskUI/io/TextCarets.h"
#include "Helpers.h"
#include "WhiskUI/objects/Text2D.h"
#include "WhiskUI/objects/UI.h"
#include "config/W3dProfile.h"
#include "WhiskUI/widgets/PopupMenu.h"
#include "ViewPorts/PopUp/ConfirmPopup.h"
#include "ViewPorts/PopUp/FindPopup.h"
#include "script/W3dScript.h"
#include <filesystem>
#include "w3dFilesystem.h"
#include "W3dLang.h"
#include <cmath>
#include "objects/Objects.h"
#include "objects/Mesh.h"
#include "render/RayTracer.h"
#include "render/RenderOptions.h"
#include "ViewPorts/LayoutInput.h"
#include "WhiskUI/Propieties/GroupPropertie.h"
#include "ViewPorts/Properties.h"
#include "ViewPorts/ViewPort3D.h"
#include "ViewPorts/Timeline.h"
#include "ViewPorts/PopUp/PopUpBase.h"
#include "ViewPorts/IDE.h"
#include "w3dTexture.h"
#include "io/W3dZip.h"
#include "base/W3dConfig.h"
#include "io/W3dContainer.h"
#include "io/ProjectResources.h"
#include "WhiskUI/Propieties/PropertieBase.h"
#include "objects/Empty.h"
#include <SDL2/SDL.h>
#include "objects/ObjectMode.h"
#include "Undo.h"
#include "variables.h"
#include <cstdio>

bool ScriptTextEditorCmd(const std::string& cmd, std::istringstream& ss, std::string& err, bool& handled) {
    handled = true;
    // ============================================================================
    //  idelua <proyecto origen> <carpeta scratch> : EL IDE GUARDA EL .lua A SU ENTRADA.
    //
    //  Con el proyecto v4 los scripts viven ADENTRO del .w3d y su "ruta" en memoria
    //  es un NOMBRE DE ENTRADA ("scripts/menu.lua"). El IDE hacia fopen sobre eso,
    //  o sea que creaba una carpeta scripts/ RELATIVA AL DIRECTORIO ACTUAL (al lado
    //  del binario del editor) y el cambio no llegaba nunca al proyecto: se perdia
    //  entero al cerrar. Este test fija las tres cosas:
    //    1) el colector de scripts sale del contenedor y NO de escanear content/;
    //    2) guardar desde el IDE no escribe NINGUN archivo suelto, y lo guardado se
    //       lee en caliente por ReadFileBytes (lo ve el resto del editor);
    //    3) al guardar el proyecto, el .w3d nuevo lleva los bytes EDITADOS y no los
    //       del zip viejo (que es el reenvasado byte a byte que hace el guardado).
    // ============================================================================
    if (cmd == "worldtextfocus") {
        rootViewport->Render();
        Viewport3D* view = Viewport3DActive;
        if (!view) { err = "missing 3D view"; return false; }
        Empty* parent = new Empty(NULL, Vector3(6, -4, 3));
        parent->SetRotEuler(Vector3(10, -17, 5));
        parent->scale = Vector3(1.5f, 0.6f, 1.2f);
        Text2D* text = new Text2D(parent, Vector3(-2, 3, 1));
        text->size = 1.0f;
        text->depth = 0.8f;
        text->SetRotEuler(Vector3(3, 24, -14));
        text->scale = Vector3(-0.8f, 1.3f, 1.0f);
        DeselectAll();
        text->Select();
        for (int solid = 0; solid <= 1; ++solid) {
            text->solid = solid != 0;
            text->alignH = solid ? 0 : 2;
            text->alignV = solid ? 2 : 0;
            text->text = "Whisk3D con una linea larga\ny otra corta";
            for (int ortho = 0; ortho <= 1; ++ortho) {
                view->orthographic = ortho != 0;
                view->FocusObject();
                Mesh* mesh = text->Geometry(false);
                if (!mesh || !mesh->aabbOk) { err = "missing glyph bounds"; return false; }
                const Vector3 center = text->LocalToWorld((mesh->aabbMin + mesh->aabbMax) * 0.5f);
                if ((view->pivot - center).Length() > 0.001f) { err = "view missed glyph center"; return false; }
                for (int v = 0; v < mesh->vertexSize; ++v) {
                    const float* p = &mesh->vertex[v * 3];
                    float x, y;
                    if (!view->ProjectPoint(text->LocalToWorld(Vector3(p[0],p[1],p[2])), x, y) ||
                        x < 0 || y < 0 || x > view->width || y > view->height) {
                        err = "framed glyph outside viewport"; return false;
                    }
                }
            }
            const float longDistance = view->orbitDistance;
            text->text = "i";
            view->FocusObject();
            if (view->orbitDistance >= longDistance * 0.5f) { err = "stale text focus after edit"; return false; }
        }
        text->text.clear();
        view->FocusObject();
        if ((view->pivot - text->GetGlobalPosition()).Length() > 0.001f || text->FocusRadius() != 0) {
            err = "empty text focus"; return false;
        }
        return true;
    }
    if(cmd=="worldtexttest") {
        std::string destination; ss>>destination;
        if(destination.empty()) { err="worldtexttest <scratch.w3d>"; return false; }
        extern void AddWorldText(); extern bool SaveW3D(const std::string&);
        extern void OpenProjectNow(const std::string&);
        extern std::vector<AnimProperty>& ActiveCurves(Object*);
        AddWorldText();
        Text2D* t=static_cast<Text2D*>(ActiveObj);
        Properties* textPanel=ScriptProps();
        if(!textPanel) {err="missing text properties panel";return false;}
        textPanel->RefreshTargetProperties();
        if(textPanel->propT2dColor->Selectable() || !textPanel->propT2dPal->hidden) {
            err="solid text exposes a separate tint";return false;
        }
        textPanel->activeTab = 2;
        textPanel->UpdateTabs();
        PropButton* picker = static_cast<PropButton*>(textPanel->propMaterial->properties.front());
        if (!textPanel->BarTabs[2]->visible || textPanel->BarTabs[2]->icon != (int)IconType::material ||
            !textPanel->propMaterial->visible || textPanel->propText2D->visible || textPanel->propMeshParts->visible ||
            !textPanel->propListLayersMat->hidden || picker->hidden || picker->button->text != T("Default")) {
            err="solid text must show a single default material in the material tab"; return false;
        }
        auto pickMaterial = [picker](const std::string& name) {
            picker->EditPropertie();
            PopupMenu* menu = OpenMenu;
            if (!menu) return false;
            for (size_t i=0; i<menu->items.size(); ++i) {
                if (menu->items[i]->text != name) continue;
                int id = menu->items[i]->id;
                menu->Close();
                return menu->Run(id);
            }
            menu->Close();
            return false;
        };
        if (!pickMaterial(T("New Material")) || !t->material) {err="create text material"; return false;}
        Material* created = t->material;
        const std::string materialName = created->name;
        W3dResourceItem item;
        if (!W3dViewRecInfo(W3D_VIEW_MATERIALS, materialName, &item) || item.users != 1) {
            err="text material counted as unused"; return false;
        }
        if (picker->button->text != materialName || textPanel->propMatChk[1]->value != &created->transparent) {
            err="text material editor binding"; return false;
        }
        if (W3dViewRecDelete(W3D_VIEW_MATERIALS, materialName, NULL) ||
            !W3dViewRecDeleteForced(W3D_VIEW_MATERIALS, materialName, NULL) || t->material) {
            err="removing a material used only by text"; return false;
        }
        UndoUndo();
        if (t->material != created) {err="restore removed text material"; return false;}
        textPanel->Rebind();
        textPanel->propMatChk[1]->EditPropertie();
        const bool transparent = created->transparent;
        if (!pickMaterial(T("Default")) || t->material || picker->button->text != T("Default")) {
            err="restore default text material"; return false;
        }
        UndoUndo();
        if (t->material != created || picker->button->text != materialName) {err="undo text material"; return false;}
        UndoRedo();
        if (t->material || !pickMaterial(materialName) || t->material != created ||
            t->Geometry(false)->materialsGroup.front().material != created) {err="reuse existing text material"; return false;}
        textPanel->activeTab = 3;
        textPanel->UpdateTabs();
        if (!textPanel->BarTabs[3]->visible || textPanel->BarTabs[3]->icon != (int)IconType::textLetter ||
            !textPanel->propText2D->visible || textPanel->propMaterial->visible) {err="text data tab"; return false;}
        t->solid=false;
        textPanel->RefreshTargetProperties();
        textPanel->activeTab = 2;
        textPanel->UpdateTabs();
        if (textPanel->BarTabs[2]->visible || textPanel->activeTab != 3 || !textPanel->propText2D->visible) {
            err="world sprite text tab"; return false;
        }
        if(textPanel->propT2dColor->value!=t->color || !textPanel->propT2dPal->hidden) {
            err="world sprite tint";return false;
        }
        t->solid=true;
        textPanel->RefreshTargetProperties();
        if(textPanel->propT2dColor->value) {err="sprite tint visible after switching back to solid";return false;}
        t->SetNameObj("TextTest"); t->text="O";
        Mesh* coarse=t->Geometry(false); Mesh* fine=t->Geometry(true);
        if(!coarse || !fine || coarse==fine || fine->facesSize<=coarse->facesSize || coarse!=t->Geometry(false)) {
            err="preview/render resolution or geometry cache"; return false;
        }
        rootViewport->Render();
        ViewportBase* previous=Viewport3DActive;
        viewPortActive=previous;
        if(!previous || !LayoutToggleEditMode() || viewPortActive!=previous || previous->ViewportKind()!=1) {
            err="text editing must keep the 3D viewport";return false;
        }
        IDE* editor=TextEditBuffer(previous);
        if(!editor){err="inline text buffer";return false;}
        editor->SelectAll(); IDETextText("Línea");
        editor->Enter(); IDETextText("dos");
        if(t->text!="Línea\ndos") { err="live multiline editing"; return false; }
        const std::vector<TextCaret>& stops=WorldTextCarets(*t);
        if(stops.size()!=10 || stops.back().offset!=t->text.size() || stops.back().row!=1) {
            err="UTF-8 and multiline caret layout";return false;
        }
        QwertyOpenIDE(editor);
        if(!PopUpActive || !PopUpActive->IsKeyboard() || viewPortActive!=previous || TextEditBuffer(previous)!=editor) {
            err="virtual keyboard changed the viewport";return false;
        }
        PopUpActive->Close();
        IDEKeyboardCapture(W3dK_ESCAPE,false);
        if(viewPortActive!=previous || TextEditBuffer(previous)) {err="exit text editing";return false;}
        if(!W3dContainerEnsure() || !W3dContainerWriteEntry("scripts/text-test.lua","-- test",7)) {err="text test script";return false;}
        t->scriptData=new W3dScriptData(); W3dScriptEntry game; game.path="scripts/text-test.lua"; t->scriptData->scripts.push_back(game);
        if(!W3dScriptLoad(t)) {err=W3dScriptLastError();return false;}
        if(!W3dScriptRun(t,"setText(self(),'Uno'); setTextStyle(self(),{bold=true, italic=true, spacing=1.25, depth=0.3}); assert(getText(self())=='Uno')",err)) return false;
        W3dScriptUnloadAll();
        textPanel->activeTab = 3;
        textPanel->propText2D->open = true;
        textPanel->UpdateTabs();
        textPanel->Resize(textPanel->width, textPanel->height);
        const auto seek = [](int frame) { CurrentFrame = frame; ApplyAnimationObjects(); };
        const auto keyText = [&](int frame, const std::string& value, bool contextMenu) {
            seek(frame);
            textPanel->RefreshTargetProperties();
            PropText* row = textPanel->propT2dText;
            const int right = textPanel->x + textPanel->PosX + borderGS + textPanel->propText2D->width - bordersGS;
            const int x = right - textPanel->propText2D->keyBtnCol / 2;
            for (int y = textPanel->y; y < textPanel->y + textPanel->height; ++y) {
                if (textPanel->PropInPoint(x, y) != row) continue;
                row->EditPropertie();
                row->field.SelectAll();
                row->field.InsertText(value);
                if (contextMenu) {
                    g_activeTextField = NULL;
                    TextFieldContinueFocus();
                    if (!textPanel->MenuContext(x, y) || !OpenMenu) return false;
                    PopupMenu* menu = OpenMenu;
                    int insert = -1;
                    for (size_t m=0; m<menu->items.size(); ++m)
                        if (menu->items[m]->text == T("Insert Keyframe")) insert = menu->items[m]->id;
                    menu->Close();
                    if (insert < 0 || !menu->Run(insert)) return false;
                } else textPanel->ClickIn(x, y);
                return W3dKeyframeState(AnimText, AnimX) == 2;
            }
            return false;
        };
        if (!keyText(1, "Uno", false) || !keyText(10, "Dos", false) || !keyText(10, "Última frase", true)) { err="text property diamond"; return false; }
        seek(9);
        if (t->text != "Uno") { err="text before second key"; return false; }
        seek(10);
        if (t->text != "Última frase") { err="text on second key"; return false; }
        AnimProperty& channel = ActiveCurves(t).back();
        if (channel.Property != AnimText || channel.keyframes.size() != 2 ||
            channel.keyframes.Interp(0) != KfConstant || channel.keyframes.Interp(1) != KfConstant) {
            err="text keys must be constant"; return false;
        }
        {
            Timeline timeline;
            timeline.Resize(900, 300);
            timeline.BuildDopeRows();
            int row = -1;
            for (size_t i = 0; i < timeline.dopeRows.size(); ++i)
                if (timeline.dopeRows[i].propId == AnimText) row = (int)i;
            if (row < 0) { err = "text keys missing in timeline"; return false; }
            timeline.DopeSegmentPick(row, 0, false);
            PopupMenu interpolationMenu;
            timeline.BuildMenuInterp(&interpolationMenu);
            if (interpolationMenu.items.size() != 1 || interpolationMenu.items[0]->text != T("Constant")) {
                err = "text interpolation menu"; return false;
            }
            timeline.SetInterpolationSel(KfBezier);
            timeline.SetInterpolationSel(KfLinear);
            if (channel.keyframes.Interp(0) != KfConstant || channel.keyframes.Interp(1) != KfConstant) {
                err = "timeline changed text interpolation"; return false;
            }
        }
        t->ApplyTextKey(channel, 9.99f);
        if (t->text != "Uno") { err="text must hold between keys"; return false; }
        if(!SaveW3D(destination)) {err="save world text";return false;}
        OpenProjectNow(destination);
        const std::vector<Object*>& texts=W3dLiveOfType(ObjectType::text2d);
        t=NULL;
        for(size_t i=0;i<texts.size();++i) if(texts[i]->name=="TextTest") t=static_cast<Text2D*>(texts[i]);
        if(!t || !t->solid || !t->bold || !t->italic || t->spacing!=1.25f || t->textValues.size()!=3 ||
           !t->Geometry(false)) {err="world text round trip";return false;}
        if (!t->material || t->material->name != materialName || t->material->transparent != transparent ||
            t->Geometry(true)->materialsGroup.front().material != t->material) {err="saved text material"; return false;}
        std::vector<AnimProperty>& props=ActiveCurves(t);
        seek(10);
        if (t->text != "Última frase") { err="last saved text key"; return false; }
        seek(1);
        if (t->text != "Uno") { err="first saved text key"; return false; }
        W3dApplyCurvesGame(t, props, 10.0f);
        if (t->text != "Última frase") { err="text key in game"; return false; }
        W3dApplyCurvesGame(t, props, 9.99f);
        if (t->text != "Uno") { err="subframe text in game"; return false; }
        DeselectAll();t->Select();
        if(!LayoutConvertCurveToMesh() || !ActiveObj || ActiveObj->getType()!=ObjectType::mesh) {err="solid conversion";return false;}
        AddWorldText(); t=static_cast<Text2D*>(ActiveObj); t->solid=false;
        if(!t->Geometry(false) || !LayoutConvertCurveToMesh()) {err="sprite conversion";return false;}
        UI* canvas=new UI(NULL,Vector3()); Text2D* overlay=new Text2D(canvas);
        if(!overlay->InCanvas() || overlay->Geometry(false)) {err="canvas text must draw once";return false;}
        DeselectAll();overlay->Select();
        textPanel=ScriptProps();
        textPanel->RefreshTargetProperties();
        if(textPanel->propT2dPal->hidden || textPanel->propT2dColor->value!=overlay->color ||
           textPanel->propT2dColor->palRef!=&overlay->palColor) {err="canvas text color and palette";return false;}
        rootViewport->Render();
        LayoutChangeViewportType(Viewport3DActive,5);
        if(!viewPortActive || viewPortActive->ViewportKind()!=6) {err="open canvas";return false;}
        Editor2D* ed=static_cast<Editor2D*>(viewPortActive);
        const std::string original=overlay->text;
        canvas->equalScaleEditor=false;canvas->scaleGlobal=1.25f;
        overlay->alignH=1; overlay->rot2d=12;
        if(!LayoutToggleEditMode() || !TextEditBuffer(ed)) {err="enter canvas text editing";return false;}
        TextEditBuffer(ed)->SelectAll(); IDETextText("Oído");
        IDEKeyboardCapture(W3dK_RETURN,false);IDETextText("Radio");
        rootViewport->Render();
        const UI2DPos* placement=NULL;
        for(size_t i=0;i<ed->positions.size();++i) if(ed->positions[i].obj==overlay) placement=&ed->positions[i];
        if(!placement) {err="canvas text layout";return false;}
        std::vector<TextCaret> marks;CanvasTextCarets(*overlay,*placement,ed->lastEsc,marks);
        if(marks.size()!=11 || marks[4].offset!=5 || marks.back().row!=1) {err="canvas caret metrics";return false;}
        const float angle=overlay->rot2d*0.01745329252f;
        int pointX[2],pointY[2];
        for(int i=0;i<2;++i){
            const TextCaret& mark=marks[(size_t)i*3];
            const float dx=mark.x-placement->sx,dy=mark.y+mark.height*0.5f-placement->sy;
            pointX[i]=ed->x+(int)std::floor(placement->sx+std::cos(angle)*dx-std::sin(angle)*dy+0.5f);
            pointY[i]=ed->y+(int)std::floor(placement->sy+std::sin(angle)*dx+std::cos(angle)*dy+0.5f);
        }
        if(!TextEditPress(ed,pointX[0],pointY[0],false,false) ||
           !TextEditMotion(pointX[1],pointY[1]) || !TextEditRelease(false) ||
           TextEditBuffer(ed)->TextSelected()!="Oíd") {err="drag across rotated canvas text";return false;}
        IDETextText("Eco");IDEKeyboardCapture(W3dK_TAB,false);
        if(ed!=viewPortActive || overlay->text!="Ecoo\nRadio" || TextEditBuffer(ed)) {err="replace canvas selection";return false;}
        UndoUndo();if(overlay->text!=original) {err="undo in-place edit";return false;}
        UndoRedo();if(overlay->text!="Ecoo\nRadio"){err="redo in-place edit";return false;}
        if(!LayoutConvertCurveToMesh() || ActiveObj->Parent!=canvas) {err="convert canvas text";return false;}
        return true;
    }
    if (cmd == "idelua") {
        extern std::string w3dPath;
        extern bool SaveW3D(const std::string&);
        extern void OpenProjectNow(const std::string&);
        std::string ori, dst; ss >> ori >> dst;
        if (ori.empty() || dst.empty()) { err = "idelua: uso: idelua <proyecto origen> <carpeta scratch>"; return false; }
        std::error_code ec;
        std::filesystem::remove_all(dst, ec);
        std::filesystem::create_directories(dst, ec);
        for (const auto& it : std::filesystem::directory_iterator(ori, ec)) {
            if (!it.is_regular_file()) continue;
            std::string x = it.path().extension().string();
            if (x == ".w3d" || x == ".w3dui" || x == ".lua" || x == ".png")
                std::filesystem::copy_file(it.path(), std::filesystem::path(dst) / it.path().filename(), ec);
        }
        if (std::filesystem::exists(std::filesystem::path(ori) / "content"))
            std::filesystem::copy(std::filesystem::path(ori) / "content",
                                  std::filesystem::path(dst) / "content",
                                  std::filesystem::copy_options::recursive, ec);
        const std::string proj = dst + "/whiskpaddle.w3d";
        if (!w3dFileSystem::FileExists(proj)) { err = "idelua: la copia scratch no tiene whiskpaddle.w3d"; return false; }
        OpenProjectNow(proj);
        if (!SaveW3D(proj)) { err = "idelua: fallo la migracion a v4"; return false; }
        OpenProjectNow(proj);
        if (!W3dContainerHasMounted()) { err = "idelua: el proyecto migrado no monto"; return false; }
        bool ok = true;

        // 1) el colector: TODO nombre de entrada, nada de rutas de content/
        std::vector<std::string> paths;
        IDECollectScripts(&paths);
        int fromEntry = 0, fromContent = 0;
        for (size_t i = 0; i < paths.size(); i++) {
            if (W3dIsEntryName(paths[i])) fromEntry++;
            if (paths[i].find("content/") != std::string::npos) fromContent++;
        }
        printf("      [idelua] scripts del proyecto: %d (entradas=%d de contenido/=%d) %s\n",
               (int)paths.size(), fromEntry, fromContent,
               (!paths.empty() && fromEntry == (int)paths.size() && fromContent == 0) ? "OK" : "<-- MAL");
        if (paths.empty() || fromEntry != (int)paths.size() || fromContent != 0) ok = false;

        // 2) GUARDAR desde el IDE: al overlay, no al disco
        const std::string entry = paths.empty() ? std::string("scripts/menu.lua") : paths[0];
        const std::string newText = "-- editado por el IDE\nlocal mark = 424242\n";
        {
            IDE* ide = new IDE();
            ide->x = 0; ide->y = 0; ide->Resize(900, 600);
            ide->file = entry;
            ide->SetText(newText);
            bool saved = ide->Save();
            bool clean = !ide->dirty;
            delete ide;
            // NADA de archivos sueltos: ni al lado del proyecto ni relativo al cwd.
            // OJO: se pregunta al DISCO (std::filesystem) y no por w3dFileSystem,
            // que resuelve el nombre de entrada contra el contenedor montado y por
            // eso siempre diria que si.
            bool looseProj = std::filesystem::exists(dst + "/" + entry, ec);
            bool looseCwd  = std::filesystem::exists(entry, ec);
            std::vector<unsigned char> d;
            bool inHot = w3dFileSystem::ReadFileBytes(entry, d) &&
                              std::string(d.begin(), d.end()) == newText;
            printf("      [idelua] guardar '%s': ok=%d limpio=%d | sueltos (proy=%d cwd=%d, esperado 0/0) | "
                   "se lee en caliente=%d %s\n",
                   entry.c_str(), saved ? 1 : 0, clean ? 1 : 0,
                   looseProj ? 1 : 0, looseCwd ? 1 : 0, inHot ? 1 : 0,
                   (saved && clean && !looseProj && !looseCwd && inHot) ? "OK" : "<-- MAL");
            if (!saved || !clean || looseProj || looseCwd || !inHot) ok = false;
        }

        // 3) el guardado del proyecto HORNEA lo editado (no reenvasa el zip viejo)
        if (!SaveW3D(proj)) { err = "idelua: fallo el guardado tras editar el script"; return false; }
        {
            std::vector<W3dZipEntry> z;
            bool zipOk = W3dZipRead(proj, &z);
            bool bake = false;
            for (size_t i = 0; i < z.size(); i++)
                if (z[i].name == entry)
                    bake = (std::string(z[i].data.begin(), z[i].data.end()) == newText);
            printf("      [idelua] el .w3d guardado lleva los bytes editados: %s\n",
                   (zipOk && bake) ? "OK" : "<-- MAL (guardar tiraba lo que el IDE escribio)");
            if (!zipOk || !bake) ok = false;
        }
        if (!ok) { err = "idelua: el IDE no guarda a su entrada del contenedor"; return false; }
        printf("      [idelua] OK (colector desde el contenedor, guardado a la entrada, horneado al guardar)\n");
        return true;
    }

    // ---- idetest : el viewport IDE (editor de texto lua) HEADLESS. Con un proyecto
    //      abierto (abrirw3d whiskpaddle antes) ejercita: el colector/selector de
    //      scripts (el ctor abre el PRIMERO), la edicion del buffer por API (insertar/
    //      borrar/enter), seleccion + copy/cut/paste (clipboard simulado), el undo
    //      agrupado, el GUARDADO ATOMICO verificado contra el disco, el lexer (linea
    //      con keyword + string + numero + comentario), la barra por ROLES con el
    //      camino REAL del click (LayoutClickBarIDE abre el selector y marca el
    //      abierto) y el round-trip del LAYOUT (guardar .w3d con un IDE y reabrirlo). ----
    // ---- ideutf8 : el editor de scripts con letras de mas de un byte (n~, acentos). Se tipean, el cursor salta la
    //      letra ENTERA, Backspace/Supr borran la letra entera, arriba/abajo conserva la columna en pantalla y pegar
    //      las deja pasar (antes el editor descartaba todo lo que no fuera ASCII) ----
    if (cmd == "ideutf8") {
        IDE* ide = new IDE();
        ide->x = 0; ide->y = 0; ide->Resize(900, 600);
        bool ok = true;
        #define IDEUTF8_SHOW(cond, that) do { const bool _c = (cond); printf("      [ideutf8] %-46s %s\n", that, _c ? "OK" : "MAL"); if (!_c) ok = false; } while (0)
        ide->SetText("a\nb");
        ide->CursorA(0, 1, false);
        ide->TextTyped("\xc3\xb1");                         // n~ (UTF-8)
        IDEUTF8_SHOW(ide->GetText() == "a\xc3\xb1\nb" && ide->curCol == 3, "tipear la n~ (2 bytes, el cursor despues)");
        ide->TextTyped("\xc3\xb3");                         // o con acento
        ide->MoveCursor(0, -1, false);
        IDEUTF8_SHOW(ide->curCol == 3, "flecha izquierda salta la letra entera");
        ide->Backspace();                                       // borra la n~ entera
        IDEUTF8_SHOW(ide->GetText() == "a\xc3\xb3\nb" && ide->curCol == 1, "Backspace borra la letra entera");
        ide->DelForward();                                      // borra la o con acento entera
        IDEUTF8_SHOW(ide->GetText() == "a\nb", "Supr borra la letra entera");
        ide->SetText("\xc3\xb1" "and" "\xc3\xba" "\nabcdef");             // "n~andu'" / "abcdef"
        ide->CursorA(0, 0, false);
        for (int k = 0; k < 3; k++) ide->MoveCursor(0, +1, false);   // 3 letras: n~, a, n
        IDEUTF8_SHOW(ide->curCol == 4, "tres flechas = tres letras (4 bytes)");
        ide->MoveCursor(+1, 0, false);
        IDEUTF8_SHOW(ide->curLin == 1 && ide->curCol == 3, "abajo conserva la columna en pantalla");
        ide->SetText("");
        ide->InsertText("a\xc3\xb1o\tz");                      // lo que pega Pegar (ya filtrado)
        IDEUTF8_SHOW(ide->GetText() == "a\xc3\xb1o    z", "insertar texto con n~ (el tab pasa a 4 espacios)");
        ide->SetText("x");
        ide->CursorA(0, 1, false);
        ide->TextTyped("\x01\xc2\xbfqu\xc3\xa9?");             // un caracter de control + "?que'?" invertido
        IDEUTF8_SHOW(ide->GetText() == "x\xc2\xbfqu\xc3\xa9?", "los de control se descartan, los acentos no");
        #undef IDEUTF8_SHOW
        delete ide;
        if (!ok) { err = "ideutf8: el editor no maneja bien las letras UTF-8"; return false; }
        return true;
    }
    // ---- idetab : el TAB del editor de scripts como en los editores de codigo (tope de 4, sangria de varias lineas,
    //      Shift+Tab, Backspace por nivel dentro de la sangria) ----
    if (cmd == "idetab") {
        IDE* ide = new IDE();
        ide->x = 0; ide->y = 0; ide->Resize(900, 600);
        bool ok = true;
        #define IDETAB_SHOW(cond, that) do { const bool _c = (cond); printf("      [idetab] %-50s %s\n", that, _c ? "OK" : "MAL"); if (!_c) ok = false; } while (0)
        ide->SetText("ab"); ide->CursorA(0, 2, false); ide->TabKey(false);
        IDETAB_SHOW(ide->GetText() == "ab  " && ide->curCol == 4, "Tab completa hasta el tope de 4");
        ide->SetText("a\nb\n\nc"); ide->CursorA(0, 0, false); ide->CursorA(3, 1, true); ide->TabKey(false);
        IDETAB_SHOW(ide->GetText() == "    a\n    b\n\n    c", "Tab con varias lineas: un nivel mas (las vacias no)");
        ide->TabKey(true);
        IDETAB_SHOW(ide->GetText() == "a\nb\n\nc", "Shift+Tab lo saca");
        ide->SetText("      x"); ide->CursorA(0, 7, false); ide->TabKey(true);
        IDETAB_SHOW(ide->GetText() == "    x" && ide->curCol == 5, "Shift+Tab en una linea: hasta el tope anterior");
        ide->SetText("      x"); ide->CursorA(0, 6, false); ide->Backspace();
        IDETAB_SHOW(ide->GetText() == "    x", "Backspace en la sangria borra hasta el tope");
        ide->Backspace();
        IDETAB_SHOW(ide->GetText() == "x", "otro Backspace: un nivel entero");
        ide->SetText("ab x"); ide->CursorA(0, 4, false); ide->Backspace();
        IDETAB_SHOW(ide->GetText() == "ab ", "fuera de la sangria borra una sola letra");
        #undef IDETAB_SHOW
        delete ide;
        if (!ok) { err = "idetab: el tab del editor no quedo como se pidio"; return false; }
        return true;
    }
    // ---- iderefresh : Refresh TRAE el archivo (lo editado con otro editor) y Guardar no pisa lo editado afuera sin
    //      preguntar. Con un .lua externo de verdad en /tmp que se cambia "desde afuera" entre paso y paso. ----
    if (cmd == "iderefresh") {
        const char* path = "/tmp/w3d_prueba_refresh.lua";
        struct F { static void Write(const char* r, const char* t) { FILE* f = fopen(r, "wb"); if (f) { fputs(t, f); fclose(f); } }
                   static std::string Read(const char* r) { std::string o; FILE* f = fopen(r, "rb"); if (f) { char b[256]; size_t n; while ((n = fread(b, 1, sizeof b, f)) > 0) o.append(b, n); fclose(f); } return o; } };
        F::Write(path, "a = 1");
        IDE* ide = new IDE();
        ide->x = 0; ide->y = 0; ide->Resize(900, 600);
        bool ok = true;
        #define IDEREF_SHOW(cond, that) do { const bool _c = (cond); printf("      [iderefresh] %-58s %s\n", that, _c ? "OK" : "MAL"); if (!_c) ok = false; } while (0)
        ide->OpenFile(path);
        F::Write(path, "a = 2");                                    // otro editor lo cambia
        ide->Refresh();
        IDEREF_SHOW(ide->GetText() == "a = 2" && F::Read(path) == "a = 2", "sin cambios locales: trae lo editado afuera");
        ide->CursorA(0, 5, false); ide->InsertText(" -- local");
        F::Write(path, "a = 3");
        ide->Refresh();
        IDEREF_SHOW(PopUpActive == confirmPopup && ide->GetText() == "a = 2 -- local" && F::Read(path) == "a = 3",
                   "con cambios locales: pregunta y no toca nada");
        PopUpActive = NULL;
        ide->Refresh(true);                                            // "Si, descartarlos"
        IDEREF_SHOW(ide->GetText() == "a = 3" && !ide->dirty && F::Read(path) == "a = 3", "confirmado: trae el archivo (no lo pisa)");
        ide->UndoText();
        IDEREF_SHOW(ide->GetText() == "a = 2 -- local", "Ctrl+Z recupera lo local discarded");
        ide->Refresh(true);
        ide->CursorA(0, 5, false); ide->InsertText(" -- mio");
        F::Write(path, "a = 4");                                    // otro editor lo cambia mientras tanto
        const bool saved = ide->Save();
        IDEREF_SHOW(!saved && PopUpActive == confirmPopup && F::Read(path) == "a = 4", "Guardar: si cambio afuera, pregunta antes de pisar");
        PopUpActive = NULL;
        ide->Save(true);                                            // "Si, sobrescribir"
        IDEREF_SHOW(F::Read(path) == "a = 3 -- mio", "confirmado: guarda lo del editor");
        ide->InsertText("!");
        IDEREF_SHOW(ide->Save() && F::Read(path) == "a = 3 -- mio!", "sin cambios afuera: guarda sin preguntar");
        #undef IDEREF_SHOW
        delete ide;
        PopUpActive = NULL;
        if (!ok) { err = "iderefresh: Refresh / Guardar no se comportan como se pidio"; return false; }
        return true;
    }
    // ---- luapropsvars armar | tarjeta <propiedad> | agregar : LAS PROPIEDADES COMO VARIABLES (speed en vez de
    //      property("speed")) y la tarjeta del script que se rearma sola cuando el script cambia.
    //      armar: un vacio "PropVars" con /tmp/w3d_propvars.lua (speed = 120 en ESE objeto); con simplay, el start()
    //      deja en los valores compartidos lo que leyo (los mira sharednum).
    //      tarjeta: la tarjeta del script del objeto activo tiene una fila con ese nombre.
    //      agregar: un IDE abre el script, le agrega "jump = 3" a properties y lo guarda (como el usuario) ----
    if (cmd == "luapropsvars") {
        std::string phase; ss >> phase;
        const char* path = "/tmp/w3d_propvars.lua";
        if (phase == "armar") {
            FILE* f = fopen(path, "wb");
            if (!f) { err = "luapropsvars: no se pudo escribir el script"; return false; }
            fputs("properties = {\n"
                  "  rotate     = true,\n"
                  "  speed      = 90,\n"
                  "  label      = \"caja\",\n"
                  "  difficulty = { \"facil\", \"normal\" },\n"
                  "  goal       = \"object\",\n"
                  "}\n"
                  "function start()\n"
                  "  setShared(\"speed\", speed)                  -- 120: el de este objeto\n"
                  "  setShared(\"fromprop\", property(\"speed\"))   -- lo mismo, por property()\n"
                  "  setShared(\"rotate\", rotate and 1 or 0)\n"
                  "  setShared(\"label\", label == \"caja\" and 1 or 0)\n"
                  "  setShared(\"dif\", difficulty == \"facil\" and 1 or 0)\n"
                  "  setShared(\"goal\", goal == nil and 1 or 0)       -- (un objeto sin elegir: nil)\n"
                  "  setShared(\"nothing\", nothingHere == nil and 1 or 0)\n"
                  "  speed = 5                                   -- una variable del script tapa a la propiedad\n"
                  "  setShared(\"shadow\", speed)\n"
                  "end\n", f);
            fclose(f);
            Empty* e = new Empty(SceneCollection, Vector3(0, 0, 0));
            e->SetNameObj("PropVars");
            e->scriptData = new W3dScriptData();
            W3dScriptEntry en; en.path = path;
            en.refs.push_back(std::make_pair(std::string("speed"), std::string("120")));
            e->scriptData->scripts.push_back(en);
            DeselectAll(); e->Select(); ActiveObj = e;
            g_redraw = true;
            return true;
        }
        if (phase == "tarjeta") {
            std::string name; ss >> name;
            Properties* P = ScriptProps();
            if (!P || !P->propScriptCards[0]) { err = "luapropsvars: sin panel de propiedades"; return false; }
            if (rootViewport) rootViewport->Render();
            GroupPropertie* g = P->propScriptCards[0];
            printf("      [luapropsvars] tarjeta '%s':", g->name.c_str());
            bool has = false;
            for (size_t i = 0; i < g->properties.size(); i++) {
                printf(" %s", g->properties[i]->name.c_str());
                if (g->properties[i]->name == name) has = true;
            }
            printf("\n");
            if (!has) { err = "luapropsvars: la tarjeta del script no tiene '" + name + "'"; return false; }
            return true;
        }
        if (phase == "agregar") {
            IDE* ide = new IDE();
            ide->x = 0; ide->y = 0; ide->Resize(900, 600);
            if (!ide->OpenFile(path)) { delete ide; err = "luapropsvars: el IDE no abrio el script"; return false; }
            ide->CursorA(0, (int)ide->lines[0].size(), false);
            ide->Enter();
            ide->InsertText("jump = 3,");
            const bool saved = ide->Save(true);
            delete ide;
            if (!saved) { err = "luapropsvars: el IDE no guardo"; return false; }
            g_redraw = true;
            return true;
        }
        err = "luapropsvars: armar | tarjeta <propiedad> | agregar"; return false;
    }
    // ---- idelayout texto <codigo con \n> | escribir <texto> | tecla down|up|enter|tab|esc|f12|ctrlspace |
    //      cursor <renglon> <columna> | definicion <renglon> <columna> : maneja el IDE del LAYOUT (el primero) como el
    //      usuario, para mirarlo con uishot (la lista del autocompletado, la ayuda de una funcion) ----
    if (cmd == "idelayout") {
        struct VK { static ViewportBase* Find(ViewportBase* v) { if (!v) return NULL; if (v->isLeaf()) return v->ViewportKind() == 8 ? v : NULL;
                        ViewportBase* a = Find(((ViewportColumn*)v)->childA); return a ? a : Find(((ViewportColumn*)v)->childB); } };
        IDE* ide = (IDE*)VK::Find(rootViewport);
        if (!ide) { err = "idelayout: no hay un IDE en el layout (vpkind <tipo> 7)"; return false; }
        std::string what; ss >> what;
        if (what == "texto") {
            std::string rest; std::getline(ss, rest);
            if (!rest.empty() && rest[0] == ' ') rest.erase(0, 1);
            std::string t;
            for (size_t i = 0; i < rest.size(); i++) {
                if (rest[i] == '\\' && i + 1 < rest.size() && rest[i + 1] == 'n') { t += '\n'; i++; } else t += rest[i];
            }
            ide->SetText(t);
        } else if (what == "escribir") {
            std::string rest; std::getline(ss, rest);
            if (!rest.empty() && rest[0] == ' ') rest.erase(0, 1);
            for (size_t i = 0; i < rest.size(); i++) { char b[2] = { rest[i], 0 }; ide->TextTyped(b); }
        } else if (what == "tecla") {
            std::string k; ss >> k;
            if (k == "ctrlspace") { extern bool LCtrlPressed; LCtrlPressed = true; ide->KeyEditor(W3dK_SPACE, false); LCtrlPressed = false; }
            else {
                const int key = k == "down" ? W3dK_DOWN : k == "up" ? W3dK_UP : k == "enter" ? W3dK_RETURN : k == "tab" ? W3dK_TAB
                              : k == "esc" ? W3dK_ESCAPE : k == "f12" ? W3dK_F12 : -1;
                if (key < 0) { err = "idelayout: tecla desconocida '" + k + "'"; return false; }
                ide->KeyEditor(key, false);
            }
        } else if (what == "cursor" || what == "definicion") {
            int l = 0, c = 0; ss >> l >> c;
            ide->CursorA(l, c, false);
            if (what == "definicion") ide->GoToDefinition(l, c);
        } else { err = "idelayout: texto | escribir | tecla | cursor | definicion"; return false; }
        viewPortActive = ide;   // (la firma de la funcion que se llama se muestra en el IDE enfocado)
        g_redraw = true;
        printf("      [idelayout] %s: renglon %d col %d, lista %s (%d)\n", what.c_str(), ide->curLin, ide->curCol,
               ide->acOpen ? "abierta" : "cerrada", (int)ide->acItems.size());
        return true;
    }
    // ---- idecompletar : el AUTOCOMPLETADO y IR A LA DEFINICION del IDE, headless: escribe letra por letra como el
    //      teclado (TextTyped), elige con las flechas, completa con Enter y busca definiciones. Falla si algo no da ----
    if (cmd == "idecompletar") {
        IDE* ide = new IDE();
        ide->x = 0; ide->y = 0; ide->Resize(900, 600);
        bool ok = true;
        std::string why;
        struct H {
            static void Type(IDE* e, const char* t) { for (const char* p = t; *p; ++p) { char b[2] = { *p, 0 }; e->TextTyped(b); } }
            static int Find(IDE* e, const char* n) { for (size_t i = 0; i < e->acItems.size(); i++) if (e->acItems[i].name == n) return (int)i; return -1; }
            static void Print(IDE* e, const char* label) {
                printf("      [idecompletar] %s:", label);
                for (size_t i = 0; i < e->acItems.size() && i < 6; i++) printf(" %s(%d)", e->acItems[i].name.c_str(), e->acItems[i].kind);
                printf("%s\n", e->acOpen ? "" : " (cerrada)");
            }
        };
        ide->SetText("properties = {\n  rotate = true,\n  speed  = 90,\n}\n\nlocal turned = 0\n\n"
                     "function spin(obj, amount)\n  turned = turned + amount\nend\n\nfunction update(dt)\n  \nend");
        // 1) "setRot" -> la lista con las funciones del motor que empiezan asi, con su ayuda
        ide->CursorA(12, 2, false);
        H::Type(ide, "setRot");
        H::Print(ide, "setRot");
        const int iz = H::Find(ide, "setRotationZ");
        if (!ide->acOpen || iz < 0 || ide->acItems[0].name.compare(0, 6, "setRot") != 0) { ok = false; why += " [setRot sin lista]"; }
        else if (ide->acItems[(size_t)iz].signature.empty()) { ok = false; why += " [setRotationZ sin firma]"; }
        // 2) flechas hasta setRotationZ y Enter: queda escrito
        while (ide->acOpen && ide->acSel != iz && iz >= 0) ide->KeyEditor(W3dK_DOWN, false);
        ide->KeyEditor(W3dK_RETURN, false);
        if (ide->lines[12] != "  setRotationZ" || ide->acOpen) { ok = false; why += " [Enter no completo: '" + ide->lines[12] + "']"; }
        // 3) "(sel" -> self; despues "spe" -> la PROPIEDAD speed primero
        H::Type(ide, "(sel");
        if (H::Find(ide, "self") < 0) { ok = false; why += " [sin self]"; }
        ide->KeyEditor(W3dK_TAB, false);
        H::Type(ide, "(), getRotationZ(self()) + spe");
        H::Print(ide, "spe");
        if (!ide->acOpen || ide->acItems[0].name != "speed" || ide->acItems[0].kind != 3) { ok = false; why += " [speed no es la primera propiedad]"; }
        ide->KeyEditor(W3dK_RETURN, false);
        H::Type(ide, " * dt)");
        if (ide->lines[12] != "  setRotationZ(self(), getRotationZ(self()) + speed * dt)") { ok = false; why += " [renglon: '" + ide->lines[12] + "']"; }
        // 4) "math." -> sus campos; Esc cierra
        ide->Enter(); H::Type(ide, "local f = math.fl");
        H::Print(ide, "math.fl");
        if (H::Find(ide, "floor") < 0) { ok = false; why += " [math.fl sin floor]"; }
        ide->KeyEditor(W3dK_ESCAPE, false);
        if (ide->acOpen) { ok = false; why += " [Esc no cerro]"; }
        // 5) en un comentario no sale nada
        ide->Enter(); H::Type(ide, "-- setRot");
        if (ide->acOpen) { ok = false; why += " [lista en un comentario]"; }
        // 6) IR A LA DEFINICION: una propiedad, una funcion del script, un local, un parametro y una del motor
        struct D { int lin, col, wantLin, wantCol; const char* what; };
        const D defs[] = {
            { 12, 48, 2, 2, "speed (la propiedad)" },
            { 8, 4, 5, 6, "turned (el local)" },
            { 8, 24, 7, 19, "amount (el parametro)" },
        };
        for (size_t i = 0; i < sizeof(defs) / sizeof(defs[0]); i++) {
            ide->hasSel = false;
            ide->GoToDefinition(defs[i].lin, defs[i].col);
            const int l0 = ide->hasSel ? ide->selLin : ide->curLin, c0 = ide->hasSel ? ide->selCol : ide->curCol;
            printf("      [idecompletar] definicion de %s -> %d:%d\n", defs[i].what, l0, c0);
            if (l0 != defs[i].wantLin || c0 != defs[i].wantCol) { ok = false; why += std::string(" [") + defs[i].what + "]"; }
        }
        ide->SetText(ide->GetText() + "\nspin(self(), 1)");
        const int lastLin = (int)ide->lines.size() - 1;
        ide->GoToDefinition(lastLin, 1);
        printf("      [idecompletar] definicion de spin -> %d:%d\n", ide->selLin, ide->selCol);
        if (ide->selLin != 7 || ide->selCol != 9) { ok = false; why += " [spin]"; }
        ide->GoToDefinition(12, 5);   // setRotationZ: es del motor -> su ayuda
        printf("      [idecompletar] definicion de setRotationZ -> ayuda: %s\n", ide->defHelp.substr(0, ide->defHelp.find('\n')).c_str());
        if (ide->defHelp.find("setRotationZ(") == std::string::npos) { ok = false; why += " [sin ayuda de setRotationZ]"; }
        delete ide;
        if (!ok) { err = "idecompletar:" + why; return false; }
        printf("      [idecompletar] OK\n");
        return true;
    }
    if (cmd == "idetest") {
        extern PopupMenu* OpenMenu;
        bool ok = true;

        // 1) COLECTOR + apertura automatica del primer script del proyecto
        std::vector<std::string> paths;
        IDECollectScripts(&paths);
        IDE* ide = new IDE();
        ide->x = 0; ide->y = 0; ide->Resize(900, 600);
        printf("      [idetest] scripts del proyecto: %d\n", (int)paths.size());
        for (size_t i = 0; i < paths.size(); i++)
            printf("         %s%s\n", IDEScriptName(paths[i]).c_str(),
                   (paths[i] == ide->file) ? "  <- abierto" : "");
        bool hasProject = !w3dPath.empty();
        if (hasProject) {
            bool openedFirst = !paths.empty() && ide->file == paths[0] && !ide->GetText().empty();
            printf("      [idetest] abre el primer script con el proyecto cargado: %s\n",
                   openedFirst ? "OK" : "MAL");
            if (!openedFirst) ok = false;
        } else {
            printf("      [idetest] (sin proyecto abierto: el colector/selector no se ejercita a fondo)\n");
        }

        // 2) EDICION por API: escribir, enter, backspace, delete
        ide->SetText("local x = 1\nprint(x)");
        ide->CursorA(1, 8, false);                       // al final de "print(x)"
        const char* end = " -- fin";
        for (const char* p = end; *p; ++p) ide->InsertChar(*p);
        ide->Enter();
        ide->InsertText("y = 2");
        bool edit = (ide->GetText() == "local x = 1\nprint(x) -- fin\ny = 2");
        ide->Backspace();                                // borra el '2'
        ide->DelForward();                               // nada que borrar (final del buffer)
        bool deleted = (ide->GetText() == "local x = 1\nprint(x) -- fin\ny = ");
        printf("      [idetest] edicion: insertar/enter=%s backspace/delete=%s\n",
               edit ? "OK" : "MAL", deleted ? "OK" : "MAL");
        if (!edit || !deleted) ok = false;

        // 3) SELECCION + copy/cut/paste (el clipboard interno respalda al de SDL:
        //    el test no depende de que el sistema tenga clipboard)
        ide->SetText("local x = 1\nprint(x)");
        ide->CursorA(0, 0, false);
        ide->CursorA(0, 5, true);                        // selecciona "local"
        bool sel = (ide->TextSelected() == "local");
        ide->Copy();
        ide->CursorA(1, 8, false);
        ide->Paste();                                    // pega "local" al final
        bool pasted = (ide->GetText() == "local x = 1\nprint(x)local");
        ide->CursorA(1, 8, false);
        ide->CursorA(1, 13, true);                       // selecciona lo pegado
        ide->Cut();                                      // lo saca
        bool isShort = (ide->GetText() == "local x = 1\nprint(x)");
        // seleccion MULTILINEA arrastrada: de (0,6) a (1,5)
        ide->CursorA(0, 6, false);
        ide->CursorA(1, 5, true);
        bool multi = (ide->TextSelected() == "x = 1\nprint");
        printf("      [idetest] selection='local'=%s paste=%s cut=%s multilinea=%s\n",
               sel ? "OK" : "MAL", pasted ? "OK" : "MAL", isShort ? "OK" : "MAL", multi ? "OK" : "MAL");
        if (!sel || !pasted || !isShort || !multi) ok = false;

        // 4) UNDO agrupado: una corrida de tipeo = UN Ctrl+Z
        ide->SetText("a");
        ide->CursorA(0, 1, false);
        ide->InsertChar('b'); ide->InsertChar('c'); ide->InsertChar('d'); // una corrida
        bool before = (ide->GetText() == "abcd");
        ide->UndoText();                            // deshace la corrida ENTERA
        bool undo1 = (ide->GetText() == "a");
        ide->UndoText();                            // pila vacia: no rompe
        bool undo2 = (ide->GetText() == "a");
        printf("      [idetest] undo agrupado: tipeo=%s 1 undo=%s pila vacia=%s\n",
               before ? "OK" : "MAL", undo1 ? "OK" : "MAL", undo2 ? "OK" : "MAL");
        if (!before || !undo1 || !undo2) ok = false;

        // 5) GUARDADO ATOMICO verificado contra el disco
        std::string pathLua = W3dDebugFile("idetest.lua");
        ide->file = pathLua;
        ide->SetText("-- idetest\nlocal greeting = \"hola\"\nprint(greeting)");
        bool saved = ide->Save();
        bool leok = false;
        std::string inDisk = w3dFileSystem::ReadTextFile(pathLua, &leok);
        bool round = saved && leok && inDisk == ide->GetText() && !ide->dirty;
        printf("      [idetest] guardar: ok=%d relectura=%d identico=%d limpio=%d -> %s\n",
               saved ? 1 : 0, leok ? 1 : 0, (inDisk == ide->GetText()) ? 1 : 0,
               ide->dirty ? 0 : 1, round ? "OK" : "MAL");
        if (!round) ok = false;
        // REFRESH sin la sim corriendo = solo guardar (el comportamiento documentado)
        ide->SetText("-- refresh sin sim\n");
        ide->Refresh();
        leok = false;
        inDisk = w3dFileSystem::ReadTextFile(pathLua, &leok);
        bool refr = leok && inDisk == ide->GetText() && !ide->dirty;
        printf("      [idetest] refresh sin sim (= solo guardar): %s\n", refr ? "OK" : "MAL");
        if (!refr) ok = false;
        remove(pathLua.c_str());

        // 6) LEXER: una linea con keyword + numero + string + comentario
        {
            std::vector<unsigned char> t; bool blq = false;
            //                0123456789012345678901234567
            IDE::LexLine("local n = 42 -- \"comentario\"", &blq, &t);
            bool kw = t.size() >= 28 && t[0] == 3 && t[4] == 3 && t[6] == 0;   // 'local' kw, 'n' normal
            bool num = t[10] == 4 && t[11] == 4;                               // '42' numero
            bool com = t[13] == 1 && t[27] == 1 && t[17] == 1;                 // '--' y el "string" DENTRO del comentario
            std::vector<unsigned char> t2; blq = false;
            //                0123456789012345678
            IDE::LexLine("print(\"hola\") -- x", &blq, &t2);
            bool str = t2.size() >= 18 && t2[6] == 2 && t2[11] == 2 && t2[0] == 0 && t2[14] == 1;
            // comentario de BLOQUE entre lineas: --[[ abre, la linea siguiente sigue comentada
            std::vector<unsigned char> t3; blq = false;
            IDE::LexLine("--[[ abre", &blq, &t3);
            bool opens = blq && !t3.empty() && t3[5] == 1;
            std::vector<unsigned char> t4;
            IDE::LexLine("sigue ]] local", &blq, &t4);
            bool closes = !blq && t4[0] == 1 && t4[7] == 1 && t4[9] == 3;      // "sigue ]]" comentario, 'local' kw
            printf("      [idetest] lexer: keyword=%s numero=%s comentario=%s string=%s bloque --[[ ]]=%s\n",
                   kw ? "OK" : "MAL", num ? "OK" : "MAL", com ? "OK" : "MAL",
                   str ? "OK" : "MAL", (opens && closes) ? "OK" : "MAL");
            if (!kw || !num || !com || !str || !opens || !closes) ok = false;
        }

        // 7) BARRA por roles + el camino REAL del click: el selector abre y MARCA el abierto
        bool roles = BarRoleBtn(ide->BarButtons, BRIDE_Script) &&
                     BarRoleBtn(ide->BarButtons, BRIDE_Save) &&
                     BarRoleBtn(ide->BarButtons, BRIDE_Refresh);
        printf("      [idetest] barra por roles (Script/Save/Refresh): %s\n", roles ? "OK" : "FALTAN");
        if (!roles) ok = false;
        if (hasProject && !paths.empty()) {
            // el titulo del selector lleva '*' con cambios sin guardar
            ide->OpenFile(paths[0]);
            ide->SyncBar();
            std::string clean = BarRoleBtn(ide->BarButtons, BRIDE_Script)->text;
            ide->InsertChar(' ');
            ide->SyncBar();
            std::string withChanges = BarRoleBtn(ide->BarButtons, BRIDE_Script)->text;
            bool asterisk = (clean.find(" *") == std::string::npos) &&
                             (withChanges.size() > 2 &&
                              withChanges.compare(withChanges.size() - 2, 2, " *") == 0);
            ide->UndoText(); ide->dirty = false; // dejarlo limpio para el click de abajo
            if (OpenMenu) OpenMenu->Close();
            ide->UpdateBar();
            Button* bSel = BarRoleBtn(ide->BarButtons, BRIDE_Script);
            bool opened = LayoutClickBarIDE(ide, bSel->sx + bSel->width / 2,
                                             bSel->sy + bSel->height / 2);
            int items = OpenMenu ? (int)OpenMenu->items.size() : -1;
            int marked = 0;
            if (OpenMenu)
                for (size_t i = 0; i < OpenMenu->items.size(); i++)
                    if (OpenMenu->items[i]->green) marked++;
            printf("      [idetest] titulo con '*'=%s | click selector: abrio=%s items=%d marcado=%d (esperado %d/1)\n",
                   asterisk ? "OK" : "MAL", opened ? "true" : "false", items,
                   marked, (int)paths.size());
            if (!asterisk || !opened || items != (int)paths.size() || marked != 1) ok = false;
            if (OpenMenu) OpenMenu->Close();
        }
        delete ide;

        // 8) ROUND-TRIP del LAYOUT: un arbol con IDE se guarda y se reabre como IDE
        if (hasProject) {
            extern bool SaveW3D(const std::string&);
            extern void OpenProjectNow(const std::string&);
            int w = rootViewport ? rootViewport->width : 1920;
            int h = rootViewport ? rootViewport->height : 1080;
            // OJO: el root viejo se deja vivo (el test termina y el proceso muere);
            // OpenProjectNow reconstruye rootViewport desde el archivo guardado
            rootViewport = new ViewportRow(new Viewport3D(), new IDE(), 0.5f);
            rootViewport->x = 0; rootViewport->y = 0; rootViewport->Resize(w, h);
            size_t sPos = w3dPath.find_last_of("/\\");
            std::string dir = (sPos == std::string::npos) ? std::string(".") : w3dPath.substr(0, sPos);
            std::string tmpW3d = dir + "/idetest_layout.w3d";
            bool g2 = SaveW3D(tmpW3d);
            if (g2) OpenProjectNow(tmpW3d);
            // buscar una hoja kind 8 en el arbol reconstruido
            bool hasIde = false;
            { std::vector<ViewportBase*> stack; if (rootViewport) stack.push_back(rootViewport);
              while (!stack.empty()) { ViewportBase* v = stack.back(); stack.pop_back();
                if (v->isLeaf()) { if (v->ViewportKind() == 8) hasIde = true; continue; }
                if (v->ContainerKind() == 1) { ViewportRow* r = (ViewportRow*)v;
                    if (r->childA) stack.push_back(r->childA); if (r->childB) stack.push_back(r->childB); }
                else { ViewportColumn* c = (ViewportColumn*)v;
                    if (c->childA) stack.push_back(c->childA); if (c->childB) stack.push_back(c->childB); } } }
            remove(tmpW3d.c_str());
            printf("      [idetest] layout con IDE: guardar=%s reabrir con IDE=%s\n",
                   g2 ? "OK" : "MAL", hasIde ? "OK" : "MAL");
            if (!g2 || !hasIde) ok = false;
        }

        printf("      [idetest] %s\n", ok ? "OK" : "FALLO");
        if (!ok) { err = "idetest: el IDE no se porta como se espera"; return false; }
        return true;
    }

    // ---- keyboardarea : EL AREA UTIL CON UN TECLADO ABIERTO (app/W3dKeyboard.h). 1) el QWERTY de Whisk3D para el IDE:
    //      el IDE MAXIMIZADO arriba del teclado (todo el alto menos el del teclado) y, al cerrarlo, el layout de antes.
    //      2) el teclado del SISTEMA que tapa sin achicar la ventana (lo que avisa Java en Android, aca forzado): los
    //      popups y el layout terminan arriba del teclado, el panel que lo pidio se maximiza y el campo que se edita se
    //      dibuja ahi ('keyboardarea captura.png' la saca con el campo a la vista). Necesita un IDE en el layout ----
    if (cmd == "keyboardarea") {
        struct VK { static ViewportBase* Find(ViewportBase* n, int k) { if (!n) return NULL; if (n->isLeaf()) return n->ViewportKind() == k ? n : NULL;
                        ViewportBase* a = Find(((ViewportColumn*)n)->childA, k); if (a) return a; return Find(((ViewportColumn*)n)->childB, k); } };
        std::string path; ss >> path;
        IDE* ide = (IDE*)VK::Find(rootViewport, 8);
        if (!ide) { err = "keyboardarea: no hay IDE en el layout (vpkind 1 7)"; return false; }
        extern void QwertyOpenIDE(IDE*); extern void W3dKeyboardRearrange(); extern void W3dKeyboardCoveredForce(int);
        extern int W3dKeyboardIDECurrentHeight(); extern bool W3dKeyboardVisible();
        extern int winW, winH;
        bool ok = true;
        #define TKA_SHOW(cond, that) do { const bool _c = (cond); printf("      [tecladoarea] %-56s %s\n", that, _c ? "OK" : "MAL"); if (!_c) ok = false; } while (0)
        ViewportBase* rootPrev = rootViewport;
        TKA_SHOW(rootViewport != (ViewportBase*)ide, "el IDE comparte la ventana con otro panel");
        // 1) el QWERTY de Whisk3D
        QwertyOpenIDE(ide);
        const int heightQ = W3dKeyboardIDECurrentHeight();
        char line[160];
        TKA_SHOW(PopUpActive && PopUpActive->IsKeyboard(), "el QWERTY de Whisk3D esta abierto");
        TKA_SHOW(rootViewport == (ViewportBase*)ide, "el IDE se maximizo");
        snprintf(line, sizeof(line), "el IDE ocupa lo de arriba del teclado (%d = %d - %d)", ide->height, winH, heightQ);
        TKA_SHOW(heightQ > 0 && ide->y == 0 && ide->height == winH - heightQ && ide->width == winW, line);
        TKA_SHOW(PopUpActive && PopUpActive->y == winH - heightQ, "el teclado queda abajo, pegado al IDE");
        PopUpActive->Close();
        TKA_SHOW(rootViewport == rootPrev && W3dKeyboardIDECurrentHeight() == 0, "al cerrarlo vuelve el layout de antes");
        TKA_SHOW(rootViewport->height == winH, "y a todo el alto");
        // 2) el del sistema que tapa sin achicar la ventana: el campo que se edita, arriba del teclado
        static TextField field; field.SetText("Escribiendo en un campo"); TextFieldFocus(&field);
        viewPortActive = (ViewportBase*)ide;
        const int covered = winH * 45 / 100;
        W3dKeyboardCoveredForce(covered); W3dKeyboardRearrange();
        TKA_SHOW(W3dKeyboardVisible(), "el teclado del sistema cuenta como abierto");
        TKA_SHOW(MenuScreenH == winH - covered, "los popups van arriba del teclado (MenuPantallaH)");
        TKA_SHOW(rootViewport == (ViewportBase*)ide && rootViewport->height == winH - covered, "el panel que lo pidio, maximizado arriba");
        if (!path.empty()) {   // la captura con la franja del campo (como uishot; abajo, negro: ahi esta el teclado)
            extern int W3dScreenHeight;
            const int w = MenuScreenW, h = W3dScreenHeight;
            w3dEngine::Disable(w3dEngine::ScissorTest); w3dEngine::Viewport(0, 0, w, h);
            w3dEngine::ClearColor(0.0f, 0.0f, 0.0f, 1.0f); w3dEngine::Clear(w3dEngine::ColorBuffer | w3dEngine::DepthBuffer);
            rootViewport->Render();
            LayoutRenderMenu(w, h);
            { extern void KeyboardSystemFieldRender(); KeyboardSystemFieldRender(); }
            w3dEngine::Finish();
            std::vector<unsigned char> px((size_t)w * h * 4, 0);
            w3dEngine::ReadPixelsRGBA(0, 0, w, h, &px[0]);
            if (!w3dEngine::SavePNG(path.c_str(), &px[0], w, h, true)) { err = "keyboardarea: no se pudo escribir " + path; ok = false; }
            else printf("      [tecladoarea] captura %dx%d -> %s\n", w, h, path.c_str());
        }
        W3dKeyboardCoveredForce(-1); W3dKeyboardRearrange();
        g_activeTextField = NULL;
        TKA_SHOW(!W3dKeyboardVisible() && MenuScreenH == winH && rootViewport == rootPrev, "cerrado: todo como antes");
        #undef TKA_SHOW
        if (!ok) { err = "keyboardarea: el area con el teclado no es la que se pidio"; return false; }
        return true;
    }
    if (cmd == "idetouch") {
        struct VK { static ViewportBase* Find(ViewportBase* n, int k) { if (!n) return NULL; if (n->isLeaf()) return n->ViewportKind() == k ? n : NULL;
                        ViewportBase* a = Find(((ViewportColumn*)n)->childA, k); if (a) return a; return Find(((ViewportColumn*)n)->childB, k); } };
        IDE* ide = (IDE*)VK::Find(rootViewport, 8);
        if (!ide) { err = "idetouch: no hay IDE en el layout (vpkind 1 7)"; return false; }
        struct Ev {
            static void SendButton(Uint32 type, int x, int y) { extern void InputUserSDL3(SDL_Event&);
                SDL_Event ev; memset(&ev, 0, sizeof(ev)); ev.type = type; ev.button.button = SDL_BUTTON_LEFT; ev.button.which = SDL_TOUCH_MOUSEID;
                ev.button.x = x; ev.button.y = y; ev.button.clicks = 1; ev.button.state = (type == SDL_MOUSEBUTTONDOWN) ? SDL_PRESSED : SDL_RELEASED;
                InputUserSDL3(ev); }
            static void Move(int x, int y) { extern void InputUserSDL3(SDL_Event&);
                SDL_Event ev; memset(&ev, 0, sizeof(ev)); ev.type = SDL_MOUSEMOTION; ev.motion.which = SDL_TOUCH_MOUSEID; ev.motion.state = SDL_BUTTON_LMASK;
                ev.motion.x = x; ev.motion.y = y; InputUserSDL3(ev); }
            static void Touch(int x, int y) { SendButton(SDL_MOUSEBUTTONDOWN, x, y); SendButton(SDL_MOUSEBUTTONUP, x, y); }
        };
        extern Uint32 g_lastFingerTicks; g_lastFingerTicks = SDL_GetTicks();   // la pantalla es tactil
        bool ok = true;
        #define ITC_SHOW(cond, that) do { const bool _c = (cond); printf("      [idetactil] %-52s %s\n", that, _c ? "OK" : "MAL"); if (!_c) ok = false; } while (0)
        ide->SetText("local velocidad = 10\nprint(velocidad)\nfin");
        rootViewport->Render();
        int px, py;
        ide->TextToPoint(0, 9, &px, &py);                     // adentro de "velocidad"
        Ev::Touch(px, py); Ev::Touch(px, py);
        ITC_SHOW(ide->TextSelected() == "velocidad", "doble toque: la palabra");
        Ev::Touch(px, py);
        ITC_SHOW(ide->TextSelected() == "local velocidad = 10\n", "triple toque: el renglon");
        SDL_Delay(500);                                        // (que el proximo toque no cuente como cuarto)
        // pulsacion larga: la lupa; el cursor sigue al dedo (antes, un toque suelto saca la seleccion)
        ide->TextToPoint(1, 12, &px, &py); Ev::Touch(px, py);   // (lejos de las agarraderas, que cuelgan sobre el renglon de abajo)
        SDL_Delay(500);
        ide->TextToPoint(1, 2, &px, &py);
        Ev::SendButton(SDL_MOUSEBUTTONDOWN, px, py);
        SDL_Delay(600);
        extern void ControlsTick(); ControlsTick();
        ITC_SHOW(ide->touchGesture == 1 && ide->curLin == 1 && ide->curCol == 2, "pulsacion larga: la lupa, el cursor en el dedo");
        rootViewport->Render();
        int qx, qy; ide->TextToPoint(1, 8, &qx, &qy);
        Ev::Move(qx, qy);
        ITC_SHOW(ide->curCol == 8, "arrastrando: el cursor sigue al dedo (no desplaza)");
        Ev::SendButton(SDL_MOUSEBUTTONUP, qx, qy);
        ITC_SHOW(ide->touchGesture == 0 && ide->curCol == 8 && !ide->hasSel, "al soltar el cursor queda ahi");
        SDL_Delay(500);
        // agarraderas: se selecciona "print" y se estira la punta del final hasta "print(velocidad"
        ide->TextToPoint(1, 2, &px, &py);
        Ev::Touch(px, py); Ev::Touch(px, py);
        ITC_SHOW(ide->TextSelected() == "print", "doble toque en 'print'");
        const int lh = (RowHeightGS > 0) ? RowHeightGS : 12, r = 5 * GlobalScale;
        int ex, ey; ide->TextToPoint(1, 5, &ex, &ey);         // la punta del final
        ITC_SHOW(ide->HandleIn(ex, ey + lh / 2 + r) == 2, "se ve la agarradera del final");
        Ev::SendButton(SDL_MOUSEBUTTONDOWN, ex, ey + lh / 2 + r);
        int fx, fy; ide->TextToPoint(1, 15, &fx, &fy);
        Ev::Move(fx, fy + lh / 2 + r);
        Ev::SendButton(SDL_MOUSEBUTTONUP, fx, fy + lh / 2 + r);
        ITC_SHOW(ide->TextSelected() == "print(velocidad", "arrastrar la agarradera estira la seleccion");
        g_lastFingerTicks = 0;
        #undef ITC_SHOW
        if (!ok) { err = "idetouch: el tactil del editor no se comporta como se pidio"; return false; }
        return true;
    }
    // ---- ideview <lupa lin col | sel lin0 col0 lin1 col1 | lapiz 0|1> : deja el IDE en un estado para mirarlo (capturas) ----
    if (cmd == "ideview") {
        std::string that; ss >> that;
        struct VK { static ViewportBase* Find(ViewportBase* n, int k) { if (!n) return NULL; if (n->isLeaf()) return n->ViewportKind() == k ? n : NULL;
                        ViewportBase* a = Find(((ViewportColumn*)n)->childA, k); if (a) return a; return Find(((ViewportColumn*)n)->childB, k); } };
        IDE* ide = (IDE*)VK::Find(rootViewport, 8);
        if (!ide) { err = "ideview: no hay IDE en el layout"; return false; }
        extern Uint32 g_lastFingerTicks; g_lastFingerTicks = SDL_GetTicks();   // pantalla tactil (las agarraderas se ven)
        rootViewport->Render();
        if (that == "magnifier") { int l = 0, c = 0; ss >> l >> c; int px, py; ide->TextToPoint(l, c, &px, &py); ide->PressLong(px, py); }
        else if (that == "sel") { int l0 = 0, c0 = 0, l1 = 0, c1 = 0; ss >> l0 >> c0 >> l1 >> c1; ide->CursorA(l0, c0, false); ide->CursorA(l1, c1, true); ide->touchGesture = 0; }
        else if (that == "pencil") { int v = 1; ss >> v; viewPortActive = ide; IDEHeldPencil(v != 0); }
        else { err = "ideview: lupa / sel / lapiz"; return false; }
        return true;
    }
    if (cmd == "idefindcheck") {
        int open = -1; ss >> open;
        std::string t; std::getline(ss, t); while (!t.empty() && t[0] == ' ') t.erase(0, 1);
        struct VK { static ViewportBase* Find(ViewportBase* n, int k) { if (!n) return NULL; if (n->isLeaf()) return n->ViewportKind() == k ? n : NULL;
                        ViewportBase* a = Find(((ViewportColumn*)n)->childA, k); if (a) return a; return Find(((ViewportColumn*)n)->childB, k); } };
        IDE* ide = (IDE*)VK::Find(rootViewport, 8);
        if (!ide) { err = "idefindcheck: no hay IDE en el layout"; return false; }
        if (PopUpActive) PopUpActive->Render();   // (el panel se sincroniza al dibujarse, como en cada cuadro del editor)
        const std::string txt = ide->GetText();
        printf("      [idever] buscar abierto=%d | cuenta '%s' | primera linea: '%s'\n", (int)IDEFindOpen(), IDEFindCount().c_str(), txt.substr(0, txt.find('\n')).c_str());
        if (open >= 0 && (int)IDEFindOpen() != open) { err = "idefindcheck: el panel Buscar no esta como se esperaba"; return false; }
        if (!t.empty() && txt.find(t) == std::string::npos) { err = "idefindcheck: el script no contiene '" + t + "'"; return false; }
        return true;
    }

    // ---- idesearchtest : el menu Editar del IDE y el panel Buscar / Reemplazar ----
    if (cmd == "idesearchtest") {
        IDE* ide = new IDE();
        ide->x = 0; ide->y = 0; ide->Resize(900, 600);
        bool ok = true;
        #define IBT_SHOW(cond, that) do { const bool _c = (cond); printf("      [idebuscartest] %-52s %s\n", that, _c ? "OK" : "MAL"); if (!_c) ok = false; } while (0)
        extern void LayoutIDEEditAction(IDE*, int);
        // Editar: deshacer / rehacer
        ide->SetText("abc"); ide->CursorA(0, 3, false); ide->InsertText("d");
        LayoutIDEEditAction(ide, 1);   // deshacer
        IBT_SHOW(ide->GetText() == "abc", "Editar > Deshacer");
        LayoutIDEEditAction(ide, 2);   // rehacer
        IBT_SHOW(ide->GetText() == "abcd", "Editar > Rehacer");
        LayoutIDEEditAction(ide, 8);   // seleccionar todo
        IBT_SHOW(ide->TextSelected() == "abcd", "Seleccionar > Todo");
        // Buscar / Reemplazar
        ide->SetText("local a\xc3\xb1o = 1\nlocal A\xc3\xb1o = a\xc3\xb1o + 2\nprint(a\xc3\xb1o)");
        ide->CursorA(0, 0, false);
        LayoutIDEEditAction(ide, 7);   // Reemplazar...
        IBT_SHOW(IDEFindOpen(), "Editar > Reemplazar abre el panel");
        const std::string of = std::string(" ") + T("of") + " ";
        IDEFindSet("a\xc3\xb1o", "anio", 0, 0);           // sin distinguir mayusculas: 4 (incluye "An~o")
        IBT_SHOW(IDEFindCount() == "1" + of + "4", "buscar sin distinguir mayusculas (la N~ tambien)");
        IDEFindButton(1);
        IBT_SHOW(IDEFindCount() == "2" + of + "4", "Siguiente");
        IDEFindButton(0);
        IBT_SHOW(IDEFindCount() == "1" + of + "4", "Anterior");
        IDEFindSet("a\xc3\xb1o", "anio", 1, 0);           // distinguiendo mayusculas: 3
        IBT_SHOW(IDEFindCount() == "1" + of + "3", "Mayusculas y minusculas");
        IDEFindButton(2);                                       // reemplaza la actual y pasa a la siguiente
        IBT_SHOW(ide->GetText().substr(0, 14) == "local anio = 1", "Reemplazar (la actual)");
        IDEFindButton(3);                                       // reemplazar todo
        IBT_SHOW(ide->GetText() == "local anio = 1\nlocal A\xc3\xb1o = anio + 2\nprint(anio)", "Reemplazar todo");
        ide->UndoText();
        IBT_SHOW(ide->GetText() == "local anio = 1\nlocal A\xc3\xb1o = a\xc3\xb1o + 2\nprint(a\xc3\xb1o)", "Reemplazar todo es UN paso de deshacer");
        IDEFindSet("a", "", 0, 1);                           // palabra completa: ninguna "a" suelta
        IBT_SHOW(IDEFindCount() == T("No results"), "Palabra completa");
        IDEFindButton(4);
        IBT_SHOW(!IDEFindOpen(), "Cerrar");
        #undef IBT_SHOW
        delete ide;
        PopUpActive = NULL;
        if (!ok) { err = "idesearchtest: Editar / Buscar no se comportan como se pidio"; return false; }
        return true;
    }

    // ---- ideload ruta.lua [esperado] : "Load .lua..." del primer IDE del layout; con 'esperado' la ruta abierta tiene que
    //      ser esa (p.ej. scripts/x.lua = quedo importado adentro del proyecto). Imprime la ruta y la primera linea ----
    // ---- idebig : un script con un renglon ENORME (las tablas que inyecta un conversor: ~800000 letras en un
    //      renglon) se dibuja sin colgarse. El IDE recorta en alto Y en ancho: los dibujos por cuadro no dependen del
    //      largo del renglon (antes media cada tramo desde el principio del renglon: cuadratico, colgaba la PC). Mide
    //      al principio, en el medio y al final del renglon, y que Buscar siga contando en el texto entero ----
    if (cmd == "idebig") {
        namespace gfx = w3dEngine;
        std::string t = "-- idegrande\nlocal T = {";
        int expected  = 0;
        for (int i = 0; (int)t.size() < 800000; i++) {
            char b[16]; sprintf(b, "%d, ", i % 997); t += b;
            if (i % 997 == 996) expected++;
        }
        t += "0}\nprint(\"fin\")";
        IDE* ide = new IDE();
        ide->x = 0; ide->y = 0; ide->Resize(900, 600);
        ide->SetText(t);
        bool ok = true;
        const int cols[3] = { 0, 400000, 800000 };
        for (int k = 0; k < 3; k++) {
            ide->CursorA(1, cols[k], false);
            ide->Render();   // (el primer cuadro acomoda el scroll)
            gfx::StatsReset();
            const double t0 = W3dNowMs();
            ide->Render(); gfx::Finish();
            const double ms = W3dNowMs() - t0;
            const long dc = gfx::g_statDrawTris;
            printf("      [idegrande] renglon de %d letras, columna %d: %ld dibujos, %.2f ms\n",
                   (int)ide->lines[1].size(), ide->curCol, dc, ms);
            if (dc > 1000 || ms > 200.0) ok = false;
        }
        std::vector<int> L, C;
        ide->Matches("996, ", true, false, &L, &C);
        printf("      [idegrande] Buscar '996, ': %d (esperadas %d)\n", (int)L.size(), expected);
        if ((int)L.size() != expected) ok = false;
        delete ide;
        if (!ok) { err = "idebig: el IDE dibuja de mas (o no encuentra) con un renglon enorme"; return false; }
        return true;
    }
    // ---- idecursor <linea> <columna> : pone el cursor del IDE del layout (lineas y columnas desde 0) ----
    if (cmd == "idecursor") {
        int lin = 0, col = 0; ss >> lin >> col;
        struct VK { static ViewportBase* Find(ViewportBase* n, int k) { if (!n) return NULL; if (n->isLeaf()) return n->ViewportKind() == k ? n : NULL;
                        ViewportBase* a = Find(((ViewportColumn*)n)->childA, k); if (a) return a; return Find(((ViewportColumn*)n)->childB, k); } };
        IDE* ide = (IDE*)VK::Find(rootViewport, 8);
        if (!ide) { err = "idecursor: no hay IDE en el layout"; return false; }
        ide->CursorA(lin, col, false);
        printf("      [idecursor] linea %d, columna %d\n", ide->curLin, ide->curCol);
        return true;
    }
    if (cmd == "ideload") {
        std::string path, expected; ss >> path >> expected;
        struct VK { static ViewportBase* Find(ViewportBase* n, int k) { if (!n) return NULL; if (n->isLeaf()) return n->ViewportKind() == k ? n : NULL;
                        ViewportBase* a = Find(((ViewportColumn*)n)->childA, k); if (a) return a; return Find(((ViewportColumn*)n)->childB, k); } };
        IDE* ide = (IDE*)VK::Find(rootViewport, 8);
        if (!ide) { err = "ideload: no hay IDE en el layout (vpkind ... 7)"; return false; }
        extern void LayoutIDELoadLua(IDE*, const std::string&);
        LayoutIDELoadLua(ide, path);
        const std::string txt = ide->GetText();
        printf("      [idecargar] abierto '%s' | primera linea: '%s'\n", ide->file.c_str(), txt.substr(0, txt.find('\n')).c_str());
        if (ide->file.empty()) { err = "ideload: el IDE no abrio nada"; return false; }
        if (!expected.empty() && ide->file != expected) { err = "ideload: se abrio '" + ide->file + "', se esperaba '" + expected + "'"; return false; }
        std::vector<std::string> list; IDECollectScripts(&list);
        bool inList = false; for (size_t i = 0; i < list.size(); i++) if (list[i] == ide->file) inList = true;
        printf("      [idecargar] en la lista del selector: %s (%d scripts)\n", inList ? "si" : "no", (int)list.size());
        return true;
    }
    // ---- idefile n : accion del menu Archivo del primer IDE (1 Guardar 2 Guardar como 3 Guardar en el w3d) ----
    // ---- ideoutside carpeta : "Guardar fuera del w3d..." con la carpeta ya elegida ----
    // ---- ideinfo [esperado] : el archivo abierto en el IDE (con esperado, falla si no es ese) ----
    if (cmd == "idefile" || cmd == "ideoutside" || cmd == "ideinfo") {
        struct VK { static ViewportBase* Find(ViewportBase* n, int k) { if (!n) return NULL; if (n->isLeaf()) return n->ViewportKind() == k ? n : NULL;
                        ViewportBase* a = Find(((ViewportColumn*)n)->childA, k); if (a) return a; return Find(((ViewportColumn*)n)->childB, k); } };
        IDE* ide = (IDE*)VK::Find(rootViewport, 8);
        if (!ide) { err = cmd + ": no hay IDE en el layout"; return false; }
        if (cmd == "idefile") { int id = 0; ss >> id; extern void LayoutIDEFileAction(IDE*, int); LayoutIDEFileAction(ide, id); }
        else if (cmd == "ideoutside") { std::string c; ss >> c; extern void LayoutIDEOutsideOfW3d(IDE*, const std::string&); LayoutIDEOutsideOfW3d(ide, c); }
        else {
            std::string expected; ss >> expected;
            printf("      [ideinfo] archivo='%s' sucio=%d interno=%d\n", ide->file.c_str(), ide->dirty ? 1 : 0, W3dIsEntryName(ide->file) ? 1 : 0);
            if (!expected.empty() && ide->file != expected) { err = "ideinfo: abierto '" + ide->file + "', se esperaba '" + expected + "'"; return false; }
        }
        return true;
    }

    handled = false;
    return false;
}
