#include "PluginProcessor.h"
#include "PluginEditor.h"

TelemetryProcessor::TelemetryProcessor() : Basic("Telemetry"), Thread("Telemetry analyser") {}
// Hosts call this (and reset) whenever they like, often on every play. The reading belongs to the user, so it is only
// lost when the sample rate changes.
void TelemetryProcessor::prepareToPlay(double rate, int) {
    if (!juce::exactlyEqual(rate, preparedRate)) {
        stopThread(2000);
        preparedRate = rate;
        meter.prepare(rate);
        analyser.prepare(rate);
    }
    if (!isThreadRunning())
        startThread(Priority::low);
}
void TelemetryProcessor::run() {
    while (!threadShouldExit()) {
        analyser.work();
        wait(50);
    }
}
void TelemetryProcessor::processBlock(juce::AudioBuffer<float> &b, juce::MidiBuffer &) {
    juce::ScopedNoDenormals noDenormals;
    const int chans = std::min(getMainBusNumInputChannels(), b.getNumChannels());
    if (chans <= 0 || preparedRate <= 0)
        return;
    const float *left = b.getReadPointer(0), *right = chans > 1 ? b.getReadPointer(1) : nullptr;
    meter.process(left, right, b.getNumSamples());
    analyser.push(left, right, b.getNumSamples());
    // An offline render runs faster than the background thread, and nothing is waiting for it, so keep up here.
    if (isNonRealtime())
        analyser.work();
}
juce::AudioProcessorEditor *TelemetryProcessor::createEditor() { return new TelemetryEditor(*this); }
juce::AudioProcessor *JUCE_CALLTYPE createPluginFilter() { return new TelemetryProcessor(); }
