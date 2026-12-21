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

#include "TrackLaneComponent.h"
#include "ClipContextActions.h"
#include "MidiFiles.h"
#include "ClipOverwriteCommand.h"
#include "FolderCollectionDrawing.h"
#include "SongEditorView.h"
#include "ScopedSaveLock.h"
#include "TimeUtils.h"

TrackLaneComponent::TrackLaneComponent(EditViewState &evs, te::Track::Ptr track, juce::String timelineID, SongEditorView &owner)
    : m_editViewState(evs),
      m_track(track),
      m_timeLineID(timelineID),
      m_songEditor(owner)
{
    // Enable mouse events for this component and its children
    setInterceptsMouseClicks(true, true);
    buildAutomationLanes();
    if (m_track->isFolderTrack())
    {
        m_track->state.addListener(this);
        refreshCollections();
    }
}

TrackLaneComponent::~TrackLaneComponent()
{
    cancelPendingUpdate();
    m_track->state.removeListener(this);
    cancelGainGesture();
}

void TrackLaneComponent::refreshCollections()
{
    if (auto* folder = dynamic_cast<te::FolderTrack*>(m_track.get()))
    {
        folder->generateCollectionClips(m_editViewState.m_selectionManager);
        if (m_hoveredCollection && !folder->contains(m_hoveredCollection.get())) m_hoveredCollection = nullptr;
        repaint();
    }
}

void TrackLaneComponent::cancelCollectionSelection(bool restore)
{
    if (m_collectionSelectionCaptured && restore)
        m_collectionOriginalSelection.restore(m_editViewState.m_edit, m_editViewState.m_selectionManager);
    m_collectionOriginalSelection.clear();
    m_collectionSelectionCaptured = false;
}

void TrackLaneComponent::handleAsyncUpdate()
{
    const auto& drag = m_songEditor.getDragState();
    if (drag.draggedCollection && !drag.collectionGuard.matches()) m_songEditor.cancelDrag();
    refreshCollections();
}
void TrackLaneComponent::valueTreePropertyChanged(juce::ValueTree&, const juce::Identifier& id)
{
    if (id == te::IDs::groupID)
        if (auto* folder = dynamic_cast<te::FolderTrack*>(m_track.get())) folder->setDirtyClips();
    triggerAsyncUpdate();
}
void TrackLaneComponent::valueTreeChildAdded(juce::ValueTree&, juce::ValueTree&) { triggerAsyncUpdate(); }
void TrackLaneComponent::valueTreeChildRemoved(juce::ValueTree&, juce::ValueTree&, int) { triggerAsyncUpdate(); }
void TrackLaneComponent::valueTreeChildOrderChanged(juce::ValueTree&, int, int) { triggerAsyncUpdate(); }

te::CollectionClip* TrackLaneComponent::getCollectionAt(juce::Point<float> point)
{
    if (auto* folder = dynamic_cast<te::FolderTrack*>(m_track.get()))
    {
        // Resolve pending model changes before input, never from paint().
        if (isUpdatePending()) { cancelPendingUpdate(); refreshCollections(); }
        if (point.y < 0 || point.y >= m_editViewState.m_trackHeightManager->getTrackHeight(m_track, false)) return nullptr;
        for (int i = 0; i < folder->getNumCollectionClips(); ++i)
            if (auto* cc = folder->getCollectionClip(i); cc->range.contains(xtoTime(point.x))) return cc;
    }
    return nullptr;
}

void TrackLaneComponent::paintCollections(juce::Graphics& g, juce::Rectangle<float> area)
{
    auto* folder = dynamic_cast<te::FolderTrack*>(m_track.get());
    if (!folder) return;
    juce::Graphics::ScopedSaveState saved(g);
    g.reduceClipRegion(area.toNearestInt());
    const auto tracks = folder->getAllAudioSubTracks(true);
    const auto selectedClips = FolderCollection::clips(m_editViewState.m_selectionManager);
    for (int i = 0; i < folder->getNumCollectionClips(); ++i)
    {
        auto* cc = folder->getCollectionClip(i);
        const float x = timeToX(cc->range.getStart()), right = timeToX(cc->range.getEnd());
        auto bounds = juce::Rectangle<float>(x, area.getY() + 2, right - x, area.getHeight() - 4);
        if (!bounds.intersects(area)) continue;
        const bool selected = FolderCollection::selected(*cc, m_editViewState.m_selectionManager, selectedClips);
        const auto& drag = m_songEditor.getDragState();
        const bool moving = selected && drag.draggedCollection && std::abs(drag.timeDelta.inSeconds()) > 1.0e-9;
        FolderCollectionDrawing::draw(g, *cc, tracks, bounds,
            [this](auto time) { return timeToX(time); },
            m_editViewState.m_applicationState.getTrackBackgroundColour(),
            m_editViewState.m_applicationState.getPrimeColour(), selected,
            m_hoveredCollection.get() == cc, moving ? 0.4f : 1.0f);
    }
}

void TrackLaneComponent::paint(juce::Graphics &g)
{
    if (m_track == nullptr)
        return;

    auto visibleTimeRange = m_editViewState.getVisibleTimeRange(m_timeLineID, getWidth());
    if (auto clipTrack = dynamic_cast<te::ClipTrack *>(m_track.get()))
    {
        float clipTrackHeight = m_editViewState.m_trackHeightManager->getTrackHeight(m_track, false);
        auto clipArea = getLocalBounds().removeFromTop(clipTrackHeight).toFloat();
        GUIHelpers::drawTrack(g, *this, m_editViewState, clipArea, clipTrack, visibleTimeRange);
    }
    else if (m_track->isFolderTrack())
    {
        float trackHeight = m_editViewState.m_trackHeightManager->getTrackHeight(m_track, false);
        auto area = getLocalBounds().removeFromTop(trackHeight).toFloat();
        auto x1beats = m_editViewState.getVisibleBeatRange(m_timeLineID, getWidth()).getStart().inBeats();
        auto x2beats = m_editViewState.getVisibleBeatRange(m_timeLineID, getWidth()).getEnd().inBeats();
        g.setColour(m_editViewState.m_applicationState.getTrackBackgroundColour());
        g.fillRect(area);
        GUIHelpers::drawBarsAndBeatLines(g, m_editViewState, x1beats, x2beats, area);
        paintCollections(g, area);
    }
    else
    {
        float trackHeight = m_editViewState.m_trackHeightManager->getTrackHeight(m_track, false);
        auto area = getLocalBounds().removeFromTop(trackHeight).toFloat();
        auto x1beats = m_editViewState.getVisibleBeatRange(m_timeLineID, getWidth()).getStart().inBeats();
        auto x2beats = m_editViewState.getVisibleBeatRange(m_timeLineID, getWidth()).getEnd().inBeats();
        g.setColour(m_editViewState.m_applicationState.getTrackBackgroundColour().darker(0.1f));
        g.fillRect(area);
        GUIHelpers::drawBarsAndBeatLines(g, m_editViewState, x1beats, x2beats, area);
    }

    if (auto *audio = m_gainEdit ? m_gainClip.get()
                                : (m_gainHovered ? dynamic_cast<te::AudioClipBase *>(m_hoveredClip.get()) : nullptr))
    {
        const auto rect = getClipRect(audio);
        if (auto handle = ClipGainHandle::geometry(rect, float(m_editViewState.m_clipHeaderHeight), audio->getGainDB()))
        {
            juce::Graphics::ScopedSaveState saved(g);
            g.reduceClipRegion(rect.toNearestInt());
            g.setColour(m_editViewState.m_applicationState.getPrimeColour());
            g.fillEllipse(handle->circle());
            auto label = juce::Rectangle<float>(handle->centre.x - 40.0f, handle->centre.y + 5.0f, 80.0f, 16.0f);
            if (label.getBottom() > rect.getBottom()) label.setY(handle->centre.y - 21.0f);
            g.setColour(m_editViewState.m_applicationState.getBackgroundColour1());
            g.fillRoundedRectangle(label, 3.0f);
            g.setColour(m_editViewState.m_applicationState.getTextColour());
            g.setFont(juce::Font(juce::FontOptions(12.0f)));
            g.drawText(ClipGainEdit::format(audio->getGainDB()), label, juce::Justification::centred);
        }
    }

    if (m_songEditor.getToolMode() == Tool::knife && m_hasKnifeSplitPosition
        && (m_hoveredClip != nullptr || m_hoveredCollection != nullptr))
    {
        auto targetRect = m_hoveredClip != nullptr
            ? getClipRect(m_hoveredClip)
            : juce::Rectangle<float>(timeToX(m_hoveredCollection->range.getStart()), 0.0f,
                timeToX(m_hoveredCollection->range.getEnd()) - timeToX(m_hoveredCollection->range.getStart()),
                float(m_editViewState.m_trackHeightManager->getTrackHeight(m_track, false)));
        const auto splitX = timeToX(m_knifeSplitPosition);

        g.saveState();
        g.reduceClipRegion(targetRect.toNearestInt());
        g.setColour(m_editViewState.m_applicationState.getTextColour());
        // Match the grid's stroke so a snapped preview has identical X coverage.
        g.drawLine(splitX, targetRect.getY(), splitX, targetRect.getBottom(), 1.0f);
        g.restoreState();
    }
}

