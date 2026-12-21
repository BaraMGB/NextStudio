
/*

This file is part of NextStudio.
Copyright (c) Steffen Baranowsky 2019-2025.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU Affero General Public License as published
by the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU Affero General Public License for more details.

You should have received a copy of the GNU Affero General Public License
along with this program.  If not, see https://www.gnu.org/licenses/.

==============================================================================
*/

#include "SongEditorView.h"
#include "ClipGestureLimits.h"
#include "Browser_Base.h"
#include "ClipOverwriteCommand.h"
#include "MidiFiles.h"
#include "FolderCollectionDrawing.h"
#include "TimeUtils.h"
#include "Utilities.h"

SongEditorView::SongEditorView(EditViewState &evs, MenuBar &toolBar, TimeLineComponent &timeLine)
    : m_editViewState(evs),
      m_toolBar(toolBar),
      m_timeLine(timeLine),
      m_timeRangeOverlay(*this)
{
    juce::Desktop::getInstance().addFocusChangeListener(this);
    setWantsKeyboardFocus(true);
    setName("SongEditorView");
    m_lassoComponent.setProjection([this](juce::Point<double> point)
    { return juce::Point<float>{m_timeLine.beatsToX(point.x), laneToViewY(point.y)}; });

    addAndMakeVisible(m_timeRangeOverlay);
    m_timeRangeOverlay.setAlwaysOnTop(true);

    clearSelectedTimeRange();

    m_editViewState.m_edit.getTransport().addChangeListener(this);
    m_editViewState.m_selectionManager.addChangeListener(this);
    m_editViewState.m_trackHeightManager->addChangeListener(this);
    m_editViewState.m_thumbNailManager->addChangeListener(this);
}

SongEditorView::~SongEditorView()
{
    juce::Desktop::getInstance().removeFocusChangeListener(this);
    stopEdgeScroll();
    m_editViewState.m_thumbNailManager->removeChangeListener(this);
    m_editViewState.m_trackHeightManager->removeChangeListener(this);
    m_editViewState.m_edit.getTransport().removeChangeListener(this);
    m_editViewState.m_selectionManager.removeChangeListener(this);
}

void SongEditorView::setTool(Tool tool)
{
    if (tool != m_toolMode)
        cancelDrag();
    m_toolMode = tool;
    syncToolButtonsFromState();
    const auto mods = juce::ModifierKeys::getCurrentModifiers();
    for (auto* lane : m_trackLanes)
        lane->refreshCursor(mods);

    const auto mouse = juce::Desktop::getInstance().getMainMouseSource();
    auto* cursorOwner = mouse.getComponentUnderMouse();
    // Master is an external lane, not a member of m_trackLanes.
    if (auto* lane = dynamic_cast<TrackLaneComponent*>(cursorOwner); lane && !m_trackLanes.contains(lane))
        lane->refreshCursor(mods);

    const auto point = getLocalPoint(nullptr, mouse.getScreenPosition()).toInt();
    if (getLocalBounds().contains(point))
    {
        if (m_timeRangeOverlay.hitTest(point.x, point.y))
            m_timeRangeOverlay.updateCursor(point);
        // JUCE retains the old cursor owner until the pointer moves. Resolve
        // the new hit target directly, including Pointer's selected-range edges.
        if (auto* target = getComponentAt(point); target && cursorOwner && (cursorOwner == this || isParentOf(cursorOwner)))
            cursorOwner->setMouseCursor(target->getMouseCursor());
    }
}

void SongEditorView::paintOverChildren(juce::Graphics &g)
{
    using namespace juce::Colours;
    auto &sm = m_editViewState.m_selectionManager;
    const auto area = getLocalBounds().toFloat();

    if (m_draggedClip)
    {
        const auto expandedSelection = FolderCollection::clips(sm);
        // Hidden child lanes cannot show ghosts: project selected collections
        // onto their visible folder rows as well as any expanded child lanes.
        if (clipGestureKind() == ClipGestureLimits::Kind::move && m_draggedVerticalOffset == 0)
        {
            for (auto* track : te::getAllTracks(m_editViewState.m_edit))
                if (auto* folder = dynamic_cast<te::FolderTrack*>(track); folder && getYForTrack(folder) >= 0)
                    for (int i = 0; i < folder->getNumCollectionClips(); ++i)
                    {
                        auto* cc = folder->getCollectionClip(i);
                        if (!FolderCollection::selected(*cc, sm, expandedSelection)) continue;
                        const auto range = cc->range + m_draggedTimeDelta;
                        const juce::Rectangle<float> rect(timeToX(range.getStart()), float(getYForTrack(folder)) + 2,
                            timeToX(range.getEnd()) - timeToX(range.getStart()),
                            float(m_editViewState.m_trackHeightManager->getTrackHeight(folder, false)) - 4);
                        FolderCollectionDrawing::draw(g, *cc, folder->getAllAudioSubTracks(true), rect,
                            [this](auto time) { return timeToX(time + m_draggedTimeDelta); },
                            m_editViewState.m_applicationState.getTrackBackgroundColour(),
                            m_editViewState.m_applicationState.getPrimeColour(), true, false, 0.94f);
                    }
        }
        const auto previewClips = clipGestureKind() == ClipGestureLimits::Kind::move
            ? expandedSelection : sm.getItemsOfType<te::Clip>();
        for (auto selectedClip : previewClips)
        {
            if (auto targetTrack = EngineHelpers::getTargetTrack(selectedClip->getTrack(), m_draggedVerticalOffset))
            {
                if (getYForTrack(targetTrack) < 0) continue;
                if (m_dragState.isTimeStretching && dynamic_cast<te::WaveAudioClip*>(selectedClip) == nullptr)
                    continue;
                const auto position = selectedClip->getPosition();
                const auto preview = ClipGestureLimits::previewRange(position, clipGestureKind(), m_draggedTimeDelta.inSeconds());
                const auto start = preview.getStart();
                const auto end = preview.getEnd();
                const float targetX = timeToX(start);
                const float targetY = static_cast<float>(getYForTrack(targetTrack));
                const float targetW = timeToX(end) - targetX;
                const float targetH = static_cast<float>(m_editViewState.m_trackHeightManager->getTrackHeight(targetTrack, false));
                juce::Rectangle<float> targetRect(targetX, targetY, targetW, targetH);

                g.setColour(white);
                g.drawRect(targetRect, 1.0f);

                if (EngineHelpers::trackWantsClip(selectedClip, targetTrack))
                {
                    auto x1 = m_editViewState.getVisibleBeatRange(m_timeLine.getTimeLineID(), getWidth()).getStart().inBeats();
                    auto x2 = m_editViewState.getVisibleBeatRange(m_timeLine.getTimeLineID(), getWidth()).getEnd().inBeats();
                    juce::Rectangle<float> trackRect(0.0f, targetY, static_cast<float>(getWidth()), targetH);
                    const te::ClipPosition previewPosition{preview, position.getOffset()};
                    GUIHelpers::drawClip(g, *this, m_editViewState, targetRect, selectedClip, targetTrack->getColour().withAlpha(0.1f), trackRect, x1, x2,
                                         isClipMove() ? &previewPosition : nullptr);
                }
                else
                {
                    g.setColour(grey);
                    g.fillRect(targetRect.reduced(1.0f, 1.0f));
                    g.setColour(black);
                    g.drawFittedText("not allowed", targetRect.toNearestInt(), juce::Justification::centred, 1);
                }
            }
        }
    }

    for (const auto &edit : m_clipPropertyPreview)
    {
        if (edit.clip == nullptr || edit.clip->getClipTrack() == nullptr)
            continue;

        const auto x = timeToX(edit.position.getStart());
        const auto y = static_cast<float>(getYForTrack(edit.clip->getClipTrack()));
        const auto width = timeToX(edit.position.getEnd()) - x;
        const auto height = static_cast<float>(m_editViewState.m_trackHeightManager->getTrackHeight(
            edit.clip->getClipTrack(), false));
        const juce::Rectangle<float> previewRect{x, y, width, height};
        if (previewRect.isEmpty())
            continue;

        const auto x1 = m_editViewState.getVisibleBeatRange(m_timeLine.getTimeLineID(), getWidth()).getStart().inBeats();
        const auto x2 = m_editViewState.getVisibleBeatRange(m_timeLine.getTimeLineID(), getWidth()).getEnd().inBeats();
        const juce::Rectangle<float> trackRect{0.0f, y, static_cast<float>(getWidth()), height};
        GUIHelpers::drawClip(g, *this, m_editViewState, previewRect, edit.clip,
                             edit.clip->getClipTrack()->getColour().withAlpha(0.18f), trackRect, x1, x2);
        g.setColour(juce::Colours::white.withAlpha(0.9f));
        g.drawRect(previewRect, 2.0f);
    }

    if (m_dragItemRect.visible)
    {
        if (m_dragItemRect.valid)
        {
            auto x1 = m_editViewState.getVisibleBeatRange(m_timeLine.getTimeLineID(), getWidth()).getStart().inBeats();
            auto x2 = m_editViewState.getVisibleBeatRange(m_timeLine.getTimeLineID(), getWidth()).getEnd().inBeats();
            juce::Rectangle<float> dragRectFloat = m_dragItemRect.drawRect.toFloat();

            GUIHelpers::drawClipBody(g, m_editViewState, m_dragItemRect.name, dragRectFloat, false, m_dragItemRect.colour, area, x1, x2);
        }
        else
        {
            g.setColour(grey);
            g.fillRect(m_dragItemRect.drawRect.toFloat().reduced(1.0f, 1.0f));
            g.setColour(black);
            g.drawFittedText("not allowed", m_dragItemRect.drawRect.toNearestIntEdges(), juce::Justification::centred, 1);
        }
    }
    m_lassoComponent.drawLasso(g);
    m_timeLine.drawMouseFeedback(g, TimelineFeedbackOwner::arrangement);
}

void SongEditorView::setMouseFeedback(const TimelineSnapResult& snap, juce::Range<float> vertical, float markerY, std::function<void()> refresh)
{
    m_timeLine.setMouseFeedback(TimelineInteractionFeedback{snap, TimelineFeedbackOwner::arrangement, vertical, markerY}, std::move(refresh));
    repaint();
}
void SongEditorView::clearMouseFeedback()
{
    m_timeLine.clearMouseFeedback(TimelineFeedbackOwner::arrangement);
    repaint();
}

void SongEditorView::resized()
{
    auto &trackHeightManager = m_editViewState.m_trackHeightManager;
    const int yScroll = juce::roundToInt(m_editViewState.getViewYScroll(m_timeLine.getTimeLineID()));
    int y = yScroll;

    for (auto lane : m_trackLanes)
    {
        auto trackHeaderHeight = trackHeightManager->getTrackHeight(lane->getTrack(), true);
        auto leftEdge = 0;
        auto w = getWidth();

        lane->setBounds(leftEdge, y, w, trackHeaderHeight);
        y += trackHeaderHeight;
    }

    m_lassoComponent.setViewBounds(getLocalBounds());
    m_timeRangeOverlay.setBounds(getLocalBounds());
    refreshMouseSnapContext();
}

