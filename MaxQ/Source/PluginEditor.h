#pragma once
#include "PluginProcessor.h"
#include "UI/AssistantView.h"
#include "UI/Chain.h"
#include "UI/Control.h"
#include "UI/Display.h"
#include "UI/Home.h"
#include "UI/Levels.h"
#include <Widgets.h>

// The window: a title bar over either the main screen (Home) or the details screen (Chain, Display, Levels, controls).
class MaxQEditor : public ui::Window, private juce::Timer
{
public:
    explicit MaxQEditor (MaxQProcessor&);
    ~MaxQEditor() override;
    juce::File snapshot (const juce::File& folder); // saves the window as a picture, at twice its size
    static juce::File snapshotDir() { return juce::File (MAXQ_DIR).getChildFile ("Snapshots"); }
    void tick();
    Home& homeForTest() { return home; }
    AssistantView& assistForTest() { return assist; }
    void showForTest (int m)
    {
        showHome (m == -2);
        if (m == -1)
            showAssistant (true);
        else if (m >= 0)
            select (m);
    }

private:
    void timerCallback() override { tick(); }
    void setUpTitleBar();
    void setUpDetails();
    void select (int module);
    void rebuild(); // the controls for the selected module and band
    void showAssistant (bool);
    void showHome (bool);
    void showModuleControls (bool);

    void layout() override;
    void draw (juce::Graphics&) override;
    void showPreset();
    void saveSnapshot();

    MaxQProcessor& p;
    ViewData data;
    juce::TooltipWindow tips { this, 600 };
    Chain chain;
    Display display;
    Levels levels;
    AssistantView assist;
    Home home;

    juce::TextButton assistBtn { "Master Assistant" }, viewBtn { "Show details" }, shotBtn { "Snapshot" };
    ui::PresetBar presets;

    juce::OwnedArray<Control> controls;
    std::unique_ptr<Control> inputGain, outputGain, gainMatch, bypass, dither;
    juce::OwnedArray<juce::TextButton> bandBtns;
    juce::Label hint;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MaxQEditor)
};
