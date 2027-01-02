// In-place editing. The buffer owns text commands, never the viewport or its camera.
#include "ViewPorts/TextEdit.h"
#include "ViewPorts/Editor2D.h"
#include "ViewPorts/ViewPort3D.h"
#include "WhiskUI/io/TextCarets.h"
#include <cmath>
#include "undo/Undo.h"
namespace {
ViewportBase* textView=NULL;
IDE* textBuffer=NULL;
bool selectingText=false;
bool undoCaptured=false;
struct TextChange {
    Text2D* object;
    unsigned serial;
    std::string text;
    explicit TextChange(Text2D* t):object(t),serial(t->serial),text(t->text) {}
    static void Apply(void* data) {
        TextChange* step=static_cast<TextChange*>(data);
        if(W3dLiveObjectSerial(step->object,step->serial)) step->object->text.swap(step->text);
    }
    static void Free(void* data){ delete static_cast<TextChange*>(data); }
};
struct ScreenCaret {
    size_t offset;
    unsigned row;
    float x,y,bx,by;
};
std::vector<ScreenCaret> textStops;

size_t TextOffset(const IDE& ed,int line,int col) {
    size_t offset=col;
    for(int i=0;i<line;++i) offset+=ed.lines[i].size()+1;
    return offset;
}
void TextCursorAt(IDE& ed,size_t offset,bool extend) {
    for(size_t i=0;i<ed.lines.size();++i) {
        if(offset<=ed.lines[i].size()) {ed.CursorA((int)i,(int)offset,extend);return;}
        offset-=ed.lines[i].size()+1;
    }
    ed.End(extend);
}
void TextPick(int x,int y,bool extend) {
    float px=(float)(x-textView->x),py=(float)(y-textView->y);
    // Resolve the nearest insertion boundary before mutating the selection.
    size_t index=0;
    float best=1e30f;
    for(size_t i=0;i<textStops.size();++i) {
        const ScreenCaret& p=textStops[i];
        float dx=p.bx-p.x,dy=p.by-p.y;
        float f=((px-p.x)*dx+(py-p.y)*dy)/std::max(0.001f,dx*dx+dy*dy);
        f=std::max(0.08f,std::min(0.92f,f));
        float ex=px-p.x-f*dx,ey=py-p.y-f*dy,d=ex*ex+ey*ey;
        if(d<best){best=d;index=i;}
    }
    if(!textStops.empty()) TextCursorAt(*textBuffer,textStops[index].offset,extend);
}
void FillTextQuad(float ax,float ay,float bx,float by,float cx,float cy,float dx,float dy) {
    float points[]={ax,ay,bx,by,cx,cy,ax,ay,cx,cy,dx,dy};
    w3dEngine::VertexPointer2f(0,points);
    w3dEngine::DrawTrianglesArray(6);
}
void TextStroke(const ScreenCaret& p,float width) {
    const float dx=p.bx-p.x,dy=p.by-p.y;
    const float norm=std::max(0.001f,(float)std::sqrt(dx*dx+dy*dy));
    const float a=width*dy/norm,b=-width*dx/norm;
    FillTextQuad(p.x-a,p.y-b,p.x+a,p.y+b,p.bx+a,p.by+b,p.bx-a,p.by-b);
}
}
void TextEditChanging(IDE* buffer) {
    if(buffer!=textBuffer || undoCaptured) return;
    UndoExternal undo;
    undo.apply=TextChange::Apply;undo.free=TextChange::Free;
    UndoPushExternal(undo,new TextChange(buffer->textObject));undoCaptured=true;
}
void TextEditEnd() {
    IDE* old=textBuffer;
    if(!old) return;
    if(W3dLiveObjectSerial(old->textObject,old->textSerial)) {
        old->SyncMemory();ReleaseWorldTextCarets(*old->textObject);
    }
    textBuffer=NULL;textView=NULL;selectingText=false;undoCaptured=false;
    KeyboardForgetIDE(old);
    std::vector<ScreenCaret>().swap(textStops);
    delete old;
    g_redraw=true;
}
bool TextEditOwnsBuffer(IDE* buffer) {return buffer && textBuffer==buffer && TextEditBuffer(textView)!=NULL;}
void TextEditViewDestroyed(ViewportBase* view) { if(view==textView) TextEditEnd(); }
IDE* TextEditBuffer(ViewportBase* view) {
    if(!textBuffer || !view || view!=textView) return NULL;
    if(ActiveObj!=textBuffer->textObject || !W3dLiveObjectSerial(textBuffer->textObject,textBuffer->textSerial)) {
        TextEditEnd();return NULL;
    }
    return textBuffer;
}
void TextEditBegin(ViewportBase* view,Text2D* object) {
    if(!view || !object) return;
    if(TextEditBuffer(view) && object==textBuffer->textObject) return;
    TextEditEnd();
    textBuffer=new IDE(object);
    textView=view;
    textBuffer->CursorA((int)textBuffer->lines.size()-1,(int)textBuffer->lines.back().size(),false);
    viewPortActive=view;
    g_redraw=true;
}
static void UpdateTextStops(ViewportBase* view) {
    textStops.clear();
    Text2D* obj=textBuffer->textObject;
    if(view->ViewportKind()==1 && !obj->InCanvas()){
        Viewport3D* vp=static_cast<Viewport3D*>(view);
        const std::vector<TextCaret>& marks=WorldTextCarets(*obj);
        Matrix4 transform; obj->GetWorldMatrix(transform);
        const float z=obj->solid?obj->depth:0;
        for(size_t i=0;i<marks.size();++i){
            const TextCaret& m=marks[i]; ScreenCaret p;
            p.offset=m.offset;p.row=m.row;
            if(vp->ProjectPoint(transform*Vector3(m.x,m.y,z),p.x,p.y) &&
               vp->ProjectPoint(transform*Vector3(m.x,m.y+m.height,z),p.bx,p.by)) textStops.push_back(p);
        }
    } else if(view->ViewportKind()==6 && obj->InCanvas()){
        Editor2D* ed=static_cast<Editor2D*>(view);
        std::vector<TextCaret> marks;
        for(size_t i=0;i<ed->positions.size();++i) if(ed->positions[i].obj==obj) {
            CanvasTextCarets(*obj,ed->positions[i],ed->lastEsc,marks);break;
        }
        for(size_t i=0;i<marks.size();++i) {
            const TextCaret& m=marks[i];
            ScreenCaret p={m.offset,m.row,m.x,m.y,m.x,m.y+m.height};
            textStops.push_back(p);
        }
        for(Object* parent=obj;parent && UI2D_IsElement2D(parent);parent=parent->Parent){
            const float angle=static_cast<Element2D*>(parent)->rot2d*0.01745329252f;
            if(angle==0) continue;
            for(size_t i=0;i<ed->positions.size();++i) if(ed->positions[i].obj==parent){
                float x=ed->positions[i].sx,y=ed->positions[i].sy;
                float c=std::cos(angle),s=std::sin(angle);
                for(size_t j=0;j<textStops.size();++j) {
                    ScreenCaret& p=textStops[j];
                    float ax=p.x-x,ay=p.y-y,bx=p.bx-x,by=p.by-y;
                    p.x=x+c*ax-s*ay;p.y=y+s*ax+c*ay;
                    p.bx=x+c*bx-s*by;p.by=y+s*bx+c*by;
                }
                break;
            }
        }
    }
}
void TextEditDraw(ViewportBase* view) {
    IDE* editor=TextEditBuffer(view);if(!editor) return;
    editor->SyncMemory();
    UpdateTextStops(view);
    const size_t current=TextOffset(*editor,editor->curLin,editor->curCol);
    const size_t anchor=editor->hasSel?TextOffset(*editor,editor->selLin,editor->selCol):current;
    const size_t lo=std::min(anchor,current),hi=std::max(anchor,current);
    w3dEngine::Disable(w3dEngine::DepthTest);w3dEngine::Disable(w3dEngine::Texture2D);
    w3dEngine::DisableArray(w3dEngine::TexCoordArray);w3dEngine::DisableArray(w3dEngine::ColorArray);
    w3dEngine::EnableArray(w3dEngine::VertexArray);
    w3dEngine::Enable(w3dEngine::Blend); w3dEngine::BlendAlpha();
    const ScreenCaret* caret=NULL;
    for(size_t i=0;i<textStops.size();++i) {
        const ScreenCaret& a=textStops[i];
        if(a.offset==current) caret=&a;
        if(a.offset<lo || a.offset>=hi || i+1>=textStops.size()) continue;
        const ScreenCaret& b=textStops[i+1];
        if(a.row!=b.row) continue;
        w3dEngine::Color4f(0.18f,0.56f,1,0.43f);
        FillTextQuad(a.x,a.y,b.x,b.y,b.bx,b.by,a.bx,a.by);
    }
    if(caret){
        float r=std::max(1,GlobalScale)*0.75f;
        w3dEngine::Color4f(0.06f,0.06f,0.06f,1);TextStroke(*caret,r+1);
        w3dEngine::Color4f(1,1,1,1);TextStroke(*caret,r);
    }
    w3dEngine::Color4f(1,1,1,1);
}
bool TextEditPress(ViewportBase* view,int x,int y,bool extend,bool touch) {
    IDE* editor=TextEditBuffer(view);
    if(!editor || view->OnBar(x,y) || view->OnToolbar(x,y)) return false;
    viewPortActive=view;
    UpdateTextStops(view);
    TextPick(x,y,extend);selectingText=true;g_redraw=true;
    (void)touch;
    return true;
}
bool TextEditMotion(int x,int y) {
    if(!selectingText || !TextEditBuffer(textView)) return false;
    TextPick(x,y,true);g_redraw=true;return true;
}
bool TextEditRelease(bool touch) {
    if(!selectingText || !TextEditBuffer(textView)) return false;
    selectingText=false;
    if(touch) KeyboardIDEOpen(textBuffer);
    g_redraw=true;return true;
}
