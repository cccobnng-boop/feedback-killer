#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "FeedbackSuppressor.h"

class Editor : public juce::AudioProcessorEditor, private juce::Timer {
    using APVTS = juce::AudioProcessorValueTreeState;
public:
    Editor(juce::AudioProcessor& p, APVTS& state, FeedbackSuppressor& d) : AudioProcessorEditor(p), dsp(d) {
        const char* ids[4] = { "sens", "depth", "q", "release" };
        const char* names[4] = { "Sensitivity (%)", "Max Cut (dB)", "Notch Q", "Release (s)" };
        for (int i = 0; i < 4; ++i) {
            knobs[i].setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
            knobs[i].setTextBoxStyle(juce::Slider::TextBoxBelow, false, 70, 18);
            addAndMakeVisible(knobs[i]);
            links[i] = std::make_unique<APVTS::SliderAttachment>(state, ids[i], knobs[i]);
            knobs[i].setNumDecimalPlacesToDisplay(0);
            knobs[i].updateText();
            labels[i].setText(names[i], juce::dontSendNotification);
            labels[i].setJustificationType(juce::Justification::centred);
            addAndMakeVisible(labels[i]);
        }
        const char* bids[2] = { "hold", "clear" };
        const char* bnames[2] = { "HOLD", "CLEAR" };
        for (int i = 0; i < 2; ++i) {
            buttons[i].setButtonText(bnames[i]);
            buttons[i].setClickingTogglesState(true);
            buttons[i].setColour(juce::TextButton::buttonOnColourId, juce::Colours::darkorange);
            addAndMakeVisible(buttons[i]);
            blinks[i] = std::make_unique<APVTS::ButtonAttachment>(state, bids[i], buttons[i]);
        }
        // CLEAR는 순간 버튼: 잠깐 켜졌다가 자동으로 꺼짐
        buttons[1].onStateChange = [this] { if (buttons[1].getToggleState() && clearTicks == 0) clearTicks = 8; };
        setSize(760, 520);
        startTimerHz(30);
    }
    void resized() override {
        auto area = getLocalBounds().reduced(12);
        auto bottom = area.removeFromBottom(110);
        list = area.removeFromBottom(50);
        graph = area.toFloat();
        for (int i = 0; i < 4; ++i) {
            auto c = bottom.removeFromLeft(155);
            labels[i].setBounds(c.removeFromTop(20));
            knobs[i].setBounds(c);
        }
        buttons[0].setBounds(bottom.removeFromTop(55).reduced(4));
        buttons[1].setBounds(bottom.reduced(4));
    }
    void paint(juce::Graphics& g) override {
        g.fillAll(juce::Colour(0xff15181d));
        g.setColour(juce::Colour(0xff0b0d10));
        g.fillRect(graph);
        auto xOf = [this](float f) { return graph.getX() + graph.getWidth() * std::log(f / 40.0f) / std::log(400.0f); };
        auto yOf = [this](float db) { return juce::jmap(juce::jlimit(-90.0f, 6.0f, db), 6.0f, -90.0f, graph.getY(), graph.getBottom()); };
        g.setFont(12.0f);
        for (float f : { 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f }) {
            g.setColour(juce::Colours::white.withAlpha(0.12f));
            g.drawVerticalLine((int) xOf(f), graph.getY(), graph.getBottom());
            g.setColour(juce::Colours::grey);
            g.drawText(f < 1000 ? juce::String((int) f) : juce::String((int) f / 1000) + "k",
                       (int) xOf(f) + 3, (int) graph.getBottom() - 16, 40, 14, juce::Justification::left);
        }
        for (float db : { 0.0f, -20.0f, -40.0f, -60.0f, -80.0f }) {
            g.setColour(juce::Colours::white.withAlpha(0.08f));
            g.drawHorizontalLine((int) yOf(db), graph.getX(), graph.getRight());
            g.setColour(juce::Colours::grey);
            g.drawText(juce::String((int) db), (int) graph.getX() + 3, (int) yOf(db) - 14, 30, 14, juce::Justification::left);
        }
        juce::Path path;
        for (int b = 0; b < FeedbackSuppressor::kBands; ++b) {
            juce::Point<float> pt(xOf(FeedbackSuppressor::bandFreq((float) b)), yOf(dsp.spectrum[b].load()));
            if (b == 0) path.startNewSubPath(pt); else path.lineTo(pt);
        }
        g.setColour(juce::Colours::aqua);
        g.strokePath(path, juce::PathStrokeType(1.5f));
        juce::String text;
        int count = 0;
        for (int k = 0; k < FeedbackSuppressor::kNotches; ++k) {
            const float f = dsp.view[k].freq, depth = dsp.view[k].depth;
            if (f < 40.0f) continue;
            const float x = xOf(f);
            g.setColour(juce::Colours::orangered);
            g.fillRect(x - 1.0f, graph.getY(), 2.0f, graph.getHeight() * depth / 40.0f);  // 길이 = 감쇠량
            g.drawText(juce::String(++count), (int) x + 3, (int) graph.getY() + 2 + (count % 3) * 14, 24, 14, juce::Justification::left);
            text << count << ": " << juce::roundToInt(f) << " Hz -" << juce::String(depth, 1) << " dB    ";
        }
        g.setColour(juce::Colours::white);
        g.setFont(13.0f);
        g.drawFittedText(count ? text : juce::String("No feedback detected"), list, juce::Justification::centredLeft, 3);
    }
private:
    void timerCallback() override {
        if (clearTicks > 0 && --clearTicks == 0) buttons[1].setToggleState(false, juce::sendNotificationSync);
        repaint();
    }
    FeedbackSuppressor& dsp;
    juce::Slider knobs[4];
    juce::Label labels[4];
    juce::TextButton buttons[2];
    std::unique_ptr<APVTS::SliderAttachment> links[4];
    std::unique_ptr<APVTS::ButtonAttachment> blinks[2];
    juce::Rectangle<float> graph;
    juce::Rectangle<int> list;
    int clearTicks = 0;
};
