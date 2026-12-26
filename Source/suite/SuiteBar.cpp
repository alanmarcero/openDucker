#include "SuiteBar.h"
#include <algorithm>
#include <functional>
#include <vector>

namespace suite {
namespace {
class PresetBrowser final : public juce::Component, private juce::Timer {
public:
    PresetBrowser(SuiteHost& hostIn, Palette paletteIn, std::function<void()> changedIn)
        : host(hostIn), palette(paletteIn), changed(std::move(changedIn)) {
        const auto style = [&](juce::TextEditor& editor) {
            editor.setJustification(juce::Justification::centredLeft);
            editor.setColour(juce::TextEditor::backgroundColourId, palette.panel);
            editor.setColour(juce::TextEditor::textColourId, palette.text);
            editor.setColour(juce::TextEditor::outlineColourId, palette.muted.withAlpha(0.4f));
            editor.setColour(juce::TextEditor::highlightColourId, palette.highlight.withAlpha(0.45f));
        };
        search.setComponentID("presetSearch");
        search.setTitle("Search presets");
        search.setTooltip("Filter presets by name.");
        search.setTextToShowWhenEmpty("Search presets", palette.muted);
        search.onTextChange = [this] { clearConfirm(); rebuild(); };
        search.onEscapeKey = [this] {
            clearConfirm();
            if(search.getText().isNotEmpty()) search.setText({}, juce::sendNotification);
        };
        style(search);
        name.setComponentID("presetName");
        name.setTitle("Preset name");
        name.setTooltip("Name for saving or renaming a user preset.");
        name.setTextToShowWhenEmpty("Preset name", palette.muted);
        name.onTextChange = [this] { if(confirmingAction == ConfirmAction::Replace) clearConfirm(); };
        name.onReturnKey = [this] { saveCurrent(); };
        name.onEscapeKey = [this] { clearConfirm(); };
        style(name);
        save.setButtonText("Save"); save.setTitle("Save"); save.setComponentID("presetSave");
        save.setTooltip("Save the current settings as a user preset.");
        renameButton.setButtonText("Rename"); renameButton.setTitle("Rename"); renameButton.setComponentID("presetRename");
        renameButton.setTooltip("Rename the selected user preset.");
        removeButton.setButtonText("Delete"); removeButton.setTitle("Delete"); removeButton.setComponentID("presetDelete");
        removeButton.setTooltip("Delete the selected user preset.");
        save.onClick = [this] { saveCurrent(); };
        renameButton.onClick = [this] { renameCurrent(); };
        removeButton.onClick = [this] { deleteCurrent(); };
        for(auto* child : std::initializer_list<juce::Component*>{&search, &name, &save, &renameButton, &removeButton, &viewport, &error})
            addAndMakeVisible(*child);
        viewport.setViewedComponent(&list, false);
        viewport.setScrollBarsShown(true, false);
        error.setColour(juce::Label::textColourId, juce::Colour {0xffff8d7a});
        error.setJustificationType(juce::Justification::centredLeft);
        syncSelectionFromActive();
        rebuild();
    }
    ~PresetBrowser() override { stopTimer(); setLookAndFeel(nullptr); }

    bool keyPressed(const juce::KeyPress& key) override {
        if(key == juce::KeyPress::escapeKey) {
            if(confirmingAction != ConfirmAction::None) { clearConfirm(); return true; }
            if(search.getText().isNotEmpty()) { search.setText({}, juce::sendNotification); return true; }
        }
        return false;
    }

    void disarm() {
        clearConfirm();
        syncSelectionFromActive();
        rebuild();
    }

    void paint(juce::Graphics& g) override { g.fillAll(palette.background); }

