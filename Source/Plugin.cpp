#include <juce_audio_processors/juce_audio_processors.h>
#include "FeedbackSuppressor.h"
#include "Editor.h"

class FeedbackKiller : public juce::AudioProcessor {
public:
    FeedbackKiller()
        : AudioProcessor(BusesProperties().withInput("In", juce::AudioChannelSet::stereo())
                                          .withOutput("Out", juce::AudioChannelSet::stereo())),
          params(*this, nullptr, "PARAMS", layout()) {}

    void prepareToPlay(double sr, int) override {
        const juce::SpinLock::ScopedLockType l(lock);
        auto saved = dsp.notches;               // 장치 재시작에도 필터 유지
        dsp.prepare(sr);
        for (auto& nt : saved) { if (nt.freq >= sr * 0.45) nt = {}; nt.depth = 0; }
        dsp.notches = saved;
        dsp.publish();
        setLatencySamples(0);
    }
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& l) const override {
        auto out = l.getMainOutputChannelSet();
        return out == l.getMainInputChannelSet()
            && (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo());
    }
    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override {
        juce::ScopedNoDenormals noDenormals;
        const juce::SpinLock::ScopedTryLockType l(lock);
        if (!l.isLocked()) return;
        auto get = [this](const char* id) { return params.getRawParameterValue(id)->load(); };
        dsp.settings = { get("sens") / 100.0f, get("depth"), get("q"), get("release"), get("hold") > 0.5f };
        const bool clear = get("clear") > 0.5f;
        if (clear && !wasClear) dsp.reset();
        wasClear = clear;
        dsp.process(buffer.getArrayOfWritePointers(), buffer.getNumChannels(), buffer.getNumSamples());
    }
    juce::AudioProcessorEditor* createEditor() override { return new Editor(*this, params, dsp); }
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Feedback Killer"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& data) override {
        auto xml = params.copyState().createXml();
        for (int i = 0; i < FeedbackSuppressor::kNotches; ++i) {   // 오디오 스레드를 막지 않음
            xml->setAttribute("f" + juce::String(i), dsp.view[i].freq.load());
            xml->setAttribute("d" + juce::String(i), dsp.view[i].target.load());
        }
        copyXmlToBinary(*xml, data);
    }
    void setStateInformation(const void* data, int size) override {
        auto xml = getXmlFromBinary(data, size);
        if (xml == nullptr) return;
        params.replaceState(juce::ValueTree::fromXml(*xml));
        const juce::SpinLock::ScopedLockType l(lock);
        for (int i = 0; i < FeedbackSuppressor::kNotches; ++i)
            dsp.notches[i] = { (float) xml->getDoubleAttribute("f" + juce::String(i)),
                               (float) xml->getDoubleAttribute("d" + juce::String(i)), 0, 0 };
        dsp.publish();
    }
private:
    static juce::AudioProcessorValueTreeState::ParameterLayout layout() {
        using F = juce::AudioParameterFloat;
        using B = juce::AudioParameterBool;
        auto id = [](const char* s) { return juce::ParameterID { s, 1 }; };
        return { std::make_unique<F>(id("sens"), "Sensitivity (%)", 0.0f, 100.0f, 50.0f),
                 std::make_unique<F>(id("depth"), "Max Cut (dB)", 6.0f, 30.0f, 18.0f),
                 std::make_unique<F>(id("q"), "Notch Q", 10.0f, 60.0f, 30.0f),
                 std::make_unique<F>(id("release"), "Release (s)", 3.0f, 120.0f, 20.0f),
                 std::make_unique<B>(id("hold"), "Hold Filters", false),
                 std::make_unique<B>(id("clear"), "Clear Filters", false) };
    }
    juce::AudioProcessorValueTreeState params;
    FeedbackSuppressor dsp;
    juce::SpinLock lock;
    bool wasClear = false;
};
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new FeedbackKiller(); }