void TrackLaneComponent::resized()
{
    auto *trackInfo = m_editViewState.m_trackHeightManager->getTrackInfoForTrack(m_track);
    if (trackInfo == nullptr)
        return;

    const int minimizedHeigth = 30;

    auto rect = getLocalBounds();
    float trackHeight = m_editViewState.m_trackHeightManager->getTrackHeight(m_track, false);
    rect.removeFromTop(trackHeight);

    for (auto *al : m_automationLanes)
    {
        auto ap = al->getParameter();
        int automationHeight = trackInfo->automationParameterHeights[ap];
        automationHeight = automationHeight < minimizedHeigth ? minimizedHeigth : automationHeight;
        automationHeight = trackInfo->isMinimized ? 0 : automationHeight;
        al->setBounds(rect.removeFromTop(automationHeight));
    }
}

void TrackLaneComponent::buildAutomationLanes()
{
    m_automationLanes.clear(true);

    m_editViewState.m_trackHeightManager->regenerateTrackHeightsFromEdit(m_track->edit);

    auto *trackInfo = m_editViewState.m_trackHeightManager->getTrackInfoForTrack(m_track);
    if (trackInfo == nullptr)
        return;

    juce::Array<te::AutomatableParameter *> params;
    for (const auto &[ap, height] : trackInfo->automationParameterHeights)
        if (ap && ap->getCurve().getNumPoints() > 0)
            params.add(ap);

    // Sort the parameters by their ID string to ensure a consistent order
    std::sort(params.begin(), params.end(), [](const auto *a, const auto *b) { return a->paramID < b->paramID; });

    for (auto *ap : params)
    {
        m_automationLanes.add(new AutomationLaneComponent(m_editViewState, ap, m_timeLineID, m_songEditor));
        addAndMakeVisible(m_automationLanes.getLast());
    }

    resized();
}

AutomationLaneComponent *TrackLaneComponent::getAutomationLane(tracktion::AutomatableParameter::Ptr ap)
{
    for (auto al : m_automationLanes)
        if (al->getParameter() == ap)
            return al;

    return nullptr;
}

//==============================================================================
// Mouse Handling
//==============================================================================

void TrackLaneComponent::mouseEnter(const juce::MouseEvent& e) { mouseMove(e); }

void TrackLaneComponent::mouseMove(const juce::MouseEvent &e)
{
    m_mouseInput.remember(e);
    const auto toolMode = m_songEditor.getToolMode();
    // A Knife preview must resolve the latest pointer position, including the
    // final 1-2px move into a detent. Dropping that event leaves a stale cut line.
    // Other tools retain the normal event throttle; its movement threshold is
    // smaller than the gain handle and avoids scanning every clip per native event.
    if (toolMode != Tool::knife && !m_mouseThrottler.shouldProcess(e))
        return;

    const bool allowFadeHandles = toolMode == Tool::pointer || toolMode == Tool::timestretch;

    bool needsRepaint = false;
    auto hoverState = getClipHoverState(e.position, allowFadeHandles);
    auto* collection = (allowFadeHandles || toolMode == Tool::knife) ? getCollectionAt(e.position) : nullptr;

    if (m_hoveredClip != hoverState.clip || m_hoveredCollection.get() != collection
        || m_leftBorderHovered != hoverState.leftBorder || m_rightBorderHovered != hoverState.rightBorder
        || m_hoveredFadeZone != hoverState.fadeZone || m_gainHovered != hoverState.gainHandle)
        needsRepaint = true;

    m_hoveredClip = hoverState.clip;
    m_hoveredCollection = collection;
    m_leftBorderHovered = hoverState.leftBorder;
    m_rightBorderHovered = hoverState.rightBorder;
    m_hoveredFadeZone = hoverState.fadeZone;
    m_gainHovered = hoverState.gainHandle;

    if (toolMode == Tool::knife && (m_hoveredClip != nullptr || m_hoveredCollection != nullptr))
    {
        updateKnifeSplitPosition(e.position.x, e.mods);
        needsRepaint = true;
    }
    else if (m_hasKnifeSplitPosition)
    {
        m_songEditor.clearMouseFeedback();
        m_hasKnifeSplitPosition = false;
        needsRepaint = true;
    }

    updateCursor(e.mods);

    if (needsRepaint)
        repaint();
}

void TrackLaneComponent::mouseExit(const juce::MouseEvent &e)
{
    if (m_hoveredClip != nullptr || m_hoveredCollection != nullptr || m_hasKnifeSplitPosition)
    {
        m_hoveredClip = nullptr;
        m_hoveredCollection = nullptr;
        m_leftBorderHovered = false;
        m_rightBorderHovered = false;
        m_hoveredFadeZone = FadeHitZone::none;
        m_gainHovered = false;
        m_hasKnifeSplitPosition = false;
        repaint();
    }
    setMouseCursor(juce::MouseCursor::NormalCursor);

    // Reset throttler when mouse leaves
    m_mouseThrottler.reset();
    if (m_songEditor.getToolMode() == Tool::knife)
        m_songEditor.clearMouseFeedback();
}

