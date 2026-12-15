#include "ViewPorts/VideoPicker.h"
#include "ViewPorts/Notifications.h"
#include "ViewPorts/PopUp/FileBrowser.h"
#include "WhiskUI/widgets/PopupMenu.h"
#include "io/ProjectResources.h"
#include "io/StripMedia.h"
#include "io/W3dContainer.h"
#include "objects/Objects.h"
#include "render/RenderOptions.h"
#include "W3dLang.h"
#include <algorithm>

namespace {
enum { LinkVideo, PackVideo, FirstVideo };
PopupMenu* picker = NULL;
std::vector<W3dResourceItem> videos;
void (*picked)(const std::string&) = NULL;
unsigned sceneSerial = 0;

bool SameScene() {
    return picked && SceneCollection && SceneCollection->serial == sceneSerial;
}

void ChooseFile(const std::string& file, bool pack) {
    if (!SameScene() || file.empty()) return;
    if (W3dStripMediaProbe(file).width <= 0) {
        Notify(T("Cannot decode video strip"), true);
        return;
    }
    if (!pack) {
        W3dExternalRefMark(file);
        picked(W3dLoadExternal(file, "videos"));
        return;
    }
    if (!W3dContainerEnsure()) return;
    const bool external = W3dRefIsExternal(file);
    if (external) W3dExternalRefUnmark(file);
    const std::string entry = W3dImportAsset(file, "videos");
    if (external) W3dExternalRefMark(file);
    if (!W3dContainerExists(entry)) {
        Notify(T("Could not pack video"), true);
        return;
    }
    W3dResourcesViewInvalidate();
    picked(entry);
}

void LinkFile(const std::string& file) { ChooseFile(file, false); }
void PackFile(const std::string& file) { ChooseFile(file, true); }

void ChooseVideo(int id) {
    if (!SameScene()) return;
    if (OpenMenu == picker) { picker->Close(); OpenMenu = NULL; }
    if (id == LinkVideo || id == PackVideo) {
        OpenFileBrowser(T(id == LinkVideo ? "Link external video" : "Pack video into the .w3d"),
                        T("Open"), ".mp4 .mov .webm .mkv .avi .gif .m4v",
                        id == LinkVideo ? LinkFile : PackFile);
    } else if (id >= FirstVideo && (size_t)(id - FirstVideo) < videos.size()) {
        picked(videos[id - FirstVideo].id);
    }
}
}

void OpenVideoPicker(int x, int y, const std::string& current, void (*pick)(const std::string&)) {
    if (!SceneCollection || !pick) return;
    if (!picker) picker = new PopupMenu();
    if (OpenMenu) OpenMenu->Close();
    picker->Clear();
    picker->title = T("Video");
    picker->action = ChooseVideo;
    picker->gridCols = 3;
    picker->gridCell = 84 * GlobalScale;
    picker->Add(T("External video"), LinkVideo, IconType::archive);
    picker->Add(T("Pack video"), PackVideo, IconType::plus);
    W3dViewRecList(W3D_VIEW_VIDEOS, videos);
    for (size_t i = 0; i < videos.size(); ++i)
        picker->Add(videos[i].name, (int)i + FirstVideo, IconType::video)->green = videos[i].id == current;
    extern int MenuScreenW, MenuScreenH;
    picked = pick;
    sceneSerial = SceneCollection->serial;
    picker->Open(x, y, MenuScreenW, MenuScreenH);
    OpenMenu = picker;
    g_redraw = true;
}

void UpdateVideoPickerThumbnails() {
    if (!picker || OpenMenu != picker || !picker->open || !SameScene()) return;
    const int cols = picker->GridColumns();
    if (cols < 1) return;
    const int end = (std::min)((int)picker->items.size(), (picker->scroll + picker->VisibleRows()) * cols);
    for (int i = picker->scroll * cols; i < end; ++i) {
        MenuItem& item = *picker->items[i];
        const int index = item.id - FirstVideo;
        if (index < 0 || item.thumb) continue;
        const W3dStripThumbnails& thumbs = W3dStripMediaThumbs(videos[index].id);
        item.thumb = thumbs.At(thumbs.duration * 0.5);
        item.thumbW = thumbs.width;
        item.thumbH = thumbs.height;
    }
}
