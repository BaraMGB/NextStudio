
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

#pragma once

#include "../JuceLibraryCode/JuceHeader.h"
#include "AutomationLaneComponent.h"
#include "MouseEventThrottler.h"
#include "MouseGestureInput.h"
#include "EditViewState.h"
#include "Utilities.h"
#include "ClipGainEdit.h"
#include "ClipGainHandle.h"
#include "ScopedSaveLock.h"
#include "SharedSelectionSnapshot.h"

namespace te = tracktion_engine;

class SongEditorView;

class TrackLaneComponent : public juce::Component, private juce::KeyListener,
                           private juce::ValueTree::Listener, private juce::AsyncUpdater
{
public:
    TrackLaneComponent(EditViewState &evs, te::Track::Ptr track, juce::String timelineID, SongEditorView &owner);

    ~TrackLaneComponent() override;

    void paint(juce::Graphics &g) override;
    void resized() override;

    void mouseEnter(const juce::MouseEvent &) override;
    void mouseMove(const juce::MouseEvent &) override;
    void mouseDown(const juce::MouseEvent &) override;
    void mouseDrag(const juce::MouseEvent &) override;
    void mouseUp(const juce::MouseEvent &) override;
    void mouseExit(const juce::MouseEvent &) override;
    void modifierKeysChanged(const juce::ModifierKeys &) override;

    te::Track::Ptr getTrack() const { return m_track; }
    te::WaveAudioClip::Ptr getDraggedWaveClip() const { return m_draggedWaveClip; }
    void setDropTargetTrack(te::Track::Ptr track, bool acceptsDrop = false);
    void setDropTargetAcceptsDrop(bool acceptsDrop);
    void waveClipDragOperationEnded();
    void discardClipPress();
    bool isClipAt(juce::Point<float> point) { return getCollectionAt(point) != nullptr || getClipHoverState(point, false).clip != nullptr; }
    void refreshCollections();
    void cancelCollectionSelection(bool restore);

    bool hasGainGesture() const { return m_gainEdit != nullptr; }
    void cancelGainGesture();
    void validateGainGesture();
    void refreshCursor(juce::ModifierKeys mods);
    void buildAutomationLanes();
    AutomationLaneComponent *getAutomationLane(tracktion::AutomatableParameter::Ptr ap);

private:
    enum class FadeHitZone
    {
        none,
        fadeInHandle,
        fadeOutHandle
    };

    struct ClipHoverState
    {
        te::Clip::Ptr clip{nullptr};
        FadeHitZone fadeZone{FadeHitZone::none};
        bool leftBorder{false};
        bool rightBorder{false};
        bool gainHandle{false};
    };

    bool keyPressed(const juce::KeyPress &, juce::Component *) override;
    void releaseGainKeyCapture();

    void handleAsyncUpdate() override;
    void valueTreePropertyChanged(juce::ValueTree&, const juce::Identifier&) override;
    void valueTreeChildAdded(juce::ValueTree&, juce::ValueTree&) override;
    void valueTreeChildRemoved(juce::ValueTree&, juce::ValueTree&, int) override;
    void valueTreeChildOrderChanged(juce::ValueTree&, int, int) override;
    te::CollectionClip* getCollectionAt(juce::Point<float>);
    void paintCollections(juce::Graphics&, juce::Rectangle<float>);
    te::CollectionClip::Ptr m_hoveredCollection;
    bool m_collectionMouseDown = false;
    bool m_collectionAdditive = false;
    bool m_collectionToggle = false;
    SharedSelectionSnapshot m_collectionOriginalSelection;
    bool m_collectionSelectionCaptured = false;

    // Helpers
    float timeToX(tracktion::TimePosition time);
    tracktion::TimePosition xtoTime(float x);
    tracktion::TimePosition getSnappedTime(tracktion::TimePosition time, bool downwards = false);
    tracktion::TimePosition getKnifeSplitTime(float x, juce::ModifierKeys mods);
    void refreshMouseSnapContext();
    void updateDragPreview(const juce::MouseEvent&);
    void updateKnifeSplitPosition(float x, juce::ModifierKeys mods);
    juce::Rectangle<float> getClipRect(te::Clip::Ptr clip);
    ClipHoverState getClipHoverState(juce::Point<float> point, bool allowFadeHandles);
    FadeHitZone getFadeHitZone(te::Clip::Ptr clip, juce::Point<float> point);
    bool canUseFadeHandles(const juce::Rectangle<float> &clipRect) const;
    bool isFadeHandle(FadeHitZone zone) const;
    bool isFadeZone(FadeHitZone zone) const;
    void showFadeCurveMenu(te::AudioClipBase::Ptr clip, bool isFadeIn, juce::Point<int> screenPosition);
    void showClipMenu(te::Clip::Ptr clip, juce::Point<int> screenPosition);
    bool isOverTrackLane(juce::Point<int> screenPosition) const;
    void startWaveClipDrag(te::WaveAudioClip::Ptr clip, const juce::MouseEvent &event);
    void updateWaveClipDragImage(juce::Point<int> screenPosition);
    void prepareClipSelectionForDrag(te::Clip::Ptr clip);
    void applyPendingClipClickSelection();
    void clearPendingClipSelection();
    void updateCursor(juce::ModifierKeys mods);

    EditViewState &m_editViewState;
    juce::String m_timeLineID;
    te::Track::Ptr m_track;
    SongEditorView &m_songEditor;
    juce::OwnedArray<AutomationLaneComponent> m_automationLanes;

    // State
    te::Clip::Ptr m_hoveredClip{nullptr};
    bool m_leftBorderHovered{false};
    bool m_rightBorderHovered{false};
    bool m_gainHovered{false};
    bool m_gainMouseDown{false};
    te::AudioClipBase::Ptr m_gainClip;
    std::unique_ptr<ScopedSaveLock> m_gainSaveLock;
    std::unique_ptr<ClipGainEdit> m_gainEdit;
    juce::Component::SafePointer<juce::Component> m_gainKeyTarget;
    FadeHitZone m_hoveredFadeZone{FadeHitZone::none};
    tracktion::TimePosition m_knifeSplitPosition;
    bool m_hasKnifeSplitPosition{false};
    te::Clip::Ptr m_pendingClipSelection{nullptr};
    te::Clip::Ptr m_pendingCtrlToggleClip{nullptr};
    te::WaveAudioClip::Ptr m_draggedWaveClip{nullptr};
    juce::ScaledImage m_waveClipDragImage;
    bool m_waveClipDragImageVisible{false};
    bool m_clipSelectionPreparedForDrag{false};
    bool m_pendingClipSelectionIsAdditive{false};
    bool m_isWaveClipDragActive{false};
    MouseGestureInput m_mouseInput;

    // Note: Dragging state is now managed centrally by SongEditorView via DragState

    // Mouse event throttling
    MouseEventThrottler m_mouseThrottler;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(TrackLaneComponent)
};