void TrackLaneComponent::mouseDown(const juce::MouseEvent &e)
{
    if (e.mods.isMiddleButtonDown())
        return;

    m_draggedWaveClip = nullptr;
    m_waveClipDragImage = {};
    m_waveClipDragImageVisible = false;
    m_isWaveClipDragActive = false;
    clearPendingClipSelection();
    m_songEditor.beginSelectionInput();
    m_mouseInput.remember(e);
    cancelGainGesture();
    m_gainMouseDown = false;
    if (m_editViewState.clipInteractionBeginning)
        m_editViewState.clipInteractionBeginning();
    m_songEditor.grabKeyboardFocus();
    auto &sm = m_editViewState.m_selectionManager;
    const auto toolMode = m_songEditor.getToolMode();
    const bool allowFadeHandles = toolMode == Tool::pointer || toolMode == Tool::timestretch;

    bool leftButton = e.mods.isLeftButtonDown();
    bool rightButton = e.mods.isRightButtonDown();
    auto hoverState = getClipHoverState(e.position, allowFadeHandles);
    m_hoveredClip = hoverState.clip;
    m_leftBorderHovered = hoverState.leftBorder;
    m_rightBorderHovered = hoverState.rightBorder;
    m_hoveredFadeZone = hoverState.fadeZone;
    m_gainHovered = hoverState.gainHandle;
    bool isClipClicked = m_hoveredClip != nullptr;
    auto* collectionAtPointer = getCollectionAt(e.position);
    m_hoveredCollection = (allowFadeHandles || toolMode == Tool::knife) ? collectionAtPointer : nullptr;
    m_collectionMouseDown = false;
    if (leftButton && (toolMode == Tool::pointer || toolMode == Tool::timestretch))
        if (auto* collection = collectionAtPointer)
        {
            m_collectionOriginalSelection.capture(sm);
            m_collectionSelectionCaptured = true;
            m_collectionMouseDown = true;
            m_collectionAdditive = e.mods.isCtrlDown() || e.mods.isCommandDown() || e.mods.isShiftDown();
            m_collectionToggle = (e.mods.isCtrlDown() || e.mods.isCommandDown())
                && FolderCollection::selected(*collection, sm, FolderCollection::clips(sm));
            m_songEditor.startDrag(DragType::Clip, xtoTime(e.position.x), e.getPosition());
            auto& drag = m_songEditor.getDragState();
            drag.draggedCollection = collection;
            drag.collectionGuard.add(collection);
            drag.draggedClip = collection->getClip(0);
            m_songEditor.beginClipMouseGesture(e.position.x);
            drag.refreshPreview = [safe = juce::Component::SafePointer<TrackLaneComponent>(this)]
            { if (safe) safe->refreshMouseSnapContext(); };
            return;
        }

    if (leftButton && m_gainHovered)
    {
        m_gainMouseDown = true;
        m_gainClip = dynamic_cast<te::AudioClipBase *>(m_hoveredClip.get());
        m_gainSaveLock = std::make_unique<ScopedSaveLock>(m_editViewState);
        m_gainEdit = std::make_unique<ClipGainEdit>(m_editViewState.m_edit, sm.getItemsOfType<te::Clip>());
        if (e.getNumberOfClicks() > 1)
        {
            auto gesture = std::move(m_gainEdit);
            gesture->previewAbsolute(0.0f);
            gesture->commit();
            m_gainSaveLock.reset();
        }
        else
        {
            m_gainKeyTarget = getTopLevelComponent();
            m_gainKeyTarget->addKeyListener(this);
        }
        setMouseCursor(juce::MouseCursor::UpDownResizeCursor);
        repaint();
        return;
    }

    ScopedSaveLock saveLock(m_editViewState);
    if (leftButton && toolMode == Tool::knife && collectionAtPointer != nullptr)
    {
        const auto splitTime = getKnifeSplitTime(e.position.x, e.mods);
        m_knifeSplitPosition = splitTime;
        m_hasKnifeSplitPosition = true;
        if (FolderCollection::canSplitAt(*collectionAtPointer, splitTime))
        {
            m_editViewState.m_edit.getUndoManager().beginNewTransaction("Split folder contents");
            FolderCollection::splitAt(*collectionAtPointer, splitTime);
        }
        m_hoveredCollection = nullptr;
        refreshCollections();
        return;
    }

    // 1. Clip Interaction
    if (isClipClicked && rightButton)
    {
        if (isFadeZone(m_hoveredFadeZone))
        {
            if (auto audioClip = te::AudioClipBase::Ptr(dynamic_cast<te::AudioClipBase *>(m_hoveredClip.get())))
                showFadeCurveMenu(audioClip, m_hoveredFadeZone == FadeHitZone::fadeInHandle, e.getScreenPosition());
        }
        else
        {
            showClipMenu(m_hoveredClip, e.getScreenPosition());
        }

        return;
    }

    if (isClipClicked && leftButton)
    {
        if (toolMode == Tool::pointer || toolMode == Tool::timestretch)
        {
            if (auto audioClip = te::AudioClipBase::Ptr(dynamic_cast<te::AudioClipBase *>(m_hoveredClip.get())); audioClip != nullptr && isFadeHandle(m_hoveredFadeZone))
            {
                m_songEditor.startDrag(DragType::Clip, xtoTime(e.position.x), e.getPosition(), m_hoveredClip->itemID);
                auto &dragState = m_songEditor.getDragState();
                dragState.draggedClip = m_hoveredClip;
                dragState.isFadeIn = m_hoveredFadeZone == FadeHitZone::fadeInHandle;
                dragState.isFadeOut = m_hoveredFadeZone == FadeHitZone::fadeOutHandle;
                audioClip->setAutoCrossfade(false);
                repaint();
                return;
            }

            const bool isDoubleClick = e.getNumberOfClicks() > 1;

            // Double Click -> Piano Roll
            if (EngineHelpers::shouldOpenMidiEditorForArrangementClip(m_hoveredClip->isMidi(), isDoubleClick,
                                                                      m_editViewState.getLowerRangeView() == LowerRangeView::midiEditor))
            {
                EngineHelpers::openMidiEditorForTrack(m_editViewState, m_track.get(), isDoubleClick);

                if (isDoubleClick && m_track->itemID.isValid())
                {
                    auto trackTimeLineID = "ID" + m_track->itemID.toString().removeCharacters("{}-)");
                    GUIHelpers::centerMidiEditorToClip(m_editViewState, m_hoveredClip, trackTimeLineID, getWidth());
                }
            }

            // Defer selection until mouse-up so the currently selected track keeps
            // owning the lower range while a potential clip drag is beginning.
            m_pendingClipSelection = m_hoveredClip;
            m_pendingClipSelectionIsAdditive = e.mods.isCtrlDown();
            if (m_pendingClipSelectionIsAdditive && sm.isSelected(m_hoveredClip))
                m_pendingCtrlToggleClip = m_hoveredClip;

            // Start clip drag
            m_songEditor.startDrag(DragType::Clip, xtoTime(e.position.x), e.getPosition(), m_hoveredClip->itemID);
            auto &dragState = m_songEditor.getDragState();
            dragState.draggedClip = m_hoveredClip;
            dragState.targetTrack = sm.getFirstItemOfType<te::Track>();
            dragState.isLeftEdge = m_leftBorderHovered;
            dragState.isRightEdge = m_rightBorderHovered;
            dragState.isTimeStretching = dragState.isRightEdge && !m_hoveredClip->isMidi() && (toolMode == Tool::timestretch || e.mods.isCommandDown());
            m_songEditor.beginClipMouseGesture(e.position.x);
            dragState.refreshPreview = [safe = juce::Component::SafePointer<TrackLaneComponent>(this)]
            { if (safe) safe->refreshMouseSnapContext(); };

            repaint();
            return;
        }
        else if (toolMode == Tool::knife)
        {
            const auto splitTime = getKnifeSplitTime(e.position.x, e.mods);
            m_knifeSplitPosition = splitTime;
            m_hasKnifeSplitPosition = true;
            te::splitClips({m_hoveredClip}, splitTime);
            repaint();
            return;
        }
    }

    // 2. Empty Space Interaction
    // The range tool must be able to draw a time range no matter what is under the
    // cursor, so an active range tool also enters this branch even when a clip was hit.
    if (leftButton && (!isClipClicked || toolMode == Tool::range || toolMode == Tool::lasso))
    {
        // Double Click -> Create MIDI Clip (only on actual empty space)
        if (!isClipClicked && e.getNumberOfClicks() > 1 && toolMode != Tool::range)
        {
            auto beat = e.mods.isShiftDown() ? m_editViewState.timeToBeat(xtoTime(e.x).inSeconds()) : m_songEditor.xToSnapedBeat(e.getEventRelativeTo(&m_songEditor).x, true);

            if (auto at = dynamic_cast<te::AudioTrack *>(m_track.get()))
            {
                if ((bool)m_track->state.getProperty(IDs::isMidiTrack))
                {
                    const auto clipLength = m_songEditor.getClipInsertLength();
                    auto start = m_editViewState.m_edit.tempoSequence.toTime(
                        tracktion::BeatPosition::fromBeats(beat));
                    auto end = m_editViewState.m_edit.tempoSequence.toTime(
                        tracktion::BeatPosition::fromBeats(beat + clipLength));

                    ClipEditing::Placement placement;
                    placement.mode = ClipEditing::PlacementMode::insertMidi;
                    placement.destination = at;
                    placement.finalPosition = {{start, end}, {}};
                    placement.name = at->getName();

                    ClipEditing::Options options;
                    options.undoName = "Create MIDI clip";
                    auto result = ClipEditing::applyOverwrite(m_editViewState, {std::move(placement)}, options);
                    if (!result.succeeded)
                        GUIHelpers::log("MIDI clip creation failed: " + result.error);
                }
            }
        }
        else
        {
            // Start Lasso
            auto globalEvent = e.getEventRelativeTo(&m_songEditor);
            if (toolMode == Tool::range) m_songEditor.startTimeRangeSelection(globalEvent);
            else m_songEditor.startLasso(globalEvent, false);
        }
    }
}