// Mouse events are now handled by TrackLaneComponent and AutomationLaneComponent.
// These components call startLasso/updateLasso/stopLasso directly for lasso functionality.

void SongEditorView::changeListenerCallback(juce::ChangeBroadcaster *source)
{
    if (source == &m_editViewState.m_edit.getTransport())
    {
        for (auto t : te::getAudioTracks(m_editViewState.m_edit))
            buildRecordingClips(t);
    }
    else if (source == &m_editViewState.m_selectionManager)
    {
        for (auto *lane : m_trackLanes) lane->validateGainGesture();
        if (m_draggedClip && (!m_draggedClip->state.isAChildOf(m_editViewState.m_edit.state)
            || !FolderCollection::clips(m_editViewState.m_selectionManager).contains(m_draggedClip.get())))
            cancelDrag();
    }
    else if (source == m_editViewState.m_trackHeightManager.get())
    {
        resized();
    }
    else if (source == m_editViewState.m_thumbNailManager.get())
    {
        repaint();
    }
}

bool SongEditorView::isInterestedInDragSource(const SourceDetails &dragSourceDetails)
{
    if (auto fileTreeComp = dynamic_cast<juce::FileTreeComponent *>(dragSourceDetails.sourceComponent.get()))
        return true;

    NS_LOG_DEBUG(ui, "SongEditor drag source: " + dragSourceDetails.description.toString());

    if (dragSourceDetails.description == "FileBrowser")
    {
        auto f = juce::File();
        if (auto b = dynamic_cast<BrowserListBox *>(dragSourceDetails.sourceComponent.get()))
            f = b->getSelectedFile();

        if (f.existsAsFile())
        {
            if (MidiFiles::accepts(f) || f.getFileName().endsWith("tracktion_edit"))
                return true;

            auto af = te::AudioFile(m_editViewState.m_edit.engine, f);
            if (af.isValid())
                return true;
        }
    }

    if (dragSourceDetails.description == "SampleBrowser")
        return true;

    return false;
}

void SongEditorView::refreshMouseSnapContext()
{
    if (auto event = m_selectionMouseInput.forContext(*this, juce::ModifierKeys::getCurrentModifiers()))
    {
        if (m_lassoComponent.active()) updateLasso(*event);
        else if (m_timeRangeGesture.active()) updateTimeRangeSelection(*event);
    }
    if (m_lastFileDrag)
    {
        previewFile(m_lastFileDrag->file, getMouseXYRelative());
    }
}

void SongEditorView::modifierKeysChanged(const juce::ModifierKeys& modifiers)
{
    if (auto event = m_selectionMouseInput.withModifiers(modifiers))
    {
        if (m_lassoComponent.active()) updateLasso(*event);
        else if (m_timeRangeGesture.active()) updateTimeRangeSelection(*event);
    }
    if (m_lastFileDrag)
    {
        previewFile(m_lastFileDrag->file, m_lastFileDrag->position);
    }
    juce::Component::modifierKeysChanged(modifiers);
}

namespace
{
juce::File browserFile(const juce::DragAndDropTarget::SourceDetails &details)
{
    if (auto *tree = dynamic_cast<juce::FileTreeComponent *>(details.sourceComponent.get()))
        return tree->getSelectedFile();
    if (auto *browser = dynamic_cast<BrowserListBox *>(details.sourceComponent.get()))
        return browser->getSelectedFile();
    return {};
}
} // namespace

void SongEditorView::itemDragEnter(const SourceDetails &details) { itemDragMove(details); }
void SongEditorView::itemDragMove(const SourceDetails &details) { previewFile(browserFile(details), details.localPosition); }
void SongEditorView::itemDragExit(const SourceDetails &) { clearFileDrag(); }
void SongEditorView::itemDropped(const SourceDetails &details) { dropFile(browserFile(details), details.localPosition); }

bool SongEditorView::isInterestedInFileDrag(const juce::StringArray &files)
{
    return files.size() == 1 && MidiFiles::accepts(juce::File(files[0]));
}

void SongEditorView::fileDragMove(const juce::StringArray &files, int x, int y)
{
    if (isInterestedInFileDrag(files))
        previewFile(juce::File(files[0]), {x, y});
}

void SongEditorView::fileDragExit(const juce::StringArray &) { clearFileDrag(); }

void SongEditorView::filesDropped(const juce::StringArray &files, int x, int y)
{
    if (isInterestedInFileDrag(files))
        dropFile(juce::File(files[0]), {x, y});
}

// File managers may offer text/plain before text/uri-list. JUCE dispatches only one.
bool SongEditorView::isInterestedInTextDrag(const juce::String &text)
{
    return MidiFiles::fromDropText(text) != juce::File();
}

void SongEditorView::textDragMove(const juce::String &text, int x, int y)
{
    if (auto file = MidiFiles::fromDropText(text); file != juce::File())
        previewFile(file, {x, y});
    else
        clearFileDrag();
}

void SongEditorView::textDragExit(const juce::String &) { clearFileDrag(); }

void SongEditorView::textDropped(const juce::String &text, int x, int y)
{
    if (auto file = MidiFiles::fromDropText(text); file != juce::File())
        dropFile(file, {x, y});
    else
        clearFileDrag();
}

void SongEditorView::previewFile(const juce::File &f, juce::Point<int> pos)
{
    if (!m_lastFileDrag || m_lastFileDrag->file != f)
    {
        m_lastFileDrag = FileDrag{f, pos, {}, {}};
        if (MidiFiles::accepts(f))
        {
            auto &drag = *m_lastFileDrag;
            drag.midi = std::make_shared<MidiFiles::Song>();
            drag.error = MidiFiles::read(f, *drag.midi).getErrorMessage();
        }
    }
    m_lastFileDrag->position = pos;
    clearMouseFeedback();
    bool isShiftDown = juce::ModifierKeys::getCurrentModifiers().isShiftDown();
    auto dropTime = isShiftDown ? xtoTime(pos.x) : snapTimeForMouse(xtoTime(pos.x));
    dropTime = std::max(tracktion::TimePosition(), dropTime);

    m_dragItemRect.valid = false;
    if (!f.existsAsFile())
    {
        clearFileDrag();
        return;
    }

    auto targetTrack = getTrackAt(pos.y);
    const auto &midi = m_lastFileDrag->midi;
    auto &ts = m_editViewState.m_edit.tempoSequence;
    auto end = dropTime;
    if (midi)
    {
        auto cursor = te::createPosition(ts);
        cursor.set(dropTime);
        // Only the first part can overwrite the hovered track by default.
        if (!midi->parts.empty())
            cursor.setPPQTime(cursor.getPPQTime() + midi->parts.front().endQuarter);
        end = ts.toTime(cursor.getBeats());
    }
    else
    {
        te::AudioFile audioFile(m_editViewState.m_edit.engine, f);
        if (audioFile.isValid())
            end = dropTime + tracktion::TimeDuration::fromSeconds(audioFile.getLength());
    }
    const auto pixels = timeRangeToX({dropTime, end});
    const auto x = pixels.getStart();
    const auto w = pixels.getLength();
    float y = 0.0f;
    float h = 0.0f;

    if (targetTrack)
    {
        y = (float)getYForTrack(targetTrack);
        h = (float)m_editViewState.m_trackHeightManager->getTrackHeight(targetTrack, false);

        m_dragItemRect.drawRect = {x, y, w, h};
        m_dragItemRect.name = f.getFileNameWithoutExtension();
        m_dragItemRect.visible = true;

        if (auto at = dynamic_cast<te::AudioTrack *>(targetTrack.get()))
        {
            if (!at->isFrozen(te::Track::anyFreeze) && EngineHelpers::isMidiTrack(*at) == (midi != nullptr))
            {
                m_dragItemRect.valid = true;
                m_dragItemRect.colour = targetTrack->getColour();
            }
        }
    }
    else
    {
        auto showedTracks = m_editViewState.m_trackHeightManager->getShowedTracks(m_editViewState.m_edit);
        te::Track::Ptr lastTrack;

        if (!showedTracks.isEmpty())
            lastTrack = m_editViewState.m_trackHeightManager->getTrackFromID(m_editViewState.m_edit, showedTracks.getLast());

        y = lastTrack ? getYForTrack(lastTrack) + m_editViewState.m_trackHeightManager->getTrackHeight(lastTrack, true) : 0;
        h = static_cast<int>(m_editViewState.m_trackDefaultHeight);

        m_dragItemRect.drawRect = {x, y, w, h};
        m_dragItemRect.name = f.getFileNameWithoutExtension();
        m_dragItemRect.valid = true;
        m_dragItemRect.visible = true;
        m_dragItemRect.colour = m_editViewState.m_applicationState.getPrimeColour();
    }

    m_dragItemRect.valid &= end > dropTime && m_lastFileDrag->error.isEmpty();
    const auto resolver = getMouseSnapResolver();
    setMouseFeedback(resolver.resolveForMouse(resolver.timeToBeat(xtoTime(pos.x).inSeconds()), isShiftDown)
        .withEffectiveBeat(resolver.timeToBeat(dropTime.inSeconds()), m_dragItemRect.valid),
        m_dragItemRect.drawRect.getVerticalRange(), m_dragItemRect.drawRect.getCentreY(),
        [safe = juce::Component::SafePointer<SongEditorView>(this)]
        { if (safe) safe->refreshMouseSnapContext(); });
    repaint();
}

void SongEditorView::clearFileDrag()
{
    m_lastFileDrag.reset();
    m_dragItemRect.visible = false;
    clearMouseFeedback();
    repaint();
}

void SongEditorView::dropFile(const juce::File &file, juce::Point<int> pos)
{
    previewFile(file, pos);
    if (!m_lastFileDrag)
        return;
    const auto drag = std::move(*m_lastFileDrag);
    const bool valid = m_dragItemRect.valid;
    clearFileDrag();
    if (drag.error.isNotEmpty())
        juce::AlertWindow::showMessageBoxAsync(juce::AlertWindow::WarningIcon, "Import MIDI", drag.error);
    if (!valid)
        return;

    const bool shift = juce::ModifierKeys::getCurrentModifiers().isShiftDown();
    const auto time = std::max(tracktion::TimePosition(), shift ? xtoTime(pos.x) : snapTimeForMouse(xtoTime(pos.x)));
    auto *track = dynamic_cast<te::AudioTrack *>(getTrackAt(pos.y).get());
    if (drag.midi)
        MidiFiles::showImport(*this, m_editViewState, drag.midi, m_editViewState.m_edit.tempoSequence.toBeats(time), track);
    else if (track != nullptr)
        addWaveFileToTrack(te::AudioFile(m_editViewState.m_edit.engine, file), time.inSeconds(), track);
    else
        EngineHelpers::loadAudioFileOnNewTrack(m_editViewState, file, m_editViewState.m_applicationState.getRandomTrackColour(), time.inSeconds());
}

