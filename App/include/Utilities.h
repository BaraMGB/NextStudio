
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
#include "PluginMenu.h"
#include "ApplicationViewState.h"
#include "ThumbNailManager.h"
#include "ProjectLifecycle.h"
#include "ClipPropertyEdit.h"
#include "Logging.h"
#include "juce_gui_basics/juce_gui_basics.h"

namespace te = tracktion_engine;
class EditViewState;
enum class Tool
{
    pointer,
    draw,
    range,
    eraser,
    knife,
    lasso,
    timestretch
};
enum KeyPressCommandIDs
{
    // IDs 1..25 belonged to the removed virtual-MIDI note commands. Start at
    // the previous transport-command value so all remaining IDs stay stable.
    togglePlay = 26,
    toggleRecord,
    play,
    stop,
    deleteSelectedClips,
    duplicateSelectedClips,
    selectAllClips,
    selectAllTracks,
    selectAllClipsOnTrack,

    loopAroundSelection,
    loopOn,
    loopOff,
    loopAroundAll,
    loopToggle,

    toggleSnap,
    toggleMetronome,
    snapToBar,
    snapToBeat,
    snapToGrid,
    snapToTime,
    snapToOff,

    deleteSelectedTracks,
    duplicateSelectedTracks,

    renderSelectedTimeRangeToNewTrack,

    deleteSelectedNotes,
    duplicateSelectedNotes,
    copySelectedNotes,
    pasteNotesInPlace,
    confirmPendingPaste,
    cancelPendingPaste,
    nudgeNotesUp,
    nudgeNotesDown,
    nudgeNotesLeft,
    nudgeNotesRight,
    nudgeNotesOctaveUp,
    nudgeNotesOctaveDown,

    transposeClipDown,
    transposeClipUp,
    reverseClip,

    undo,
    redo,

    debugOutputEdit,
    saveProject,

    selectSongEditorTool,
    lassoSelectSongEditorTool,
    timeRangeSelectSongEditorTool,
    splitSongEditorTool,
    timeStretchSongEditorTool,

    selectMidiEditorTool,
    drawMidiEditorTool,
    rangeSelectMidiEditorTool,
    eraserMidiEditorTool,
    splitMidiEditorTool,
    lassoMidiEditorTool,

    toggleArmSelectedTracks,
    toggleMuteSelectedTracks,
    toggleSoloSelectedTracks,
    joinSelectedMidiClips,
    quitApplication // Append commands so existing numeric IDs remain stable.
};

namespace Helpers
{
void addAndMakeVisible(juce::Component &parent, const juce::Array<juce::Component *> &children);

juce::String getStringOrDefault(const juce::String &stringToTest, const juce::String &stringToReturnIfEmpty);

juce::File findRecentEdit(const juce::File &dir);

template <typename T> static T invert(T value) { return value * (-1); }
} // namespace Helpers

