#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <set>
#include <complex>
#include "PluginProcessor.h"

// Toda la interfaz se dibuja en las coordenadas de la imagen original (1672 x 941) y se escala.
class View : public juce::Component, private juce::Timer {
public:
    explicit View(EqPercProcessor&);
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    struct Knob { juce::String id; juce::Point<float> c; float r; juce::Rectangle<float> box; };
    struct Btn { juce::Rectangle<float> area; std::function<void()> action; };

    EqPercProcessor& proc;
    juce::Image bg, icons;
    juce::TextEditor entry;
    std::unique_ptr<juce::FileChooser> chooser;
    std::vector<Knob> knobs;
    std::vector<Btn> buttons;     // zonas clicables, reconstruidas en cada paint
    std::set<int> selection;
    int sel = -1, dragBand = -1;
    juce::String dragParam, entryParam, presetName{"Drums Default"};
    int presetIndex = 0;
    float dragStart = 0;
    struct Start { int band; float f, g; };
    std::vector<Start> starts;
    juce::ValueTree other;
    bool slotB = false, showSettings = false;
    std::vector<float> specPre, specPost, hold{0, 0};
    std::vector<float> wave = std::vector<float>(4096, 0.0f);
    float level[2] = {0, 0};

    juce::RangedAudioParameter* par(const juce::String& id) const { return proc.apvts.getParameter(id); }
    void set(const juce::String& id, float v);
    int opt(const char* n, int def) const { return (int) proc.apvts.state.getProperty(n, def); }
    void setOpt(const char* n, int v) { proc.apvts.state.setProperty(n, v, nullptr); }
    float fmax() const { const int m[3] = {20000, 33600, 40000}; return (float) m[opt("fmax", 1)]; }
    float dbRange() const { const int m[4] = {6, 12, 18, 24}; return (float) m[opt("range", 1)]; }
    float xOf(double f) const { return 128.0f + 1256.0f * (float) (std::log(f / 20.0) / std::log(fmax() / 20.0)); }
    double fOf(float x) const { return 20.0 * std::pow(fmax() / 20.0, (x - 128.0f) / 1256.0f); }
    float yOf(double db) const { return 402.0f - (float) db / dbRange() * 157.0f; }
    double dbOf(float y) const { return (402.0f - y) / 157.0f * dbRange(); }
    juce::Point<float> node(int i) const;
    bool used(int i) const { return proc.value(bandId(i, "on")) > 0.5f; }
    juce::Colour colour(int i) const;

    void timerCallback() override;
    void spectrum(const Ring&, std::vector<float>&);
    void paintGraph(juce::Graphics&);
    void paintControls(juce::Graphics&);
    void paintKnob(juce::Graphics&, const Knob&);
    void button(juce::Graphics&, juce::Rectangle<float>, const juce::String&, bool lit, std::function<void()>, float font = 14);
    void addBand(float f, float g, int type);
    void removeBand(int);
    void duplicateBand(int);
    void bandMenu(int);
    void choose(const juce::String& id);
    void applyPreset(int);
    void presetMenu(int cat);
    void resetAll();
    void savePreset();
    void loadPreset();
    void loadFile(const juce::File&);
    static juce::File userDir();
};

class EqPercEditor : public juce::AudioProcessorEditor {
public:
    explicit EqPercEditor(EqPercProcessor&);
    void resized() override { view.setTransform(juce::AffineTransform::scale((float) getWidth() / 1672.0f)); }
private:
    View view;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(EqPercEditor)
};