void SongEditorView::addWaveFileToTrack(te::AudioFile audioFile, double dropTime, te::AudioTrack::Ptr track) const
{
    if (audioFile.isValid())
    {
        auto length = tracktion::TimeDuration::fromSeconds(audioFile.getLength());
        auto dropPos = tracktion::TimePosition::fromSeconds(dropTime);
        te::ClipPosition clipPos;
        clipPos.time = {dropPos, length};

        EngineHelpers::loadAudioFileToTrack(m_editViewState, audioFile.getFile(), track, clipPos);
    }
}

te::Track::Ptr SongEditorView::getTrackAt(int y)
{
    for (auto trackID : m_editViewState.m_trackHeightManager->getShowedTracks(m_editViewState.m_edit))
    {
        auto t = m_editViewState.m_trackHeightManager->getTrackFromID(m_editViewState.m_edit, trackID);
        auto s = getYForTrack(t);
        auto e = s + m_editViewState.m_trackHeightManager->getTrackHeight(t, true);
        auto vRange = juce::Range<int>(s, e);
        if (vRange.contains(y))
            return t;
    }

    return nullptr;
}

int SongEditorView::getYForTrack(te::Track *track)
{
    if (track == nullptr)
        return -1;

    int y = juce::roundToInt(m_editViewState.getViewYScroll(m_timeLine.getTimeLineID()));
    const auto showedTracks = m_editViewState.m_trackHeightManager->getShowedTracks(m_editViewState.m_edit);

    for (const auto &trackID : showedTracks)
    {
        auto visibleTrack = m_editViewState.m_trackHeightManager->getTrackFromID(m_editViewState.m_edit, trackID);
        if (visibleTrack == nullptr)
            continue;

        if (visibleTrack.get() == track)
            return y;

        y += m_editViewState.m_trackHeightManager->getTrackHeight(visibleTrack, true);
    }

    return -1;
}

bool SongEditorView::isClipMove() const
{
    return m_dragState.isClipDrag() && m_dragState.draggedClip
        && !m_dragState.isLeftEdge && !m_dragState.isRightEdge
        && !m_dragState.isTimeStretching && !m_dragState.isFadeIn && !m_dragState.isFadeOut;
}

juce::MouseEvent SongEditorView::constrainClipMoveEvent(const juce::MouseEvent& event) const
{
    if (!isClipMove()) return event;
    auto local = event.getEventRelativeTo(const_cast<SongEditorView*>(this));
    const juce::Point<float> position{
        float(DragEdgeScroll::clampInteractionPosition(local.position.x, dragScrollWidth())),
        float(DragEdgeScroll::clampInteractionPosition(local.position.y, getHeight()))};
    return local.withNewPosition(position).getEventRelativeTo(event.eventComponent);
}

juce::MouseEvent SongEditorView::dragEventAfterEdgeScroll(const juce::MouseEvent& event)
{
    const bool moving = isClipMove();
    if (!moving && !m_lassoComponent.active()) return event;
    if (moving)
    {
        m_clipMoveSource = event.source;
        m_clipSourceLane = dynamic_cast<TrackLaneComponent*>(event.eventComponent);
    }

    // Only dispatched mouseDrag (including JUCE auto-repeat) advances the view.
    // Geometry/modifier replay and mouseUp only refresh the preview.
    const auto local = event.getEventRelativeTo(this);
    const auto speed = DragEdgeScroll::velocity(local.position.x, local.position.y, dragScrollWidth(), getHeight(),
        {true, !m_dragState.draggedCollection}, m_edgeScrollConfig);
    if (!event.mouseWasDraggedSinceMouseDown() || speed.isZero())
    {
        stopEdgeScroll();
        return event;
    }
    const double now = juce::Time::getMillisecondCounterHiRes() / 1000.0;
    if (!m_edgeRepeatActive)
    {
        m_edgeRepeatActive = true;
        m_lastEdgeScrollTime = now;
        beginDragAutoRepeat(1000 / 60);
        return event;
    }

    const auto delta = DragEdgeScroll::advance(speed, now - m_lastEdgeScrollTime, m_edgeScrollConfig);
    m_lastEdgeScrollTime = now;
    const auto id = m_timeLine.getTimeLineID();
    const auto range = m_editViewState.getVisibleBeatRange(id, getWidth());
    const double oldStart = range.getStart().inBeats();
    const double maximum = juce::jmax(0.0, m_editViewState.getEndScrollBeat() - range.getLength().inBeats());
    const auto start = juce::jlimit(0.0, maximum, oldStart + delta.x * range.getLength().inBeats() / juce::jmax(1, getWidth()));
    if (delta.x != 0 && start != oldStart)
    {
        if (!m_edgeFollowPause) m_edgeFollowPause.emplace(m_editViewState, id);
        m_editViewState.setNewStartAndZoom(id, start);
    }
    const double actualY = m_verticalDragScroll ? m_verticalDragScroll(delta.y) : 0;
    if ((delta.x != 0 || delta.y != 0) && start == oldStart && actualY == 0)
        stopEdgeScroll();

    // Vertical scrolling moves the source lane underneath the captured pointer.
    return local.getEventRelativeTo(event.eventComponent);
}

void SongEditorView::stopEdgeScroll()
{
    if (std::exchange(m_edgeRepeatActive, false))
        beginDragAutoRepeat(0);
}

void SongEditorView::globalFocusChanged(juce::Component* focused)
{
    if (focused != nullptr || (!m_dragState.isClipDrag() && !m_lassoComponent.active() && !m_cancelledClipPress))
        return;
    // A transfer between our own JUCE peers is not application deactivation.
    for (int i = 0; i < juce::ComponentPeer::getNumPeers(); ++i)
        if (juce::ComponentPeer::getPeer(i)->isFocused()) return;

    if (m_clipSourceLane != nullptr)
        m_clipSourceLane->discardClipPress();
    m_cancelledClipPress.reset();
    cancelDrag();
}

std::pair<TimelineSnapResolver, double> SongEditorView::clipGestureInput(double localX) const
{
    if (!isClipMove()) return {getMouseSnapResolver(), localX};
    auto resolver = m_timeLine.getMouseSnapResolver(TimeLineComponent::MouseSpace::content);
    if (resolver.valid())
        localX += m_timeLine.getCurrentBeatRange().getStart().inBeats() / resolver.context().beatsPerPixel;
    return {resolver, localX};
}

void SongEditorView::beginClipMouseGesture(double pointerX)
{
    if (auto clip = m_dragState.draggedClip)
    {
        const auto position = m_dragState.draggedCollection ? m_dragState.draggedCollection->getPosition() : clip->getPosition();
        const auto edge = m_dragState.isRightEdge ? position.getEnd() : position.getStart();
        const auto [resolver, x] = clipGestureInput(pointerX);
        m_dragState.originalEdgeBeat = resolver.timeToBeat(edge.inSeconds());
        m_dragState.mouseGesture.begin(m_dragState.originalEdgeBeat, x, resolver);
    }
}

ClipGestureLimits::Kind SongEditorView::clipGestureKind() const
{
    return m_dragState.isTimeStretching ? ClipGestureLimits::Kind::stretch
         : m_dragState.isLeftEdge ? ClipGestureLimits::Kind::resizeLeft
         : m_dragState.isRightEdge ? ClipGestureLimits::Kind::resizeRight : ClipGestureLimits::Kind::move;
}

void SongEditorView::updateClipMouseGesture(double pointerX, bool bypass)
{
    const auto [resolver, x] = clipGestureInput(pointerX);
    const auto candidate = m_dragState.mouseGesture.update(x, resolver, bypass);
    const auto kind = clipGestureKind();
    const auto position = m_dragState.draggedCollection ? m_dragState.draggedCollection->getPosition() : m_dragState.draggedClip->getPosition();
    const auto sourceEdgeTime = ClipGestureLimits::edgeTime(position, kind);
    const auto selection = kind == ClipGestureLimits::Kind::move ? FolderCollection::clips(m_editViewState.m_selectionManager)
        : m_editViewState.m_selectionManager.getItemsOfType<te::Clip>();
    const auto delta = ClipGestureLimits::constrain(selection, kind,
        resolver.beatToTime(candidate) - sourceEdgeTime);
    m_dragState.timeDelta = tracktion::TimeDuration::fromSeconds(delta);
    m_dragState.mouseGesture.setDisplayedBeat(resolver.timeToBeat(sourceEdgeTime + delta));
}

void SongEditorView::updateDragGhost(te::Clip::Ptr clip, tracktion::TimeDuration delta, int verticalOffset)
{
    m_draggedClip = clip;
    m_draggedTimeDelta = delta;
    m_draggedVerticalOffset = verticalOffset;
    if (clip && m_dragState.mouseGesture.active())
    {
        const auto position = m_dragState.draggedCollection ? m_dragState.draggedCollection->getPosition() : clip->getPosition();
        const auto preview = ClipGestureLimits::previewRange(position, clipGestureKind(), delta.inSeconds());
        m_clipInteractionActive = true;
        if (m_editViewState.clipInteractionPreviewChanged)
            m_editViewState.clipInteractionPreviewChanged(ClipTimingPreview{preview,
                FolderCollection::clips(m_editViewState.m_selectionManager).size()});
        const bool moving = clipGestureKind() == ClipGestureLimits::Kind::move;
        const auto target = m_dragState.draggedCollection ? m_dragState.draggedCollection->getTrack()
            : moving ? EngineHelpers::getTargetTrack(clip->getTrack(), verticalOffset) : clip->getTrack();
        const bool valid = !moving || ClipGestureLimits::validMoveDestinations(
            FolderCollection::clips(m_editViewState.m_selectionManager),
            EngineHelpers::getSortedTrackList(m_editViewState.m_edit), verticalOffset,
            [](const te::Clip* item, const te::Track* destination) { return EngineHelpers::trackWantsClip(item, destination); });
        const float y = target ? float(getYForTrack(target)) : 0;
        const float h = target ? float(m_editViewState.m_trackHeightManager->getTrackHeight(target, false)) : 0;
        setMouseFeedback(m_dragState.mouseGesture.feedback().withEffectiveBeat(m_dragState.mouseGesture.displayedBeat(), valid),
                         {y, y + h}, y + h * 0.5f, m_dragState.refreshPreview);
    }
    else if (!clip)
    {
        if (m_clipInteractionActive && m_editViewState.clipInteractionPreviewChanged)
            m_editViewState.clipInteractionPreviewChanged({});
        m_clipInteractionActive = false;
        clearMouseFeedback();
    }
    repaint();
}

