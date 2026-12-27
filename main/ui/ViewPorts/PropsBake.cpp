#include "ViewPorts/TextureSourceMenu.h"
#include "ViewPorts/Properties.h"
#include "ViewPorts/PropertiesInternal.h"
#include "ViewPorts/PopUp/FileBrowser.h"
#include "io/W3dContainer.h"
#include "WhiskUI/widgets/PopupMenu.h"   // los desplegables de la textura y de la capa UV
#include "objects/Mesh.h"
#include "objects/MeshResource.h"
#include "objects/Textures.h"
#include "io/EditedTexture.h"
#include "io/ProjectMeshes.h"
#include "io/ProjectChanges.h"
#include "io/ProjectResources.h"
#include "render/RayTracer.h"
#include "importers/import_obj.h"
#include "undo/Undo.h"
#include "W3dLang.h"
#include <stdio.h>
#include <map>

extern void Notify(const std::string& text, bool error);

// LA TEXTURA Y LA CAPA UV DE CADA MALLA (por su serial): cada objeto hornea en la SUYA. Antes eran una sola para todos y,
// al pasar a otro objeto, seguia elegida la del anterior: el escenario se horneaba sin querer en la textura del cubo (y sus
// materiales quedaban con las dos capas de luz). La primera vez arranca con la de su luz ya horneada, si tiene
static const char* const channelNames[BakeChannelCount]={"Shadows","Color","Metallic","Roughness","Normal","Emission","Ambient Occlusion"};
static const char* const channelKeys[BakeChannelCount]={"shadows","base","metallic","roughness","normal","emission","occlusion"};
struct BakeMap {
    Texture* tex = NULL;
    int uv = -1;
    bool layerMode = false;
    std::string layer;
    bool selected() const { return layerMode ? !layer.empty() : tex!=NULL; }
};
struct PickedBake {
    BakeMap maps[BakeChannelCount];
    bool ready, separate, splitRealtime;
    bool hasColor() const { return maps[BakeColor].selected(); }
    PickedBake() : ready(false), separate(false), splitRealtime(true) {}
};
static std::map<unsigned int, PickedBake> gBakePerMesh;
static Mesh* ActiveMesh();
static PickedBake& PickedOf(Mesh* m) {
    static PickedBake nothing;
    if (!m) { nothing = PickedBake(); return nothing; }
    PickedBake& e = gBakePerMesh[m->serial];
    if (!e.ready) {
        e.ready = true;
        const int maps[] = {-1, W3D_MAP_BASE, W3D_MAP_METALLIC, W3D_MAP_ROUGHNESS, W3D_MAP_NORMAL, W3D_MAP_EMISSION, W3D_MAP_OCCLUSION};
        for (size_t g = 0; g < m->materialsGroup.size(); ++g) {
            Material* owner = m->materialsGroup[g].material;
            if (!owner || owner == MaterialDefault) continue;
            Material* surface = owner->bakedConfigured ? owner->baked.data : owner;
            if (owner->bakedConfigured) {
                if (surface->namedVertexColor) { e.maps[BakeColor].layerMode=true; e.maps[BakeColor].layer=m->bakedColorLayer; }
                TexturesWake(surface);
                if (!surface->texture && !PendingTextureOf(surface).empty()) LoadAllPendingTextures();
                for (int k=BakeColor; k<BakeChannelCount; ++k) {
                    Texture* texture = surface->MapTexture(maps[k]);
                    if (!texture || e.maps[k].tex || texture==owner->MapTexture(maps[k])) continue;
                    if (k==BakeColor && PendingTextureOf(owner)==texture->path) continue;
                    e.maps[k].tex=texture;
                    e.maps[k].uv=surface->uvMap[maps[k]];
                }
            }
            for (size_t k=0; k<surface->layers.size() && !e.maps[BakeShadows].tex; ++k) {
                const TexLayer& layer = surface->layers[k];
                if (layer.baked && layer.tex) {
                    e.maps[BakeShadows].tex=layer.tex;
                    e.maps[BakeShadows].uv=layer.uvMap;
                    e.splitRealtime=layer.shadowmask;
                }
            }
        }
        for (int k=0;k<BakeChannelCount;++k) {
            auto binding=m->bakeLayerTargets.find(channelKeys[k]);
            if (binding!=m->bakeLayerTargets.end()) {
                e.maps[k].layer=binding->second;
                e.maps[k].layerMode=true;
            }
        }
        e.separate=e.hasColor() && e.maps[BakeShadows].selected();
    }
    return e;
}
static float    gBakeSamples = 32.0f;
static bool     gBakeIndirect = true;   // la luz que rebota (el fondo y lo de alrededor)
static float    gBakeBounces = 3.0f;    // cuantas veces rebota (con mas, la sombra recibe la luz que rebota en lo que la tapa)
static bool     gBakeDenoiser = true;   // la indirecta suavizada (sin granulado)
// SHADOWMASK: la textura lleva las SOMBRAS del sol (alfa) y la luz INDIRECTA (RGB) y el material sigue con su luz de tiempo
// real (el normal map, el brillo, el metal y los reflejos no se pierden: ver TexLayer::shadowmask). Sin tildar, la luz
// entera queda en la textura y el material va sin luz de tiempo real (el horneado de siempre)
static bool     gBakeShadowmask = false;
static Mesh*    gBakeMesh = NULL;   // la malla que se esta horneando
static float    gBakeProgress = 0.0f;
static PopupMenu* gMenuBakeUV = NULL;

static Mesh* ActiveMesh() {
    return (ActiveObj && ActiveObj->getType() == ObjectType::mesh) ? (Mesh*)ActiveObj : NULL;
}
static bool TextureLive(const Texture* t) {
    if (!t) return false;
    for (size_t i = 0; i < Textures.size(); i++) if (Textures[i] == t) return true;
    return false;
}
static std::string TexName(const Texture* t) {
    if (!t) return std::string(T("Nothing"));
    std::string n = t->path;
    const size_t b = n.find_last_of("/\\"); if (b != std::string::npos) n = n.substr(b + 1);
    return n;
}

