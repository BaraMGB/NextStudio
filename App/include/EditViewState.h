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
#include "ApplicationViewState.h"
#include "PianoRollNoteLength.h"
#include "TimelineViewGeometry.h"
#include "TimelineInteractionPreview.h"
#include "TrackHeightManager.h"
#include "Utilities.h"
#include <map>
#include "SelectableAutomationPoint.h"

namespace te = tracktion_engine;

// sheetcheat for snapTypes
// SnapTypeNumber 0 : 1 tick
// SnapTypeNumber 1 : 2 ticks
// SnapTypeNumber 2 : 5 ticks
// SnapTypeNumber 3 : 1/64 beat
// SnapTypeNumber 4 : 1/32 beat      0.03125
// SnapTypeNumber 5 : 1/16 beat      0.0625
// SnapTypeNumber 6 : 1/8 beat       0.125
// SnapTypeNumber 7 : 1/4 beat       0.25
// SnapTypeNumber 8 : 1/2 beat       0.5
// SnapTypeNumber 9 : Beat           1
// SnapTypeNumber 10 : Bar           4
// SnapTypeNumber 11 : 2 bars        8
// SnapTypeNumber 12 : 4 bars        16
// SnapTypeNumber 13 : 8 bars        32
// SnapTypeNumber 14 : 16 bars       64
// SnapTypeNumber 15 : 64 bars
// SnapTypeNumber 16 : 128 bars
// SnapTypeNumber 17 : 256 bars
// SnapTypeNumber 18 : 1024 bars

namespace IDs
{
#define DECLARE_ID(name) const juce::Identifier name(#name);
DECLARE_ID(EDITVIEWSTATE)
DECLARE_ID(showGlobalTrack)
DECLARE_ID(showMarkerTrack)
DECLARE_ID(showChordTrack)
DECLARE_ID(showMidiDevices)
DECLARE_ID(showWaveDevices)
DECLARE_ID(viewData)
DECLARE_ID(viewX)
DECLARE_ID(beatsPerPixel)
DECLARE_ID(viewY)
DECLARE_ID(viewYScale)
DECLARE_ID(pianorollHeight)
DECLARE_ID(snapType)
DECLARE_ID(drawWaveforms)
DECLARE_ID(showHeaders)
DECLARE_ID(showFooters)
DECLARE_ID(showArranger)
DECLARE_ID(showMaster)
DECLARE_ID(trackMinimized)
DECLARE_ID(headerHeight)
DECLARE_ID(headerWidth)
DECLARE_ID(isMidiTrack)
DECLARE_ID(isAutoArmed)
DECLARE_ID(lowerRangeView)
DECLARE_ID(timeLineHeight)
DECLARE_ID(lastNoteLenght)
DECLARE_ID(name)
DECLARE_ID(footerBarHeight)
DECLARE_ID(folderTrackHeight)
DECLARE_ID(isTrackMinimized)
DECLARE_ID(automationFollowsClip)
DECLARE_ID(playHeadStartTime)
DECLARE_ID(followsPlayhead)
DECLARE_ID(followMode)
DECLARE_ID(timeLineZoomUnit)
DECLARE_ID(zoomMode)
DECLARE_ID(velocityEditorHeight)
DECLARE_ID(isHovered)
DECLARE_ID(lastVelocity)
DECLARE_ID(pianoRollKeyboardWidth)
DECLARE_ID(selected)
DECLARE_ID(selectedRangeStart)
DECLARE_ID(selectedRangeEnd)
DECLARE_ID(clipHeaderHeight)
DECLARE_ID(tmpTrack)
DECLARE_ID(syncAutomation)
DECLARE_ID(needAutoSave)
DECLARE_ID(snapToGrid)
DECLARE_ID(pianoRollSnapMode)
DECLARE_ID(pianoRollSnapDenominator)
DECLARE_ID(pianoRollNoteLengthMode)
DECLARE_ID(pianoRollNoteLengthDenominator)
DECLARE_ID(clipSnapMode)
DECLARE_ID(clipSnapDenominator)
DECLARE_ID(clipInsertLengthMode)
DECLARE_ID(clipInsertLengthDenominator)
DECLARE_ID(showLowerRange)
DECLARE_ID(editNoteOutsideOfClipRange)
DECLARE_ID(pluginPresetManagerUIStates)
DECLARE_ID(trackPluginChainViewState)
DECLARE_ID(selectedModifier)

#undef DECLARE_ID
} // namespace IDs

//==============================================================================
enum class ClipInsertLengthMode
{
    adaptive = 0,
    fixed = 1
};