void SongEditorView::setClipPropertyPreview(const juce::Array<ClipPropertyEdit> &preview)
{
    m_clipPropertyPreview = preview;
    repaint();
}

juce::Rectangle<float> SongEditorView::getAutomationRect(te::AutomatableParameter::Ptr ap)
{
    if (auto *automationLane = getAutomationLane(ap))
        return getLocalArea(automationLane, automationLane->getLocalBounds()).toFloat();

    return {};
}

bool SongEditorView::hitTestTimeRange(int x, te::Track *track, bool &outLeftEdge, bool &outRightEdge) const
{
    outLeftEdge = false;
    outRightEdge = false;

    if (track == nullptr)
        return false;

    if (!m_selectedRange.selectedTracks.contains(track))
        return false;

    if (m_selectedRange.timeRange.getLength().inSeconds() <= 0)
        return false;

    auto x1 = m_editViewState.getVisibleBeatRange(m_timeLine.getTimeLineID(), getWidth()).getStart().inBeats();
    auto x2 = m_editViewState.getVisibleBeatRange(m_timeLine.getTimeLineID(), getWidth()).getEnd().inBeats();
    auto timeAtX = tracktion::TimePosition::fromSeconds(m_editViewState.xToTime(x, getWidth(), x1, x2));
    auto leftX = static_cast<int>(m_editViewState.timeToX(m_selectedRange.timeRange.getStart().inSeconds(), getWidth(), x1, x2));
    auto rightX = static_cast<int>(m_editViewState.timeToX(m_selectedRange.timeRange.getEnd().inSeconds(), getWidth(), x1, x2));

    const int edgeThreshold = 5;
    if (x >= leftX - edgeThreshold && x <= leftX + edgeThreshold)
    {
        outLeftEdge = true;
        return true;
    }

    if (x >= rightX - edgeThreshold && x <= rightX + edgeThreshold)
    {
        outRightEdge = true;
        return true;
    }

    if (!m_selectedRange.timeRange.contains(timeAtX))
        return false;

    return true;
}

bool SongEditorView::hitTestTimeRange(int x, te::AutomatableParameter *param, bool &outLeftEdge, bool &outRightEdge) const
{
    outLeftEdge = false;
    outRightEdge = false;

    if (param == nullptr)
        return false;

    if (!m_selectedRange.selectedAutomations.contains(param))
        return false;

    if (m_selectedRange.timeRange.getLength().inSeconds() <= 0)
        return false;

    auto x1 = m_editViewState.getVisibleBeatRange(m_timeLine.getTimeLineID(), getWidth()).getStart().inBeats();
    auto x2 = m_editViewState.getVisibleBeatRange(m_timeLine.getTimeLineID(), getWidth()).getEnd().inBeats();
    auto timeAtX = tracktion::TimePosition::fromSeconds(m_editViewState.xToTime(x, getWidth(), x1, x2));
    auto leftX = static_cast<int>(m_editViewState.timeToX(m_selectedRange.timeRange.getStart().inSeconds(), getWidth(), x1, x2));
    auto rightX = static_cast<int>(m_editViewState.timeToX(m_selectedRange.timeRange.getEnd().inSeconds(), getWidth(), x1, x2));

    const int edgeThreshold = 5;
    if (x >= leftX - edgeThreshold && x <= leftX + edgeThreshold)
    {
        outLeftEdge = true;
        return true;
    }

    if (x >= rightX - edgeThreshold && x <= rightX + edgeThreshold)
    {
        outRightEdge = true;
        return true;
    }

    if (!m_selectedRange.timeRange.contains(timeAtX))
        return false;

    return true;
}

void SongEditorView::startTimeRangeDrag()
{
    m_isDraggingSelectedTimeRange = false;
    m_draggedTimeDelta = tracktion::TimeDuration();
}

void SongEditorView::updateTimeRangeDragMove(tracktion::TimeDuration delta)
{
    const auto minimumDelta = tracktion::TimePosition() - m_selectedRange.getStart();
    const auto maximumDelta = te::Edit::getMaximumEditEnd() - m_selectedRange.getEnd();
    m_draggedTimeDelta = juce::jlimit(minimumDelta, maximumDelta, delta);
    m_isDraggingSelectedTimeRange = std::abs(m_draggedTimeDelta.inSeconds()) > 1.0e-9;
    repaint();
}

void SongEditorView::updateTimeRangeDragResizeLeft(tracktion::TimePosition newEdgeTime, bool snap)
{
    if (snap)
        newEdgeTime = snapTimeForMouse(newEdgeTime);

    newEdgeTime = juce::jmax(tracktion::TimePosition(), newEdgeTime);
    if (newEdgeTime >= m_selectedRange.getEnd())
        return;

    m_selectedRange.timeRange = {newEdgeTime, m_selectedRange.getEnd()};
    repaint();
}

void SongEditorView::updateTimeRangeDragResizeRight(tracktion::TimePosition newEdgeTime, bool snap)
{
    if (snap)
        newEdgeTime = snapTimeForMouse(newEdgeTime);

    newEdgeTime = juce::jmin(te::Edit::getMaximumEditEnd(), newEdgeTime);
    if (newEdgeTime <= m_selectedRange.getStart())
        return;

    m_selectedRange.timeRange = {m_selectedRange.getStart(), newEdgeTime};
    repaint();
}

void SongEditorView::finishTimeRangeDrag(bool copy)
{
    if (m_isDraggingSelectedTimeRange
        && std::abs(m_draggedTimeDelta.inSeconds()) > 1.0e-9
        && moveSelectedTimeRanges(m_draggedTimeDelta, copy))
    {
        auto newStart = m_selectedRange.getStart() + m_draggedTimeDelta;
        m_selectedRange.timeRange = m_selectedRange.timeRange.movedToStartAt(newStart);
    }

    m_isDraggingSelectedTimeRange = false;
    m_draggedTimeDelta = tracktion::TimeDuration();
    repaint();
}

void SongEditorView::cancelTimeRangeDrag()
{
    m_isDraggingSelectedTimeRange = false;
    m_draggedTimeDelta = tracktion::TimeDuration();
    repaint();
}

void SongEditorView::startLasso(const juce::MouseEvent &e, bool fromAutomation)
{
    if (!e.mods.isLeftButtonDown()) return;
    grabKeyboardFocus();
    m_selectionMouseInput.remember(e);
    m_sharedOriginalSelection.capture(m_editViewState.m_selectionManager);
    m_lassoOriginalSelection = captureObjectSelection();
    m_rangeBeforeLasso = m_selectedRange;
    retainRangeSources();
    clearSelectedTimeRange();
    m_isLassoStartedInAutomation = fromAutomation;
    m_lassoComponent.begin({m_timeLine.xToBeatPos(e.mouseDownPosition.x).inBeats(), viewYToLane(e.mouseDownPosition.y)});
    applyObjectSelection(combineLassoSelection(m_lassoOriginalSelection, juce::Array<juce::ValueTree>{}, lassoSelectionMode(e.mods)));
}

void SongEditorView::updateLasso(const juce::MouseEvent &e)
{
    if (!m_lassoComponent.active() || !m_selectionMouseInput.belongsToGesture(e)) return;
    m_selectionMouseInput.remember(e);
    const auto x = DragEdgeScroll::clampInteractionPosition(e.position.x, dragScrollWidth(), 0);
    const auto y = DragEdgeScroll::clampInteractionPosition(e.position.y, getHeight(), 0);
    m_lassoComponent.update({m_timeLine.xToBeatPos(x).inBeats(), viewYToLane(y)});
    if (m_isLassoStartedInAutomation) updateAutomationSelection(e.mods);
    else updateClipSelection(e.mods);
    repaint();
}

void SongEditorView::stopLasso()
{
    if (!m_lassoComponent.active()) return;
    stopEdgeScroll();
    m_edgeFollowPause.reset();
    m_lassoComponent.end();
    m_lassoOriginalSelection.clear();
    m_sharedOriginalSelection.clear();
    m_rangeTrackGuards.clear();
    m_rangeParameterGuards.clear();
    m_selectionMouseInput.reset();
    m_isLassoStartedInAutomation = false;
    if (m_toolMode == Tool::lasso) setTool(Tool::pointer);
    repaint();
}

void SongEditorView::startTimeRangeSelection(const juce::MouseEvent& e)
{
    if (!e.mods.isLeftButtonDown()) return;
    grabKeyboardFocus();
    m_selectionMouseInput.remember(e);
    m_sharedOriginalSelection.capture(m_editViewState.m_selectionManager);
    m_rangeBeforeSelection = m_selectedRange;
    retainRangeSources();
    const auto resolver = getMouseSnapResolver();
    const auto beat = m_timeLine.xToBeatPos(e.position.x).inBeats();
    m_timeRangeGesture.begin(e.mods.isShiftDown() ? beat : resolver.startAtOrBefore(beat), viewYToLane(e.position.y));
    clearSelectedTimeRange();
    m_editViewState.m_selectionManager.deselectAll();
}

void SongEditorView::updateTimeRangeSelection(const juce::MouseEvent& e)
{
    if (!m_timeRangeGesture.active() || !m_selectionMouseInput.belongsToGesture(e)) return;
    m_selectionMouseInput.remember(e);
    const auto end = e.mods.isShiftDown() ? xtoTime(e.position.x) : snapTimeForMouse(xtoTime(e.position.x));
    m_timeRangeGesture.update(m_editViewState.timeToBeat(end.inSeconds()), viewYToLane(e.position.y));
    updateRangeSelection(e);
    repaint();
}

void SongEditorView::stopTimeRangeSelection()
{
    if (!m_timeRangeGesture.active()) return;
    m_timeRangeGesture.end();
    m_sharedOriginalSelection.clear();
    m_rangeTrackGuards.clear();
    m_rangeParameterGuards.clear();
    m_selectionMouseInput.reset();
    clearMouseFeedback();
    if (m_toolMode == Tool::range) setTool(Tool::pointer);
}

void SongEditorView::retainRangeSources()
{
    m_rangeTrackGuards.clear();
    m_rangeParameterGuards.clear();
    for (auto* track : m_selectedRange.selectedTracks) m_rangeTrackGuards.add(track);
    for (auto* parameter : m_selectedRange.selectedAutomations) m_rangeParameterGuards.add(parameter);
}

void SongEditorView::restoreSelectedRange(const GUIHelpers::SelectedTimeRange& original)
{
    clearSelectedTimeRange();
    const auto tracks = te::getAllTracks(m_editViewState.m_edit);
    const auto parameters = m_editViewState.m_edit.getAllAutomatableParams(true);
    for (auto* track : original.selectedTracks)
        if (tracks.contains(track)) m_selectedRange.selectedTracks.add(track);
    for (auto* parameter : original.selectedAutomations)
        if (parameters.contains(parameter)) m_selectedRange.selectedAutomations.add(parameter);
    m_selectedRange.timeRange = original.timeRange;
}

