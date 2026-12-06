#include "timelinecontrol.h"

#include "vstgui/lib/platform/platformfactory.h"
#include "../cids.h"
#include "../consts.h"
#include "../resourcemanager.h"
#include "cdrawcontextextensions.h"

namespace TTK
{
    TimelineControl::TimelineControl(
        const CRect& viewSize,
        const CRect& timelineBox,
        const CRect& filePathBox,
        const CRect& holdIndicatorBox,
        const CRect& deClickerBox,
        IControlListener* listener,
        ITimelineControlProcessor& processor)
        : CControl(viewSize, listener, Playhead),
        timelineBox(timelineBox),
        filePathBox(filePathBox),
        holdIndicatorBox(holdIndicatorBox),
        deClickerBox(deClickerBox),
        processor(processor),
        filePath(DEFAULT_FILE_PATH),
        waveform(0)
    {
        std::string panelBackgroundContent = ResourceManager::getFileContent("panel-background.bmp");

        const IPlatformFactory& factory = VSTGUI::getPlatformFactory();
        panelBackgroundBitmap
            = VSTGUI::owned(
                new CBitmap(
                    factory.createBitmapFromMemory(
                        panelBackgroundContent.c_str(),
                        (unsigned int)panelBackgroundContent.size())));

        readProcessorSegment();
        readProcessorFilePath();

        holdControl = new HoldControl(viewSize, listener, processor);
        listener->controlTagDidChange(holdControl);

        dropTarget = makeOwned<FileDropTarget>(*this);
        setDropTarget(dropTarget);

        timer = makeOwned<CVSTGUITimer>(
            [this](auto*) { invalid(); },
            TIMER_DELAY_MS,
            true);
    }

    TimelineControl::~TimelineControl()
    {
        dropTarget->detach();
        setDropTarget(nullptr);

        listener->controlTagWillChange(holdControl);
        delete holdControl;
    }

    void TimelineControl::draw(CDrawContext* context)
    {
        const std::string& processorFilePath = processor.getFilePath();
        if (!processorFilePath.empty() && filePath != processorFilePath)
        {
            readProcessorSegment();
            readProcessorFilePath();
        }

        // panel background
        context->drawBitmap(panelBackgroundBitmap, getViewSize());

        // timeline background
        context->setLineWidth(ThinLine);
        context->setFrameColor(BorderColor);
        context->setFillColor(BackgroundColor);
        context->drawRect(timelineBox, kDrawFilledAndStroked);

        // file path box
        CRect filePathStringBox = filePathBox;
        filePathStringBox.inset(4, 4);
        filePathStringBox.offset(0, -1);
        context->setFontColor(TextColor);
        context->setFont(kSystemFont, filePathStringBox.getHeight());
        context->drawString(filePath, filePathStringBox, kRightText);
        context->setLineWidth(ThinLine);
        context->setFrameColor(BorderColor);
        context->drawRect(filePathBox, kDrawStroked);

        if (waveform.empty())
        {
            setDirty(false);
            return;
        }

        // waveform
        {
            double start = (double)processor.getWindowStart() / SAMPLE_WAVEFORM_RATIO;
            double end = (double)processor.getWindowEnd() / SAMPLE_WAVEFORM_RATIO;

            CDrawContext::Transform _(*context, CGraphicsTransform()
                .translate(-start, 0.0)
                .scale(timelineBox.getWidth() / (end - start), 1.0));

            context->setLineWidth(ThickLine);
            context->setFrameColor(WaveformColor);
            drawPolygon(context, waveform, (size_t)start, (size_t)end);
        }

        // playhead bar
        double playhead = processor.getPlayheadValue();
        if (0.0 < playhead && playhead < 1.0)
        {
            playhead *= timelineBox.getWidth();
            CRect playheadBar(playhead - 1.0, 0.0, playhead + 1.0, timelineBox.getHeight());
            context->setFillColor(MainColor);
            context->drawRect(playheadBar, kDrawFilled);
        }

        // hold indicator
        if (processor.getHoldValue())
        {
            CRect holdIndicatorEllipseBox = holdIndicatorBox;
            holdIndicatorEllipseBox.setWidth(holdIndicatorEllipseBox.getHeight());
            holdIndicatorEllipseBox.inset(4, 4);
            CRect holdIndicatorStringBox = holdIndicatorBox;
            holdIndicatorStringBox.inset(4, 4);
            holdIndicatorStringBox.offset(0, -1);
            context->setFontColor(TextColor);
            context->setFont(kSystemFont, holdIndicatorStringBox.getHeight());
            context->drawString("HOLD", holdIndicatorStringBox, kRightText);
            context->setFrameColor(BorderColor);
            context->setFillColor(MainColor);
            context->drawEllipse(holdIndicatorEllipseBox, kDrawFilledAndStroked);
            context->setLineWidth(ThinLine);
            context->drawRect(holdIndicatorBox, kDrawStroked);
        }

        // de clicker
        CRect deClickerStringBox = deClickerBox;
        deClickerStringBox.inset(4, 4);
        deClickerStringBox.offset(0, -1);
        CRect deClickerBarBox = deClickerBox;
        deClickerBarBox.inset(4, 4);
        deClickerBarBox.right = deClickerBarBox.left + processor.getDeClickerValue() * deClickerBox.getWidth() * 0.5;
        context->setFontColor(TextColor);
        context->setFont(kSystemFont, deClickerStringBox.getHeight());
        context->drawString("DC", deClickerStringBox, kRightText);
        context->setLineWidth(ThinLine);
        context->setFrameColor(BorderColor);
        context->drawRect(deClickerBox, kDrawStroked);
        context->setFillColor(MainColor);
        context->drawRect(deClickerBarBox, kDrawFilledAndStroked);

        setDirty(false);
    }