namespace GUIHelpers
{
enum class HeaderPosition
{
    top,
    left,
    right
};

enum class CustomMouseCursor
{
    ShiftLeft,
    ShiftRight,
    TimeShiftRight,
    CurveSteepnes,
    ShiftHand,
    Draw,
    Range,
    Lasso,
    Split,
    Erasor
};

float getScale(const juce::Component &c);

juce::MouseCursor createCustomMouseCursor(CustomMouseCursor cursorType, float scale);
juce::MouseCursor getMouseCursorFromPng(const char *png, const int size, juce::Point<int> hotPoint);
juce::MouseCursor getMouseCursorFromSvg(const char *svgbinary, juce::Point<int> hitPoint, float scale = 1.f);

std::unique_ptr<juce::Drawable> getDrawableFromSvg(const char *svgbinary, juce::Colour colour);
void drawDrawableWithin(juce::Graphics &g, const juce::Drawable &drawable, juce::Rectangle<float> drawRect,
                        juce::RectanglePlacement placement = juce::RectanglePlacement::centred, float opacity = 1.0f);
void drawFromSvg(juce::Graphics &g, const char *svgbinary, juce::Colour newColour, juce::Rectangle<float> drawRect);
void setDrawableOnButton(juce::DrawableButton &button, const char *svgbinary, juce::Colour colour);
juce::Image drawableToImage(const juce::Drawable &drawable, float targetWidth, float targetHeight);

inline constexpr int midiDisplayMiddleCOctave = 4;

float getZoomScaleFactor(int delta, float unitDistance);
juce::String getMidiNoteName(int noteNumber, bool includeOctaveNumber = true, bool useSharps = true);

template <typename T> void log(T message)
{
    NS_LOG_DEBUG(ui, NextStudio::Logging::toLogString(message));
}
template <typename T> void log(const juce::String &d, T message)
{
    NS_LOG_DEBUG(ui, d + " : " + NextStudio::Logging::toLogString(message));
}

// void centerView(EditViewState& evs);

juce::Rectangle<float> getSensibleArea(juce::Point<float> p, float w);

void drawTrack(juce::Graphics &g, juce::Component &parent, EditViewState &evs, juce::Rectangle<float> displayedRect, te::ClipTrack::Ptr clipTrack, tracktion::TimeRange etr, bool forDragging = false, tracktion::TimeDuration previewDelta = {});
void drawClip(juce::Graphics &g, juce::Component &parent, EditViewState &evs, juce::Rectangle<float> rect, te::Clip *clip, juce::Colour color, juce::Rectangle<float> displayedRect, double x1Beat, double x2beat, const te::ClipPosition *previewPosition = nullptr);

void drawClipBody(juce::Graphics &g, EditViewState &evs, juce::String name, juce::Rectangle<float> clipRect, bool isSelected, juce::Colour color, juce::Rectangle<float> displayedRect, double x1Beat, double x2beat);

void drawMidiClip(juce::Graphics &g, EditViewState &evs, te::MidiClip::Ptr clip, juce::Rectangle<float> clipRect, juce::Rectangle<float> displayedRect, juce::Colour color, double x1Beat, double x2beat, const te::ClipPosition *previewPosition = nullptr);

void drawWaveform(juce::Graphics &g, EditViewState &evs, te::AudioClipBase &c, SimpleThumbnail &thumb, juce::Colour colour, juce::Rectangle<float>, juce::Rectangle<float> displayedRect, double x1Beat, double x2beat, const te::ClipPosition *previewPosition = nullptr);
void drawChannels(juce::Graphics &g, SimpleThumbnail &thumb, juce::Rectangle<float> area, bool useHighRes, tracktion::core::TimeRange time, bool useLeft, bool useRight, float leftGain, float rightGain);

void strokeRoundedRectWithSide(juce::Graphics &g, juce::Rectangle<float> area, float cornerSize, bool topLeft, bool topRight, bool bottomLeft, bool bottomRight);
void drawRoundedRectWithSide(juce::Graphics &g, juce::Rectangle<float> area, float cornerSize, bool topLeft, bool topRight, bool bottomLeft, bool bottomRight);

using ProjectSaveResult = ProjectLifecycle::SaveResult;

ProjectSaveResult saveEditToFile(EditViewState &evs, const juce::File &targetFile);

void drawBarsAndBeatLines(juce::Graphics &g, EditViewState &evs, double x1beats, double x2beats, juce::Rectangle<float> boundingRect, bool printDescription = false);

double getIntervalBeatsOfSnap(int snapLevel, int numBeatsPerBar);

void drawFakeRoundCorners(juce::Graphics &g, juce::Rectangle<float> bounds, juce::Colour colour, juce::Colour outline, int stroke = 1);
// void moveView(EditViewState& evs, double newBeatPos);
void centerMidiEditorToClip(EditViewState &evs, te::Clip::Ptr c, juce::String timeLineID, int width);

double getSnapBeats(const te::TimecodeSnapType &snapType);
void drawBarBeatsShadow(juce::Graphics &g, const EditViewState &evs, double x1beats, double x2beats, const juce::Rectangle<float> &boundingRect, const juce::Colour &shade);
struct SelectedTimeRange
{
    juce::Array<te::Track *> selectedTracks;
    juce::Array<te::AutomatableParameter *> selectedAutomations;
    tracktion::TimeRange timeRange;

