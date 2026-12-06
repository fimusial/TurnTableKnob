#pragma once

#include "vstgui/vstgui.h"

#include "itimelinecontrolprocessor.h"
#include "holdcontrol.h"

using namespace VSTGUI;

namespace TTK
{
    class TimelineControl : public CControl
    {
    public:
        TimelineControl(
            const CRect& viewSize,
            const CRect& timelineBox,
            const CRect& filePathBox,
            const CRect& holdIndicatorBox,
            const CRect& deClickerBox,
            IControlListener* listener,
            ITimelineControlProcessor& processor);

        ~TimelineControl();
        void draw(CDrawContext* context) override;
        void onMouseDownEvent(MouseDownEvent& event) override;
        void onMouseMoveEvent(MouseMoveEvent& event) override;
        void onMouseUpEvent(MouseUpEvent& event) override;
        void onMouseWheelEvent(MouseWheelEvent& event) override;
        CBaseObject* newCopy() const override { return new TimelineControl(*this); }

    private:
        class FileDropTarget
            : public DropTargetAdapter,
            public NonAtomicReferenceCounted
        {
        public:
            FileDropTarget(TimelineControl& owner) : owner(&owner) {}
            void detach() { owner = nullptr; }

            DragOperation onDragEnter(DragEventData eventData) override;
            DragOperation onDragMove(DragEventData eventData) override;
            bool onDrop(DragEventData eventData) override;

        private:
            TimelineControl* owner;
        };

        CRect timelineBox;
        CRect filePathBox;
        CRect holdIndicatorBox;
        CRect deClickerBox;

        SharedPointer<CBitmap> panelBackgroundBitmap;
        HoldControl* holdControl;
        ITimelineControlProcessor& processor;
        UTF8String filePath;
        std::vector<CPoint> waveform;
        SharedPointer<FileDropTarget> dropTarget;
        SharedPointer<CVSTGUITimer> timer;

        void selectNewFile();
        void readNewFile(const char* path);
        void readProcessorSegment();
        void readProcessorFilePath();
    };
}
