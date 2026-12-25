#include "PluginProcessor.h"
#include "PluginEditor.h"

static const char* kBandNames[14] = {"on","byp","type","freq","gain","q","slope","place","dyn","thr","atk","rel","range","ratio"};

static juce::AudioProcessorValueTreeState::ParameterLayout layout() {
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout p;
    auto num = [&p](const String& id, const String& name, float lo, float hi, float centre, float def, const String& unit) {
        NormalisableRange<float> r(lo, hi);
        if (centre > 0) r.setSkewForCentre(centre);
        p.add(std::make_unique<AudioParameterFloat>(ParameterID{id, 1}, name, r, def,
            AudioParameterFloatAttributes()
              .withStringFromValueFunction([unit](float v, int) {
                  if (unit == "Hz") return v >= 1000 ? String(v / 1000, 2) + " kHz" : String(roundToInt(v)) + " Hz";
                  if (unit == "dB") return (v > 0.05f ? "+" : "") + String(v, 1) + " dB";
                  if (unit == "%")  return String(roundToInt(v)) + "%";
                  return String(v, 2) + (unit.isEmpty() ? "" : " " + unit); })
              .withValueFromStringFunction([](const String& s) {
                  return s.getFloatValue() * (s.containsIgnoreCase("k") ? 1000.0f : 1.0f); })));
    };
    auto toggle = [&p](const String& id, const String& name, bool def) {
        p.add(std::make_unique<AudioParameterBool>(ParameterID{id, 1}, name, def)); };
    auto choice = [&p](const String& id, const String& name, StringArray c, int def) {
        p.add(std::make_unique<AudioParameterChoice>(ParameterID{id, 1}, name, c, def)); };

    for (int i = 0; i < eq::kBands; ++i) {
        const String n = "Band " + String(i + 1) + " ";
        toggle(bandId(i, "on"), n + "On", false);
        toggle(bandId(i, "byp"), n + "Bypass", false);
        choice(bandId(i, "type"), n + "Type", {"Bell","Low Shelf","High Shelf","Low Cut","High Cut","Notch","Band Pass","Tilt Shelf","All Pass","Flat Tilt"}, 0);
        num(bandId(i, "freq"), n + "Freq", 10, 40000, 700, 1000, "Hz");
        num(bandId(i, "gain"), n + "Gain", -24, 24, 0, 0, "dB");
        num(bandId(i, "q"), n + "Q", 0.1f, 30, 1.4f, 0.71f, "");
        choice(bandId(i, "slope"), n + "Slope", {"6 dB/oct","12 dB/oct","18 dB/oct","24 dB/oct","36 dB/oct","48 dB/oct","72 dB/oct","96 dB/oct"}, 1);
        choice(bandId(i, "place"), n + "Channel", {"Stereo","Left","Right","Mid","Side"}, 0);
        toggle(bandId(i, "dyn"), n + "Dynamic", false);
        num(bandId(i, "thr"), n + "Threshold", -60, 0, 0, -24, "dB");
        num(bandId(i, "atk"), n + "Attack", 0.1f, 200, 15, 10, "ms");
        num(bandId(i, "rel"), n + "Release", 5, 1000, 150, 120, "ms");
        num(bandId(i, "range"), n + "Range", -24, 24, 0, -6, "dB");
        num(bandId(i, "ratio"), n + "Ratio", 1, 20, 4, 4, ":1");
    }
    num("input", "Input Gain", -24, 24, 0, 0, "dB");
    num("output", "Output Gain", -24, 24, 0, 0, "dB");
    num("mix", "Mix", 0, 100, 0, 100, "%");
    num("lowcut", "Low Cut", 20, 2000, 200, 20, "Hz");
    num("highcut", "High Cut", 200, 20000, 4000, 20000, "Hz");
    toggle("phase", "Phase Invert", false);
    toggle("mono", "Mono", false);
    toggle("bypass", "Bypass", false);
    choice("os", "Oversampling", {"Off", "2x", "4x"}, 0);
    return p;
}

EqPercProcessor::EqPercProcessor()
    : AudioProcessor(BusesProperties().withInput("Input", juce::AudioChannelSet::stereo(), true)
                                      .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, &undo, "EQPERC", layout()) {
    for (int i = 0; i < eq::kBands; ++i) {
        for (int k = 0; k < 14; ++k) ptr[(size_t) i].v[k] = apvts.getRawParameterValue(bandId(i, kBandNames[k]));
    }
}

eq::Settings EqPercProcessor::bandSettings(int i) const {
    const auto& v = ptr[(size_t) i].v;
    eq::Settings s;
    s.on = v[0]->load() > 0.5f && v[1]->load() < 0.5f;
    s.type = (int) v[2]->load(); s.freq = v[3]->load(); s.gain = v[4]->load(); s.q = v[5]->load();
    s.slope = (int) v[6]->load(); s.place = (int) v[7]->load(); s.dyn = v[8]->load() > 0.5f;
    s.thresh = v[9]->load(); s.attack = v[10]->load(); s.release = v[11]->load(); s.range = v[12]->load(); s.ratio = v[13]->load();
    return s;
}

bool EqPercProcessor::isBusesLayoutSupported(const BusesLayout& l) const {
    const auto out = l.getMainOutputChannelSet();
    return out == l.getMainInputChannelSet()
        && (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo());
}

void EqPercProcessor::setRate(int mode) {
    osMode = mode;
    rate = baseRate * (1 << mode);
    for (auto& b : bands) b.prepare(rate);
    lowCut.prepare(rate); highCut.prepare(rate); soloFilter.reset();
    if (mode > 0) os[mode - 1]->reset();
}