void TrackLaneComponent::mouseDrag(const juce::MouseEvent &e)
{
    if (!m_mouseInput.belongsToGesture(e) || m_songEditor.isCancelledClipPress(e)) return;
    updateDragPreview(m_songEditor.dragEventAfterEdgeScroll(e));
}

void TrackLaneComponent::updateDragPreview(const juce::MouseEvent &rawEvent)
{
    if (!m_mouseInput.belongsToGesture(rawEvent) || m_songEditor.isCancelledClipPress(rawEvent)) return;
    m_mouseInput.remember(rawEvent);
    const auto e = m_songEditor.constrainClipMoveEvent(rawEvent);
    if (m_gainMouseDown)
    {
        validateGainGesture();
        if (m_gainEdit)
        {
            const float delta = -float(e.getDistanceFromDragStartY() / 4) * 0.5f;
            if (!m_gainEdit->previewRelative(delta)) cancelGainGesture();
        }
        m_songEditor.repaint();
        repaint();
        return;
    }
    auto toolMode = m_songEditor.getToolMode();
    auto &dragState = m_songEditor.getDragState();

    if (m_collectionMouseDown)
    {
        auto collection = dragState.draggedCollection;
        if (!collection) return; // Escape/tool change suppresses the remaining press.
        if (!dragState.collectionGuard.matches()) { m_songEditor.cancelDrag(); return; }
        auto& sm = m_editViewState.m_selectionManager;
        if (!FolderCollection::selected(*collection, sm, FolderCollection::clips(sm)))
        {
            if (!m_collectionAdditive) sm.deselectAll();
            sm.addToSelection(collection);
        }
        for (auto* cc : sm.getItemsOfType<te::CollectionClip>()) dragState.collectionGuard.add(cc);
        m_songEditor.clearSelectedTimeRange();
        m_songEditor.updateClipMouseGesture(e.position.x, e.mods.isShiftDown());
        // Folder content stays on its original child tracks; only time changes.
        m_songEditor.updateDragGhost(dragState.draggedClip, dragState.timeDelta, 0);
        return;
    }

    if (dragState.draggedClip && (toolMode == Tool::pointer || toolMode == Tool::timestretch))
    {
        if (dragState.isFadeIn || dragState.isFadeOut)
        {
            if (auto audioClip = te::AudioClipBase::Ptr(dynamic_cast<te::AudioClipBase *>(dragState.draggedClip.get())))
            {
                const auto clipPos = audioClip->getPosition();
                const auto clipLength = clipPos.getLength();
                const auto mouseTime = xtoTime(e.position.x);

                if (dragState.isFadeIn)
                {
                    auto fadeLength = mouseTime - clipPos.getStart();
                    fadeLength = juce::jlimit(tracktion::TimeDuration(), clipLength, fadeLength);
                    audioClip->setFadeIn(fadeLength);
                }
                else if (dragState.isFadeOut)
                {
                    auto fadeLength = clipPos.getEnd() - mouseTime;
                    fadeLength = juce::jlimit(tracktion::TimeDuration(), clipLength, fadeLength);
                    audioClip->setFadeOut(fadeLength);
                }

                repaint();
                m_songEditor.repaint();
            }

            return;
        }

        if (!dragState.draggedClip->state.isAChildOf(m_editViewState.m_edit.state))
        {
            clearPendingClipSelection();
            m_songEditor.endDrag();
            m_songEditor.updateDragGhost(nullptr, {}, 0);
            return;
        }

        prepareClipSelectionForDrag(dragState.draggedClip);

        if (!dragState.isLeftEdge && !dragState.isRightEdge)
            if (auto waveClip = te::WaveAudioClip::Ptr(dynamic_cast<te::WaveAudioClip *>(dragState.draggedClip.get()));
                waveClip != nullptr && !m_isWaveClipDragActive)
                startWaveClipDrag(waveClip, e);

        if (m_isWaveClipDragActive)
            updateWaveClipDragImage(rawEvent.getScreenPosition());

        m_songEditor.updateClipMouseGesture(e.position.x, e.mods.isShiftDown());

        auto globalEvent = e.getEventRelativeTo(&m_songEditor);
        int verticalOffset = m_songEditor.getVerticalOffset(m_track, globalEvent.position.toInt());

        m_songEditor.updateDragGhost(dragState.draggedClip, dragState.timeDelta, verticalOffset);
    }
    else
    {
        // Lasso Drag
        auto globalEvent = e.getEventRelativeTo(&m_songEditor);
        if (m_songEditor.isSelectingTimeRange()) m_songEditor.updateTimeRangeSelection(globalEvent);
        else m_songEditor.updateLasso(globalEvent);
    }

    repaint();
}

