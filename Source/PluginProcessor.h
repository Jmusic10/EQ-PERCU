#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include "Eq.h"

inline juce::String bandId(int i, const char* n) { return "b" + juce::String(i) + "_" + n; }

// Historial circular para analizador y forma de onda (audio -> GUI, sin bloqueos)
struct Ring {
    static constexpr int size = 32768;
    std::array<std::atomic<float>, size> data{};
    std::atomic<int> pos{0};
    void push(float v) { const int p = pos.load(); data[(size_t) p].store(v); pos.store((p + 1) % size); }
    void read(float* out, int n) const {
        const int p = pos.load();
        for (int i = 0; i < n; ++i) out[i] = data[(size_t) ((p - n + i + size) % size)].load();
    }
};

class EqPercProcessor : public juce::AudioProcessor, private juce::AsyncUpdater {
public:
    EqPercProcessor();
    ~EqPercProcessor() override { cancelPendingUpdate(); }
    void prepareToPlay(double, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout&) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "EQ Perc"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.2; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;
    juce::AudioProcessorParameter* getBypassParameter() const override { return apvts.getParameter("bypass"); }

    eq::Settings bandSettings(int i) const;
    float value(const juce::String& id) const { return apvts.getRawParameterValue(id)->load(); }
    double dspRate() const { return rate.load(); }

    juce::UndoManager undo;
    juce::AudioProcessorValueTreeState apvts;
    Ring pre, post;
    std::array<std::atomic<float>, eq::kBands> dynDb{};
    std::array<std::atomic<float>, 2> peakOut{};
    std::atomic<int> solo{-1};
    std::atomic<bool> clipped{false};

private:
    struct BandPtrs { std::atomic<float>* v[14]; };
    std::array<BandPtrs, eq::kBands> ptr{};
    std::array<eq::Band, eq::kBands> bands;
    eq::Band lowCut, highCut;
    eq::Filter soloFilter;
    std::unique_ptr<juce::dsp::Oversampling<float>> os[2];
    juce::AudioBuffer<float> scratch;
    std::atomic<double> rate{48000};
    double baseRate = 48000, inG = 1, outG = 1, mix = 1, active = 1;
    int osMode = -1, blockSize = 512;
    void setRate(int mode);
    void run(float* l, float* r, int n);
    void handleAsyncUpdate() override;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(EqPercProcessor)
};