void SongEditorView::cancelSelectionGestures(bool restore)
{
    const bool lasso = m_lassoComponent.active(), range = m_timeRangeGesture.active();
    if (!lasso && !range) return;
    stopEdgeScroll();
    m_edgeFollowPause.reset();
    m_cancelledSelection.cancel(m_selectionMouseInput);
    m_lassoComponent.end();
    m_timeRangeGesture.end();
    m_selectionMouseInput.reset();
    if (restore)
    {
        m_sharedOriginalSelection.restore(m_editViewState.m_edit, m_editViewState.m_selectionManager);
        restoreSelectedRange(lasso ? m_rangeBeforeLasso : m_rangeBeforeSelection);
    }
    m_lassoOriginalSelection.clear();
    m_sharedOriginalSelection.clear();
    m_rangeTrackGuards.clear();
    m_rangeParameterGuards.clear();
    m_isLassoStartedInAutomation = false;
    if (range) clearMouseFeedback();
    repaint();
}

void SongEditorView::duplicateSelectedClipsOrTimeRange()
{
    // This function handles duplication of either selected clips or a time range.
    // The editor allows selection of either individual clips OR a time range, but not both simultaneously.
    auto isTimeRangeSelected = hasSelectedTimeRange();

    if (isTimeRangeSelected)
    {
        if (moveSelectedTimeRanges(m_selectedRange.getLength(), true))
            setSelectedTimeRange({m_selectedRange.getStart() + m_selectedRange.getLength(), m_selectedRange.getLength()}, false, false);
        repaint(); // Repaint all tracks and lanes after duplication
    }
    else
    {
        auto selectedClips = FolderCollection::clips(m_editViewState.m_selectionManager);
        auto range = te::getTimeRangeForSelectedItems(selectedClips);
        auto delta = range.getLength().inSeconds();

        NS_LOG_INFO(edit, "duplicating selected clips");
        moveSelectedClips(true, delta, 0);
        NS_LOG_DEBUG(edit, "selected clips duplicated");
    }
}

void SongEditorView::moveSelectedClips(bool copy, double delta, int verticalOffset)
{
    EngineHelpers::moveSelectedClips(copy, delta, verticalOffset, m_editViewState);
    repaint();
}

int SongEditorView::getVerticalOffset(te::Track::Ptr sourceTrack, const juce::Point<int> &dropPos)
{
    auto targetTrack = getTrackAt(dropPos.getY());

    if (targetTrack)
    {
        auto showedTracks = m_editViewState.m_trackHeightManager->getShowedTracks(m_editViewState.m_edit);
        if (showedTracks.contains(sourceTrack->itemID) && showedTracks.contains(targetTrack->itemID))
            return showedTracks.indexOf(targetTrack->itemID) - showedTracks.indexOf(sourceTrack->itemID);
    }

    return 0;
}

void SongEditorView::resizeSelectedClips(bool snap, bool fromLeftEdge) { EngineHelpers::resizeSelectedClips(fromLeftEdge, m_draggedTimeDelta.inSeconds(), m_editViewState); }

tracktion_engine::MidiClip::Ptr SongEditorView::createNewMidiClip(double beatPos, te::Track::Ptr track)
{

    if (auto at = dynamic_cast<te::AudioTrack *>(track.get()))
    {

        const auto startBeat = m_timeLine.getMouseSnapResolver().startAtOrBefore(beatPos);
        const auto endBeat = startBeat + m_timeLine.getClipInsertLength();
        auto start = m_editViewState.m_edit.tempoSequence.toTime(tracktion::BeatPosition::fromBeats(startBeat));
        auto end = m_editViewState.m_edit.tempoSequence.toTime(tracktion::BeatPosition::fromBeats(endBeat));
        tracktion::core::TimeRange newPos(start, end);
        ClipEditing::Placement placement;
        placement.mode = ClipEditing::PlacementMode::insertMidi;
        placement.destination = at;
        placement.finalPosition = {newPos, {}};
        placement.name = at->getName();

        ClipEditing::Options options;
        options.undoName = "Create MIDI clip";
        auto result = ClipEditing::applyOverwrite(m_editViewState, {std::move(placement)}, options);
        if (!result.succeeded || result.clips.isEmpty())
            return nullptr;

        auto mc = te::MidiClip::Ptr(dynamic_cast<te::MidiClip *>(result.clips.getFirst().get()));
        if (mc == nullptr)
            return nullptr;

        auto trackTimeLineID = "ID" + track->itemID.toString().removeCharacters("{}-");
        setPianoRoll(track.get());
        GUIHelpers::centerMidiEditorToClip(m_editViewState, mc, trackTimeLineID, getWidth());

        return mc;
    }
    return nullptr;
}

void SongEditorView::setPianoRoll(te::Track *track)
{
    EngineHelpers::setLowerRangeTrack(m_editViewState, track, static_cast<int>(LowerRangeView::midiEditor));
}

void SongEditorView::updateRangeSelection(const juce::MouseEvent& e)
{
    auto &sm = m_editViewState.m_selectionManager;
    sm.deselectAll();
    clearSelectedTimeRange();

    const auto lanes = m_timeRangeGesture.lanes();
    const juce::Range<int> rangeY{int(std::floor(laneToViewY(lanes.getStart()))),
        int(std::ceil(laneToViewY(lanes.getEnd())))};

    for (auto trackID : m_editViewState.m_trackHeightManager->getShowedTracks(m_editViewState.m_edit))
    {
        auto t = m_editViewState.m_trackHeightManager->getTrackFromID(m_editViewState.m_edit, trackID);
        auto trackVRange = getVerticalRangeOfTrack(t, false);
        if (trackVRange.intersects(rangeY))
            m_selectedRange.selectedTracks.add(t);
    }

    for (auto *ap : m_editViewState.m_edit.getAllAutomatableParams(true))
    {
        auto *automationLane = getAutomationLane(ap);
        if (automationLane == nullptr || !automationLane->isShowing())
            continue;

        const auto rect = getAutomationRect(ap);
        const juce::Range<int> automationRangeY(rect.getY(), rect.getBottom());

        if (automationRangeY.intersects(rangeY))
            m_selectedRange.selectedAutomations.addIfNotAlreadyThere(ap);
    }

    const auto resolver = getMouseSnapResolver();
    const auto interval = m_timeRangeGesture.interval();
    setSelectedTimeRangeRaw({tracktion::TimePosition::fromSeconds(resolver.beatToTime(interval.getStart())),
                            tracktion::TimePosition::fromSeconds(resolver.beatToTime(interval.getEnd()))});
    const auto effective = m_timeLine.xToBeatPos(e.position.x).inBeats() < m_timeRangeGesture.anchor()
        ? m_selectedRange.getStart() : m_selectedRange.getEnd();
    setMouseFeedback(resolver.resolveForMouse(resolver.timeToBeat(xtoTime(e.position.x).inSeconds()), e.mods.isShiftDown())
        .withEffectiveBeat(resolver.timeToBeat(effective.inSeconds())),
        {0.0f, float(getHeight())}, float(e.y),
        [safe = juce::Component::SafePointer<SongEditorView>(this)]
        { if (safe) safe->m_timeRangeOverlay.refreshMouseSnapContext(); });
}

void SongEditorView::clearSelectedTimeRange()
{
    m_selectedRange.timeRange = tracktion::TimeRange();
    m_selectedRange.selectedTracks.clear();
    m_selectedRange.selectedAutomations.clear();
}

void SongEditorView::deleteSelectedTimeRange()
{
    for (auto t : m_selectedRange.selectedTracks)
        if (auto ct = dynamic_cast<te::ClipTrack *>(t))
            ct->deleteRegion(m_selectedRange.timeRange, &m_editViewState.m_selectionManager);

    for (auto a : m_selectedRange.selectedAutomations)
        a->getCurve().removePointsInRegion(m_selectedRange.timeRange, &a->getEdit().getUndoManager());
}
void SongEditorView::setSelectedTimeRange(tracktion::TimeRange tr, bool snapDownAtStart, bool snapDownAtEnd)
{
    setSelectedTimeRangeRaw({getSnappedTime(tr.getStart(), snapDownAtStart), getSnappedTime(tr.getEnd(), snapDownAtEnd)});
}

void SongEditorView::setSelectedTimeRangeRaw(tracktion::TimeRange tr)
{
    const auto minimumTime = tracktion::TimePosition();
    const auto maximumTime = te::Edit::getMaximumEditEnd();
    auto start = juce::jlimit(minimumTime, maximumTime, tr.getStart());
    auto end = juce::jlimit(minimumTime, maximumTime, tr.getEnd());
    m_selectedRange.timeRange = end > start ? tracktion::TimeRange(start, end)
                                            : tracktion::TimeRange();
}

juce::Array<te::Track *> SongEditorView::getTracksWithSelectedTimeRange() { return m_selectedRange.selectedTracks; }

bool SongEditorView::hasSelectedTimeRange() const
{
    return !m_selectedRange.timeRange.isEmpty()
           && (!m_selectedRange.selectedTracks.isEmpty()
               || !m_selectedRange.selectedAutomations.isEmpty());
}

tracktion::TimeRange SongEditorView::getSelectedTimeRange() { return m_selectedRange.timeRange; }

// splitClipAt removed as it is now handled in TrackLaneComponent

void SongEditorView::reverseSelectedClips()
{
    auto selectedClips = m_editViewState.m_selectionManager.getItemsOfType<te::Clip>();

    for (auto c : selectedClips)
    {
        if (auto wac = dynamic_cast<te::WaveAudioClip *>(c))
        {
            auto reversed = wac->getIsReversed();
            wac->setIsReversed(!reversed);
            m_editViewState.removeThumbnail(wac->itemID);
        }
    }
}
void SongEditorView::transposeSelectedClips(float pitchChange)
{
    auto selectedClips = m_editViewState.m_selectionManager.getItemsOfType<te::Clip>();

    for (auto c : selectedClips)
    {
        if (auto wac = dynamic_cast<te::WaveAudioClip *>(c))
        {
            auto pitch = wac->getPitchChange();
            wac->setPitchChange(pitch + pitchChange);
            m_editViewState.removeThumbnail(wac->itemID);
        }
    }
}

double SongEditorView::viewYToLane(double y)
{
    const auto tracks = m_editViewState.m_trackHeightManager->getShowedTracks(m_editViewState.m_edit);
    for (int i = 0; i < tracks.size(); ++i)
    {
        auto track = m_editViewState.m_trackHeightManager->getTrackFromID(m_editViewState.m_edit, tracks[i]);
        if (track == nullptr) continue;
        const double top = getYForTrack(track);
        const double height = juce::jmax(1, m_editViewState.m_trackHeightManager->getTrackHeight(track, true));
        if (y < top + height || i == tracks.size() - 1) return i + (y - top) / height;
    }
    return 0.0;
}

