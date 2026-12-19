#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "GateProcessor.h"
#include "PsyUI.h"

class PsyGateEditor : public juce::AudioProcessorEditor
{
public:
    explicit PsyGateEditor (PsyGateProcessor&);
    ~PsyGateEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    PsyGateProcessor& proc;
    psyui::PsyLookAndFeel laf;           // must outlive the child components
    juce::Image background;
    juce::OwnedArray<juce::Component> parts;
    juce::Component* patternBar = nullptr;
    juce::Component* grid = nullptr;
    juce::Component* panels[3] = { nullptr, nullptr, nullptr };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PsyGateEditor)
};