    void TimelineControl::onMouseDownEvent(MouseDownEvent& event)
    {
        if (!event.buttonState.isLeft())
        {
            return;
        }

        event.consumed = true;

        if (filePathBox.pointInside(event.mousePosition))
        {
            selectNewFile();
            return;
        }

        if (waveform.empty())
        {
            return;
        }

        if (isEditing())
        {
            return;
        }

        beginEdit();
        holdControl->begin();
        setValue(event.mousePosition.x / timelineBox.getWidth());
        processor.resetPlayhead(getValue());
        processor.setUiPlayheadValue(getValue());
        valueChanged();
    }

    void TimelineControl::onMouseMoveEvent(MouseMoveEvent& event)
    {
        if (waveform.empty())
        {
            return;
        }

        if (!isEditing())
        {
            return;
        }

        setValue(event.mousePosition.x / timelineBox.getWidth());
        processor.setUiPlayheadValue(getValue());
        valueChanged();

        event.consumed = true;
    }

    void TimelineControl::onMouseUpEvent(MouseUpEvent& event)
    {
        if (waveform.empty())
        {
            return;
        }

        if (!event.buttonState.isLeft())
        {
            return;
        }

        if (isEditing())
        {
            holdControl->end();
            endEdit();
        }

        processor.setUiPlayheadValue(-1.0);
        event.consumed = true;
    }

    void TimelineControl::onMouseWheelEvent(MouseWheelEvent& event)
    {
        if (waveform.empty())
        {
            return;
        }

        int direction = event.deltaY > 0.0 ? 1 : -1;

        if (event.modifiers.has(ModifierKey::Control))
        {
            processor.zoomSegment(ZOOM_SPEED * direction);
        }
        else
        {
            processor.scrollSegment(SCROLL_SPEED * direction);
        }

        invalid();
        event.consumed = true;
    }

    DragOperation TimelineControl::FileDropTarget::onDragEnter(DragEventData eventData)
    {
        return DragOperation::Copy;
    }

    DragOperation TimelineControl::FileDropTarget::onDragMove(DragEventData eventData)
    {
        return DragOperation::Copy;
    }

    bool TimelineControl::FileDropTarget::onDrop(DragEventData eventData)
    {
        if (!owner)
        {
            return false;
        }

        if (!eventData.drag)
        {
            return false;
        }

        for (unsigned int index = 0; index < eventData.drag->getCount(); index++)
        {
            const void* data = nullptr;
            IDataPackage::Type type = IDataPackage::kError;
            eventData.drag->getData(index, data, type);
            if (type != IDataPackage::kFilePath || !data)
            {
                continue;
            }

            owner->readNewFile(static_cast<const char*>(data));
            return true;
        }

        return false;
    }

    void TimelineControl::selectNewFile()
    {
        CNewFileSelector* selector = CNewFileSelector::create(getFrame(), CNewFileSelector::kSelectFile);
        if (!selector)
        {
            return;
        }

        selector->setTitle("Select an audio file");
        selector->setAllowMultiFileSelection(false);
        selector->addFileExtension(CFileExtension("WAVE", "wav"));
        selector->addFileExtension(CFileExtension("MP3", "mp3"));
        selector->addFileExtension(CFileExtension("FLAC", "flac"));
        selector->run(this);

        readNewFile(selector->getSelectedFile(0));

        selector->forget();
    }

    void TimelineControl::readNewFile(const char* path)
    {
        if (path && processor.readNewFile(path))
        {
            readProcessorSegment();
            readProcessorFilePath();
            invalid();
        }
        else
        {
            filePath = ERROR_FILE_PATH;
        }
    }

    void TimelineControl::readProcessorSegment()
    {
        waveform.clear();

        AudioSegment32* segment = processor.getSegment();
        if (!segment)
        {
            return;
        }

        waveform.resize(segment->sampleCount / SAMPLE_WAVEFORM_RATIO);

        int channelCount = (int)segment->channels.size();
        double height = timelineBox.getHeight();
        for (size_t waveformSample = 0; waveformSample < waveform.size(); waveformSample++)
        {
            double sum = 0.0;
            for (int channel = 0; channel < channelCount; channel++)
            {
                sum += segment->channels[channel][waveformSample * SAMPLE_WAVEFORM_RATIO];
            }

            double y = ((sum / channelCount) + 1) / 2 * height;
            waveform[waveformSample] = CPoint(waveformSample, y);
        }
    }

    void TimelineControl::readProcessorFilePath()
    {
        const std::string& newFilePath = processor.getFilePath();
        filePath = newFilePath.empty() ? DEFAULT_FILE_PATH : newFilePath;
    }
}