static int menuChannel=BakeShadows;
static unsigned menuOwner=0;
static Mesh* MenuMeshOwner() {
    Mesh* m=ActiveMesh(); return m && m->serial==menuOwner ? m : NULL;
}
static void PickNewBakeTexture(const std::string& path) {
    Mesh* m=MenuMeshOwner(); if (m) PickedOf(m).maps[menuChannel].tex=TextureFind(path);
    PropsLayoutDirty(); g_redraw=true;
}
static void PickBakeFile(const std::string& file) {
    if (!MenuMeshOwner() || file.empty()) return;
    Texture* t = TextureTake(W3dLoadExternal(file, "textures"));
    if (t) { PickNewBakeTexture(t->path); TextureRelease(t); }
    else Notify(T("Could not load texture"), true);
}
static void ActionPickedTex(int id) {
    if (OpenTextureSource(id, PickNewBakeTexture)) return;
    Mesh* m=MenuMeshOwner(); if (!m) return;
    if (id==1) { OpenFileBrowser(T("Load Texture"), T("Open"), ".png .jpg .jpeg .bmp .tga .webp .w3dt", PickBakeFile); return; }
    const size_t i=id+3;
    PickedOf(m).maps[menuChannel].tex=id>=2 && i<Textures.size() ? Textures[i] : NULL;
    PropsLayoutDirty(); g_redraw=true;
}
static int ColorIndex(const Mesh* mesh,const std::string& name) {
    for (size_t i=0;i<mesh->colorLayers.size();++i)
        if (mesh->colorLayers[i] && mesh->colorLayers[i]->name==name) return (int)i;
    return -1;
}

struct ColorBindingUndo { Mesh* mesh; unsigned serial; std::string previous; };
static void SwapColorBinding(void* data) {
    ColorBindingUndo& u=*static_cast<ColorBindingUndo*>(data);
    if (!W3dObjectLive(u.mesh) || u.mesh->serial!=u.serial) return;
    u.mesh->bakedColorLayer.swap(u.previous);
    u.mesh->bakedColorStream.clear();
    if (u.mesh->genValid) u.mesh->GenerateMeshModified();
    RTInvalidate(); RebindMaterialMeshPart(); g_redraw=true;
}
static void FreeColorBinding(void* data) { delete static_cast<ColorBindingUndo*>(data); }
static void SetObjectBakedColor(Mesh* mesh,const std::string& name) {
    if (mesh->bakedColorLayer==name) return;
    UndoExternal cmd; cmd.apply=SwapColorBinding; cmd.free=FreeColorBinding;
    UndoPushExternal(cmd,new ColorBindingUndo{mesh,mesh->serial,mesh->bakedColorLayer});
    mesh->bakedColorLayer=name;
    mesh->bakedColorStream.clear();
    if (mesh->genValid) mesh->GenerateMeshModified();
    W3dTouchedChanges();
}
// Older files may share one render vertex across corners where an inactive layer differs.
void SelectObjectBakedColor(Mesh* mesh, ColorLayer* layer) {
    UndoGroupStart();
    if (layer && !layer->perVertex && layer->color.size()==(size_t)mesh->CountCorners()*4) {
        std::vector<int> first(mesh->vertexSize,-1);
        bool split=false;
        int corner=0;
        for (size_t f=0;f<mesh->faces3d.size() && !split;++f) for (int v : mesh->faces3d[f].idx) {
            if (v>=0 && v<mesh->vertexSize) {
                if (first[v]<0) first[v]=corner;
                else if (memcmp(&layer->color[4*first[v]],&layer->color[4*corner],4)!=0) { split=true; break; }
            }
            ++corner;
        }
        if (split) {
            UndoCaptureMeshGeo(mesh);
            mesh->GenerateRender(false);
            mesh->ApplyLayersToRender();
        }
    }
    SetObjectBakedColor(mesh,layer ? layer->name : "");
    UndoGroupSequentialEnd();
}
void RenameObjectBakedColors(Mesh* source,const std::string& from,const std::string& to) {
    const std::vector<Object*>& objects=W3dLiveOfType(ObjectType::mesh);
    for (size_t i=0;i<objects.size();++i) {
        Mesh* mesh=static_cast<Mesh*>(objects[i]);
        if (mesh!=source && (!source->mesh || mesh->mesh!=source->mesh)) continue;
        if (mesh->bakedColorLayer==from) {
            mesh->bakedColorLayer=to;
            mesh->bakedColorStream.clear();
        }
        auto picks=gBakePerMesh.find(mesh->serial);
        for (auto& binding : mesh->bakeLayerTargets) if (binding.second==from) binding.second=to;
        if (picks!=gBakePerMesh.end()) for (BakeMap& map : picks->second.maps)
            if (map.layer==from) map.layer=to;
    }
}
template<int Channel> static void ToggleBakeLayer() {
    Mesh* mesh=ActiveMesh(); if (!mesh) return;
    BakeMap& map=PickedOf(mesh).maps[Channel]; map.layerMode=!map.layerMode;
    PropsLayoutDirty(); g_redraw=true;
}
void OpenColorLayerList(Mesh* mesh,Button* button,const std::string& selected,void (*pick)(int),bool create) {
    static PopupMenu menu;
    mesh->PopulateLayers();
    menu.Clear(); menu.action=pick;
    menu.Add(T("None"),0)->green=ColorIndex(mesh,selected)<0;
    for (size_t i=0;i<mesh->colorLayers.size();++i) if (mesh->colorLayers[i]) {
        ColorLayer* layer=mesh->colorLayers[i];
        menu.Add(layer->name,(int)i+1,layer->perVertex ? IconType::selVertex : IconType::selFace)->green=layer->name==selected;
    }
    if (create) {
        menu.Add(T("New face corner color"),(int)mesh->colorLayers.size()+1,IconType::selFace);
        menu.Add(T("New vertex color"),(int)mesh->colorLayers.size()+2,IconType::selVertex);
    }
    PropsOpenMenuUnderButton(&menu,button);
}
static void PickBakeLayer(int id) {
    Mesh* mesh=MenuMeshOwner(); if (!mesh) return;
    BakeMap& map=PickedOf(mesh).maps[menuChannel];
    const int firstNew=(int)mesh->colorLayers.size()+1;
    if (id==firstNew || id==firstNew+1) {
        UndoCaptureMeshGeo(mesh);
        ColorLayer* layer=new ColorLayer(mesh->FreeNameColor(T(menuChannel==BakeColor ? "Baked color" : channelNames[menuChannel]),-1));
        layer->perVertex=id==firstNew+1;
        layer->color.assign((size_t)mesh->CountCorners()*4,255);
        mesh->colorLayers.push_back(layer);
        W3dMeshMarkEdited(mesh);
        map.layer=layer->name;
    } else if (!id) map.layer.clear();
    else if (id>0 && (size_t)id<=mesh->colorLayers.size()) map.layer=mesh->colorLayers[id-1]->name;
    PropsLayoutDirty(); g_redraw=true;
}
template<int Channel> static void ActionMenuTex() {
    if (!ActiveMesh() || !PropsActive) return;
    menuOwner=ActiveMesh()->serial; menuChannel=Channel;
    if (PickedOf(ActiveMesh()).maps[Channel].layerMode) {
        OpenColorLayerList(ActiveMesh(),PropsActive->propBakeMaps[Channel]->button,PickedOf(ActiveMesh()).maps[Channel].layer,PickBakeLayer,true);
        return;
    }
    OpenBakeTexturePicker(PropsActive->propBakeMaps[Channel]->button,ActionPickedTex,T("Nothing"));
}
static void ActionPickedUV(int id) {
    Mesh* m=MenuMeshOwner(); if (m) PickedOf(m).maps[menuChannel].uv=id;
    g_redraw=true;
}
template<int Channel> static void ActionMenuUV() {
    Mesh* m=ActiveMesh(); if (!m || !PropsActive) return;
    m->PopulateLayers(); menuOwner=m->serial; menuChannel=Channel;
    if (!gMenuBakeUV) { gMenuBakeUV=new PopupMenu(); gMenuBakeUV->action=ActionPickedUV; }
    gMenuBakeUV->Clear();
    const int chosen=PickedOf(m).maps[Channel].uv;
    const int active=chosen<0 ? (std::max)(0,m->uvActiveMap) : chosen;
    if (m->uvMaps.empty()) gMenuBakeUV->Add("UV",0,IconType::mesh);
    for (size_t u=0;u<m->uvMaps.size();++u) {
        MenuItem* item=gMenuBakeUV->Add(m->uvMaps[u] ? m->uvMaps[u]->name : "UV",(int)u,IconType::mesh);
        item->green=(int)u==active;
    }
    PropsOpenMenuUnderButton(gMenuBakeUV,PropsActive->propBakeMaps[Channel]->extras[1]);
}