void TrackLaneComponent::mouseUp(const juce::MouseEvent &e)
{
    if (m_songEditor.releaseCancelledClipPress(e))
    {
        clearPendingClipSelection();
        m_collectionMouseDown = false;
        m_isWaveClipDragActive = false;
        m_waveClipDragImageVisible = false;
        m_waveClipDragImage = {};
        m_draggedWaveClip = nullptr;
        m_mouseInput.reset();
        refreshCursor(e.mods);
        return;
    }
    if (!m_mouseInput.belongsToGesture(e)) return;
    if (m_gainMouseDown)
    {
        updateDragPreview(e);
        releaseGainKeyCapture();
        auto gesture = std::move(m_gainEdit);
        if (gesture) gesture->commit();
        m_gainSaveLock.reset();
        m_gainMouseDown = false;
        m_gainClip = nullptr;
        m_mouseInput.reset();
        refreshCursor(e.mods);
        m_songEditor.repaint();
        repaint();
        return;
    }
    if (m_collectionMouseDown)
    {
        if (e.mouseWasDraggedSinceMouseDown()) updateDragPreview(e);
        auto& drag = m_songEditor.getDragState();
        if (auto collection = drag.draggedCollection; collection && drag.collectionGuard.matches())
        {
            auto& sm = m_editViewState.m_selectionManager;
            if (e.mouseWasDraggedSinceMouseDown())
            {
                if (std::abs(drag.timeDelta.inSeconds()) > 1.0e-9)
                    EngineHelpers::moveSelectedClips(e.mods.isCtrlDown() || e.mods.isCommandDown(), drag.timeDelta.inSeconds(), 0, m_editViewState);
            }
            else
            {
                m_songEditor.clearSelectedTimeRange();
                if (m_collectionToggle) FolderCollection::deselectContents(*collection, sm);
                else if (m_collectionAdditive) sm.addToSelection(collection);
                else sm.selectOnly(collection);
            }
        }
        m_collectionMouseDown = false;
        m_collectionOriginalSelection.clear();
        m_collectionSelectionCaptured = false;
        m_mouseInput.reset();
        m_songEditor.endDrag();
        refreshCursor(e.mods);
        return;
    }
    if (m_songEditor.takeCancelledSelection(e))
    {
        clearPendingClipSelection();
        m_isWaveClipDragActive = false;
        m_waveClipDragImage = {};
        m_waveClipDragImageVisible = false;
        m_mouseInput.reset();
        return;
    }
    if (e.mouseWasDraggedSinceMouseDown())
        updateDragPreview(e);
    auto &dragState = m_songEditor.getDragState();

    auto *dragContainer = juce::DragAndDropContainer::findParentDragContainerFor(this);
    const bool waveDragStillActive = dragContainer != nullptr
                                  && dragContainer->isDragAndDropActive()
                                  && dragContainer->getCurrentDragDescription() == "WaveClip";
    const bool droppedOnTrackTarget = m_isWaveClipDragActive && waveDragStillActive
                                   && dragState.dropTargetAcceptsDrop;
    auto dropTargetTrack = dragState.targetTrack;
    m_isWaveClipDragActive = false;
    m_waveClipDragImageVisible = false;

    if (droppedOnTrackTarget)
    {
        clearPendingClipSelection();
        m_mouseInput.reset();
        m_songEditor.endDrag();
        m_songEditor.updateDragGhost(nullptr, {}, 0);

        // Track selection is committed by the drag host, not by the plugin.
        if (dropTargetTrack != nullptr)
            m_editViewState.m_selectionManager.selectOnly(dropTargetTrack);

        m_songEditor.repaint();
        repaint();
        return;
    }

    if (dragState.isClipDrag() && dragState.draggedClip)
    {
        if (dragState.isFadeIn || dragState.isFadeOut)
        {
            m_pendingCtrlToggleClip = nullptr;
            m_mouseInput.reset();
            m_songEditor.endDrag();
            m_songEditor.updateDragGhost(nullptr, {}, 0);
            m_songEditor.repaint();
            repaint();
            return;
        }

        // Finalize the same in-bounds move destination as the preview, even
        // when release occurs outside the visible arrangement.
        auto globalEvent = m_songEditor.constrainClipMoveEvent(e).getEventRelativeTo(&m_songEditor);
        int verticalOffset = m_songEditor.getVerticalOffset(m_track, globalEvent.position.toInt());

        m_songEditor.updateDragGhost(dragState.draggedClip, dragState.timeDelta, verticalOffset);

        // Only apply changes if the mouse was actually dragged and there is real movement
        // to avoid unnecessary processing and audio graph rebuilds on simple clicks.
        if (e.mouseWasDraggedSinceMouseDown())
        {
            if (dragState.isLeftEdge || dragState.isRightEdge)
            {
                if (std::abs(dragState.timeDelta.inSeconds()) > 1.0e-9)
                {
                    if (dragState.isTimeStretching)
                        EngineHelpers::timeStretchSelectedClips(dragState.timeDelta.inSeconds(), m_editViewState);
                    else
                        EngineHelpers::resizeSelectedClips(dragState.isLeftEdge, dragState.timeDelta.inSeconds(), m_editViewState);
                }
            }
            else
            {
                if (std::abs(dragState.timeDelta.inSeconds()) > 1.0e-9 || verticalOffset != 0)
                {
                    EngineHelpers::moveSelectedClips(e.mods.isCtrlDown(), dragState.timeDelta.inSeconds(), verticalOffset, m_editViewState);
                }
            }
        }
        else
        {
            applyPendingClipClickSelection();
        }

        clearPendingClipSelection();
    }
    else
    {
        clearPendingClipSelection();

        // Finish Lasso
        if (m_songEditor.isSelectingTimeRange()) m_songEditor.stopTimeRangeSelection();
        else m_songEditor.stopLasso();

        auto &sm = m_editViewState.m_selectionManager;
        auto toolMode = m_songEditor.getToolMode();

        if (!dragState.draggedClip && e.mods.isLeftButtonDown() && !e.mouseWasDraggedSinceMouseDown() && !e.mods.isShiftDown() && !e.mods.isCommandDown() && e.getNumberOfClicks() == 1 && toolMode != Tool::knife)
        {
            sm.deselectAll();
            m_songEditor.clearSelectedTimeRange();
        }
    }

    m_mouseInput.reset();
    m_songEditor.endDrag();
    m_songEditor.updateDragGhost(nullptr, {}, 0);
    m_songEditor.repaint();
    repaint();
}

bool TrackLaneComponent::keyPressed(const juce::KeyPress &key, juce::Component *)
{
    if (m_gainEdit && key.getKeyCode() == juce::KeyPress::escapeKey)
    {
        cancelGainGesture();
        return true;
    }
    return false;
}

void TrackLaneComponent::releaseGainKeyCapture()
{
    if (m_gainKeyTarget) m_gainKeyTarget->removeKeyListener(this);
    m_gainKeyTarget = nullptr;
}

void TrackLaneComponent::cancelGainGesture()
{
    releaseGainKeyCapture();
    auto gesture = std::move(m_gainEdit);
    if (gesture) gesture->cancel();
    m_gainSaveLock.reset();
    m_gainClip = nullptr;
    if (gesture) repaint();
}

void TrackLaneComponent::validateGainGesture()
{
    if (m_gainEdit && !m_gainEdit->matches(m_editViewState.m_selectionManager.getItemsOfType<te::Clip>()))
        cancelGainGesture();
}

void TrackLaneComponent::refreshMouseSnapContext()
{
    if (auto event = m_mouseInput.forContext(*this, juce::ModifierKeys::getCurrentModifiers()))
    {
        m_mouseInput.remember(*event);
        modifierKeysChanged(event->mods);
    }
}

void TrackLaneComponent::modifierKeysChanged(const juce::ModifierKeys &mods)
{
    m_songEditor.modifierKeysChanged(mods);
    if (m_songEditor.getDragState().isClipDrag())
        if (auto event = m_mouseInput.withModifiers(mods); event && event->mouseWasDraggedSinceMouseDown())
            updateDragPreview(*event);
    if (m_songEditor.getToolMode() == Tool::knife && (m_hoveredClip != nullptr || m_hoveredCollection != nullptr))
    {
        const auto event = m_mouseInput.withModifiers(mods);
        updateKnifeSplitPosition(event ? event->position.x : static_cast<float>(getMouseXYRelative().x), mods);
        repaint();
    }

    updateCursor(mods);
}

//==============================================================================
// Helpers
//==============================================================================

float TrackLaneComponent::timeToX(tracktion::TimePosition time) { return TimeUtils::timeToX(time, m_editViewState, m_timeLineID, getWidth()); }

tracktion::TimePosition TrackLaneComponent::xtoTime(float x) { return TimeUtils::xToTime(x, m_editViewState, m_timeLineID, getWidth()); }

