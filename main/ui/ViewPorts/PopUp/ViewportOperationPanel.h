#ifndef VIEWPORT_OPERATION_PANEL_H
#define VIEWPORT_OPERATION_PANEL_H
#include "PopUpBase.h"
class ViewportBase;

class ViewportOperationPanel : public CardPanel {
public:
    ViewportOperationPanel(ViewportBase* owner, int width);
    virtual ~ViewportOperationPanel();
    static ViewportOperationPanel* Current(const ViewportBase* owner = NULL);
    static bool ToolbarAction(ViewportBase* owner, int role);
    bool OwnedBy(const ViewportBase* viewport) const { return owner == viewport; }
    static void AcceptActive();
    static void CancelActive();
    virtual void CancelOperation() = 0;
    void Render() W3D_OVERRIDE;
    bool Click(int mx, int my) W3D_OVERRIDE;
    bool Key(int key) W3D_OVERRIDE;
    void Close() W3D_OVERRIDE;
protected:
    ViewportBase* owner;
    int panelWidth;
    Card* list;
    Card* frame;
    void AddActions();
    void ResizeGroup();
    void Relocate();
    virtual void ChoiceExtent(int& top, int& bottom) const {}
    virtual void DrawChoices() {}
};
#endif