float SongEditorView::laneToViewY(double lane)
{
    const auto tracks = m_editViewState.m_trackHeightManager->getShowedTracks(m_editViewState.m_edit);
    if (tracks.isEmpty()) return 0.0f;
    const int index = juce::jlimit(0, tracks.size() - 1, int(std::floor(lane)));
    auto track = m_editViewState.m_trackHeightManager->getTrackFromID(m_editViewState.m_edit, tracks[index]);
    if (track == nullptr) return 0.0f;
    return float(getYForTrack(track) + (lane - index) * m_editViewState.m_trackHeightManager->getTrackHeight(track, true));
}

juce::Array<juce::ValueTree> SongEditorView::captureObjectSelection()
{
    juce::Array<juce::ValueTree> result;
    for (auto* track : m_editViewState.m_selectionManager.getItemsOfType<te::Track>()) result.add(track->state);
    for (auto* clip : FolderCollection::clips(m_editViewState.m_selectionManager)) result.add(clip->state);
    for (auto* point : m_editViewState.m_selectionManager.getItemsOfType<SelectableAutomationPoint>())
    {
        const auto state = point->pointState;
        if (state.isValid()) result.add(state);
    }
    return result;
}

void SongEditorView::applyObjectSelection(const juce::Array<juce::ValueTree>& items)
{
    te::SelectableList selected;
    const SelectionTreeSet wanted(items.begin(), items.end());
    for (auto* track : te::getAllTracks(m_editViewState.m_edit))
    {
        if (wanted.contains(track->state)) selected.add(track);
        if (auto* clipTrack = dynamic_cast<te::ClipTrack*>(track))
            for (auto* clip : clipTrack->getClips())
                if (wanted.contains(clip->state)) selected.add(clip);
    }
    for (auto* lane : m_trackLanes)
        if (auto track = lane->getTrack())
            for (auto* parameter : track->getAllAutomatableParams())
                if (auto* automation = lane->getAutomationLane(parameter)) automation->appendLassoSelection(wanted, selected);
    m_editViewState.m_selectionManager.select(selected);
}

void SongEditorView::updateAutomationSelection(juce::ModifierKeys modifiers)
{
    juce::Array<juce::ValueTree> hits;
    for (auto* lane : m_trackLanes)
        if (auto track = lane->getTrack())
            for (auto* parameter : track->getAllAutomatableParams())
                if (auto* automation = lane->getAutomationLane(parameter))
                    hits.addArray(automation->findPointsInLasso(m_lassoComponent.viewBounds()));
    applyObjectSelection(combineLassoSelection(m_lassoOriginalSelection, hits, lassoSelectionMode(modifiers)));
}

void SongEditorView::updateClipSelection(juce::ModifierKeys modifiers)
{
    juce::Array<juce::ValueTree> hits;
    const auto rect = m_lassoComponent.viewBounds();
    for (auto trackID : m_editViewState.m_trackHeightManager->getShowedTracks(m_editViewState.m_edit))
    {
        auto track = m_editViewState.m_trackHeightManager->getTrackFromID(m_editViewState.m_edit, trackID);
        if (auto* folder = dynamic_cast<te::FolderTrack*>(track.get()))
            for (int i = 0; i < folder->getNumCollectionClips(); ++i)
            {
                auto* cc = folder->getCollectionClip(i);
                const juce::Rectangle<float> bounds(timeToX(cc->range.getStart()), float(getYForTrack(folder)),
                    timeToX(cc->range.getEnd()) - timeToX(cc->range.getStart()),
                    float(m_editViewState.m_trackHeightManager->getTrackHeight(folder, false)));
                if (rect.intersects(bounds))
                    for (auto* clip : cc->getClips()) hits.addIfNotAlreadyThere(clip->state);
            }
        if (auto* clipTrack = dynamic_cast<te::ClipTrack*>(track.get()))
            if (!track->isFolderTrack())
                for (auto* clip : clipTrack->getClips())
                    if (rect.intersects(getClipRect(clip))) hits.add(clip->state);
    }
    applyObjectSelection(combineLassoSelection(m_lassoOriginalSelection, hits, lassoSelectionMode(modifiers)));
}

juce::Range<int> SongEditorView::getVerticalRangeOfTrack(tracktion_engine::Track::Ptr track, bool withAutomation)
{
    auto trackY = getYForTrack(track);
    auto trackHeight = m_editViewState.m_trackHeightManager->getTrackHeight(track, withAutomation);

    return {trackY, trackY + trackHeight};
}

bool SongEditorView::moveSelectedTimeRanges(tracktion::TimeDuration duration, bool copy)
{
    const auto sourceRange = m_selectedRange.timeRange;
    const auto targetRange = sourceRange + duration;
    std::vector<ClipEditing::Placement> placements;
    ClipEditing::Options options;
    options.undoName = copy ? "Copy time range" : "Move time range";

    for (auto track : m_selectedRange.selectedTracks)
    {
        auto *clipTrack = dynamic_cast<te::ClipTrack *>(track);
        if (clipTrack == nullptr)
            continue;

        options.destinationRemovals.push_back({clipTrack, targetRange});

        for (auto *clip : clipTrack->getClips())
        {
            const auto segment = clip->getPosition().time.getIntersectionWith(sourceRange);
            if (segment.isEmpty())
                continue;

            auto finalPosition = clip->getPosition();
            finalPosition.time = segment + duration;
            finalPosition.offset = finalPosition.offset
                                   + (segment.getStart() - clip->getPosition().getStart());

            ClipEditing::Placement placement;
            placement.mode = ClipEditing::PlacementMode::insertState;
            placement.state = clip->state.createCopy();
            placement.destination = clipTrack;
            placement.finalPosition = finalPosition;
            placement.name = clip->getName();
            placements.push_back(std::move(placement));

            if (!copy)
                options.sourceRemovals.push_back({clip, sourceRange});
        }
    }

    juce::Array<te::TrackAutomationSection> automationSections;
    for (auto *parameter : m_selectedRange.selectedAutomations)
        automationSections.add(EngineHelpers::getTrackAutomationSection(parameter, sourceRange));

    if (!automationSections.isEmpty())
        options.additionalEdit = [automationSections, duration, copy]
        {
            EngineHelpers::moveAutomationOrCopy(automationSections, duration, copy);
            return true;
        };

    auto result = ClipEditing::applyOverwrite(m_editViewState, std::move(placements), options);
    if (!result.succeeded)
    {
        GUIHelpers::log("Time range move failed: " + result.error);
        return false;
    }

    for (auto clip : result.clips)
        m_editViewState.m_selectionManager.deselect(clip.get());
    return true;
}

tracktion::TimeDuration SongEditorView::distanceToTime(int distance)
{
    auto timePerPixel = m_editViewState.getVisibleTimeRange(m_timeLine.getTimeLineID(), getWidth()).getLength().inSeconds() / getWidth();
    auto time = distance * timePerPixel;
    return tracktion::TimeDuration::fromSeconds(time);
}

tracktion::BeatPosition SongEditorView::xToBeatPosition(int x)
{
    auto visibleRange = m_editViewState.getVisibleBeatRange(m_timeLine.getTimeLineID(), getWidth());
    auto beatsPerPixel = visibleRange.getLength().inBeats() / getWidth();

    auto startBeat = visibleRange.getStart().inBeats();
    auto beatPosition = (x * beatsPerPixel) + startBeat;

    return tracktion::BeatPosition::fromBeats(beatPosition);
}
tracktion::TimePosition SongEditorView::xtoTime(float x) { return TimeUtils::xToTime(x, m_editViewState, m_timeLine.getTimeLineID(), getWidth()); }

tracktion::BeatPosition SongEditorView::getSnapedBeat(tracktion::BeatPosition beatPos, bool downwards)
{

    auto &ts = m_editViewState.m_edit.tempoSequence;
    auto timePos = ts.toTime(beatPos);
    auto snapTime = getSnappedTime(timePos, downwards);

    return ts.toBeats(snapTime);
}

tracktion::TimePosition SongEditorView::getSnappedTime(tracktion::TimePosition time, bool downwards)
{
    return m_timeLine.snapTime(time, downwards);
}

juce::Range<float> SongEditorView::timeRangeToX(tracktion::TimeRange range)
{
    return TimeUtils::timeRangeToX(range, m_editViewState, m_timeLine.getTimeLineID(), getWidth());
}
float SongEditorView::timeToX(tracktion::TimePosition time) { return TimeUtils::timeToX(time, m_editViewState, m_timeLine.getTimeLineID(), getWidth()); }

float SongEditorView::beatToX(tracktion::BeatPosition beat)
{
    auto x1 = m_editViewState.getVisibleBeatRange(m_timeLine.getTimeLineID(), getWidth()).getStart().inBeats();
    auto x2 = m_editViewState.getVisibleBeatRange(m_timeLine.getTimeLineID(), getWidth()).getEnd().inBeats();
    return m_editViewState.beatsToX(beat.inBeats(), getWidth(), x1, x2);
}

double SongEditorView::xToSnapedBeat(int x, bool downwards)
{
    auto time = xtoTime(x);
    time = getSnappedTime(time, downwards);
    return m_editViewState.timeToBeat(time.inSeconds());
}

juce::Rectangle<float> SongEditorView::getClipRect(te::Clip::Ptr clip)
{
    float x = timeToX(clip->getPosition().getStart());
    float y = static_cast<float>(getYForTrack(clip->getClipTrack()));
    float w = timeToX(clip->getPosition().getEnd()) - x;
    float h = static_cast<float>(m_editViewState.m_trackHeightManager->getTrackHeight(clip->getClipTrack(), false));

    juce::Rectangle<float> clipRect = {x, y, w, h};
    return clipRect;
}

void SongEditorView::renderSelectionToNewTrack()
{
    if (getTracksWithSelectedTimeRange().size() > 0)
    {
        renderSelectedTimeRangeToNewTrack();
        return;
    }

    if (!m_editViewState.m_selectionManager.getItemsOfType<te::Clip>().isEmpty())
        renderSelectedClipsToNewTrack();
}

void SongEditorView::renderSelectedTimeRangeToNewTrack()
{
    if (getTracksWithSelectedTimeRange().size() <= 0)
        return;

    auto selectedTracks = m_selectedRange.selectedTracks;

    auto range = getSelectedTimeRange();

    EngineHelpers::renderToNewTrack(m_editViewState, selectedTracks, range);
}

void SongEditorView::renderSelectedClipsToNewTrack()
{
    EngineHelpers::renderSelectedClipsToNewTrack(m_editViewState);
}

