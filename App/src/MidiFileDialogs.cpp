/*

This file is part of NextStudio.
Copyright (c) Steffen Baranowsky 2019-2026.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU Affero General Public License as published
by the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

*/


#include "MidiFiles.h"
#include "ScopedSaveLock.h"

namespace MidiFiles
{
namespace
{
void report(const juce::Result &result)
{
    if (result.failed())
        juce::AlertWindow::showMessageBoxAsync(juce::AlertWindow::WarningIcon, "MIDI File", result.getErrorMessage());
}

// Return belongs to the dialog's Import shortcut. JUCE buttons otherwise also
// toggle the focused part on Return, changing the selection just before import.
class ImportToggle final : public juce::ToggleButton
{
public:
    using juce::ToggleButton::ToggleButton;

    bool keyPressed(const juce::KeyPress &key) override
    {
        if (key.isKeyCode(juce::KeyPress::returnKey))
            return false;
        if (key.isKeyCode(juce::KeyPress::spaceKey))
        {
            triggerClick();
            return true;
        }
        return juce::ToggleButton::keyPressed(key);
    }
};

class MidiImportDialog final : public juce::AlertWindow
{
public:
    explicit MidiImportDialog(const Song &song)
        : AlertWindow("Import MIDI File", "Select the parts to import:", NoIcon)
    {
        int y = 0;
        for (const auto &part : song.parts)
        {
            auto *button = parts.add(new ImportToggle(part.name + "  [Ch " + juce::String(part.channel) + "]"));
            button->setComponentID("midiPart"); // The default centre tick would obscure the name.
            button->setToggleState(true, juce::dontSendNotification);
            list.addAndMakeVisible(button);
            button->setBounds(0, y, 350, 24);
            y += 24;
        }
        list.setSize(350, y);
        viewport.setSize(375, std::min(y, 216));
        viewport.setViewedComponent(&list, false);
        addCustomComponent(&viewport);
        separate.setToggleState(true, juce::dontSendNotification);
        separate.setTooltip("When off, merge all parts onto the first selected MIDI channel.");
        if (parts.size() > 1)
            addOption(separate);
        if (song.hasTempo)
            addOption(tempo);
        if (song.hasMeter)
            addOption(meter);
        addButton("Import", 1, juce::KeyPress(juce::KeyPress::returnKey));
        addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
    }

    void apply(Song &song, Options &options) const
    {
        for (int i = 0; i < parts.size(); ++i)
            song.parts[static_cast<size_t>(i)].selected = parts[i]->getToggleState();
        options.separate = separate.getToggleState();
        options.tempo = tempo.getToggleState();
        options.meter = meter.getToggleState();
    }

private:
    void addOption(juce::ToggleButton &button)
    {
        button.setComponentID("midiOption");
        button.setSize(375, 24);
        addCustomComponent(&button);
    }
    juce::OwnedArray<juce::ToggleButton> parts;
    juce::Component list;
    juce::Viewport viewport;
    ImportToggle separate{"Create separate tracks"}, tempo{"Import tempo changes"}, meter{"Import time signatures"};
};
} // namespace

void showImport(juce::Component &owner, EditViewState &evs, std::shared_ptr<Song> song,
                tracktion::BeatPosition start, te::AudioTrack *target)
{
    auto *dialog = new MidiImportDialog(*song);
    juce::Component::SafePointer<juce::Component> safe(&owner);
    te::SafeSelectable<te::AudioTrack> track(target);
    dialog->enterModalState(true, juce::ModalCallbackFunction::create(
        [safe, &evs, song, start, track, existing = target != nullptr, dialog](int result)
        {
            if (!safe || result != 1 || (existing && !track.get()))
                return;
            Options options;
            dialog->apply(*song, options);
            options.trackHeight = static_cast<int>(evs.m_trackDefaultHeight);
            options.colour = evs.m_applicationState.getRandomTrackColour();
            ScopedSaveLock lock(evs);
            auto imported = insert(evs.m_edit, evs.m_selectionManager, *song, options, start, track.get());
            evs.m_trackHeightManager->regenerateTrackHeightsFromEdit(evs.m_edit);
            if (imported.wasOk() && safe)
                safe->grabKeyboardFocus();
            report(imported);
        }), true);
}

void chooseExport(juce::Component &owner, EditViewState &evs, te::AudioTrack *track, te::MidiClip *clip)
{
    const auto name = clip ? clip->getName() : track ? track->getName() : te::EditFileOperations(evs.m_edit).getEditFile().getFileNameWithoutExtension();
    const auto directory = juce::File(evs.m_applicationState.m_renderDir.get());
    const auto initial = directory.getNonexistentChildFile(juce::File::createLegalFileName(name.isEmpty() ? "Arrangement" : name), ".mid");
    auto chooser = std::make_shared<juce::FileChooser>("Export MIDI", initial, "*.mid;*.midi");
    juce::Component::SafePointer<juce::Component> safe(&owner);
    te::SafeSelectable<te::AudioTrack> safeTrack(track);
    te::SafeSelectable<te::MidiClip> safeClip(clip);
    chooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
        [chooser, safe, &evs, safeTrack, safeClip, single = track || clip](const juce::FileChooser &fc)
        {
            auto file = fc.getResult();
            if (!safe || file == juce::File())
                return;
            if (!accepts(file))
                file = file.withFileExtension(".mid");
            auto save = [safe, &evs, file, safeTrack, safeClip, single](int result)
            {
                if (safe && result == 1 && (!single || safeTrack.get() || safeClip.get()))
                    report(write(file, evs.m_edit, safeTrack.get(), safeClip.get()));
            };
            if (file.existsAsFile())
                juce::AlertWindow::showAsync(juce::MessageBoxOptions().withIconType(juce::MessageBoxIconType::WarningIcon)
                    .withTitle("Export MIDI").withMessage("Replace " + file.getFileName() + "?")
                    .withButton("Replace", 1).withButton("Cancel", 0), save);
            else
                save(1);
        });
}
} // namespace MidiFiles