    tracktion::TimePosition getStart() { return timeRange.getStart(); }
    tracktion::TimeDuration getLength() { return timeRange.getLength(); }
    tracktion::TimePosition getEnd() { return timeRange.getEnd(); }
};
void drawSnapLines(juce::Graphics &g, const EditViewState &evs, double x1beats, double x2beats, const juce::Rectangle<int> &boundingRect, const juce::Colour &colour);
void drawPolyObject(juce::Graphics &g, juce::Rectangle<int> area, int edges, float tilt, float rotation, float radiusFac, float heightFac, float scale, float strokeThickness = 2.0f);
void drawLogoQuad(juce::Graphics &g, juce::Rectangle<int> area);
void printTextAt(juce::Graphics &graphic, juce::Rectangle<float> textRect, const juce::String &text, const juce::Colour &textColour);
void drawRectWithShadow(juce::Graphics &g, juce::Rectangle<float> area, float cornerSize, const juce::Colour &colour, const juce::Colour &shade);
void drawCircleWithShadow(juce::Graphics &g, juce::Rectangle<float> area, const juce::Colour &colour, const juce::Colour &shade);
void drawHeaderBox(juce::Graphics &g, juce::Rectangle<float> area, juce::Colour headerColour, juce::Colour strokeColour, juce::Colour backgroundColour, float headerWidth = 20.0f, HeaderPosition headerPosition = HeaderPosition::top, const juce::String &title = {});

void drawLogo(juce::Graphics &g, juce::Colour colour, float scale);

juce::String translate(juce::String stringToTranslate, ApplicationViewState &aps);
} // namespace GUIHelpers

namespace PlayHeadHelpers
{
juce::String timeToTimecodeString(double seconds);
juce::StringArray getTimeCodeParts(te::Edit &edit, double time);
juce::String barsBeatsString(te::Edit &edit, double time);

struct TimeCodeStrings
{
    explicit TimeCodeStrings(te::Edit &edit)
    {
        auto tp = edit.getTransport().getPosition();
        auto currenttime = tp.inSeconds();
        bpm = juce::String(edit.tempoSequence.getTempoAt(tp).bpm, 2);
        auto &timesig = edit.tempoSequence.getTimeSigAt(tp);
        signature = juce::String(juce::String(timesig.numerator) + " / " + juce::String(timesig.denominator));
        time = timeToTimecodeString(currenttime);
        beats = barsBeatsString(edit, currenttime);
        loopIn = barsBeatsString(edit, edit.getTransport().getLoopRange().getStart().inSeconds());
        loopOut = barsBeatsString(edit, edit.getTransport().getLoopRange().getEnd().inSeconds());
    }

    juce::String bpm, signature, time, beats, loopIn, loopOut;
};
} // namespace PlayHeadHelpers