void SongEditorView::syncToolButtonsFromState()
{
    for (auto *button : m_toolBar.getButtons())
    {
        const auto name = button->getName();
        const bool shouldBeSelected = (name == "select" && m_toolMode == Tool::pointer)
                                      || (name == "lasso" && m_toolMode == Tool::lasso)
                                      || (name == "range" && m_toolMode == Tool::range)
                                      || (name == "timestretch" && m_toolMode == Tool::timestretch)
                                      || (name == "knife" && m_toolMode == Tool::knife);
        button->setToggleState(shouldBeSelected, juce::dontSendNotification);
    }
}

void SongEditorView::buildRecordingClips(te::Track::Ptr track)
{
    bool needed = false;

    if (track->edit.getTransport().isRecording())
    {
        for (auto in : track->edit.getAllInputDevices())
        {
            if (in->isRecordingActive() && track->itemID == in->getTargets().getFirst())
            {
                needed = true;
                break;
            }
        }
    }
    if (needed)
    {
        for (auto rc : m_recordingClips)
            if (rc->getTrack() == track)
                break;

        auto recordingClip = std::make_unique<RecordingClipComponent>(track, m_editViewState, m_timeLine);
        addAndMakeVisible(*recordingClip);
        m_recordingClips.add(std::move(recordingClip));
    }
    else
    {
        for (auto rc : m_recordingClips)
            if (rc->getTrack() == track)
                m_recordingClips.removeObject(rc, true);
    }
}

void SongEditorView::logMousePositionInfo()
{
    juce::String message = "mouse context: toolMode=" + juce::String(static_cast<int>(m_toolMode))
        + ", hasHoveredTrack=" + NextStudio::Logging::toLogString(m_hoveredTrack != nullptr);

    if (m_hoveredTrack)
        message << ", hoveredTrack=" << m_hoveredTrack->getName();

    NS_LOG_DEBUG(ui, message);
    repaint();
}

void SongEditorView::startDrag(DragType type, tracktion::TimePosition time, juce::Point<int> pos)
{
    m_dragState.startDrag(type, time, pos);
    m_isDragging = true;

    if (type == DragType::TimeRangeLeft || type == DragType::TimeRangeRight || type == DragType::TimeRangeMove)
    {
        m_isDraggingSelectedTimeRange = true;
    }
}

void SongEditorView::startDrag(DragType type, tracktion::TimePosition time, juce::Point<int> pos, tracktion::EditItemID itemId)
{
    m_dragState.startDrag(type, time, pos, itemId);
    m_isDragging = true;

    if (type == DragType::TimeRangeLeft || type == DragType::TimeRangeRight || type == DragType::TimeRangeMove)
    {
        m_isDraggingSelectedTimeRange = true;
    }
}

void SongEditorView::updateDrag(tracktion::TimePosition time, juce::Point<int> pos)
{
    m_dragState.currentTime = time;

    if (m_dragState.isTimeRangeDrag())
    {
        if (m_dragState.type == DragType::TimeRangeLeft)
        {
            updateTimeRangeDragResizeLeft(time);
        }
        else if (m_dragState.type == DragType::TimeRangeRight)
        {
            updateTimeRangeDragResizeRight(time);
        }
        else if (m_dragState.type == DragType::TimeRangeMove)
        {
            auto delta = time - m_dragState.startTime;
            updateTimeRangeDragMove(delta);
        }
    }
}

void SongEditorView::endDrag()
{
    stopEdgeScroll();
    m_edgeFollowPause.reset();
    // The input owner has committed the feasible preview. Completion is not
    // cancellation: do not restore selection or run a second range commit.
    cancelTimeRangeDrag();
    m_dragState.reset();
    m_clipMoveSource.reset();
    m_clipSourceLane = nullptr;
    for (auto* lane : m_trackLanes) lane->refreshCollections();
    m_isDragging = false;
    updateDragGhost(nullptr, {}, 0);
}

void SongEditorView::cancelHeldClipDrag()
{
    if (isClipMove() && m_clipMoveSource && m_clipMoveSource->isDragging()
        && (m_edgeFollowPause || m_edgeRepeatActive))
    {
        // Take ownership before cancelDrag releases the scroll gesture's pause.
        m_cancelledClipPress.emplace(m_editViewState, m_timeLine.getTimeLineID(), *m_clipMoveSource);
    }
    cancelDrag();
}

bool SongEditorView::isCancelledClipPress(const juce::MouseEvent& e) const
{
    return m_cancelledClipPress && m_cancelledClipPress->source == e.source
        && m_cancelledClipPress->down == e.mouseDownTime;
}

bool SongEditorView::releaseCancelledClipPress(const juce::MouseEvent& e)
{
    if (!isCancelledClipPress(e)) return false;
    m_cancelledClipPress.reset();
    return true;
}

bool SongEditorView::keyPressed(const juce::KeyPress& key)
{
    bool gainActive = false;
    for (auto *lane : m_trackLanes) gainActive |= lane->hasGainGesture();
    if (key.getKeyCode() == juce::KeyPress::escapeKey && (gainActive || m_dragState.isActive() || m_timeRangeGesture.active() || m_lassoComponent.active()))
    {
        if (isClipMove()) cancelHeldClipDrag();
        else cancelDrag();
        return true;
    }
    return false;
}

void SongEditorView::cancelGainEdits()
{
    for (auto *lane : m_trackLanes) lane->cancelGainGesture();
}

void SongEditorView::cancelDrag(bool restoreSelection)
{
    cancelGainEdits();
    for (auto* lane : m_trackLanes) lane->cancelCollectionSelection(restoreSelection);
    cancelSelectionGestures(restoreSelection);
    endDrag();
}

//==============================================================================
// TimeRangeOverlayComponent Implementation
//==============================================================================

SongEditorView::TimeRangeOverlayComponent::TimeRangeOverlayComponent(SongEditorView &owner)
    : m_owner(owner)
{
    setInterceptsMouseClicks(true, false); // Handle mouse, but don't block child mouse Move unless hitTest passes
}

bool SongEditorView::TimeRangeOverlayComponent::hitTest(int x, int y)
{
    if (m_owner.getToolMode() == Tool::range)
        return true;

    if (m_owner.getToolMode() != Tool::pointer)
        return false;

    // If no range is selected, we are invisible to mouse
    if (m_owner.m_selectedRange.selectedTracks.isEmpty() && m_owner.m_selectedRange.selectedAutomations.isEmpty())
        return false;

    if (m_owner.m_selectedRange.timeRange.getLength().inSeconds() <= 0)
        return false;

    auto x1 = m_owner.m_editViewState.getVisibleBeatRange(m_owner.m_timeLine.getTimeLineID(), m_owner.getWidth()).getStart().inBeats();
    auto x2 = m_owner.m_editViewState.getVisibleBeatRange(m_owner.m_timeLine.getTimeLineID(), m_owner.getWidth()).getEnd().inBeats();
    auto leftX = static_cast<int>(m_owner.m_editViewState.timeToX(m_owner.m_selectedRange.timeRange.getStart().inSeconds(), m_owner.getWidth(), x1, x2));
    auto rightX = static_cast<int>(m_owner.m_editViewState.timeToX(m_owner.m_selectedRange.timeRange.getEnd().inSeconds(), m_owner.getWidth(), x1, x2));

    const int edgeThreshold = 5;
    if (x < leftX - edgeThreshold || x > rightX + edgeThreshold)
        return false;

    // Check if Y is actually within one of the selected tracks or automations.
    // Otherwise a click on a non-selected track in the same time range would be intercepted.
    auto track = m_owner.getTrackAt(y);
    if (track != nullptr && m_owner.m_selectedRange.selectedTracks.contains(track))
        return true;

    for (auto ap : m_owner.m_selectedRange.selectedAutomations)
    {
        if (m_owner.getAutomationRect(ap).contains(static_cast<float>(x), static_cast<float>(y)))
            return true;
    }

    return false;
}