// ---- hornear ----
struct BakeOutput {
    RTBakeChannel channel;
    int localLights = 0;
    TextureEditable* target;
    int uv;
    std::string layer;
    std::vector<unsigned char> pixels, covered;
};
static std::vector<BakeOutput> outputs;
static size_t currentOutput;
static unsigned bakeSerial, bakeGeometry;
static int jobSamples, jobBounces;
static bool jobIndirect, jobDenoise, jobShadowmask;

static void ClearJob() {
    RTBakeCancel();
    for (size_t i=0;i<outputs.size();++i) if (outputs[i].target) --outputs[i].target->pins;
    outputs.clear(); gBakeMesh=NULL; gBakeProgress=0.f;
}

void PropsBakeForget() {
    if (!outputs.empty()) ClearJob();
    gBakePerMesh.clear();
}
static bool QueueOutput(Mesh* m, RTBakeChannel channel, Texture* t, int uv, std::string& reason) {
    if (!TextureLive(t)) { reason="Choose a texture to bake into"; return false; }
    for (size_t i=0;i<outputs.size();++i) {
        const TextureEditable* target = outputs[i].target;
        if (target && target->tex == t) {
            reason="Choose a different texture for each output"; return false;
        }
    }
    TextureEditable* te=TexEditGet(t);
    if (!te || te->w<=0 || te->h<=0 || te->rgba.size()!=(size_t)te->w*te->h*4) { reason="Could not read the image"; return false; }
    if (!m->UVOfLayer(uv)) { reason="The mesh has no UV"; return false; }
    BakeOutput out; out.channel=channel; out.target=te; out.uv=uv;
    outputs.push_back(out); ++te->pins;
    return true;
}

static bool BeginOutput(std::string& reason) {
    const BakeOutput& out=outputs[currentOutput];
    const bool corners=!out.layer.empty();
    const int width=corners ? gBakeMesh->CountCorners() : out.target->w;
    const int height=corners ? 1 : out.target->h;
    return RTBakeBegin(gBakeMesh,out.uv,width,height,jobSamples,&reason,jobIndirect,jobBounces,jobDenoise && !corners,
                       out.channel==BakeShadows && jobShadowmask,out.channel,corners);
}