tracktion::TimePosition TrackLaneComponent::getSnappedTime(tracktion::TimePosition time, bool downwards)
{
    juce::ignoreUnused(downwards);
    return m_songEditor.snapTimeForMouse(time);
}

tracktion::TimePosition TrackLaneComponent::getKnifeSplitTime(float x, juce::ModifierKeys mods)
{
    const auto time = xtoTime(x);
    return mods.isShiftDown() ? time : getSnappedTime(time);
}

void TrackLaneComponent::updateKnifeSplitPosition(float x, juce::ModifierKeys mods)
{
    m_knifeSplitPosition = getKnifeSplitTime(x, mods);
    m_hasKnifeSplitPosition = true;
    const auto resolver = m_songEditor.getMouseSnapResolver();
    const auto raw = resolver.timeToBeat(xtoTime(x).inSeconds());
    const bool valid = m_hoveredClip
        ? m_knifeSplitPosition > m_hoveredClip->getPosition().getStart()
            && m_knifeSplitPosition < m_hoveredClip->getPosition().getEnd()
        : m_hoveredCollection && FolderCollection::canSplitAt(*m_hoveredCollection, m_knifeSplitPosition);
    const float y = float(m_songEditor.getYForTrack(m_track));
    const float h = float(m_editViewState.m_trackHeightManager->getTrackHeight(m_track, false));
    m_songEditor.setMouseFeedback(resolver.resolveForMouse(raw, mods.isShiftDown())
        .withEffectiveBeat(resolver.timeToBeat(m_knifeSplitPosition.inSeconds()), valid), {y, y + h}, y + h * 0.5f,
        [safe = juce::Component::SafePointer<TrackLaneComponent>(this)]
        { if (safe) safe->refreshMouseSnapContext(); });
}

TrackLaneComponent::ClipHoverState TrackLaneComponent::getClipHoverState(juce::Point<float> point, bool allowFadeHandles)
{
    ClipHoverState result;
    const auto mousePosTime = xtoTime(point.x);

    if (auto at = dynamic_cast<te::AudioTrack *>(m_track.get()))
    {
        for (auto clip : at->getClips())
        {
            if (!clip->getEditTimeRange().contains(mousePosTime))
                continue;

            result.clip = clip;
            if (allowFadeHandles)
                result.fadeZone = getFadeHitZone(clip, point);

            if (!isFadeZone(result.fadeZone))
            {
                auto clipRect = getClipRect(clip);
                auto borderWidth = clipRect.getWidth() > 30.0f ? 10.0f : clipRect.getWidth() / 3.0f;

                if (point.x < clipRect.getX() + borderWidth)
                    result.leftBorder = true;
                else if (point.x > clipRect.getRight() - borderWidth)
                    result.rightBorder = true;
            }

            if (allowFadeHandles && !isFadeZone(result.fadeZone) && !result.leftBorder && !result.rightBorder
                && m_editViewState.m_selectionManager.isSelected(clip))
                if (auto *audio = dynamic_cast<te::AudioClipBase *>(clip))
                    if (auto handle = ClipGainHandle::geometry(getClipRect(clip), float(m_editViewState.m_clipHeaderHeight), audio->getGainDB()))
                        result.gainHandle = handle->hit(point);
            break;
        }
    }

    return result;
}

TrackLaneComponent::FadeHitZone TrackLaneComponent::getFadeHitZone(te::Clip::Ptr clip, juce::Point<float> point)
{
    auto audioClip = te::AudioClipBase::Ptr(dynamic_cast<te::AudioClipBase *>(clip.get()));
    if (audioClip == nullptr)
        return FadeHitZone::none;

    const auto clipRect = getClipRect(clip);
    if (!canUseFadeHandles(clipRect) || !clipRect.contains(point))
        return FadeHitZone::none;

    auto fadeArea = clipRect.withTrimmedTop(static_cast<float>(m_editViewState.m_clipHeaderHeight)).reduced(2.0f, 3.0f);

    if (fadeArea.isEmpty())
        return FadeHitZone::none;

    const auto clipPos = audioClip->getPosition();
    const auto fadeInEndX = timeToX(clipPos.getStart() + audioClip->getFadeIn());
    const auto fadeOutStartX = timeToX(clipPos.getEnd() - audioClip->getFadeOut());
    const auto handleSize = juce::jlimit(6.0f, 12.0f, clipRect.getWidth() * 0.18f);
    const auto handleY = fadeArea.getY() + juce::jmin(5.0f, fadeArea.getHeight() * 0.25f);

    auto fadeInHandle = juce::Rectangle<float>(fadeInEndX, handleY - handleSize, handleSize, handleSize).expanded(2.0f);
    auto fadeOutHandle = juce::Rectangle<float>(fadeOutStartX - handleSize, handleY - handleSize, handleSize, handleSize).expanded(2.0f);

    if (fadeInHandle.contains(point))
        return FadeHitZone::fadeInHandle;

    if (fadeOutHandle.contains(point))
        return FadeHitZone::fadeOutHandle;

    return FadeHitZone::none;
}

bool TrackLaneComponent::canUseFadeHandles(const juce::Rectangle<float> &clipRect) const
{
    const auto minimizedHeight = static_cast<float>(m_editViewState.m_trackHeightManager->getTrackMinimizedHeight());
    return getHeight() > minimizedHeight && clipRect.getHeight() > minimizedHeight;
}

bool TrackLaneComponent::isFadeHandle(FadeHitZone zone) const
{
    return zone == FadeHitZone::fadeInHandle || zone == FadeHitZone::fadeOutHandle;
}

bool TrackLaneComponent::isFadeZone(FadeHitZone zone) const
{
    return zone != FadeHitZone::none;
}

