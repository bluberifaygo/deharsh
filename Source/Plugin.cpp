#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <array>
#include <atomic>
#include <iterator>
#include "Suppressor.h"

using APVTS = juce::AudioProcessorValueTreeState;
static constexpr int kPoints = 256;

static float pointToHz(int i) { return 20.0f * std::pow(1000.0f, i / float(kPoints - 1)); }

struct Knob { const char* id; const char* name; float min, max, def, skewMid; const char* suffix; };
static const Knob kKnobs[] = {
    { "depth",     "Depth",     0,    100,   30,    50,   " %" },
    { "sharpness", "Sharpness", 0,    100,   40,    50,   " %" },
    { "threshold", "Threshold", 0,    18,    6,     9,    " dB" },
    { "attack",    "Attack",    0.1f, 100,   10,    10,   " ms" },
    { "release",   "Release",   5,    500,   120,   80,   " ms" },
    { "low",       "Low",       20,   2000,  100,   200,  " Hz" },
    { "high",      "High",      1000, 20000, 16000, 6000, " Hz" },
    { "maxcut",    "Max Cut",   1,    24,    4,     6,    " dB" },
    { "ear",       "Ear",       0,    100,   70,    50,   " %" },
    { "mix",       "Mix",       0,    100,   100,   50,   " %" },
    { "output",    "Output",    -18,  18,    0,     0,    " dB" },
};

static constexpr int kNumKnobs = (int) std::size(kKnobs);

static APVTS::ParameterLayout makeLayout() {
    APVTS::ParameterLayout layout;
    for (auto& k : kKnobs) {
        juce::NormalisableRange<float> range(k.min, k.max, 0.1f);
        if (k.min >= 0) range.setSkewForCentre(k.skewMid == 50 && k.max == 100 ? 50.0f : k.skewMid);
        layout.add(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID{ k.id, 1 }, k.name, range, k.def));
    }
    layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{ "delta", 1 }, "Delta", false));
    return layout;
}

class DeHarshProcessor : public juce::AudioProcessor {
public:
    DeHarshProcessor()
        : AudioProcessor(BusesProperties()
              .withInput("Input", juce::AudioChannelSet::stereo(), true)
              .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
          state(*this, nullptr, "state", makeLayout()) {}

    APVTS state;
    std::array<std::atomic<float>, kPoints> curve {};

    bool isBusesLayoutSupported(const BusesLayout& l) const override {
        const auto out = l.getMainOutputChannelSet();
        return out == l.getMainInputChannelSet()
            && (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo());
    }

    void prepareToPlay(double rate, int) override {
        engine.prepare(rate, getTotalNumOutputChannels());
        setLatencySamples(engine.latency());
    }
    void releaseResources() override {}

    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override {
        juce::ScopedNoDenormals noDenormals;
        auto get = [this](const char* id) { return state.getRawParameterValue(id)->load(); };
        auto& s = engine.settings;
        s.depth = get("depth") / 100.0f;
        s.sharpness = get("sharpness") / 100.0f;
        s.threshold = get("threshold");
        s.attackMs = get("attack");
        s.releaseMs = get("release");
        s.lowHz = get("low");
        s.highHz = get("high");
        s.maxCutDb = get("maxcut");
        s.ear = get("ear") / 100.0f;
        s.mix = get("mix") / 100.0f;
        s.outputDb = get("output");
        s.delta = get("delta") > 0.5f;

        engine.process(buffer.getArrayOfWritePointers(), buffer.getNumSamples());

        const auto& cut = engine.reduction();
        const float binHz = (float) getSampleRate() / engine.fftSize();
        for (int i = 0; i < kPoints; ++i) {
            const int a = juce::jlimit(0, (int) cut.size() - 1, (int) (pointToHz(i) / binHz));
            const int b = juce::jlimit(a, (int) cut.size() - 1, (int) (pointToHz(i + 1) / binHz));
            curve[(size_t) i].store(*std::max_element(cut.begin() + a, cut.begin() + b + 1));
        }
    }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "DeHarsh"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& data) override {
        if (auto xml = state.copyState().createXml()) copyXmlToBinary(*xml, data);
    }
    void setStateInformation(const void* data, int size) override {
        if (auto xml = getXmlFromBinary(data, size))
            state.replaceState(juce::ValueTree::fromXml(*xml));
    }

private:
    Suppressor engine;
};