static bool StartJob(Mesh* m, const PickedBake& picks, int samples, bool shadowmask, std::string& reason) {
    if (!outputs.empty() || RTBakeActive()) { reason="Bake in progress"; return false; }
    m->PopulateLayers();
    const bool color=picks.hasColor();
    bool hasMaterial = false;
    for (size_t g=0; g<m->materialsGroup.size(); ++g) {
        Material* mat = m->materialsGroup[g].material;
        if (mat && mat != MaterialDefault && mat->lib.empty()) hasMaterial = true;
    }
    if (!hasMaterial) { reason="Select an editable material"; return false; }
    if (color && picks.separate && !picks.maps[BakeShadows].selected()) { reason="Choose a shadow output"; return false; }
    std::set<std::string> layers;
    for (int k=0;k<BakeChannelCount;++k) {
        const BakeMap& map=picks.maps[k];
        if (!map.selected() || (k==BakeShadows && color && !picks.separate)) continue;
        RTBakeChannel channel=(k==BakeColor && !picks.separate) ? BakeLitColor : (RTBakeChannel)k;
        if (map.layerMode) {
            if (!layers.insert(map.layer).second) { reason="Choose a different color layer for each output"; ClearJob(); return false; }
            int index=ColorIndex(m,map.layer);
            if (index<0) { reason="Choose a color layer"; ClearJob(); return false; }
            for (size_t g=0;index==m->activeColor && g<m->materialsGroup.size();++g) {
                Material* source=m->materialsGroup[g].material;
                if (source && source->vertexColor) {
                    reason="Choose a color layer separate from the original material"; ClearJob(); return false;
                }
            }
            BakeOutput out; out.target=NULL; out.uv=-1; out.layer=map.layer;
            out.channel=channel; outputs.push_back(out);
            continue;
        }
        const int uv=picks.maps[k].uv>=0 ? picks.maps[k].uv : (std::max)(0,m->uvActiveMap);
        if (!QueueOutput(m,channel,picks.maps[k].tex,uv,reason)) { ClearJob(); return false; }
    }
    if (outputs.empty()) { reason="Choose a bake output"; return false; }
    std::set<const Texture*> targets;
    for (size_t i = 0; i < outputs.size(); ++i) if (outputs[i].target) targets.insert(outputs[i].target->tex);
    if (W3dBakeOverwritesSource(targets)) {
        ClearJob();
        reason = "Choose a bake texture separate from the original material";
        return false;
    }
    gBakeMesh=m; bakeSerial=m->serial; bakeGeometry=m->geoVersion; currentOutput=0; gBakeProgress=0;
    jobSamples=samples; jobBounces=(int)(gBakeBounces+0.5f); jobIndirect=gBakeIndirect; jobDenoise=gBakeDenoiser; jobShadowmask=shadowmask;
    if (!BeginOutput(reason)) { ClearJob(); return false; }
    return true;
}

static unsigned char BakeByte(float v) { return v<=0.f ? 0 : v>=1.f ? 255 : (unsigned char)(v*255.f+0.5f); }

static void StagePixels(BakeOutput& out) {
    const int w=out.target ? out.target->w : (int)RTCoveredBake().size(), h=out.target ? out.target->h : 1;
    out.covered=RTCoveredBake();
    const bool shadow=out.channel==BakeShadows;
    out.localLights = shadow ? RTBakeLocalLights() : 0;
    const std::vector<float>& rgb=RTBakeLight();
    const std::vector<float>& alpha=shadow ? RTBakeSun() : RTBakeAlpha();
    const float scale=shadow && !RTBakePicker() ? 0.5f : 1.f;
    out.pixels.resize((size_t)w*h*4);
    for (size_t i=0;i<out.covered.size();++i) if (out.covered[i]) {
        for (int k=0;k<3;++k) out.pixels[i*4+k]=BakeByte(rgb[i*3+k]*scale);
        out.pixels[i*4+3]=BakeByte(alpha[i]);
    }
    if (!out.target) return;
    // Extend the island by two texels so bilinear filtering reads valid edge colors.
    for (int pass=0;pass<2;++pass) {
        const std::vector<unsigned char> before=out.covered;
        for (int y=0;y<h;++y) for (int x=0;x<w;++x) {
            const int i=y*w+x; if (before[i]) continue;
            int sum[4]={}, n=0;
            for (int yy=(std::max)(0,y-1);yy<=(std::min)(h-1,y+1);++yy)
                for (int xx=(std::max)(0,x-1);xx<=(std::min)(w-1,x+1);++xx) {
                    const int j=yy*w+xx; if (!before[j]) continue;
                    for (int k=0;k<4;++k) sum[k]+=out.pixels[j*4+k];
                    ++n;
                }
            if (n) {
                for (int k=0;k<4;++k) out.pixels[i*4+k]=(unsigned char)((sum[k]+n/2)/n);
                out.covered[i]=1;
            }
        }
    }
}