void TrackLaneComponent::showClipMenu(te::Clip::Ptr clip, juce::Point<int> screenPosition)
{
    if (clip == nullptr)
        return;

    constexpr int saveAs = 1;
    constexpr int rename = 2;
    constexpr int deleteClip = 3;
    constexpr int renderToNewTrack = 4;

    auto waveClip = te::WaveAudioClip::Ptr(dynamic_cast<te::WaveAudioClip *>(clip.get()));
    juce::PopupMenu menu;
    if (waveClip != nullptr)
        menu.addItem(saveAs, "Save As...");
    else if (clip->isMidi())
        menu.addItem(saveAs, "Save MIDI Clip As...");
    menu.addItem(renderToNewTrack, "Render to New Track");
    menu.addSeparator();
    menu.addItem(rename, "Rename Clip...");
    menu.addItem(deleteClip, "Delete Clip");

    const auto targetArea = juce::Rectangle<int>(screenPosition.x, screenPosition.y, 1, 1);
    juce::Component::SafePointer<TrackLaneComponent> safeThis(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea(targetArea), [safeThis, clip, waveClip](int result)
    {
        if (safeThis == nullptr || clip == nullptr)
            return;

        if (result == renderToNewTrack)
        {
            if (!EngineHelpers::renderCliptoNewTrack(safeThis->m_editViewState, clip))
                juce::AlertWindow::showMessageBoxAsync(juce::AlertWindow::WarningIcon,
                                                       "Render Clip",
                                                       "The clip could not be rendered to a new track.");
            return;
        }

        if (result == rename)
        {
            auto *dialog = new juce::AlertWindow("Rename Clip", "Enter a new clip name:", juce::AlertWindow::NoIcon);
            dialog->addTextEditor("name", clip->getName());
            dialog->addButton("Rename", 1, juce::KeyPress(juce::KeyPress::returnKey));
            dialog->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));

            juce::Component::SafePointer<juce::AlertWindow> safeDialog(dialog);
            dialog->enterModalState(false,
                                    juce::ModalCallbackFunction::create([safeThis, safeDialog, clip](int dialogResult)
            {
                if (dialogResult != 1 || safeThis == nullptr || safeDialog == nullptr || clip->getTrack() == nullptr)
                    return;

                (void) ClipContextActions::renameClip(safeThis->m_editViewState.m_edit, clip,
                                                      safeDialog->getTextEditorContents("name"));
            }),
                                    true);
            dialog->toFront(true);

            if (auto *editor = dialog->getTextEditor("name"))
            {
                editor->setWantsKeyboardFocus(true);
                editor->grabKeyboardFocus();
                editor->selectAll();

                juce::Component::SafePointer<juce::TextEditor> safeEditor(editor);
                const auto focusEditor = [safeEditor]
                {
                    if (safeEditor != nullptr && !safeEditor->hasKeyboardFocus(false))
                    {
                        safeEditor->grabKeyboardFocus();
                        safeEditor->selectAll();
                    }
                };
                juce::Timer::callAfterDelay(50, focusEditor);
                juce::Timer::callAfterDelay(200, focusEditor);
            }
            return;
        }

        if (result == deleteClip)
        {
            (void) ClipContextActions::deleteClip(safeThis->m_editViewState.m_edit, clip);
            return;
        }

        if (result == saveAs && clip->isMidi())
        {
            if (auto *midi = dynamic_cast<te::MidiClip *>(clip.get()))
                MidiFiles::chooseExport(*safeThis, safeThis->m_editViewState, nullptr, midi);
            return;
        }

        if (result != saveAs || waveClip == nullptr)
            return;

        auto name = juce::File::createLegalFileName(waveClip->getName().trim());
        if (name.isEmpty())
            name = "Wave Clip";

        const auto initialFile = safeThis->m_editViewState.m_applicationState.getWaveClipSaveDirectory()
                                     .getChildFile(name + ".wav");
        auto chooser = std::make_shared<juce::FileChooser>("Save Wave Clip As", initialFile, "*.wav");

        chooser->launchAsync(juce::FileBrowserComponent::saveMode
                                 | juce::FileBrowserComponent::canSelectFiles
                                 | juce::FileBrowserComponent::warnAboutOverwriting,
                             [safeThis, waveClip, chooser](const juce::FileChooser &fileChooser)
        {
            if (safeThis == nullptr || fileChooser.getResults().isEmpty())
                return;

            auto outputFile = fileChooser.getResult();
            if (!outputFile.hasFileExtension(".wav"))
                outputFile = outputFile.withFileExtension(".wav");

            safeThis->m_editViewState.m_applicationState.setWaveClipSaveDirectory(outputFile.getParentDirectory());

            if (!EngineHelpers::renderWaveClipToFile(safeThis->m_editViewState.m_edit, waveClip, outputFile))
                juce::AlertWindow::showMessageBoxAsync(juce::AlertWindow::WarningIcon,
                                                       "Save Wave Clip",
                                                       "The wave clip could not be saved.");
        });
    });
}

void TrackLaneComponent::prepareClipSelectionForDrag(te::Clip::Ptr clip)
{
    if (m_clipSelectionPreparedForDrag || clip == nullptr)
        return;

    auto &selectionManager = m_editViewState.m_selectionManager;
    if (!selectionManager.isSelected(clip))
    {
        if (!m_pendingClipSelectionIsAdditive)
        {
            const auto previousSelection = selectionManager.getSelectedObjects();
            for (auto *selected : previousSelection)
                if (dynamic_cast<te::Track *>(selected) == nullptr)
                    selectionManager.deselect(selected);
        }

        selectionManager.addToSelection(clip);
    }

    // Ctrl toggles only apply to clicks. A Ctrl-drag keeps the clip selected
    // because Ctrl is used by the arrangement as the copy modifier.
    m_pendingCtrlToggleClip = nullptr;
    m_clipSelectionPreparedForDrag = true;
}

void TrackLaneComponent::applyPendingClipClickSelection()
{
    if (m_pendingClipSelection == nullptr)
        return;

    auto &selectionManager = m_editViewState.m_selectionManager;
    if (m_pendingClipSelectionIsAdditive)
    {
        if (m_pendingCtrlToggleClip == m_pendingClipSelection)
            selectionManager.deselect(m_pendingClipSelection);
        else
            selectionManager.addToSelection(m_pendingClipSelection);
    }
    else
    {
        selectionManager.selectOnly(m_pendingClipSelection);
    }
}

void TrackLaneComponent::clearPendingClipSelection()
{
    m_pendingClipSelection = nullptr;
    m_pendingCtrlToggleClip = nullptr;
    m_clipSelectionPreparedForDrag = false;
    m_pendingClipSelectionIsAdditive = false;
}

void TrackLaneComponent::setDropTargetTrack(te::Track::Ptr track, bool acceptsDrop)
{
    if (m_songEditor.getDragState().isClipDrag())
    {
        m_songEditor.getDragState().targetTrack = track;
        m_songEditor.getDragState().dropTargetAcceptsDrop = acceptsDrop;
    }
}

void TrackLaneComponent::setDropTargetAcceptsDrop(bool acceptsDrop)
{
    if (m_songEditor.getDragState().isClipDrag())
        m_songEditor.getDragState().dropTargetAcceptsDrop = acceptsDrop;
}

void TrackLaneComponent::discardClipPress()
{
    if (m_isWaveClipDragActive && m_waveClipDragImageVisible)
        if (auto* host = juce::DragAndDropContainer::findParentDragContainerFor(this))
            host->setCurrentDragImage(juce::ScaledImage(juce::Image(juce::Image::ARGB, 1, 1, true)));
    m_isWaveClipDragActive = false;
    m_waveClipDragImage = {};
    m_waveClipDragImageVisible = false;
    m_draggedWaveClip = nullptr; // A late native drop must not expose the cancelled payload.
    m_collectionMouseDown = false;
    clearPendingClipSelection();
    m_mouseInput.reset();
    repaint();
}

void TrackLaneComponent::waveClipDragOperationEnded()
{
    // Normal mouse-up finalises the arrangement gesture before JUCE tears down
    // its drag image. If the image ends first, Escape or an external cancellation
    // owns the result and the later mouse-up must not commit a clip move.
    if (!m_isWaveClipDragActive)
        return;

    m_isWaveClipDragActive = false;
    m_waveClipDragImage = {};
    m_waveClipDragImageVisible = false;
    clearPendingClipSelection();
    m_mouseInput.reset();
    m_draggedWaveClip = nullptr;
    m_songEditor.cancelHeldClipDrag();
    repaint();
}

bool TrackLaneComponent::isOverTrackLane(juce::Point<int> screenPosition) const
{
    const auto localPosition = m_songEditor.getLocalPoint(nullptr, screenPosition);
    if (!m_songEditor.getLocalBounds().contains(localPosition))
        return false;

    for (int i = 0; i < m_songEditor.getNumChildComponents(); ++i)
        if (auto *lane = dynamic_cast<TrackLaneComponent *>(m_songEditor.getChildComponent(i)))
            if (lane->getBounds().contains(localPosition))
                return true;

    return false;
}