namespace EngineHelpers
{
[[nodiscard]] constexpr bool shouldOpenMidiEditorForArrangementClip(bool isMidiClip, bool isDoubleClick, bool midiEditorIsCurrentView)
{
    return isMidiClip && (isDoubleClick || midiEditorIsCurrentView);
}

void openLowerRangeView(EditViewState &evs, int lowerRangeView, bool expandLowerRange);
void setLowerRangeTrack(EditViewState &evs, te::Track *track, int lowerRangeView);
void openMidiEditorForTrack(EditViewState &evs, te::Track *track, bool expandLowerRange);

enum class PluginChainRole
{
    midiEffect,
    instrument,
    audioEffect
};

enum class PluginInsertResult
{
    inserted,
    blockedTrackType,
    blockedInstrumentSlot,
    invalidInput
};

void renderEditToFile(EditViewState &evs, juce::File renderFile, tracktion::TimeRange range = {});
bool renderWaveClipToFile(te::Edit &edit, te::WaveAudioClip::Ptr clip, const juce::File &outputFile);
bool renderCliptoNewTrack(EditViewState &evs, te::Clip::Ptr clip);
bool renderSelectedClipsToNewTrack(EditViewState &evs);
bool renderToNewTrack(EditViewState &evs, juce::Array<tracktion_engine::Track *> tracksToRender, tracktion::TimeRange range);

bool initialiseMidiInputRouting(EditViewState &evs);
bool updateMidiInputFocusToSelection(EditViewState &evs, juce::UndoManager *undoManager = nullptr);
te::MidiInputDevice *getVirtualMidiInputDevice(te::Edit &edit);
tracktion::core::TimePosition getTimePos(double t);
te::AudioTrack::Ptr getAudioTrack(te::Track::Ptr track, EditViewState &evs);

bool trackWantsClip(const te::Clip *clip, const te::Track *track);
bool trackWantsClip(const juce::ValueTree state, const te::Track *track);
te::Track *getTargetTrack(te::Track *, int verticalOffset);
juce::Array<te::Track *> getSortedTrackList(te::Edit &edit);
juce::Array<te::MidiClip *> getMidiClipsOfTrack(te::Track &track);
double getNoteStartBeat(const te::MidiClip *midiClip, const te::MidiNote *n);
double getNoteEndBeat(const te::MidiClip *midiClip, const te::MidiNote *n);
void deleteSelectedClips(EditViewState &evs);

juce::Array<ClipPropertyEdit> calculateSelectedClipMove(double timeDelta, EditViewState &evs);
juce::Array<ClipPropertyEdit> calculateSelectedClipResize(bool fromLeftEdge, double delta, EditViewState &evs);
void moveSelectedClips(bool copy, double timeDelta, int verticalOffset, EditViewState &evs);
void duplicateSelectedClips(EditViewState &evs);

void selectAllClips(te::SelectionManager &sm, te::Edit &edit);
void selectAllClipsOnTrack(te::SelectionManager &sm, te::AudioTrack &at);
void moveAutomationOrCopy(const juce::Array<te::TrackAutomationSection> &origSections, tracktion::TimeDuration offset, bool copy);
void moveAutomation(te::Track *src, te::TrackAutomationSection::ActiveParameters par, tracktion::TimeRange range, double insertTime, bool copy);

te::TrackAutomationSection getTrackAutomationSection(te::AutomatableParameter *ap, tracktion::TimeRange tr);

juce::String getDefaultTimeStretchModeName(te::Engine &engine);
te::TimeStretcher::Mode getPreferredTimeStretchMode(const ApplicationViewState &appState, te::Engine &engine);
void resizeSelectedClips(bool fromLeftEdge, double delta, EditViewState &evs);
void timeStretchSelectedClips(double delta, EditViewState &evs);

te::Project::Ptr createTempProject(te::Engine &engine);

void browseForAudioFile(te::Engine &engine, std::function<void(const juce::File &)> fileChosenCallback);

void removeAllClips(te::AudioTrack &track);

te::AudioTrack *getOrInsertAudioTrackAt(te::Edit &edit, int index);

tracktion_engine::FolderTrack::Ptr addFolderTrack(juce::Colour trackColour, EditViewState &evs);
tracktion_engine::FolderTrack::Ptr addFolderTrack(juce::Colour trackColour, EditViewState &evs,
                                                  tracktion_engine::TrackInsertPoint insertPoint);

tracktion_engine::AudioTrack::Ptr addAudioTrack(bool isMidiTrack, juce::Colour trackColour, EditViewState &evs);
tracktion_engine::AudioTrack::Ptr addAudioTrack(bool isMidiTrack, juce::Colour trackColour, EditViewState &evs,
                                                tracktion_engine::TrackInsertPoint insertPoint);

tracktion_engine::AudioTrack::Ptr addSoundFontTrack(EditViewState &evs, const juce::File &file, juce::Colour trackColour);

te::WaveAudioClip::Ptr loadAudioFileOnNewTrack(EditViewState &evs, const juce::File &file, juce::Colour trackColour, double insertTime = 0.0);

te::WaveAudioClip::Ptr loadAudioFileToTrack(EditViewState &evs, const juce::File &file, te::AudioTrack::Ptr track, te::ClipPosition pos);

void refreshRelativePathsToNewEditFile(EditViewState &evs, const juce::File &newFile,
                                       ProjectLifecycle::PropertyRollback *rollback = nullptr);

void insertPlugin(te::Track::Ptr track, te::Plugin::Ptr plugin, int index = -1);

bool isSoundFontFile(const juce::File &file);
te::Plugin::Ptr createSoundFontPlugin(te::Edit &edit, const juce::File &file);

// Inserts a plugin and tries to load its 'init' preset if available.
// Use this for UI interactions where user adds a new plugin.
PluginInsertResult insertPluginWithPreset(EditViewState &evs, te::Track::Ptr track, te::Plugin::Ptr plugin, int index = -1, te::Plugin::Ptr *insertedPlugin = nullptr);
bool movePluginWithChainRules(te::Track::Ptr track, te::Plugin::Ptr plugin, int requestedIndex);
PluginChainRole getPluginChainRole(const juce::PluginDescription &desc, const juce::String &xmlType = {});
PluginChainRole getPluginChainRole(te::Plugin &plugin);
bool isPluginAllowedOnTrack(const te::Track &track, te::Plugin &plugin);
bool trackHasInstrumentPlugin(const te::Track &track);
bool isMidiTrack(const te::Track &track);

template <typename ClipType> typename ClipType::Ptr loopAroundClip(ClipType &clip)
{
    auto &transport = clip.edit.getTransport();
    transport.setLoopRange(clip.getEditTimeRange());
    transport.looping = true;
    transport.position = 0.0;
    transport.play(false);

    return clip;
}

juce::PluginDescription getPluginDesc(const juce::String &uniqueId, const juce::String &name, juce::String xmlType_, bool isSynth);

juce::Array<juce::PluginDescription> getInternalPlugins();

tracktion::TimeRange getTimeRangeOfSelectedClips(EditViewState &evs);

void play(EditViewState &evs);
void stopPlay(EditViewState &evs);
void togglePlay(EditViewState &evs);
void toggleLoop(te::Edit &edit);
void loopAroundSelection(EditViewState &evs);
void loopOff(te::Edit &edit);
void loopOn(te::Edit &edit);
void loopAroundAll(te::Edit &edit);

void toggleSnap(EditViewState &evs);
void toggleMetronome(te::Edit &edit);

void toggleRecord(EditViewState &evs);
void armTrack(te::AudioTrack &t, bool arm, int position = 0);
bool isTrackArmed(te::AudioTrack &t, int position = 0);
bool isInputMonitoringEnabled(te::AudioTrack &t, int position = 0);
void enableInputMonitoring(te::AudioTrack &t, bool im, int position = 0);
bool trackHasInput(te::AudioTrack &t, int position = 0);

std::unique_ptr<juce::KnownPluginList::PluginTree> createPluginTree(te::Engine &engine);

struct CompareNameForward
{
    static int compareElements(const juce::PluginDescription &first, const juce::PluginDescription &second) { return first.name.compareNatural(second.name, false); }
};

struct CompareNameBackwards
{
    static int compareElements(const juce::PluginDescription &first, const juce::PluginDescription &second) { return second.name.compareNatural(first.name, false); }
};

struct CompareFormatForward
{
    static int compareElements(const juce::PluginDescription &first, const juce::PluginDescription &second)
    {
        const auto formatOrder = first.pluginFormatName.compareNatural(second.pluginFormatName, false);
        return formatOrder != 0 ? formatOrder : first.name.compareNatural(second.name, false);
    }
};

struct CompareFormatBackward
{
    static int compareElements(const juce::PluginDescription &first, const juce::PluginDescription &second)
    {
        const auto formatOrder = second.pluginFormatName.compareNatural(first.pluginFormatName, false);
        return formatOrder != 0 ? formatOrder : second.name.compareNatural(first.name, false);
    }
};

void sortByFormatName(juce::Array<juce::PluginDescription> &list, bool forward);
void sortByName(juce::Array<juce::PluginDescription> &list, bool forward);

// INTERN

} // namespace EngineHelpers

//==============================================================================
class FlaggedAsyncUpdater : public juce::AsyncUpdater
{
public:
    //==============================================================================
    void markAndUpdate(bool &flag)
    {
        flag = true;
        triggerAsyncUpdate();
    }

    static bool compareAndReset(bool &flag) noexcept
    {
        if (!flag)
            return false;

        flag = false;
        return true;
    }
};