static void ApplyOutput(Mesh* mesh, Material* mat, const BakeOutput& out, bool initialize, bool sourceLit) {
    Texture* target=out.target ? out.target->tex : NULL;
    if (out.channel==BakeShadows) {
        for (size_t k=mat->layers.size();k-- >0;)
            if (mat->layers[k].baked || mat->layers[k].tex==target) {
                TextureSetIn(mat->layers[k].tex,NULL); mat->layers.erase(mat->layers.begin()+k);
            }
        TexLayer l; l.baked=true; l.uvMap=out.uv; l.shadowmask=jobShadowmask && !mesh->catchesShadows; l.localDirectLights=out.localLights; l.maskSun=!l.shadowmask && !l.localDirectLights;
        l.blend=mesh->catchesShadows ? W3D_LAYER_MULTIPLY : W3D_LAYER_MULTIPLY2X;
        TextureSetIn(l.tex,target); mat->layers.push_back(l);
        if (l.shadowmask) {
            mat->lighting=true;
            mat->perPixel=true;
        }
        return;
    }
    int map=W3D_MAP_BASE;
    switch (out.channel) {
    case BakeColor: case BakeLitColor:
        mat->bakedLitColor = sourceLit && out.channel==BakeLitColor;
        mat->namedVertexColor=!out.layer.empty();
        mat->vertexColor=mat->namedVertexColor;
        mat->textureOn=!mat->namedVertexColor;
        if (target) TextureSetIn(mat->texture,target);
        if (initialize) {
            std::fill(mat->diffuse,mat->diffuse+4,1.f);
            mat->textureOffset[0]=mat->textureOffset[1]=0.f;
            for (size_t k=mat->layers.size();k-- >0;) {
                TextureSetIn(mat->layers[k].tex,NULL); mat->layers.erase(mat->layers.begin()+k);
            }
        }
        if (out.channel==BakeLitColor) {
            mat->lighting=false;
            mat->shaderOn=false;
            mat->chrome=false;
            for (size_t k=mat->layers.size(); k-- >0;) if (mat->layers[k].baked) {
                TextureSetIn(mat->layers[k].tex,NULL);
                mat->layers.erase(mat->layers.begin()+k);
            }
        } else {
            mat->lighting=true;
        }
        break;
    case BakeOcclusion: map=W3D_MAP_OCCLUSION; if (initialize) mat->occlusionStrength=1.f; break;
    case BakeNormal:
        map=W3D_MAP_NORMAL; TextureSetIn(mat->normalTexture,target); mat->normalMap=true; break;
    case BakeMetallic: map=W3D_MAP_METALLIC; break;
    case BakeRoughness: map=W3D_MAP_ROUGHNESS; break;
    case BakeEmission: map=W3D_MAP_EMISSION; if (initialize) mat->emissionStrength=1.f; break;
    default: return;
    }
    if (map!=W3D_MAP_BASE && map!=W3D_MAP_NORMAL) {
        TextureSetIn(mat->mapTex[map],target); mat->mapWithTexture[map]=true;
    }
    if (!out.target) return;
    mat->uvMap[map]=out.uv;
    // Map zero otherwise follows the active editing UV. Keep an explicitly chosen first layer.
    if (!out.uv && mesh->uvActiveMap>0 && !mesh->uvMaps.empty() && mesh->uvMaps[0]) {
        extern void SetUVPersonalWithUndo(Mesh*, Material*, int, const std::string&);
        SetUVPersonalWithUndo(mesh,mat,map,mesh->uvMaps[0]->name);
    }
}
struct BakeSlotUndo {
    Material* owner;
    W3dBakedSlot previous;
    bool configured, enabled;
    explicit BakeSlotUndo(Material* m) : owner(m), previous(m->baked), configured(m->bakedConfigured), enabled(m->bakedEnabled) {
        if (!previous.data) previous.data = new Material("", true);
    }
};
static void SwapBakeSlot(void* data) {
    BakeSlotUndo* step = static_cast<BakeSlotUndo*>(data);
    Material* m = step->owner;
    if (std::find(Materials.begin(), Materials.end(), m) == Materials.end()) return;
    if (!m->baked.data) m->baked.data = new Material("", true);
    std::swap(*m->baked.data, *step->previous.data);
    std::swap(m->bakedConfigured, step->configured);
    std::swap(m->bakedEnabled, step->enabled);
    RebindMaterialMeshPart(); RTInvalidate(); g_redraw = true;
}
static void FreeBakeSlotUndo(void* data) { delete static_cast<BakeSlotUndo*>(data); }
void CaptureBakeSlot(Material* m) {
    if (m->bakedConfigured) TexturesWake(m->baked.data);
    TexturesWake(m); LoadAllPendingTextures();
    UndoExternal cmd; cmd.apply = SwapBakeSlot; cmd.free = FreeBakeSlotUndo;
    UndoPushExternal(cmd, new BakeSlotUndo(m));
}
static bool BindsShader(const BakeOutput& out) {
    return out.target || out.channel==BakeColor || out.channel==BakeLitColor;
}
// A repeat bake into the same slots changes pixels only. The texture undo already owns that change.
static bool SameBakeBindings(const Mesh* mesh, const Material* shader, bool sourceLit) {
    for (size_t i=0; i<outputs.size(); ++i) {
        const BakeOutput& out=outputs[i];
        if (!BindsShader(out)) continue;
        if (out.channel==BakeShadows) {
            bool found=false;
            for (size_t j=0; j<shader->layers.size(); ++j) {
                const TexLayer& layer=shader->layers[j];
                if (layer.baked && layer.tex==out.target->tex && layer.uvMap==out.uv &&
                    layer.shadowmask==(jobShadowmask && !mesh->catchesShadows) && layer.localDirectLights==out.localLights) found=true;
            }
            if (!found || (jobShadowmask && !mesh->catchesShadows && (!shader->lighting || !shader->perPixel))) return false;
        } else {
            if (out.channel==BakeLitColor) {
                if (shader->lighting || shader->bakedLitColor!=sourceLit) return false;
                for (size_t j=0; j<shader->layers.size(); ++j) if (shader->layers[j].baked) return false;
            } else if (out.channel==BakeColor && (!shader->lighting || shader->bakedLitColor)) return false;
            if (!out.target) {
                if (!shader->namedVertexColor || !shader->vertexColor || shader->textureOn) return false;
                continue;
            }
            if ((out.channel==BakeColor || out.channel==BakeLitColor) && shader->namedVertexColor) return false;
            int map=W3D_MAP_BASE;
            if (out.channel==BakeMetallic) map=W3D_MAP_METALLIC;
            else if (out.channel==BakeRoughness) map=W3D_MAP_ROUGHNESS;
            else if (out.channel==BakeNormal) map=W3D_MAP_NORMAL;
            else if (out.channel==BakeEmission) map=W3D_MAP_EMISSION;
            else if (out.channel==BakeOcclusion) map=W3D_MAP_OCCLUSION;
            if (shader->MapTexture(map)!=out.target->tex || shader->uvMap[map]!=out.uv) return false;
            const float* coords=mesh->UVOfMap(shader,map);
            if ((coords ? coords : mesh->uv)!=mesh->UVOfLayer(out.uv)) return false;
        }
    }
    return true;
}
// Color layers store RGBA per logical corner. Vertex-domain layers share the
// average of the incident samples at each position, including UV/normal seams.
static void WriteCornerColors(Mesh* mesh,const BakeOutput& out) {
    ColorLayer* layer=mesh->colorLayers[ColorIndex(mesh,out.layer)];
    layer->color.resize(out.pixels.size(),255);
    for (size_t i=0;i<out.covered.size();++i) if (out.covered[i])
        memcpy(&layer->color[i*4],&out.pixels[i*4],4);
    layer->byIndex=false; layer->index.clear();
    if (!layer->perVertex) return;
    struct Sum { double rgba[4] = {}; unsigned count = 0; };
    std::map<std::string,Sum> sums;
    for (int pass=0; pass<2; ++pass) {
        size_t i=0;
        for (const MeshFace& face : mesh->faces3d) for (int v : face.idx) {
            if (v>=0 && v<mesh->vertexSize && out.covered[i/4]) {
                Sum& sum=sums[std::string((const char*)&mesh->vertex[v*3],3*sizeof(GLfloat))];
                if (!pass) {
                    for (int k=0;k<4;++k) sum.rgba[k]+=out.pixels[i+k];
                    ++sum.count;
                } else {
                    for (int k=0;k<4;++k) layer->color[i+k]=(GLubyte)(sum.rgba[k]/sum.count+0.5);
                    if (out.channel==BakeNormal) {
                        const double mid=sum.count*127.5;
                        const double x=sum.rgba[0]-mid, y=sum.rgba[1]-mid, z=sum.rgba[2]-mid;
                        const double len=sqrt(x*x+y*y+z*z);
                        for (int k=0;k<3;++k) {
                            double n=len>0.01*mid ? (sum.rgba[k]-mid)/len : (k==2 ? 1.0 : 0.0);
                            layer->color[i+k]=BakeByte((float)(0.5+0.5*n));
                        }
                    }
                }
            }
            i+=4;
        }
    }
}
struct LayerTargetsUndo { Mesh* mesh; unsigned serial; std::map<std::string,std::string> previous; };
static void SwapLayerTargets(void* data) {
    auto& undo=*static_cast<LayerTargetsUndo*>(data);
    if (W3dObjectLive(undo.mesh) && undo.mesh->serial==undo.serial)
        undo.mesh->bakeLayerTargets.swap(undo.previous);
}
static void FreeLayerTargets(void* data) { delete static_cast<LayerTargetsUndo*>(data); }
static bool CommitJob(std::string& reason) {
    Mesh* m=gBakeMesh;
    for (const BakeOutput& out : outputs) if (!out.target &&
        (m->geoVersion!=bakeGeometry || ColorIndex(m,out.layer)<0 || out.pixels.size()!=(size_t)m->CountCorners()*4)) {
        reason="Color layer changed during bake"; return false;
    }
    UndoGroupStart();
    bool wroteLayers=false;
    for (const BakeOutput& out : outputs) {
        if (!out.target) {
            if (!wroteLayers) UndoCaptureMeshGeo(m);
            WriteCornerColors(m,out);
            wroteLayers=true;
            if (out.channel==BakeColor || out.channel==BakeLitColor) SetObjectBakedColor(m,out.layer);
        }
    }
    if (wroteLayers) {
        m->GenerateRender(false);
        m->ApplyLayersToRender();
    }
    auto targets=m->bakeLayerTargets;
    for (const BakeOutput& out : outputs) {
        if (out.channel!=BakeColor && out.channel!=BakeLitColor) {
            if (out.target) targets.erase(channelKeys[out.channel]);
            else targets[channelKeys[out.channel]]=out.layer;
        }
    }
    if (targets!=m->bakeLayerTargets) {
        UndoExternal cmd; cmd.apply=SwapLayerTargets; cmd.free=FreeLayerTargets;
        UndoPushExternal(cmd,new LayerTargetsUndo{m,m->serial,m->bakeLayerTargets});
        m->bakeLayerTargets.swap(targets);
    }
    for (size_t i=0;i<outputs.size();++i) {
        const BakeOutput& out=outputs[i]; TextureEditable* te=out.target;
        if (!te) continue;
        UndoTextureStart(te,true);
        for (size_t j=0;j<out.covered.size();++j) if (out.covered[j])
            memcpy(&te->rgba[j*4],&out.pixels[j*4],4);
        if (out.channel==BakeShadows || out.channel==BakeColor || out.channel==BakeLitColor) te->alpha=true;
        te->modified=true; if (!TexEditIsExternal(te->tex)) te->inMemory=true;
        TexEditUpload(te,0,0,te->w,te->h); UndoTextureConfirm(true);
    }
    std::set<Material*> updated;
    const bool binds=std::any_of(outputs.begin(),outputs.end(),BindsShader);
    for (size_t g=0; binds && g<m->materialsGroup.size(); ++g) {
        Material* owner = m->materialsGroup[g].material;
        if (!owner || owner == MaterialDefault || !owner->lib.empty() || !updated.insert(owner).second) continue;
        const bool initialize = !owner->bakedConfigured;
        if (!initialize && SameBakeBindings(m,owner->baked.data,owner->lighting)) continue;
        CaptureBakeSlot(owner);
        Material* slot = owner->EnsureBaked();
        if (initialize) {
            for (int k=0; k<W3D_MAPS; ++k) if (m->UVIsPersonal(owner,k)) {
                const float* coords=m->UVOfMap(owner,k);
                if (!coords) coords=m->uv;
                for (size_t uv=0; uv<m->uvMaps.size(); ++uv)
                    if (m->UVOfLayer((int)uv)==coords) { slot->uvMap[k]=(int)uv; break; }
            }
        }
        for (size_t i=0; i<outputs.size(); ++i) if (BindsShader(outputs[i]) && outputs[i].channel!=BakeShadows) ApplyOutput(m,slot,outputs[i],initialize,owner->lighting);
        for (size_t i=0; i<outputs.size(); ++i) if (outputs[i].target && outputs[i].channel==BakeShadows) ApplyOutput(m,slot,outputs[i],initialize,owner->lighting);
    }
    UndoGroupSequentialEnd();
    RebindMaterialMeshPart(); RTInvalidate(); Notify(T("Lighting baked"),false);
    return true;
}

