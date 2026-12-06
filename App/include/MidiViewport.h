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
#include "TimeLineComponent.h"
#include "MouseGestureInput.h"
#include "MidiPendingPaste.h"
#include "MidiNotePropertyEdit.h"
#include "ToolStrategy.h"
#include "LassoSelectionComponent.h"
#include "MidiSelectionSnapshot.h"
#include "SharedSelectionSnapshot.h"
#include "EditViewState.h"
#include "DragEdgeScroll.h"
#include "PanDragGesture.h"
#include "ToolWheelCycling.h"
#include "Utilities.h"

#include <functional>
#include <optional>

namespace te = tracktion_engine;

class ToolStrategy;

class MidiViewport
    : public juce::Component
    , public juce::ChangeBroadcaster
    , public juce::MultiTimer
    , private juce::ValueTree::Listener
    , private juce::ChangeListener
    , private juce::FocusChangeListener
{
public:
    struct MidiClipboardNote
    {
        te::EditItemID clipID;
        juce::ValueTree copiedState;
    };

    using MidiClipboard = juce::Array<MidiClipboardNote>;
    using NoteUnderMouseHandler = std::function<void(std::optional<int>)>;

    MidiViewport(EditViewState &, te::Track::Ptr, TimeLineComponent &timeLine);
    ~MidiViewport() override;

    void paint(juce::Graphics &g) override;
    void paintOverChildren(juce::Graphics &g) override;
    void resized() override;

    void mouseEnter(const juce::MouseEvent &) override;
    void mouseMove(const juce::MouseEvent &) override;
    void mouseDown(const juce::MouseEvent &) override;
    void mouseDrag(const juce::MouseEvent &) override;
    void mouseUp(const juce::MouseEvent &) override;
    void mouseExit(const juce::MouseEvent &) override;
    void mouseWheelMove(const juce::MouseEvent &event, const juce::MouseWheelDetails &wheel) override;

    void timerCallback(int timerID) override;

    void setNoteUnderMouseHandler(NoteUnderMouseHandler);
    void refreshNoteUnderMouse();

    te::Track::Ptr getTrack();
    TimeLineComponent *getTimeLine() { return &m_timeLine; }

    float getCursorScale() { return m_evs.m_applicationState.m_mouseCursorScale; }

    tracktion::MidiClip *getClipAt(float x);
    te::MidiNote *getNoteByPos(juce::Point<float> pos);
    int getNoteNumber(int y);

    void setTool(Tool tool);
    ToolStrategy *getCurrentTool() { return m_currentTool.get(); }
    bool cancelActiveDraw();
    bool cancelActiveInteraction();
    void refreshMouseSnapContext();
    bool isRefreshingMouseSnapContext() const { return m_refreshingSnapContext; }
    void modifierKeysChanged(const juce::ModifierKeys&) override;
    Tool getCurrentToolType() { return m_currentTool->getToolId(); }
    void setSnap(bool snap) { m_snap = snap; }
    bool isSnapping() { return m_snap; }
    void setClickedNote(te::MidiNote *note) { m_clickedNote = note; }
    void setClickedClip(te::MidiClip *clip) { m_clickedClip = clip; }
    te::MidiNote *getClickedNote() const { return m_clickedNote; }
    te::MidiClip *getClickedClip() const { return m_clickedClip; }

    juce::Array<te::MidiNote *> getSelectedNotes();
    void updateSelectedEvents();
    void duplicateSelectedNotes();
    void deleteSelectedNotes();

    MidiClipboard copySelectedNotesToClipboard();
    bool beginPendingPaste(const MidiClipboard &clipboard);
    bool hasPendingPaste() const { return m_pendingPasteState.isActive(); }
    bool nudgePendingPaste(int leftRight, int upDown);
    void nudgeSelectedNotes(int leftRight, int upDown);
    bool confirmPendingPaste(bool keepSelection = true);
    bool finishPendingPasteOnDeselect();
    bool cancelPendingPaste();

    class InteractionCommitScope
    {
    public:
        explicit InteractionCommitScope(MidiViewport& viewport) : flag(viewport.m_committingInteraction, true) {}
    private:
        juce::ScopedValueSetter<bool> flag;
    };
    void publishNoteInteractionPreview(NoteTimingPreview, const TimelineSnapResult&, juce::Range<float>, float markerY,
                                       juce::ValueTree source);
    void clearNoteInteractionPreview();
    void setNotePropertyPreview(const juce::Array<MidiNotePropertyEdit> &);
    void commitNotePropertyEdit(const juce::Array<MidiNotePropertyEdit> &, bool resolveOverlaps);

    te::SelectedMidiEvents &getSelectedEvents();
    const juce::Array<te::MidiClip *> &getCachedMidiClips();
    juce::Rectangle<float> getNoteRect(tracktion_engine::MidiClip *const &midiClip, const tracktion_engine::MidiNote *n);
    void setNoteSelected(te::MidiNote *n, bool addToSelection);
    bool isSelected(tracktion_engine::MidiNote *note);
    void unselectAll();
    void cleanUpFlags();

    // Methods needed by Tools and other components
    void cleanUnderNote(int noteNumb, tracktion::BeatRange beatRange, const te::MidiClip *clip);
    void cleanUnderNoteRanges(int noteNumb, const juce::Array<tracktion::BeatRange> &ranges, const te::MidiClip *clip);
    te::MidiNote *addNewNoteAt(int x, int y, te::MidiClip *clip);
    te::MidiNote *addNewNote(int noteNumb, const te::MidiClip *clip, double beat, double length = -1);
    void playGuideNote(const te::MidiClip *clip, int noteNumber, int velocity = 100);
    void beginSustainedGuideNote(const te::MidiClip *clip, int noteNumber, int velocity = 100);
    void stopGuideNotes();
    bool isNoteAuditionEnabled() const { return m_evs.m_applicationState.m_midiNoteAuditionEnabled; }
    double getKeyForY(int y);
    int getYForKey(double key);
    juce::Range<float> getNoteLane(int pitch) const { return getNoteRect(pitch, 0, 1).getVerticalRange(); }
    // All MIDI sources share gesture ownership, snapshots and batch selection.
    struct LassoSource
    {
        juce::Component::SafePointer<juce::Component> component;
        std::function<juce::Point<double>(juce::Point<float>)> toContent;
        LassoSelectionComponent::Projection project;
        std::function<MidiSelectionSnapshot::Items(juce::Rectangle<float>)> hits;
    };
    void startLasso(const juce::MouseEvent &e);
    void startLasso(const juce::MouseEvent &e, LassoSource source);
    bool ownsLasso(const juce::Component &source) const;
    void drawLasso(juce::Graphics &, const juce::Component &source);
    void updateLasso(const juce::MouseEvent &e);
    void stopLasso();
    void startTimeRangeSelection(const juce::MouseEvent &e);
    void updateTimeRangeSelection(const juce::MouseEvent &e);
    void stopTimeRangeSelection();
    bool cancelSelectionGesture(bool restore = true);
    bool isLassoActive() const { return m_lassoComponent.active(); }

private:
    MouseGestureInput m_mouseInput;
    MouseGestureInput m_pressInput;
    void updateToolCursor();
    bool beginPanGesture(const juce::MouseEvent&);
    void finishPanGesture();
    void globalFocusChanged(juce::Component*) override;
    void changeListenerCallback(juce::ChangeBroadcaster *) override;
    void valueTreeChildAdded(juce::ValueTree &, juce::ValueTree &) override;
    void valueTreeChildRemoved(juce::ValueTree &, juce::ValueTree &, int) override;

    void drawClipRange(juce::Graphics &g, tracktion_engine::MidiClip *const &midiClip);
    void drawNote(juce::Graphics &g, tracktion_engine::MidiClip *const &midiClip, te::MidiNote *n);
    void drawDraggedNotes(juce::Graphics &g, te::MidiNote *n, te::MidiClip *clip);
    void drawNotePropertyPreview(juce::Graphics &g);
    void drawPendingPasteNotes(juce::Graphics &g);
    void drawBarsAndBeatLines(juce::Graphics &g, juce::Colour colour);
    void drawKeyLines(juce::Graphics &g) const;
    void drawKeyNum(juce::Graphics &g, const tracktion_engine::MidiNote *n, juce::Rectangle<float> &noteRect) const;

    float getStartKey() const;
    float getKeyWidth() const;

    juce::Rectangle<float> getNoteRect(int noteNum, float x1, float x2) const;

    juce::Colour getNoteColour(tracktion_engine::MidiClip *const &midiClip, tracktion_engine::MidiNote *n);

    bool deleteNoteFromSecondaryClick(te::MidiNote *note);
    static float getVelocity(const tracktion_engine::MidiNote *note);

    te::MidiClip *getMidiClipAt(float x);
    te::MidiClip *getNearestClipAfter(int x);
    te::MidiClip *getNearestClipBefore(int x);
    juce::Rectangle<float> getClipRect(te::Clip *clip);

    void snapToGrid(te::MidiNote *note, const te::MidiClip *clip) const;
    void scrollPianoRoll(float delta);
    void updateNoteUnderMouse();
    juce::MouseEvent constrainNoteDragEvent(const juce::MouseEvent&) const;
    void updateAutoScrollTimer(const juce::MouseEvent&);
    void stopAutoScroll();
    void performAutoScroll();

    void replaceSelection(const MidiSelectionSnapshot::Items&);
    void updateLassoSelection(juce::ModifierKeys);
    void updateRangeNoteSelection();

    bool isHovered(te::MidiNote *note);
    void setHovered(te::MidiNote *note, bool hovered);

    void refreshClipCache();
    void invalidateClipCache();

    te::MidiClip *findClipboardClip(te::EditItemID clipID) const;
    void deselectActualNotes();
    bool resolvePendingPaste(MidiPendingPaste::Resolution resolution, bool keepSelection);

    EditViewState &m_evs;
    std::unique_ptr<ToolStrategy> m_currentTool;

    te::Track::Ptr m_track;
    TimeLineComponent &m_timeLine;
    LassoSelectionComponent m_lassoComponent;
    LassoSource m_lassoSource;
    void clearLassoSource();
    TimeRangeGesture m_timeRangeGesture;
    MidiSelectionSnapshot::Items m_selectionAtGestureStart;
    SharedSelectionSnapshot m_sharedOriginalSelection;

    // states
    te::MidiNote *m_clickedNote{nullptr};
    te::MidiClip *m_clickedClip{nullptr};
    std::unique_ptr<te::SelectedMidiEvents> m_selectedEvents;
    bool m_snap{false};
    te::MidiNote *m_hoveredNote{nullptr};
    NoteUnderMouseHandler m_noteUnderMouseHandler;
    std::optional<int> m_noteUnderMouse;
    juce::Point<int> m_lastMousePosition;
    bool m_mouseInside{false};

    MidiPendingPaste::State m_pendingPasteState;
    MidiClipboard m_pendingPasteNotes;
    juce::Array<MidiNotePropertyEdit> m_notePropertyPreview;
    juce::Array<int> m_activeGuideNoteKeys;

    bool m_noteInteractionActive = false, m_committingInteraction = false, m_refreshingSnapContext = false;
    std::optional<EditViewState::FollowPause> m_panFollowPause, m_lassoFollowPause;
    PanDragGesture m_panGesture;
    MouseGestureInput m_panInput;
    ToolWheelCycling::Accumulator m_toolWheelAccumulator;
    juce::MouseCursor m_cursorBeforePan{juce::MouseCursor::NormalCursor};
    static constexpr int guideNoteTimerID = 1, autoScrollTimerID = 2;
    DragEdgeScroll::Config m_autoScrollConfig;
    double m_lastAutoScrollTime = 0.0;
    bool m_suppressToolGesture = false;
    juce::ValueTree m_noteInteractionSource;
    bool m_expandLeft{false}, m_expandRight{false}, m_noteAdding{false};

    // Cached clips for performance optimization
    juce::Array<te::MidiClip *> m_cachedClips;
    bool m_clipCacheValid{false};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MidiViewport)
};