class DeHarshEditor : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit DeHarshEditor(DeHarshProcessor& p) : AudioProcessorEditor(p), proc(p) {
        for (int i = 0; i < kNumKnobs; ++i) {
            auto& s = sliders[(size_t) i];
            s.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
            s.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 74, 18);
            s.setColour(juce::Slider::rotarySliderFillColourId, juce::Colour(0xffffb454));
            s.setTextValueSuffix(kKnobs[i].suffix);
            addAndMakeVisible(s);
            attachments[(size_t) i] = std::make_unique<APVTS::SliderAttachment>(p.state, kKnobs[i].id, s);
            labels[(size_t) i].setText(kKnobs[i].name, juce::dontSendNotification);
            labels[(size_t) i].setJustificationType(juce::Justification::centred);
            addAndMakeVisible(labels[(size_t) i]);
        }
        addAndMakeVisible(delta);
        deltaAttachment = std::make_unique<APVTS::ButtonAttachment>(p.state, "delta", delta);
        setSize(860, 420);
        startTimerHz(30);
    }

    void paint(juce::Graphics& g) override {
        g.fillAll(juce::Colour(0xff15161a));
        g.setColour(juce::Colours::white);
        g.setFont(20.0f);
        g.drawText("DeHarsh", 16, 8, 200, 28, juce::Justification::centredLeft);

        const auto area = graphArea();
        g.setColour(juce::Colour(0xff202228));
        g.fillRoundedRectangle(area, 6.0f);

        juce::Path path;
        path.startNewSubPath(area.getX(), area.getY());
        for (int i = 0; i < kPoints; ++i) {
            const float x = area.getX() + area.getWidth() * i / float(kPoints - 1);
            const float cut = juce::jmin(24.0f, proc.curve[(size_t) i].load());
            path.lineTo(x, area.getY() + area.getHeight() * cut / 24.0f);
        }
        path.lineTo(area.getRight(), area.getY());
        path.closeSubPath();
        g.setColour(juce::Colour(0x88ffb454));
        g.fillPath(path);

        g.setFont(12.0f);
        g.setColour(juce::Colours::grey);
        for (float hz : { 100.0f, 1000.0f, 10000.0f }) {
            const float x = area.getX() + area.getWidth() * std::log(hz / 20.0f) / std::log(1000.0f);
            g.drawVerticalLine((int) x, area.getY(), area.getBottom());
            g.drawText(hz < 1000 ? "100" : hz < 10000 ? "1k" : "10k",
                       (int) x + 4, (int) area.getBottom() - 18, 40, 14, juce::Justification::left);
        }
    }

    void resized() override {
        delta.setBounds(getWidth() - 90, 10, 80, 24);
        const int w = (getWidth() - 20) / kNumKnobs;
        for (int i = 0; i < kNumKnobs; ++i) {
            labels[(size_t) i].setBounds(10 + i * w, 290, w, 20);
            sliders[(size_t) i].setBounds(10 + i * w, 310, w, 96);
        }
    }

private:
    juce::Rectangle<float> graphArea() const { return { 16.0f, 44.0f, getWidth() - 32.0f, 232.0f }; }
    void timerCallback() override { repaint(graphArea().toNearestInt()); }

    DeHarshProcessor& proc;
    std::array<juce::Slider, kNumKnobs> sliders;
    std::array<juce::Label, kNumKnobs> labels;
    std::array<std::unique_ptr<APVTS::SliderAttachment>, kNumKnobs> attachments;
    juce::ToggleButton delta { "Delta" };
    std::unique_ptr<APVTS::ButtonAttachment> deltaAttachment;
};

juce::AudioProcessorEditor* DeHarshProcessor::createEditor() { return new DeHarshEditor(*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new DeHarshProcessor(); }