static bool AdvanceJob(int budget, std::string& reason) {
    if (!W3dObjectLive(gBakeMesh) || gBakeMesh->serial!=bakeSerial) { reason="Bake canceled"; ClearJob(); return false; }
    const float progress=RTBakeStep(budget);
    gBakeProgress=(currentOutput+progress)/(float)outputs.size();
    if (RTBakeActive()) return true;
    StagePixels(outputs[currentOutput++]);
    if (currentOutput<outputs.size()) {
        if (BeginOutput(reason)) return true;
        ClearJob(); return false;
    }
    const bool committed=CommitJob(reason);
    ClearJob(); PropsLayoutDirty(); return committed;
}
static void ActionCancel() {
    ClearJob(); Notify(T("Bake canceled"),true); PropsLayoutDirty(); g_redraw=true;
}
static void ActionBake() {
    Mesh* m=ActiveMesh(); if (!m || !outputs.empty()) return;
    std::string reason;
    PickedBake& picks=PickedOf(m);
    const bool mixed=picks.separate && picks.hasColor() ? picks.splitRealtime : gBakeShadowmask;
    if (!StartJob(m,picks,(int)(gBakeSamples+0.5f),mixed,reason)) Notify(T(reason.c_str()),true);
    g_redraw=true;
}
bool PropsBakeNowMode(Mesh* m, Texture* t, int uv, int samples, int shadowmask, std::string* reason) {
    std::string msg; PickedBake picks;
    picks.maps[BakeShadows].tex=t; picks.maps[BakeShadows].uv=uv;
    bool ok=m && StartJob(m,picks,samples,shadowmask<0 ? gBakeShadowmask : shadowmask!=0,msg);
    while (ok && !outputs.empty()) ok=AdvanceJob(1000,msg);
    if (reason) *reason=msg;
    return ok;
}