void EqPercProcessor::prepareToPlay(double sr, int block) {
    baseRate = sr;
    blockSize = juce::jmax(block, 32);
    scratch.setSize(2, blockSize);
    for (int i = 0; i < 2; ++i) {
        os[i] = std::make_unique<juce::dsp::Oversampling<float>>(2, (size_t) i + 1,
                    juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, true);
        os[i]->initProcessing((size_t) blockSize);
    }
    setRate((int) value("os"));
    handleAsyncUpdate();
}

void EqPercProcessor::handleAsyncUpdate() {
    const int m = (int) value("os");
    setLatencySamples(m > 0 && os[m - 1] ? juce::roundToInt(os[m - 1]->getLatencyInSamples()) : 0);
}

// Cadena: entrada -> bandas -> cortes -> mix -> salida -> fase -> bypass
void EqPercProcessor::run(float* L, float* R, int n) {
    std::array<eq::Settings, eq::kBands> s;
    for (int i = 0; i < eq::kBands; ++i) bands[(size_t) i].target = s[(size_t) i] = bandSettings(i);
    eq::Settings lc; lc.type = eq::LowCut;  lc.freq = value("lowcut");  lc.slope = 3; lc.on = lc.freq > 20.5;
    eq::Settings hc; hc.type = eq::HighCut; hc.freq = value("highcut"); hc.slope = 3; hc.on = hc.freq < 19990;
    lowCut.target = lc; highCut.target = hc;

    const double tIn = juce::Decibels::decibelsToGain((double) value("input"));
    const double tOut = juce::Decibels::decibelsToGain((double) value("output")) * (value("phase") > 0.5f ? -1 : 1);
    const double tMix = value("mix") / 100.0, tAct = value("bypass") > 0.5f ? 0.0 : 1.0;
    const bool mono = value("mono") > 0.5f;
    const int so = solo.load();
    eq::Design sd;
    if (so >= 0) sd = eq::design(eq::BandPass, s[(size_t) so].freq, 0, juce::jmax(1.0, s[(size_t) so].q), 1, rate);
    const double a = 1 - std::exp(-1.0 / (0.01 * rate));

    for (int i = 0; i < n; ++i) {
        inG += a * (tIn - inG); outG += a * (tOut - outG); mix += a * (tMix - mix); active += a * (tAct - active);
        const double rawL = L[i], rawR = R[i];
        double l = rawL * inG, r = rawR * inG;
        if (mono) l = r = 0.5 * (l + r);
        const double dryL = l, dryR = r;
        for (auto& b : bands) b.process(l, r);
        lowCut.process(l, r); highCut.process(l, r);
        if (so >= 0) { l = soloFilter.process(sd, dryL, 0); r = soloFilter.process(sd, dryR, 1); }
        l = (dryL + mix * (l - dryL)) * outG;
        r = (dryR + mix * (r - dryR)) * outG;
        L[i] = (float) (rawL + active * (l - rawL));
        R[i] = (float) (rawR + active * (r - rawR));
    }
    for (int i = 0; i < eq::kBands; ++i) dynDb[(size_t) i] = (float) bands[(size_t) i].dynDb;
}

void EqPercProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    juce::ScopedNoDenormals noDenormals;
    const int mode = (int) value("os");
    if (mode != osMode) { setRate(mode); triggerAsyncUpdate(); }
    const int ch = juce::jmin(2, buffer.getNumChannels());
    if (ch == 0) return;

    for (int start = 0; start < buffer.getNumSamples(); start += blockSize) {
        const int n = juce::jmin(blockSize, buffer.getNumSamples() - start);
        for (int c = 0; c < 2; ++c) scratch.copyFrom(c, 0, buffer, juce::jmin(c, ch - 1), start, n);
        for (int i = 0; i < n; ++i) pre.push(0.5f * (scratch.getSample(0, i) + scratch.getSample(1, i)));

        juce::dsp::AudioBlock<float> block(scratch.getArrayOfWritePointers(), 2, (size_t) n);
        if (mode > 0) {
            auto up = os[mode - 1]->processSamplesUp(block);
            run(up.getChannelPointer(0), up.getChannelPointer(1), (int) up.getNumSamples());
            os[mode - 1]->processSamplesDown(block);
        } else run(scratch.getWritePointer(0), scratch.getWritePointer(1), n);

        for (int c = 0; c < ch; ++c) buffer.copyFrom(c, start, scratch, c, 0, n);
        for (int i = 0; i < n; ++i) post.push(0.5f * (scratch.getSample(0, i) + scratch.getSample(1, i)));
        for (int c = 0; c < 2; ++c) {
            const float m = scratch.getMagnitude(c, 0, n);
            if (m > peakOut[(size_t) c].load()) peakOut[(size_t) c] = m;
            if (m >= 1.0f) clipped = true;
        }
    }
}

void EqPercProcessor::getStateInformation(juce::MemoryBlock& d) {
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary(*xml, d);
}
void EqPercProcessor::setStateInformation(const void* data, int size) {
    if (auto xml = getXmlFromBinary(data, size))
        if (xml->hasTagName(apvts.state.getType())) apvts.replaceState(juce::ValueTree::fromXml(*xml));
}
juce::AudioProcessorEditor* EqPercProcessor::createEditor() { return new EqPercEditor(*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new EqPercProcessor(); }