enum class LowerRangeView
{
    none,
    midiEditor,
    pluginRack,
    mixer
};

enum class PianoRollSnapMode
{
    off,
    adaptive,
    fixed
};

class EditViewState
{
public:
    EditViewState(te::Edit &e, te::SelectionManager &s, ApplicationViewState &avs);
    ~EditViewState();
    // Explicit edit-local UI routing for clip ghosts (including Piano Roll overlay).
    // Never serialized or sent as selection/model changes; owner disconnects at teardown.
    ClipTimingPreviewHandler clipInteractionPreviewChanged;
    std::function<void()> clipInteractionBeginning;

    void setLowerRangeView(LowerRangeView newView) { m_lowerRangeView = static_cast<int>(newView); }

    LowerRangeView getLowerRangeView() { return static_cast<LowerRangeView>((int)m_lowerRangeView); }

    juce::ValueTree getPresetManagerUIStateForPlugin(const te::Plugin &plugin);
    juce::ValueTree getTrackPluginChainViewState(te::EditItemID trackID);

    void setTrackSelectedModifier(te::EditItemID trackID, te::EditItemID modifierID);
    te::EditItemID getTrackSelectedModifier(te::EditItemID trackID);

    double getViewYScale(juce::String timeLineID)
    {
        auto node = m_viewDataTree.getChildWithName(timeLineID);
        if (node.isValid())
            return node.getProperty(IDs::viewYScale, 20.0);
        return 20.0;
    }

    double getViewYScroll(juce::String timeLineID)
    {
        auto node = m_viewDataTree.getChildWithName(timeLineID);
        if (node.isValid())
            return node.getProperty(IDs::viewY, 0.0);
        return 0.0;
    }

    bool setViewYScale(juce::String timeLineID, double newScale)
    {
        auto node = m_viewDataTree.getOrCreateChildWithName(timeLineID, nullptr);
        if (node.isValid())
        {
            // nullptr passed to UndoManager: View changes should not be undoable
            node.setProperty(IDs::viewYScale, newScale, nullptr);
            return true;
        }
        return false;
    }

    bool setYScroll(juce::String timeLineID, double newScroll)
    {
        auto node = m_viewDataTree.getOrCreateChildWithName(timeLineID, nullptr);
        if (node.isValid())
        {
            // nullptr passed to UndoManager: View changes should not be undoable
            node.setProperty(IDs::viewY, newScroll, nullptr);
            return true;
        }
        return false;
    }

    float getTimeLineZoomUnit()
    {
        if (m_zoomMode == "B")
            return m_timeLineZoomUnit;
        return m_timeLineZoomUnit * (-1);
    }

    juce::String getZoomMode() { return m_zoomMode; }

    [[nodiscard]] float beatsToX(double beats, double width, double x1beats, double x2beats) const;
    [[nodiscard]] double xToBeats(float x, double width, double x1beats, double x2beats) const;
    [[nodiscard]] float timeToX(double time, double width, double x1beats, double x2beats) const;
    [[nodiscard]] double xToTime(float x, double width, double x1beats, double x2beats) const;

    [[nodiscard]] float beatsToX(double beats, const juce::String &timeLineID, int width);
    [[nodiscard]] double xToBeats(float x, const juce::String &timeLineID, int width);
    [[nodiscard]] float timeToX(double time, const juce::String &timeLineID, int width);
    [[nodiscard]] double xToTime(float x, const juce::String &timeLineID, int width);

    [[nodiscard]] double beatToTime(double b) const;
    [[nodiscard]] double timeToBeat(double t) const;

    void configureTimelineViewport(const juce::String &timeLineID, double width, double rasterScale);
    TimelineViewGeometry::ViewportContext getTimelineViewport(const juce::String &timeLineID) const;
    void applyTimelineZoom(const juce::String &timeLineID, TimelineViewGeometry::ZoomRequest request);
    void fitTimelineToClip(const juce::String &timeLineID, double clipStart, double clipLength, double width);
    uint64_t getTimelineRevision(const juce::String &timeLineID) const;
    void setNewStartAndZoom(juce::String timeLineID, double startBeat, double beatsPerPixel = -1);
    void setNewBeatRange(juce::String timeLineID, tracktion::BeatRange beatRange, float width);
    void setNewTimeRange(juce::String timeLineID, tracktion::TimeRange timeRange, float width);

    tracktion::BeatRange getVisibleBeatRange(juce::String id, int width);
    tracktion::TimeRange getVisibleTimeRange(juce::String id, int width);

    [[nodiscard]] double getSnappedTime(double t, te::TimecodeSnapType snapType, bool downwards = false) const;