    void resized() override {
        auto area = getLocalBounds().reduced(8);
        search.setBounds(area.removeFromTop(28));
        area.removeFromTop(6);
        viewport.setBounds(area.removeFromTop(getHeight() - 132));
        area.removeFromTop(6);
        name.setBounds(area.removeFromTop(28));
        area.removeFromTop(6);
        auto buttons = area.removeFromTop(32);
        const int width = buttons.getWidth() / 3;
        save.setBounds(buttons.removeFromLeft(width).reduced(2, 0));
        renameButton.setBounds(buttons.removeFromLeft(width).reduced(2, 0));
        removeButton.setBounds(buttons.reduced(2, 0));
        error.setBounds(area.removeFromTop(22));
        layoutRows();
    }

    void rebuild() {
        list.removeAllChildren();
        rows.clear();
        const auto entries = host.presets().filtered(search.getText());
        for(const auto& entry : entries) {
            auto row = std::make_unique<SuiteButton>((entry.favorite ? "* " : "") + entry.name + (entry.factory ? "" : "  ·"));
            row->setComponentID(entry.factory ? "factoryPreset" : "userPreset");
            row->setTitle(entry.name);
            row->setTooltip(entry.factory ? "Factory preset" : "User preset");
            row->setToggleState(entry.key == selected, juce::dontSendNotification);
            row->onClick = [this, key = entry.key, factory = entry.factory, presetName = entry.name] {
                clearConfirm();
                selected = key;
                selectedFactory = factory;
                name.setText(factory ? juce::String() : presetName, juce::dontSendNotification);
                if(!host.loadPreset(key)) error.setText("Could not load that preset.", juce::dontSendNotification);
                else error.setText({}, juce::dontSendNotification);
                if(changed) changed();
                juce::MessageManager::callAsync([safe = juce::Component::SafePointer<PresetBrowser>(this)] {
                    if(safe != nullptr) safe->rebuild();
                });
            };
            list.addAndMakeVisible(*row);
            rows.push_back(std::move(row));
        }
        renameButton.setEnabled(!selectedFactory && selected.isNotEmpty());
        removeButton.setEnabled(!selectedFactory && selected.isNotEmpty());
        layoutRows();
    }

private:
    void layoutRows() {
        const int width = std::max(120, viewport.getWidth() - viewport.getScrollBarThickness() - 2);
        int y = 0;
        for(auto& row : rows) {
            row->setBounds(0, y, width, 28);
            y += 30;
        }
        list.setSize(width, std::max(y, 30));
    }

    enum class ConfirmAction { None, Replace, Delete };

    void timerCallback() override { clearConfirm(); }

    void clearConfirm() {
        stopTimer();
        confirmingAction = ConfirmAction::None;
        pendingReplaceName.clear();
        save.setButtonText("Save");
        save.setTitle("Save");
        removeButton.setButtonText("Delete");
        removeButton.setTitle("Delete");
    }

    void saveCurrent() {
        const auto sanitized = PresetLibrary::sanitize(name.getText());
        if(sanitized.isNotEmpty() && host.presets().find("user:" + sanitized).has_value()
           && !(confirmingAction == ConfirmAction::Replace && pendingReplaceName == sanitized)) {
            clearConfirm();
            confirmingAction = ConfirmAction::Replace;
            pendingReplaceName = sanitized;
            save.setButtonText("Replace?");
            save.setTitle("Replace?");
            startTimer(3000);
            return;
        }
        clearConfirm();
        juce::String message;
        if(!host.savePreset(name.getText(), message)) error.setText(message, juce::dontSendNotification);
        else {
            error.setText({}, juce::dontSendNotification);
            selected = host.presets().activeKey();
            selectedFactory = false;
        }
        if(changed) changed();
        rebuild();
    }

    void renameCurrent() {
        clearConfirm();
        juce::String message;
        if(!host.renamePreset(selected, name.getText(), message)) error.setText(message, juce::dontSendNotification);
        else {
            error.setText({}, juce::dontSendNotification);
            selected = host.presets().activeKey();
        }
        if(changed) changed();
        rebuild();
    }

