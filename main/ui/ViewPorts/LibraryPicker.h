// Folder browser for property selectors. Callers supply compatible entries and
// keep their own choice IDs. Navigation never dispatches a property change.
#ifndef W3D_LIBRARY_PICKER_H
#define W3D_LIBRARY_PICKER_H
#include "WhiskUI/widgets/PopupMenu.h"
#include "W3dLang.h"
#include <map>
#include <vector>
#include <limits>

class LibraryPicker {
    struct Entry {
        std::string label;
        int id, icon;
        bool selected;
        Entry(const std::string& n, int i, int k, bool s) : label(n), id(i), icon(k), selected(s) {}
    };
    struct Page {
        int parent;
        std::string label, library;
        std::map<std::string,int> children;
        std::vector<Entry> entries;
        Page(int p, const std::string& n) : parent(p), label(n) {}
    };
    PopupMenu* menu;
    std::vector<Page> pages;
    int current;
    std::string title;
    void (*choose)(int);
    void (*loadLibrary)(int, const std::string&);
    static LibraryPicker*& Active() { static LibraryPicker* picker=NULL; return picker; }
    static int FolderId(int page) { return (std::numeric_limits<int>::max)()-page; }
    static void Dispatch(int id) {
        LibraryPicker* picker=Active();
        if (!picker) return;
        const int page=FolderId(id);
        if (page<0 || page>=(int)picker->pages.size()) {
            picker->choose(id);
            return;
        }
        const int x=picker->menu->x, y=picker->menu->y;
        picker->current=page;
        std::string source;
        source.swap(picker->pages[page].library);
        if (!source.empty() && picker->loadLibrary) picker->loadLibrary(page,source);
        picker->Build();
        picker->menu->Open(x,y,MenuScreenW,MenuScreenH);
        picker->menu->closeFar=false;
        OpenMenu=picker->menu;
    }
public:
    void Reset(PopupMenu& popup, const std::string& label, int cell, void (*apply)(int),
               void (*load)(int,const std::string&)=NULL) {
        Active()=this; menu=&popup; current=0; title=label; choose=apply; loadLibrary=load;
        pages.clear(); pages.push_back(Page(-1,label));
        menu->closeFar=true; menu->action=Dispatch; menu->gridCols=4; menu->gridCell=cell;
    }
    int Child(int parent, const std::string& key, const std::string& label) {
        std::map<std::string,int>::iterator it=pages[parent].children.find(key);
        if (it!=pages[parent].children.end()) return it->second;
        const int index=(int)pages.size();
        pages[parent].children[key]=index;
        pages.push_back(Page(parent,label));
        return index;
    }
    int Folder(int parent, const std::string& path) {
        for (size_t start=0; start<path.size();) {
            const size_t slash=path.find('/',start);
            const std::string name=path.substr(start,slash-start);
            if (!name.empty()) parent=Child(parent,name,name);
            if (slash==std::string::npos) break;
            start=slash+1;
        }
        return parent;
    }
    void Library(const std::string& name) {
        // A linked library and a local folder may have the same display name.
        const int page=Child(0,std::string(1,'\0')+name,name);
        pages[page].library=name;
    }
    void Add(int page, const std::string& label, int id, int icon, bool selected=false) {
        pages[page].entries.push_back(Entry(label,id,icon,selected));
    }
    void Build() {
        const Page& page=pages[current];
        menu->Clear(); menu->title=title;
        std::string path;
        for (int p=current; p>0; p=pages[p].parent)
            path=pages[p].label+(path.empty() ? "" : " / "+path);
        if (!path.empty()) menu->title+=" / "+path;
        if (page.parent>=0) menu->Add(T("Back"),FolderId(page.parent),IconType::folder);
        for (std::map<std::string,int>::const_iterator it=page.children.begin(); it!=page.children.end(); ++it)
            menu->Add(pages[it->second].label,FolderId(it->second),IconType::folder);
        for (size_t i=0;i<page.entries.size();++i) {
            const Entry& e=page.entries[i];
            menu->Add(e.label,e.id,e.icon)->green=e.selected;
        }
    }
    bool IsFolder(int id) const { return id>=0 && FolderId(id)<(int)pages.size(); }
};
#endif