bool PropsBakeNow(Mesh* m, Texture* t, int uv, int samples, std::string* reason) {
    return PropsBakeNowMode(m, t, uv, samples, -1, reason);
}

void PropsBakeBuild(Properties* p) {
    if (!p) return;
    p->propBake = new GroupPropertie(T("Bake Lighting"));
    p->propBake->icon=(int)IconType::light;
    static void (*const texActions[])()={ActionMenuTex<0>,ActionMenuTex<1>,ActionMenuTex<2>,ActionMenuTex<3>,ActionMenuTex<4>,ActionMenuTex<5>,ActionMenuTex<6>};
    static void (*const uvActions[])()={ActionMenuUV<0>,ActionMenuUV<1>,ActionMenuUV<2>,ActionMenuUV<3>,ActionMenuUV<4>,ActionMenuUV<5>,ActionMenuUV<6>};
    static void (*const layerActions[])()={ToggleBakeLayer<0>,ToggleBakeLayer<1>,ToggleBakeLayer<2>,ToggleBakeLayer<3>,ToggleBakeLayer<4>,ToggleBakeLayer<5>,ToggleBakeLayer<6>};
    const int order[]={BakeColor,BakeShadows,BakeMetallic,BakeRoughness,BakeNormal,BakeEmission,BakeOcclusion};
    p->propBakeMaps.resize(BakeChannelCount);
    p->propBakeSeparate=new PropBool(T("Separate shadows"));
    p->propBakeSeparate->onChange=PropsLayoutDirty;
    for (int i=0;i<BakeChannelCount;++i) {
        const int k=order[i]; PropButton* row=new PropButton(T(channelNames[k]),IconType::texture);
        row->withLabel=true; row->button->dropdown=true; row->action=texActions[k];
        row->AddExtra(IconType::selVertex,layerActions[k],"Vertex Color");
        row->AddExtra(IconType::mesh,uvActions[k],"UV Map");
        p->propBakeMaps[k]=row; p->propBake->properties.push_back(row);
        if (k==BakeColor) p->propBake->properties.push_back(p->propBakeSeparate);
    }
    p->propBakeNoticeTex=new PropLabel("",true); p->propBakeNoticeTex->hidden=true;
    p->propBake->properties.push_back(p->propBakeNoticeTex);
    p->propBakeSamples = new PropFloat(T("Samples"));
    p->propBakeSamples->SetRange(1.0f, 1024.0f);
    p->propBakeSamples->integer = true;
    p->propBakeSamples->fineStep = 8.0f; p->propBakeSamples->thickStep = 32.0f; p->propBakeSamples->dragStep = 0.5f;
    p->propBakeIndirect = new PropBool(T("Indirect light"));
    p->propBakeIndirect->onChange=PropsLayoutDirty;
    p->propBake->properties.push_back(p->propBakeSamples);
    p->propBake->properties.push_back(p->propBakeIndirect);
    p->propBakeBounces = new PropFloat(T("Bounces"));
    p->propBakeBounces->SetRange(1.0f, 8.0f);
    p->propBakeBounces->integer = true;
    p->propBakeBounces->fineStep = 1.0f; p->propBakeBounces->thickStep = 1.0f; p->propBakeBounces->dragStep = 0.05f;
    p->propBake->properties.push_back(p->propBakeBounces);
    p->propBakeDenoiser = new PropBool(T("Denoiser"));
    p->propBake->properties.push_back(p->propBakeDenoiser);
    p->propBakeShadowmask = new PropBool(T("Shadowmask (real-time light)"));
    p->propBake->properties.push_back(p->propBakeShadowmask);
    p->propBakeButton = new PropButton(T("Bake"), IconType::sphere);
    p->propBakeButton->action = ActionBake;
    p->propBake->properties.push_back(p->propBakeButton);
    p->propBakeBar = new PropButton("0%");   // (la barra del progreso, solo mientras hornea)
    p->propBakeBar->button->bar = 0.0f;
    p->propBake->properties.push_back(p->propBakeBar);
    // CANCELAR (la cruz), abajo de la barra: solo mientras hornea (el boton Bake se esconde)
    p->propBakeCancel = new PropButton(T("Cancel"), IconType::close);
    p->propBakeCancel->action = ActionCancel;
    p->propBakeCancel->hidden = true;
    p->propBake->properties.push_back(p->propBakeCancel);
    p->GroupProperties.push_back(p->propBake);
}