void SongEditorView::TimeRangeOverlayComponent::paint(juce::Graphics &g)
{
    using namespace juce::Colours;
    const auto area = getLocalBounds().toFloat();

    for (auto track : te::getAllTracks(m_owner.m_editViewState.m_edit))
    {
        bool isShowable = m_owner.m_editViewState.m_trackHeightManager->isTrackShowable(track);
        bool isVisible = !(m_owner.m_editViewState.m_trackHeightManager->isTrackInMinimizedFolderRecursive(track));
        bool isSelected = m_owner.m_selectedRange.selectedTracks.contains(track);
        bool isTimeRangeValid = m_owner.m_selectedRange.getLength().inSeconds() > 0;

        if (isShowable && isVisible && isSelected && isTimeRangeValid)
        {
            float y = static_cast<float>(m_owner.getYForTrack(track));
            float h = static_cast<float>(m_owner.m_editViewState.m_trackHeightManager->getTrackHeight(track, false));
            float rangeX = m_owner.timeToX(m_owner.m_selectedRange.getStart());
            float rangeW = m_owner.timeToX(m_owner.m_selectedRange.getEnd()) - rangeX;
            g.setColour(juce::Colour(0x50ffffff));
            juce::Rectangle<float> timeRangeRect(rangeX, y, rangeW, h);
            timeRangeRect = timeRangeRect.getIntersection(area);

            g.fillRect(timeRangeRect);
        }

        for (auto &ap : track->getAllAutomatableParams())
        {
            if (m_owner.m_editViewState.m_trackHeightManager->isAutomationVisible(*ap) == false)
                continue;

            auto rect = m_owner.getAutomationRect(ap);

            if (rect.getHeight() <= 0)
                continue;

            if (m_owner.m_selectedRange.selectedAutomations.contains(ap) == false)
                continue;

            if (m_owner.m_selectedRange.getLength().inSeconds() <= 0)
                continue;

            float rangeX = m_owner.timeToX(m_owner.m_selectedRange.getStart());
            float rangeY = rect.getY();
            float rangeW = m_owner.timeToX(m_owner.m_selectedRange.getEnd()) - rangeX;
            float rangeH = rect.getHeight();

            g.setColour(juce::Colour(0x50ffffff));
            juce::Rectangle<float> automationRangeRect(rangeX, rangeY, rangeW, rangeH);
            automationRangeRect = automationRangeRect.getIntersection(area);
            g.fillRect(automationRangeRect);
        }
    }

    if (m_owner.m_isDraggingSelectedTimeRange)
    {
        g.setColour(juce::Colours::black.withAlpha(0.6f));
        g.fillAll();
        juce::Rectangle<float> selectedRangeRect;
        const auto movedRange = m_owner.m_selectedRange.timeRange + m_owner.m_draggedTimeDelta;
        const auto pixels = m_owner.timeRangeToX(movedRange);

        for (auto track : m_owner.m_selectedRange.selectedTracks)
        {
            const float x = pixels.getStart();
            const float y = static_cast<float>(m_owner.getYForTrack(track));
            const float w = pixels.getLength();
            const float h = static_cast<float>(m_owner.m_editViewState.m_trackHeightManager->getTrackHeight(track, false));

            juce::Rectangle<float> rect(x, y, w, h);

            selectedRangeRect = selectedRangeRect.getUnion(rect);
            if (auto ct = dynamic_cast<te::ClipTrack *>(track))
            {
                GUIHelpers::drawTrack(g, m_owner, m_owner.m_editViewState, rect, ct, m_owner.m_selectedRange.timeRange, true, m_owner.m_draggedTimeDelta);
            }
            else if (track->isFolderTrack())
            {
                auto beatX1 = m_owner.m_editViewState.timeToBeat(movedRange.getStart().inSeconds());
                auto beatX2 = m_owner.m_editViewState.timeToBeat(movedRange.getEnd().inSeconds());

                GUIHelpers::drawBarsAndBeatLines(g, m_owner.m_editViewState, beatX1, beatX2, rect);
            }
        }

        for (auto automation : m_owner.m_selectedRange.selectedAutomations)
        {
            auto rect = m_owner.getAutomationRect(automation);

            if (rect.getHeight() <= 0)
                continue;

            if (!m_owner.m_selectedRange.selectedAutomations.contains(automation))
                continue;

            if (m_owner.m_selectedRange.getLength().inSeconds() <= 0)
                continue;

            juce::Rectangle<float> automationRangeRect(pixels.getStart(), rect.getY(), pixels.getLength(), rect.getHeight());
            // Keep the full projection for content mapping; clip only the paint.
            if (auto al = m_owner.getAutomationLane(automation))
                al->drawAutomationLane(g, m_owner.m_selectedRange.timeRange, automationRangeRect, m_owner.m_draggedTimeDelta);

            selectedRangeRect = selectedRangeRect.getUnion(automationRangeRect);
        }

        g.setColour(juce::Colours::yellowgreen);
        selectedRangeRect = selectedRangeRect.getIntersection(area);
        g.drawRect(selectedRangeRect, 1.0f);
    }

    auto drawHoveredEdge = [&](tracktion::TimePosition time)
    {
        const float x = m_owner.timeToX(time);
        g.setColour(yellowgreen);

        for (auto track : m_owner.m_selectedRange.selectedTracks)
        {
            if (!m_owner.m_editViewState.m_trackHeightManager->isTrackShowable(track))
                continue;

            if (m_owner.m_editViewState.m_trackHeightManager->isTrackInMinimizedFolderRecursive(track))
                continue;

            const float y = static_cast<float>(m_owner.getYForTrack(track));
            const float h = static_cast<float>(m_owner.m_editViewState.m_trackHeightManager->getTrackHeight(track, false));
            g.drawLine(x, y, x, y + h, 1.0f);
        }

        for (auto automation : m_owner.m_selectedRange.selectedAutomations)
        {
            const auto rect = m_owner.getAutomationRect(automation);
            if (rect.getHeight() > 0.0f)
                g.drawLine(x, rect.getY(), x, rect.getBottom(), 1.0f);
        }
    };

    if (m_hoveredHandleLeft)
        drawHoveredEdge(m_owner.m_selectedRange.getStart());

    if (m_hoveredHandleRight)
        drawHoveredEdge(m_owner.m_selectedRange.getEnd());
}

void SongEditorView::TimeRangeOverlayComponent::mouseMove(const juce::MouseEvent &e)
{
    updateCursor(e.getPosition());
}

void SongEditorView::TimeRangeOverlayComponent::updateCursor(juce::Point<int> position)
{
    if (m_owner.getToolMode() == Tool::range)
    {
        setMouseCursor(juce::MouseCursor::IBeamCursor);
        return;
    }

    bool left = false, right = false;
    if (auto track = m_owner.getTrackAt(position.y); track != nullptr && m_owner.m_selectedRange.selectedTracks.contains(track))
    {
        m_owner.hitTestTimeRange(position.x, track, left, right);
    }
    else
    {
        for (auto automation : m_owner.m_selectedRange.selectedAutomations)
        {
            if (m_owner.getAutomationRect(automation).contains(position.toFloat()))
            {
                m_owner.hitTestTimeRange(position.x, automation, left, right);
                break;
            }
        }
    }

    const bool changed = m_hoveredHandleLeft != left || m_hoveredHandleRight != right;
    m_hoveredHandleLeft = left;
    m_hoveredHandleRight = right;

    if (left)
        setMouseCursor(juce::MouseCursor::LeftEdgeResizeCursor);
    else if (right)
        setMouseCursor(juce::MouseCursor::RightEdgeResizeCursor);
    else
        setMouseCursor(GUIHelpers::createCustomMouseCursor(GUIHelpers::CustomMouseCursor::ShiftHand, m_owner.m_editViewState.m_applicationState.m_mouseCursorScale));

    if (changed)
        repaint();
}

void SongEditorView::TimeRangeOverlayComponent::mouseExit(const juce::MouseEvent &)
{
    if (m_hoveredHandleLeft || m_hoveredHandleRight)
    {
        m_hoveredHandleLeft = false;
        m_hoveredHandleRight = false;
        repaint();
    }
}

void SongEditorView::TimeRangeOverlayComponent::mouseDown(const juce::MouseEvent &e)
{
    if (e.mods.isMiddleButtonDown())
        return;

    m_owner.beginSelectionInput();
    m_mouseInput.remember(e);
    m_owner.grabKeyboardFocus();
    if (m_owner.getToolMode() == Tool::range)
    {
        if (e.mods.isLeftButtonDown())
            m_owner.startTimeRangeSelection(e);
        return;
    }

    if (e.mods.isLeftButtonDown())
    {
        bool left = false, right = false;
        bool hit = false;

        if (auto track = m_owner.getTrackAt(e.y);
            track != nullptr && m_owner.m_selectedRange.selectedTracks.contains(track))
            hit = m_owner.hitTestTimeRange(e.x, track, left, right);

        if (!hit)
            for (auto automation : m_owner.m_selectedRange.selectedAutomations)
                if (m_owner.getAutomationRect(automation).contains(static_cast<float>(e.x), static_cast<float>(e.y)))
                {
                    hit = m_owner.hitTestTimeRange(e.x, automation, left, right);
                    break;
                }

        if (hit)
        {
            DragType dragType = left ? DragType::TimeRangeLeft : (right ? DragType::TimeRangeRight : DragType::TimeRangeMove);
            m_owner.startDrag(dragType, m_owner.xtoTime(e.position.x), e.getPosition());
            m_owner.m_dragState.isLeftEdge = left;
            m_owner.m_dragState.isRightEdge = right;
            m_owner.startTimeRangeDrag();
            m_originalRange = m_owner.m_selectedRange.timeRange;
            const auto edge = right ? m_originalRange.getEnd() : m_originalRange.getStart();
            m_mouseGesture.begin(m_owner.getMouseSnapResolver().timeToBeat(edge.inSeconds()), e.position.x,
                                 m_owner.getMouseSnapResolver());
        }
    }
}

void SongEditorView::TimeRangeOverlayComponent::refreshMouseSnapContext()
{
    if (m_owner.isSelectingTimeRange() || m_owner.getDragState().isTimeRangeDrag())
        if (auto event = m_mouseInput.forContext(*this, juce::ModifierKeys::getCurrentModifiers()); event && event->mouseWasDraggedSinceMouseDown())
            mouseDrag(*event);
}

void SongEditorView::TimeRangeOverlayComponent::modifierKeysChanged(const juce::ModifierKeys& mods)
{
    if (m_owner.isSelectingTimeRange() || m_owner.getDragState().isTimeRangeDrag())
        if (auto event = m_mouseInput.withModifiers(mods); event && event->mouseWasDraggedSinceMouseDown())
            mouseDrag(*event);
    juce::Component::modifierKeysChanged(mods);
}

void SongEditorView::TimeRangeOverlayComponent::mouseDrag(const juce::MouseEvent &e)
{
    if (!m_mouseInput.belongsToGesture(e)) return;
    m_mouseInput.remember(e);
    if (m_owner.isSelectingTimeRange())
    {
        m_owner.updateTimeRangeSelection(e);
        return;
    }

    auto &dragState = m_owner.getDragState();
    if (dragState.isTimeRangeDrag())
    {
        const auto resolver = m_owner.getMouseSnapResolver();
        const auto currentTime = tracktion::TimePosition::fromSeconds(resolver.beatToTime(
            m_mouseGesture.update(e.position.x, resolver, e.mods.isShiftDown())));
        if (dragState.isLeftEdge)
            m_owner.updateTimeRangeDragResizeLeft(currentTime, false);
        else if (dragState.isRightEdge)
            m_owner.updateTimeRangeDragResizeRight(currentTime, false);
        else
            m_owner.updateTimeRangeDragMove(currentTime - m_originalRange.getStart());
        const auto displayed = dragState.isLeftEdge ? m_owner.m_selectedRange.getStart()
                             : dragState.isRightEdge ? m_owner.m_selectedRange.getEnd()
                             : m_originalRange.getStart() + m_owner.m_draggedTimeDelta;
        m_mouseGesture.setDisplayedBeat(resolver.timeToBeat(displayed.inSeconds()));
        m_owner.setMouseFeedback(m_mouseGesture.feedback(), {0.0f, float(getHeight())}, float(e.y),
            [safe = juce::Component::SafePointer<TimeRangeOverlayComponent>(this)]
            { if (safe) safe->refreshMouseSnapContext(); });
    }
}

void SongEditorView::TimeRangeOverlayComponent::mouseUp(const juce::MouseEvent &e)
{
    if (!m_mouseInput.belongsToGesture(e)) return;
    if (m_owner.takeCancelledSelection(e))
    {
        m_mouseInput.reset();
        m_mouseGesture.reset();
        return;
    }
    if (e.mouseWasDraggedSinceMouseDown())
        mouseDrag(e);
    m_mouseGesture.reset();
    m_mouseInput.reset();
    if (m_owner.isSelectingTimeRange())
    {
        const bool selectedByDragging = e.mouseWasDraggedSinceMouseDown();
        m_owner.stopTimeRangeSelection();
        if (!selectedByDragging)
            m_owner.clearSelectedTimeRange();
        return;
    }

    if (m_owner.getDragState().isTimeRangeDrag())
    {
        if (e.mouseWasDraggedSinceMouseDown())
            m_owner.finishTimeRangeDrag(e.mods.isCommandDown() || e.mods.isCtrlDown());
        else
        {
            m_owner.cancelTimeRangeDrag();
            m_owner.clearSelectedTimeRange();
        }
        m_owner.endDrag();
    }
}