    [[nodiscard]] te::TimecodeSnapType getBestSnapType(double beat1, double beat2, int width) const;

    [[nodiscard]] juce::String getSnapTypeDescription(int idx) const;

    enum class FollowMode
    {
        Off,
        Page,
        Continuous
    };

    [[nodiscard]] double getEndScrollBeat() const;

    void followsPlayhead(const juce::String &timeLineID, bool shouldFollow);
    void toggleFollowPlayhead(const juce::String &timeLineID);
    [[nodiscard]] bool viewFollowsPos(const juce::String &timeLineID) const;

    void setFollowMode(const juce::String &timeLineID, FollowMode mode);
    FollowMode getFollowMode(const juce::String &timeLineID) const;
    void updatePositionFollower(const juce::String &timeLineID, int width);
    // Gesture-owned, not timer-owned: overlapping owners release independently.
    class FollowPause
    {
    public:
        FollowPause(EditViewState&, juce::String timeline);
        ~FollowPause();
        FollowPause(const FollowPause&) = delete;
        FollowPause& operator=(const FollowPause&) = delete;
    private:
        EditViewState& state;
        const juce::String id;
    };
    [[nodiscard]] bool isPositionFollowerSuspended(const juce::String &timeLineID) const;
    void resetPositionFollower(const juce::String &timeLineID);

    void beginRecordCountIn();
    void clearRecordCountIn();
    bool isRecordCountingIn();
    int getRecordCountInBeatsRemaining();
    juce::String getRecordCountInText();

    SimpleThumbnail *getOrCreateThumbnail(te::WaveAudioClip::Ptr wac);
    void clearThumbnails();
    void removeThumbnail(te::EditItemID id);

    std::unique_ptr<TrackHeightManager> m_trackHeightManager;
    std::unique_ptr<ThumbNailManager> m_thumbNailManager;
    te::Edit &m_edit;
    te::SelectionManager &m_selectionManager;

    juce::CachedValue<bool> m_showGlobalTrack, m_showMarkerTrack, m_showChordTrack, m_showArrangerTrack, m_showMasterTrack, m_drawWaveforms, m_showHeaders, m_showFooters, m_showMidiDevices, m_showWaveDevices, m_isAutoArmed, m_automationFollowsClip, m_syncAutomation;
    juce::CachedValue<int> m_lowerRangeView, m_pianoRollSnapMode, m_pianoRollSnapDenominator, m_pianoRollNoteLengthMode, m_pianoRollNoteLengthDenominator, m_clipSnapMode, m_clipSnapDenominator, m_clipInsertLengthMode, m_clipInsertLengthDenominator;
    juce::CachedValue<double> m_lastNoteLength, m_playHeadStartTime, m_timeLineZoomUnit;
    juce::CachedValue<int> m_midiEditorHeight, m_velocityEditorHeight, m_clipHeaderHeight;
    juce::CachedValue<int> m_snapType;
    juce::CachedValue<bool> m_snapToGrid, m_editNotesOutsideClipRange;
    juce::CachedValue<int> m_trackHeightMinimized, m_trackDefaultHeight, m_trackHeaderWidth, m_timeLineHeight, m_folderTrackHeight, m_footerBarHeight, m_lastVelocity, m_keyboardWidth;

    juce::CachedValue<juce::String> m_editName, m_zoomMode;

    juce::ValueTree m_state;
    juce::ValueTree m_viewDataTree;
    juce::ValueTree m_pluginPresetManagerUIStates;
    juce::ValueTree m_trackPluginChainViewState;
    bool m_isSavingLocked{false}, m_needAutoSave{false};
    ApplicationViewState &m_applicationState;

private:
    void writeTimelineView(const juce::String &id, double start, double beatsPerPixel);
    std::map<juce::String, TimelineViewGeometry::ViewportContext> m_timelineContexts;
    std::map<juce::String, uint64_t> m_timelineRevisions;
    struct PendingTimelineFit
    {
        double start, length;
    };
    std::map<juce::String, PendingTimelineFit> m_pendingTimelineFits;

    struct RecordCountInState
    {
        bool active = false;
        tracktion::TimePosition punchInTime{};
        tracktion::TimePosition visibleStartTime{};
    };

    void updateRecordCountIn();

    struct FollowScrollState
    {
        double targetViewX = -1.0;
        double scrollStartViewX = 0.0;
        double scrollProgress = 0.0;
        bool isScrolling = false;
    };
    std::map<juce::String, FollowScrollState> m_followScrollStates;
    std::map<juce::String, unsigned> m_suspendedPositionFollowers;
    RecordCountInState m_recordCountIn;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(EditViewState)
};