// las OTRAS mallas de la escena que ya tienen la luz horneada en 't' (una capa de luz de sus materiales): hornear 'm' en la
// misma textura pisa lo que se cruce con sus UV
static void MeshesWithLightIn(Object* o, Mesh* m, Texture* t, std::vector<std::string>& out) {
    if (!o || out.size() >= 4) return;
    if (o->getType() == ObjectType::mesh && o != (Object*)m) {
        Mesh* me  = (Mesh*)o;
        bool uses = false;
        for (size_t g = 0; g < me->materialsGroup.size() && !uses; g++) {
            Material* mat = me->materialsGroup[g].material;
            if (!mat) continue;
            for (size_t k = 0; k < mat->layers.size() && !uses; k++) uses = mat->layers[k].baked && mat->layers[k].tex == t;
        }
        if (uses) out.push_back(o->name);
    }
    for (size_t i = 0; i < o->Childrens.size(); i++) MeshesWithLightIn(o->Childrens[i], m, t, out);
}
void PropsBakeUpdate(Properties* p, bool visible) {
    if (!p || !p->propBake) return;
    // EL TRABAJO avanza una vez por cuadro (aunque haya varios paneles): ~25 ms por cuadro, el editor sigue andando
    static unsigned int last = 0;
    extern unsigned int w3dGetTicks();
    if (!outputs.empty() && w3dGetTicks() - last >= 10) {
        last = w3dGetTicks();
        std::string reason;
        if (!AdvanceJob(25,reason)) Notify(T(reason.c_str()),true);
        g_redraw = true;
    }
    Mesh* m = visible ? ActiveMesh() : NULL;
    if (p->propBake->visible != (m != NULL)) PropsLayoutDirty();
    p->propBake->visible = (m != NULL);
    if (!m) return;
    PickedBake& el = PickedOf(m);
    for (int k=0;k<BakeChannelCount;++k)
        if (!TextureLive(el.maps[k].tex)) el.maps[k].tex=NULL;
    Texture* shadow=el.maps[BakeShadows].layerMode ? NULL : el.maps[BakeShadows].tex;
    const bool working = RTBakeActive();
    // EL AVISO: esa textura ya tiene la luz de otro objeto
    if (p->propBakeNoticeTex) {
        std::string av;
        if (shadow && !working && (!el.hasColor() || el.separate)) {
            std::vector<std::string> other;
            MeshesWithLightIn(SceneCollection, m, shadow, other);
            for (size_t i = 0; i < other.size(); i++) av += (i ? ", " : "") + other[i];
            if (!av.empty()) av = std::string(T("This texture already has the baked light of")) + ": " + av + ". " +
                                  T("Baking here overwrites where their UVs overlap");
        }
        if (p->propBakeNoticeTex->name != av || p->propBakeNoticeTex->hidden != av.empty()) {
            p->propBakeNoticeTex->name = av; p->propBakeNoticeTex->hidden = av.empty(); PropsLayoutDirty();
        }
    }
    const bool hasColor=el.hasColor();
    for (int k=0;k<BakeChannelCount;++k) {
        PropButton* row=p->propBakeMaps[k];
        const bool layer=el.maps[k].layerMode;
        const std::string name=layer ? (ColorIndex(m,el.maps[k].layer)<0 ? T("None") : el.maps[k].layer) : TexName(el.maps[k].tex);
        row->extras[0]->focusMenu=layer; row->extras[1]->visible=!layer;
        if (row->button->text!=name) { row->button->text=name; PropsLayoutDirty(); }
        const bool hide=working || (k==BakeShadows && hasColor && !el.separate);
        if (row->hidden!=hide) { row->hidden=hide; PropsLayoutDirty(); }
    }
    bool* separateValue=hasColor && !working ? &el.separate : NULL;
    if (p->propBakeSeparate->value!=separateValue) PropsLayoutDirty();
    p->propBakeSeparate->value=separateValue;
    p->propBakeIndirect->value = working ? NULL : &gBakeIndirect;
    p->propBakeSamples->value = working ? NULL : &gBakeSamples;
    p->propBakeBounces->value = (working || !gBakeIndirect) ? NULL : &gBakeBounces;
    p->propBakeDenoiser->value = (working || !gBakeIndirect) ? NULL : &gBakeDenoiser;
    if (p->propBakeShadowmask) p->propBakeShadowmask->value = (working || (hasColor && !el.separate)) ? NULL : hasColor ? &el.splitRealtime : &gBakeShadowmask;
    // MIENTRAS HORNEA: sin la textura ni la capa UV (no se cambian a mitad de camino) ni el boton Bake; la barra y abajo
    // Cancelar
    {
        bool change = false;
        if (p->propBakeButton->hidden != working) { p->propBakeButton->hidden = working; change = true; }
        if (p->propBakeBar->hidden != !working) { p->propBakeBar->hidden = !working; change = true; }
        if (p->propBakeCancel && p->propBakeCancel->hidden != !working) { p->propBakeCancel->hidden = !working; change = true; }
        if (change) PropsLayoutDirty();
    }
    if (working) {
        char b[32]; snprintf(b, sizeof(b), "%d%%", (int)(gBakeProgress * 100.0f));
        p->propBakeBar->button->text = b;
        p->propBakeBar->button->bar = gBakeProgress;
    }
}
