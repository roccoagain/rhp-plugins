#include "PluginProcessor.h"
#include "PluginEditor.h"

TelemetryProcessor::TelemetryProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)) {}
bool TelemetryProcessor::isBusesLayoutSupported(const BusesLayout &b) const {
    const auto out = b.getMainOutputChannelSet();
    return out == b.getMainInputChannelSet() &&
           (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo());
}
// Hosts call this (and reset) whenever they like, often on every play. The reading belongs to the user, so it is only
// lost when the sample rate changes.
void TelemetryProcessor::prepareToPlay(double rate, int) {
    if (juce::exactlyEqual(rate, preparedRate))
        return;
    preparedRate = rate;
    meter.prepare(rate);
}
void TelemetryProcessor::processBlock(juce::AudioBuffer<float> &b, juce::MidiBuffer &) {
    juce::ScopedNoDenormals noDenormals;
    const int chans = std::min(getMainBusNumInputChannels(), b.getNumChannels());
    if (chans > 0 && preparedRate > 0)
        meter.process(b.getReadPointer(0), chans > 1 ? b.getReadPointer(1) : nullptr, b.getNumSamples());
}
juce::AudioProcessorEditor *TelemetryProcessor::createEditor() { return new TelemetryEditor(*this); }
juce::AudioProcessor *JUCE_CALLTYPE createPluginFilter() { return new TelemetryProcessor(); }