void TrackLaneComponent::startWaveClipDrag(te::WaveAudioClip::Ptr clip, const juce::MouseEvent &event)
{
    auto *dragContainer = juce::DragAndDropContainer::findParentDragContainerFor(this);
    if (clip == nullptr || dragContainer == nullptr || dragContainer->isDragAndDropActive())
        return;

    m_draggedWaveClip = clip;
    m_isWaveClipDragActive = true;

    auto snapshotBounds = getClipRect(clip).getIntersection(getLocalBounds().toFloat()).toNearestInt();
    auto dragImage = snapshotBounds.isEmpty() ? juce::Image{} : createComponentSnapshot(snapshotBounds);
    m_waveClipDragImage = juce::ScaledImage(dragImage);
    m_waveClipDragImageVisible = true;
    // WaveClip's drop targets (track headers and Drum Sampler pads) are in the
    // main drag container. Keep its image there too: a separate desktop peer
    // can retain keyboard focus when the source window loses mouse capture.
    dragContainer->startDragging("WaveClip", this, m_waveClipDragImage, false, nullptr, &event.source);
}

void TrackLaneComponent::updateWaveClipDragImage(juce::Point<int> screenPosition)
{
    auto *dragContainer = juce::DragAndDropContainer::findParentDragContainerFor(this);
    if (dragContainer == nullptr || !dragContainer->isDragAndDropActive())
        return;

    const bool shouldBeVisible = !isOverTrackLane(screenPosition);
    if (m_waveClipDragImageVisible == shouldBeVisible)
        return;

    m_waveClipDragImageVisible = shouldBeVisible;
    if (shouldBeVisible)
        dragContainer->setCurrentDragImage(m_waveClipDragImage);
    else
        dragContainer->setCurrentDragImage(juce::ScaledImage(juce::Image(juce::Image::ARGB, 1, 1, true)));
}

void TrackLaneComponent::showFadeCurveMenu(te::AudioClipBase::Ptr clip, bool isFadeIn, juce::Point<int> screenPosition)
{
    if (clip == nullptr)
        return;

    const auto currentType = isFadeIn ? clip->getFadeInType() : clip->getFadeOutType();

    juce::PopupMenu menu;
    menu.addItem(1, "Linear", true, currentType == te::AudioFadeCurve::linear);
    menu.addItem(2, "Convex", true, currentType == te::AudioFadeCurve::convex);
    menu.addItem(3, "Concave", true, currentType == te::AudioFadeCurve::concave);
    menu.addItem(4, "S-Curve", true, currentType == te::AudioFadeCurve::sCurve);

    juce::Component::SafePointer<TrackLaneComponent> safeThis(this);
    const auto targetArea = juce::Rectangle<int>(screenPosition.x, screenPosition.y, 1, 1);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea(targetArea), [safeThis, clip, isFadeIn](int result)
    {
        if (safeThis == nullptr || result == 0 || clip == nullptr)
            return;

        auto type = te::AudioFadeCurve::linear;
        if (result == 2)
            type = te::AudioFadeCurve::convex;
        else if (result == 3)
            type = te::AudioFadeCurve::concave;
        else if (result == 4)
            type = te::AudioFadeCurve::sCurve;

        ScopedSaveLock saveLock(safeThis->m_editViewState);

        if (isFadeIn)
            clip->setFadeInType(type);
        else
            clip->setFadeOutType(type);

        safeThis->repaint();
    });
}

juce::Rectangle<float> TrackLaneComponent::getClipRect(te::Clip::Ptr clip)
{
    float x = timeToX(clip->getPosition().getStart());
    float y = 0.0f; // Relative to TrackLaneComponent top
    float w = timeToX(clip->getPosition().getEnd()) - x;
    float h = static_cast<float>(m_editViewState.m_trackHeightManager->getTrackHeight(clip->getClipTrack(), false));

    juce::Rectangle<float> clipRect = {x, y, w, h};
    return clipRect;
}

void TrackLaneComponent::refreshCursor(juce::ModifierKeys mods)
{
    if (m_songEditor.getDragState().isClipDrag() || m_gainMouseDown)
        return;

    const auto point = getLocalPoint(nullptr, juce::Desktop::getInstance().getMainMouseSource().getScreenPosition());
    const auto tool = m_songEditor.getToolMode();
    const bool underMouse = getLocalBounds().toFloat().contains(point) && getComponentAt(point.toInt()) == this;
    const auto hover = underMouse
        ? getClipHoverState(point, tool == Tool::pointer || tool == Tool::timestretch) : ClipHoverState{};
    m_hoveredCollection = underMouse && (tool == Tool::pointer || tool == Tool::timestretch || tool == Tool::knife)
        ? getCollectionAt(point) : nullptr;
    m_hoveredClip = hover.clip;
    m_leftBorderHovered = hover.leftBorder;
    m_rightBorderHovered = hover.rightBorder;
    m_hoveredFadeZone = hover.fadeZone;
    m_gainHovered = hover.gainHandle;
    updateCursor(mods);
    repaint();
}

void TrackLaneComponent::updateCursor(juce::ModifierKeys modifierKeys)
{
    auto toolMode = m_songEditor.getToolMode();

    auto timeRightcursor = GUIHelpers::createCustomMouseCursor(GUIHelpers::CustomMouseCursor::TimeShiftRight, m_editViewState.m_applicationState.m_mouseCursorScale);
    auto shiftRightcursor = GUIHelpers::createCustomMouseCursor(GUIHelpers::CustomMouseCursor::ShiftRight, m_editViewState.m_applicationState.m_mouseCursorScale);
    auto shiftLeftcursor = GUIHelpers::createCustomMouseCursor(GUIHelpers::CustomMouseCursor::ShiftLeft, m_editViewState.m_applicationState.m_mouseCursorScale);
    auto shiftHandCursor = GUIHelpers::createCustomMouseCursor(GUIHelpers::CustomMouseCursor::ShiftHand, m_editViewState.m_applicationState.m_mouseCursorScale);
    auto curveCursor = GUIHelpers::createCustomMouseCursor(GUIHelpers::CustomMouseCursor::CurveSteepnes, m_editViewState.m_applicationState.m_mouseCursorScale);

    if ((toolMode == Tool::pointer || toolMode == Tool::timestretch)
        && (m_songEditor.getDragState().draggedCollection || getCollectionAt(getMouseXYRelative().toFloat())))
    {
        setMouseCursor(shiftHandCursor);
        return;
    }

    // Clip cursor handling
    if (m_hoveredClip != nullptr && (toolMode == Tool::pointer || toolMode == Tool::timestretch))
    {
        if (m_gainHovered || m_gainEdit)
        {
            setMouseCursor(juce::MouseCursor::UpDownResizeCursor);
        }
        else if (isFadeZone(m_hoveredFadeZone))
        {
            setMouseCursor(curveCursor);
        }
        else if (m_leftBorderHovered)
        {
            setMouseCursor(shiftLeftcursor);
        }
        else if (m_rightBorderHovered)
        {
            if ((modifierKeys.isCommandDown() || toolMode == Tool::timestretch) && !m_hoveredClip->isMidi())
            {
                setMouseCursor(timeRightcursor);
            }
            else
            {
                setMouseCursor(shiftRightcursor);
            }
        }
        else
        {
            setMouseCursor(shiftHandCursor);
        }
    }
    else if (toolMode == Tool::knife && (dynamic_cast<te::ClipTrack*>(m_track.get()) != nullptr
             || dynamic_cast<te::FolderTrack*>(m_track.get()) != nullptr))
    {
        setMouseCursor(GUIHelpers::createCustomMouseCursor(GUIHelpers::CustomMouseCursor::Split, m_editViewState.m_applicationState.m_mouseCursorScale));
    }
    else if (toolMode == Tool::lasso || toolMode == Tool::range)
    {
        setMouseCursor(toolMode == Tool::lasso ? juce::MouseCursor::CrosshairCursor : juce::MouseCursor::IBeamCursor);
    }
    else
    {
        setMouseCursor(juce::MouseCursor::NormalCursor);
    }
}