    void syncSelectionFromActive() {
        selected = host.presets().activeKey();
        const auto active = host.presets().find(selected);
        selectedFactory = !active || active->factory;
        name.setText(active && !active->factory ? active->name : juce::String(), juce::dontSendNotification);
    }

    void deleteCurrent() {
        if(selected.isEmpty() || selectedFactory) return;
        if(confirmingAction != ConfirmAction::Delete) {
            clearConfirm();
            confirmingAction = ConfirmAction::Delete;
            removeButton.setButtonText("Delete?");
            removeButton.setTitle("Delete?");
            startTimer(3000);
            return;
        }
        clearConfirm();
        juce::String message;
        if(!host.deletePreset(selected, message)) error.setText(message, juce::dontSendNotification);
        else {
            error.setText({}, juce::dontSendNotification);
            name.setText({}, juce::dontSendNotification);
            selected = host.presets().activeKey();
            const auto active = host.presets().find(selected);
            selectedFactory = !active || active->factory;
        }
        if(changed) changed();
        rebuild();
    }

    SuiteHost& host;
    Palette palette;
    std::function<void()> changed;
    juce::TextEditor search, name;
    SuiteButton save, renameButton, removeButton;
    juce::Viewport viewport;
    juce::Component list;
    juce::Label error;
    std::vector<std::unique_ptr<SuiteButton>> rows;
    juce::String selected;
    bool selectedFactory = true;
    ConfirmAction confirmingAction = ConfirmAction::None;
    juce::String pendingReplaceName;
};
}

SuiteBar::SuiteBar(SuiteHost& hostIn, Palette paletteIn) : host(hostIn), palette(paletteIn) {
    setComponentID("suiteBar");
    undoButton.setComponentID("undo"); undoButton.setTitle("Undo"); undoButton.setTooltip("Undo the last parameter edit.");
    redoButton.setComponentID("redo"); redoButton.setTitle("Redo"); redoButton.setTooltip("Redo the last undone edit.");
    aButton.setComponentID("slotA"); aButton.setTitle("Slot A"); aButton.setTooltip("Recall slot A.");
    bButton.setComponentID("slotB"); bButton.setTitle("Slot B"); bButton.setTooltip("Recall slot B.");
    aToBButton.setComponentID("copyAtoB"); aToBButton.setTitle("Copy A to B"); aToBButton.setTooltip("Copy slot A into slot B.");
    bToAButton.setComponentID("copyBtoA"); bToAButton.setTitle("Copy B to A"); bToAButton.setTooltip("Copy slot B into slot A.");
    presetButton.setComponentID("presets"); presetButton.setTitle("Presets"); presetButton.setTooltip("Browse factory and user presets.");
    favoriteButton.setComponentID("favorite"); favoriteButton.setTitle("Favorite"); favoriteButton.setTooltip("Mark the current preset as a favorite.");
    previousPresetButton.setComponentID("presetPrevious"); previousPresetButton.setTitle("Previous preset"); previousPresetButton.setTooltip("Previous preset");
    nextPresetButton.setComponentID("presetNext"); nextPresetButton.setTitle("Next preset"); nextPresetButton.setTooltip("Next preset");
    // Steps through the browser's list order and wraps at the ends.
    for(auto* button : {&previousPresetButton, &nextPresetButton}) {
        button->onClick = [this, step = button == &nextPresetButton ? 1 : -1] {
            const auto entries = host.presets().filtered({});
            const auto active = std::find_if(entries.begin(), entries.end(), [this](const PresetEntry& entry) { return entry.key == host.presets().activeKey(); });
            const int count = static_cast<int>(entries.size()), found = static_cast<int>(std::distance(entries.begin(), active));
            // With no active entry, Next picks the first preset and Previous the last.
            const int from = found == count && step > 0 ? -1 : found;
            host.loadPreset(entries[static_cast<size_t>((from + step + count) % count)].key);
            if(onDisarmBrowser) onDisarmBrowser();
            refresh();
        };
    }
    undoButton.onClick = [this] { host.undoEdit(); refresh(); };
    redoButton.onClick = [this] { host.redoEdit(); refresh(); };
    aButton.onClick = [this] { host.selectSlotA(); if(onDisarmBrowser) onDisarmBrowser(); refresh(); };
    bButton.onClick = [this] { host.selectSlotB(); if(onDisarmBrowser) onDisarmBrowser(); refresh(); };
    aToBButton.onClick = [this] { host.copyAToB(); if(onDisarmBrowser) onDisarmBrowser(); refresh(); };
    bToAButton.onClick = [this] { host.copyBToA(); if(onDisarmBrowser) onDisarmBrowser(); refresh(); };
    presetButton.onClick = [this] { showBrowser(); };
    favoriteButton.onClick = [this] {
        const auto key = host.presets().activeKey();
        if(key.isNotEmpty()) host.setPresetFavorite(key, !host.presets().isFavorite(key));
        refresh();
    };
    for(auto* button : {&undoButton, &redoButton, &aButton, &bButton, &aToBButton, &bToAButton, &presetButton, &favoriteButton,
             &previousPresetButton, &nextPresetButton}) {
        button->setClickingTogglesState(false);
        addAndMakeVisible(*button);
    }
    refresh();
}

void SuiteBar::paint(juce::Graphics& g) {
    const auto bounds = getLocalBounds().toFloat();
    g.setColour(palette.panel.withAlpha(0.85f));
    g.fillRoundedRectangle(bounds, 6.0f);
    g.setColour(palette.muted.withAlpha(0.2f));
    for(const float dividerX : {136.0f, 342.0f})
        g.drawVerticalLine(juce::roundToInt(dividerX), 8.0f, bounds.getHeight() - 8.0f);
}

void SuiteBar::resized() {
    auto row = getLocalBounds().reduced(6, 2);
    const int gap = 6;
    const int groupGap = 14;
    const auto take = [&](int width) {
        auto bounds = row.removeFromLeft(width);
        row.removeFromLeft(gap);
        return bounds;
    };
    undoButton.setBounds(take(58));
    redoButton.setBounds(take(58));
    row.removeFromLeft(groupGap - gap);
    aButton.setBounds(take(40));
    bButton.setBounds(take(40));
    aToBButton.setBounds(take(50));
    bToAButton.setBounds(take(50));
    row.removeFromLeft(groupGap - gap);
    previousPresetButton.setBounds(take(40));
    favoriteButton.setBounds(row.removeFromRight(48));
    row.removeFromRight(gap);
    nextPresetButton.setBounds(row.removeFromRight(40));
    row.removeFromRight(gap);
    presetButton.setBounds(row);
}

void SuiteBar::refresh() {
    undoButton.setEnabled(host.canUndo());
    redoButton.setEnabled(host.canRedo());
    aButton.setToggleState(host.slotIsA(), juce::dontSendNotification);
    bButton.setToggleState(!host.slotIsA(), juce::dontSendNotification);
    const auto key = host.presets().activeKey();
    presetButton.setButtonText(host.presets().activeName() + (host.presets().isEdited() ? " *" : ""));
    presetButton.setTitle(presetButton.getButtonText());
    favoriteButton.setToggleState(key.isNotEmpty() && host.presets().isFavorite(key), juce::dontSendNotification);
    favoriteButton.setEnabled(key.isNotEmpty());
}

std::unique_ptr<juce::Component> SuiteBar::createBrowser() {
    auto browser = std::make_unique<PresetBrowser>(host, palette, [this] { refresh(); });
    browser->setLookAndFeel(&getLookAndFeel());
    browser->setSize(320, 420);
    onDisarmBrowser = [safe = juce::Component::SafePointer<PresetBrowser>(browser.get())] {
        if(safe != nullptr) safe->disarm();
    };
    return browser;
}

void SuiteBar::showBrowser() {
    juce::CallOutBox::launchAsynchronously(createBrowser(), presetButton.getScreenBounds(), nullptr);
}
}
