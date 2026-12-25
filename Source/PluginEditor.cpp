#include "PluginEditor.h"
#include "Presets.h"
#include <BinaryData.h>
using juce::Colour; using juce::String; using Rect = juce::Rectangle<float>;

static const Colour kRed{0xffe3101c};
static juce::Font font(float h, bool bold = true) { return juce::Font(juce::FontOptions(h, bold ? juce::Font::bold : juce::Font::plain)); }

EqPercEditor::EqPercEditor(EqPercProcessor& p) : AudioProcessorEditor(p), view(p) {
    addAndMakeVisible(view);
    view.setBounds(0, 0, 1672, 941);
    setResizable(true, true);
    setResizeLimits(836, 470, 2508, 1412);
    getConstrainer()->setFixedAspectRatio(1672.0 / 941.0);
    setSize(1086, 611);
}

View::View(EqPercProcessor& p) : proc(p) {
    bg = juce::ImageCache::getFromMemory(BinaryData::background_png, BinaryData::background_pngSize);
    icons = juce::ImageCache::getFromMemory(BinaryData::icons_png, BinaryData::icons_pngSize);
    addChildComponent(entry);
    entry.setJustification(juce::Justification::centred);
    entry.onReturnKey = [this] {
        if (auto* q = par(entryParam)) q->setValueNotifyingHost(q->getValueForText(entry.getText()));
        entry.setVisible(false); };
    entry.onEscapeKey = entry.onFocusLost = [this] { entry.setVisible(false); };
    startTimerHz(30);
}

void View::set(const String& id, float v) {
    auto* q = par(id);
    q->setValueNotifyingHost(q->convertTo0to1(v));
}
juce::Point<float> View::node(int i) const {
    const auto s = proc.bandSettings(i);
    const bool hasGain = s.type == eq::Bell || s.type == eq::LowShelf || s.type == eq::HighShelf || s.type == eq::Tilt || s.type == eq::FlatTilt;
    return {xOf(proc.value(bandId(i, "freq"))), yOf(hasGain ? proc.value(bandId(i, "gain")) : 0.0f)};
}
Colour View::colour(int i) const {
    static const juce::uint32 c[8] = {0xffff2b2b,0xffffd21f,0xff1f8fff,0xff2ee62e,0xffe040fb,0xff1fe0d0,0xffff8a1f,0xffff5c9a};
    const Colour base(c[i % 8]);
    const int pal = opt("palette", 0);
    return pal == 1 ? base.withSaturation(0.55f) : pal == 2 ? kRed.withRotatedHue(i * 0.015f).brighter(i % 3 * 0.3f) : base;
}

void View::spectrum(const Ring& ring, std::vector<float>& out) {
    const int order = 11 + opt("fft", 1), n = 1 << order;
    static std::unique_ptr<juce::dsp::FFT> ffts[3];
    auto& fft = ffts[order - 11];
    if (!fft) fft = std::make_unique<juce::dsp::FFT>(order);
    std::vector<float> d((size_t) n * 2, 0.0f);
    ring.read(d.data(), n);
    for (int i = 0; i < n; ++i) d[(size_t) i] *= 0.5f - 0.5f * std::cos(juce::MathConstants<float>::twoPi * i / n);
    fft->performFrequencyOnlyForwardTransform(d.data(), true);
    out.resize((size_t) n / 2, -100.0f);
    const float speeds[3] = {0.12f, 0.3f, 0.65f};
    const float a = speeds[opt("speed", 2)];
    for (int i = 0; i < n / 2; ++i) {
        const float db = juce::Decibels::gainToDecibels(d[(size_t) i] * 4.0f / n, -100.0f);
        out[(size_t) i] += (db > out[(size_t) i] ? a : a * 0.5f) * (db - out[(size_t) i]);
    }
}

void View::timerCallback() {
    if (!juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown()) proc.undo.beginNewTransaction();
    if (opt("analyzer", 1) && !opt("freeze", 0)) { spectrum(proc.pre, specPre); spectrum(proc.post, specPost); }
    for (int c = 0; c < 2; ++c) {
        const float peak = proc.peakOut[(size_t) c].exchange(0.0f);
        level[c] = juce::jmax(peak, level[c] * 0.82f);
        hold[(size_t) c] = juce::jmax(hold[(size_t) c], peak);
    }
    if (sel >= 0 && !used(sel)) sel = -1;
    if (sel < 0) for (int i = 0; i < eq::kBands; ++i) if (used(i)) { sel = i; break; }
    repaint();
}

void View::button(juce::Graphics& g, Rect r, const String& text, bool lit, std::function<void()> action, float h) {
    g.setGradientFill({lit ? kRed.brighter(0.2f) : Colour(0xff2a2a2e), r.getX(), r.getY(),
                       lit ? kRed.darker(0.6f) : Colour(0xff101012), r.getX(), r.getBottom(), false});
    g.fillRoundedRectangle(r, 7.0f);
    g.setColour(lit ? kRed.brighter(0.5f) : Colour(0xff55555c));
    g.drawRoundedRectangle(r, 7.0f, 1.2f);
    g.setColour(juce::Colours::white);
    g.setFont(font(h));
    g.drawFittedText(text, r.toNearestInt(), juce::Justification::centred, 1);
    buttons.push_back({r, std::move(action)});
}

void View::paint(juce::Graphics& g) {
    buttons.clear(); knobs.clear();
    g.drawImage(bg, Rect(0, 0, 1672, 941));
    paintGraph(g);
    paintControls(g);

    // Zonas sobre los botones de la imagen
    buttons.push_back({{722, 42, 46, 40}, [this] { applyPreset(presetIndex - 1); }});
    buttons.push_back({{1044, 42, 46, 40}, [this] { applyPreset(presetIndex + 1); }});
    buttons.push_back({{770, 42, 272, 40}, [this] { presetMenu(-1); }});
    buttons.push_back({{1404, 20, 48, 60}, [this] { savePreset(); }});
    buttons.push_back({{1468, 20, 48, 60}, [this] { loadPreset(); }});
    buttons.push_back({{1532, 20, 50, 60}, [this] { showSettings = !showSettings; }});
    buttons.push_back({{1600, 24, 52, 54}, [this] { set("bypass", proc.value("bypass") > 0.5f ? 0.0f : 1.0f); }});
    g.setColour(juce::Colours::white); g.setFont(font(26));
    g.drawFittedText(presetName, 772, 44, 268, 36, juce::Justification::centred, 1);
    if (proc.value("bypass") > 0.5f) {     // apagado: botón gris y gráfico atenuado
        g.setColour(Colour(0xc0000000)); g.fillEllipse(1602, 26, 48, 48);
        g.fillRect(20, 215, 1366, 392);
        g.setColour(juce::Colours::grey); g.setFont(font(34));
        g.drawText("BYPASS", 20, 215, 1366, 392, juce::Justification::centred);
    }

    // Panel de presets
    static const char* cats[8] = {"Drums Default","Kick Drum","Toms","Snare","Percusión Menor","Shaker & Clap","Tambourine","User Preset"};
    for (int i = 0; i < 8; ++i) {
        const Rect row(1411, 258.0f + i * 43.5f, 228, 43);
        const bool lit = i < 7 ? kPresets[presetIndex].cat == i && presetName == kPresets[presetIndex].name : false;
        if (lit) { g.setColour(kRed.darker(0.35f)); g.fillRoundedRectangle(row, 6); }
        g.drawImage(icons, 1422, (int) row.getY(), 52, 44, 0, 44 * i, 52, 44);
        g.setColour(juce::Colours::white); g.setFont(font(17));
        g.drawFittedText(String::fromUTF8(cats[i]), 1488, (int) row.getY(), 150, 43, juce::Justification::centredLeft, 1);
        buttons.push_back({row, [this, i] { presetMenu(i); }});
    }

    if (showSettings) {
        const Rect panel(960, 100, 420, 470);
        buttons.push_back({panel, [] {}});
        g.setColour(Colour(0xf5121214)); g.fillRoundedRectangle(panel, 14);
        g.setColour(kRed); g.drawRoundedRectangle(panel, 14, 2);
        g.setColour(juce::Colours::white); g.setFont(font(22));
        g.drawText("SETTINGS", 960, 108, 420, 30, juce::Justification::centred);
        float y = 148;
        auto row = [&](const String& label, const String& val, std::function<void()> f) {
            g.setColour(juce::Colours::white); g.setFont(font(16, false));
            g.drawText(label, 980, (int) y, 190, 30, juce::Justification::centredLeft);
            button(g, {1180, y, 180, 30}, val, false, std::move(f));
            y += 37;
        };
        auto cycle = [&](const String& label, const char* key, int def, juce::StringArray v) {
            row(label, v[opt(key, def)], [this, key, def, n = v.size()] { setOpt(key, (opt(key, def) + 1) % n); });
        };
        row(String::fromUTF8("Tamaño de ventana"), String(juce::roundToInt(getParentComponent()->getWidth() / 16.72)) + " %", [this] {
            auto* e = getParentComponent(); const int w = e->getWidth();
            const int next = w < 1000 ? 1086 : w < 1200 ? 1337 : w < 1500 ? 1672 : 836;
            e->setSize(next, juce::roundToInt(next * 941.0 / 1672.0)); });
        cycle("Rango de frecuencia", "fmax", 1, {"20 kHz", "33.6 kHz", "40 kHz"});
        cycle("Rango de dB", "range", 1, {String::fromUTF8("±6 dB"), String::fromUTF8("±12 dB"), String::fromUTF8("±18 dB"), String::fromUTF8("±24 dB")});
        cycle(String::fromUTF8("Resolución FFT"), "fft", 1, {"2048", "4096", "8192"});
        cycle("Velocidad analizador", "speed", 2, {"Slow", "Medium", "Fast"});
        cycle("Colores de bandas", "palette", 0, {"Original", "Suaves", "Rojos"});
        cycle("Brillo", "bright", 0, {"100 %", "85 %", "70 %"});
        cycle("Curvas individuales", "curves", 1, {"Ocultas", "Visibles"});
        const int os = (int) proc.value("os");
        row("Oversampling", par("os")->getCurrentValueAsText(), [this, os] { set("os", (float) ((os + 1) % 3)); });
        const bool mono = proc.value("mono") > 0.5f;
        row("Salida", mono ? "Mono" : "Stereo", [this, mono] { set("mono", mono ? 0.0f : 1.0f); });
        row(String::fromUTF8("Configuración"), "Restaurar", [this] {
            for (auto* k : {"fmax","range","fft","speed","palette","bright","curves","analyzer","prepost","wave","freeze"})
                proc.apvts.state.removeProperty(k, nullptr); });
    }
    if (const int b = opt("bright", 0)) g.fillAll(juce::Colours::black.withAlpha(0.15f * b));
}

void View::paintGraph(juce::Graphics& g) {
    const Rect plot(110, 215, 1274, 367);
    const float range = dbRange();
    g.setFont(font(15));
    for (int i = -4; i <= 4; ++i) {
        const float db = range * i / 4.0f, y = yOf(db);
        g.setColour(Colour(i == 0 ? 0xffb8b8c0 : 0xff303036));
        g.drawHorizontalLine((int) y, 110, 1384);
        g.setColour(juce::Colours::white);
        g.drawText((i > 0 ? "+" : "") + String(db, std::fmod(std::abs(db), 1.0f) > 0 ? 1 : 0) + " dB", 30, (int) y - 9, 72, 18, juce::Justification::centredRight);
    }
    for (double dec = 10; dec <= 10000; dec *= 10)
        for (int m = 2; m <= 10; ++m) {
            const double f = dec * m;
            if (f >= 20 && f <= fmax()) { g.setColour(Colour(0xff29292e)); g.drawVerticalLine((int) xOf(f), 215, 575); }
        }
    for (int f : {20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000}) {
        g.setColour(juce::Colours::white);
        g.drawText(f >= 1000 ? String(f / 1000) + "k" : String(f), (int) xOf(f) - 25, 584, 50, 18, juce::Justification::centred);
    }

    {
        juce::Graphics::ScopedSaveState save(g);
        g.reduceClipRegion(plot.toNearestInt());
        const bool analyzer = opt("analyzer", 1) != 0;
        auto spec = [&](const std::vector<float>& s, Colour c) {
            if (s.empty()) return;
            const double binHz = proc.getSampleRate() / (s.size() * 2.0);
            juce::Path path; path.startNewSubPath(110, 582);
            for (float x = 128; x <= 1384; x += 2) {
                const double b0 = fOf(x) / binHz, b1 = fOf(x + 2) / binHz;
                if (b0 >= s.size() - 1) break;
                float v = s[(size_t) b0] + (float) (b0 - (int) b0) * (s[(size_t) b0 + 1] - s[(size_t) b0]);
                for (int b = (int) b0 + 1; b < (int) b1 && b < (int) s.size(); ++b) v = juce::jmax(v, s[(size_t) b]);
                path.lineTo(x, juce::jmap(juce::jlimit(-90.0f, 0.0f, v), -90.0f, 0.0f, 580.0f, 250.0f));
            }
            path.lineTo(path.getCurrentPosition().x, 582);
            g.setGradientFill({c.withAlpha(0.45f), 0, 300, c.withAlpha(0.02f), 0, 580, false});
            g.fillPath(path);
            g.setColour(c.withAlpha(0.8f)); g.strokePath(path, juce::PathStrokeType(1.3f));
        };
        // Pre/Post OFF = solo entrada; ON = entrada (gris) y salida (rojo)
        if (analyzer) { spec(specPre, Colour(0xff9a9aa0)); if (opt("prepost", 0)) spec(specPost, Colour(0xffff5560)); }

        if (opt("wave", 1)) {      // forma de onda real de la salida (~85 ms a 48 kHz)
            if (opt("freeze", 0) == 0) proc.post.read(wave.data(), 4096);
            juce::Path path;
            for (int i = 0; i < 640; ++i) {
                float lo = 0, hi = 0;
                for (int k = i * 32 / 5; k < (i + 1) * 32 / 5; ++k) { lo = juce::jmin(lo, wave[(size_t) k]); hi = juce::jmax(hi, wave[(size_t) k]); }
                const float x = 110.0f + i * 2.0f;
                path.startNewSubPath(x, 520 - juce::jlimit(-1.0f, 1.0f, hi) * 55);
                path.lineTo(x, 521 - juce::jlimit(-1.0f, 1.0f, lo) * 55);
            }
            g.setColour(Colour(0x6655d8ff)); g.strokePath(path, juce::PathStrokeType(1.2f));
        }

        const double fs = proc.dspRate();
        std::vector<std::complex<double>> total;
        std::vector<float> xs;
        for (float x = 110; x <= 1384; x += 3) { xs.push_back(x); total.push_back(1.0); }
        auto curve = [&](eq::Settings s, Colour c, bool draw) {
            const auto d = eq::design(s.type, s.freq, s.gain, s.q, s.slope, fs);
            juce::Path line;
            for (size_t i = 0; i < xs.size(); ++i) {
                const auto h = eq::response(d, fOf(xs[i]), fs);
                total[i] *= h;
                const float y = yOf(juce::Decibels::gainToDecibels(std::abs(h), -100.0));
                if (i == 0) line.startNewSubPath(xs[i], y); else line.lineTo(xs[i], y);
            }
            if (!draw) return;
            juce::Path fill(line); fill.lineTo(xs.back(), yOf(0)); fill.lineTo(xs.front(), yOf(0)); fill.closeSubPath();
            g.setColour(c.withAlpha(0.25f)); g.fillPath(fill);
            g.setColour(c); g.strokePath(line, juce::PathStrokeType(2.0f));
        };
        for (int i = 0; i < eq::kBands; ++i) {
            auto s = proc.bandSettings(i);
            if (!s.on) continue;
            s.gain += proc.dynDb[(size_t) i].load();
            curve(s, colour(i), opt("curves", 1) != 0);
        }
        eq::Settings s; s.type = eq::LowCut; s.slope = 3; s.freq = proc.value("lowcut");
        if (s.freq > 20.5) curve(s, kRed, false);
        s.type = eq::HighCut; s.freq = proc.value("highcut");
        if (s.freq < 19990) curve(s, kRed, false);
        juce::Path sum;
        for (size_t i = 0; i < xs.size(); ++i) {
            const float y = yOf(juce::Decibels::gainToDecibels(std::abs(total[i]), -100.0));
            if (i == 0) sum.startNewSubPath(xs[i], y); else sum.lineTo(xs[i], y);
        }
        g.setColour(juce::Colours::white); g.strokePath(sum, juce::PathStrokeType(2.6f));
    }

    for (int i = 0; i < eq::kBands; ++i) {
        if (!used(i)) continue;
        const auto p = node(i);
        const bool on = proc.value(bandId(i, "byp")) < 0.5f;
        if (selection.count(i) || i == sel) { g.setColour(colour(i).withAlpha(0.35f)); g.fillEllipse(p.x - 20, p.y - 20, 40, 40); }
        if (std::abs(proc.dynDb[(size_t) i].load()) > 0.1f) { g.setColour(juce::Colours::white); g.drawEllipse(p.x - 18, p.y - 18, 36, 36, 2); }
        g.setColour(on ? colour(i) : Colour(0xff555555)); g.fillEllipse(p.x - 12, p.y - 12, 24, 24);
        g.setColour(juce::Colours::white); g.drawEllipse(p.x - 12, p.y - 12, 24, 24, 3);
    }

    // Barra de herramientas
    float x = 690;
    auto tool = [&](const String& t, float w, bool lit, std::function<void()> f) {
        button(g, {x, 196, w, 19}, t, lit, std::move(f), 12); x += w + 5; };
    tool("Undo", 52, false, [this] { proc.undo.undo(); });
    tool("Redo", 52, false, [this] { proc.undo.redo(); });
    tool(slotB ? "A / [B]" : "[A] / B", 62, false, [this] {
        const auto now = proc.apvts.copyState();
        if (other.isValid()) proc.apvts.replaceState(other.createCopy());
        other = now; slotB = !slotB; });
    tool("Copy", 52, false, [this] { if (auto x1 = proc.apvts.copyState().createXml()) juce::SystemClipboard::copyTextToClipboard(x1->toString()); });
    tool("Paste", 52, false, [this] {
        if (auto x1 = juce::parseXML(juce::SystemClipboard::getTextFromClipboard()))
            if (x1->hasTagName("EQPERC")) proc.apvts.replaceState(juce::ValueTree::fromXml(*x1)); });
    tool("Reset", 52, false, [this] { resetAll(); });
    tool("Restaurar preset", 115, false, [this] { applyPreset(presetIndex); });
    tool("Wave", 52, opt("wave", 1) != 0, [this] { setOpt("wave", !opt("wave", 1)); });
    tool("Freeze", 58, opt("freeze", 0) != 0, [this] { setOpt("freeze", !opt("freeze", 0)); });

    if (sel >= 0) {
        const auto s = proc.bandSettings(sel);
        g.setColour(colour(sel)); g.setFont(font(15));
        g.drawText("Banda " + String(sel + 1) + "  |  " + par(bandId(sel, "freq"))->getCurrentValueAsText() + "  |  "
                   + par(bandId(sel, "gain"))->getCurrentValueAsText() + "  |  Q " + par(bandId(sel, "q"))->getCurrentValueAsText(),
                   125, 196, 420, 19, juce::Justification::centredLeft);
        button(g, {550, 196, 90, 19}, "Dynamic", s.dyn, [this, s] { set(bandId(sel, "dyn"), s.dyn ? 0.0f : 1.0f); }, 12);
        if (s.dyn) {
            g.setColour(Colour(0xe0101012)); g.fillRoundedRectangle(880, 472, 496, 106, 10);
            const char* ids[5] = {"thr", "range", "ratio", "atk", "rel"};
            const char* names[5] = {"Threshold", "Range", "Ratio", "Attack", "Release"};
            for (int i = 0; i < 5; ++i) {
                const float cx = 930.0f + i * 99;
                g.setColour(juce::Colours::white); g.setFont(font(13));
                g.drawText(names[i], (int) cx - 45, 475, 90, 16, juce::Justification::centred);
                knobs.push_back({bandId(sel, ids[i]), {cx, 522}, 25, {cx - 43, 554, 86, 20}});
                paintKnob(g, knobs.back());
            }
        }
    }
}

void View::paintKnob(juce::Graphics& g, const Knob& k) {
    auto* q = par(k.id);
    const float v = q->getValue(), a0 = -2.36f, a = a0 + v * 4.72f;
    const auto c = k.c; const float r = k.r;
    auto arc = [&](float to, Colour col, float w) {
        juce::Path p; p.addCentredArc(c.x, c.y, r - 3, r - 3, 0, a0, to, true);
        g.setColour(col); g.strokePath(p, juce::PathStrokeType(w, juce::PathStrokeType::curved, juce::PathStrokeType::rounded)); };
    arc(2.36f, Colour(0xff2b080b), r * 0.14f);
    arc(a, kRed.withAlpha(0.3f), r * 0.26f);
    arc(a, kRed.brighter(0.15f), r * 0.13f);
    auto disc = [&](float rr, Colour top, Colour bottom) {
        g.setGradientFill({top, c.x - rr * 0.5f, c.y - rr, bottom, c.x + rr * 0.3f, c.y + rr, false});
        g.fillEllipse(c.x - rr, c.y - rr, rr * 2, rr * 2); };
    disc(r * 0.77f, Colour(0xff6a6a70), Colour(0xff050506));
    disc(r * 0.64f, Colour(0xff3c3c42), Colour(0xff141416));
    disc(r * 0.45f, Colour(0xff222226), Colour(0xff38383e));
    g.setColour(juce::Colours::white);
    g.drawLine({c.getPointOnCircumference(r * 0.3f, a), c.getPointOnCircumference(r * 0.68f, a)}, 3.0f);
    if (!k.box.isEmpty()) {
        g.setColour(Colour(0xff0b0b0d)); g.fillRoundedRectangle(k.box, k.box.getHeight() / 2);
        g.setColour(Colour(0xff4a4a52)); g.drawRoundedRectangle(k.box, k.box.getHeight() / 2, 1.5f);
        g.setColour(juce::Colours::white); g.setFont(font(juce::jmin(19.0f, k.box.getHeight() * 0.62f)));
        g.drawFittedText(q->getCurrentValueAsText(), k.box.toNearestInt(), juce::Justification::centred, 1);
    }
}

void View::paintControls(juce::Graphics& g) {
    // Panel izquierdo
    auto pill = [&](float y, const char* key, int def) {
        const bool on = opt(key, def) != 0;
        button(g, {178, y, 90, 42}, "", on, [this, key, def] { setOpt(key, !opt(key, def)); });
        g.setColour(on ? juce::Colours::white : Colour(0xff9a9a9a));
        g.fillEllipse(on ? 232.0f : 184.0f, y + 6, 30, 30);
        g.setColour(juce::Colours::white); g.setFont(font(18));
        g.drawText(on ? "ON" : "OFF", on ? 182 : 214, (int) y, 52, 42, juce::Justification::centred);
    };
    pill(670, "analyzer", 1);
    pill(731, "prepost", 0);
    static const char* speeds[3] = {"Slow", "Medium", "Fast"};
    button(g, {168, 796, 110, 42}, String(speeds[opt("speed", 2)]) + "  v", false, [this] { setOpt("speed", (opt("speed", 2) + 1) % 3); }, 18);

    // Selector de formas: mismo orden que el parámetro "type"
    static const float shape[10][12] = {   // 6 puntos x,y en una caja de 40 x 20
        {0,15,12,15,17,4,23,4,28,15,40,15}, {0,4,10,4,17,8,23,14,30,16,40,16}, {0,16,10,16,17,12,23,6,30,4,40,4},
        {0,20,6,13,12,7,18,5,30,5,40,5}, {0,5,10,5,22,5,28,7,34,13,40,20}, {0,5,14,5,19,18,21,18,26,5,40,5},
        {0,20,10,15,17,4,23,4,30,15,40,20}, {0,16,10,15,17,11,23,9,30,5,40,4}, {0,10,8,4,16,4,24,16,32,16,40,10},
        {0,18,8,15,16,12,24,8,32,5,40,2}};
    const int type = sel >= 0 ? (int) proc.value(bandId(sel, "type")) : -1;
    for (int t = 0; t < 10; ++t) {
        const Rect r(326.0f + t * 65.2f, 635, 64, 45);
        button(g, r, "", t == type, [this, t] { if (sel >= 0) set(bandId(sel, "type"), (float) t); });
        juce::Path p; p.startNewSubPath(r.getX() + 12, r.getY() + 11 + shape[t][1]);
        for (int i = 2; i < 12; i += 2) p.lineTo(r.getX() + 12 + shape[t][i], r.getY() + 11 + shape[t][i + 1]);
        g.setColour(juce::Colours::white); g.strokePath(p, juce::PathStrokeType(2.5f, juce::PathStrokeType::curved));
    }

    const int b = sel >= 0 ? sel : 0;
    const size_t first = knobs.size();
    knobs.push_back({bandId(b, "freq"), {455, 765}, 48, {405, 814, 101, 37}});
    knobs.push_back({bandId(b, "gain"), {634, 765}, 48, {583, 814, 102, 37}});
    knobs.push_back({bandId(b, "q"),    {816, 765}, 48, {767, 814, 101, 37}});
    knobs.push_back({"lowcut",  {1088, 755}, 52, {1036, 806, 105, 37}});
    knobs.push_back({"highcut", {1250, 755}, 52, {1197, 806, 107, 37}});
    knobs.push_back({"mix",     {1411, 755}, 52, {1359, 806, 106, 37}});
    knobs.push_back({"input",   {1534, 735}, 17, {}});
    knobs.push_back({"output",  {1628, 735}, 17, {1536, 813, 90, 35}});
    for (size_t i = first; i < knobs.size(); ++i) paintKnob(g, knobs[i]);

    // Medidor estéreo (-48..0 dBFS) con retención de pico
    for (int c = 0; c < 2; ++c) {
        const float x = 1557.0f + c * 27;
        const auto pos = [](float gain) { return juce::jlimit(0.0f, 1.0f, juce::Decibels::gainToDecibels(gain, -48.0f) / 48.0f + 1.0f); };
        for (int i = 0; i < 24; ++i) {
            const bool lit = i < pos(level[c]) * 24;
            const Colour col = i > 21 ? kRed : i > 14 ? Colour(0xffffe21f) : Colour(0xff2ee62e);
            g.setColour(lit ? col : col.withAlpha(0.13f));
            g.fillRect(x, 797.0f - i * 5.0f, 16.0f, 3.5f);
        }
        g.setColour(juce::Colours::white); g.fillRect(x, 800.0f - pos(hold[(size_t) c]) * 120.0f, 16.0f, 2.0f);
    }
    g.setColour(juce::Colours::white); g.setFont(font(12));
    g.drawText(dragParam == "input" ? par("input")->getCurrentValueAsText() : String("IN"), 1508, 754, 52, 14, juce::Justification::centred);
    g.drawText("OUT", 1610, 754, 36, 14, juce::Justification::centred);
    button(g, {1517, 776, 34, 20}, String::fromUTF8("Ø"), proc.value("phase") > 0.5f, [this] { set("phase", proc.value("phase") > 0.5f ? 0.0f : 1.0f); });
    button(g, {1611, 776, 34, 20}, "CLIP", proc.clipped.load(), [this] { proc.clipped = false; hold = {0, 0}; }, 11);
}

// ---------- Bandas ----------
void View::addBand(float f, float gain, int type) {
    for (int i = 0; i < eq::kBands; ++i)
        if (!used(i)) {
            for (auto* n : {"byp","type","q","slope","place","dyn","thr","atk","rel","range","ratio"}) {
                auto* q = par(bandId(i, n)); q->setValueNotifyingHost(q->getDefaultValue()); }
            set(bandId(i, "type"), (float) type); set(bandId(i, "freq"), f);
            set(bandId(i, "gain"), gain); set(bandId(i, "on"), 1);
            sel = i; selection = {i};
            return;
        }
}
void View::removeBand(int i) {
    set(bandId(i, "on"), 0);
    if (proc.solo == i) proc.solo = -1;
    selection.erase(i);
    if (sel == i) sel = -1;
}
void View::duplicateBand(int src) {
    for (int i = 0; i < eq::kBands; ++i)
        if (!used(i)) {
            for (auto* n : {"byp","type","freq","gain","q","slope","place","dyn","thr","atk","rel","range","ratio","on"})
                par(bandId(i, n))->setValueNotifyingHost(par(bandId(src, n))->getValue());
            set(bandId(i, "freq"), proc.value(bandId(src, "freq")) * 1.15f);
            sel = i; selection = {i};
            return;
        }
}
void View::bandMenu(int i) {
    juce::PopupMenu m, type, slope, place;
    auto sub = [&](juce::PopupMenu& s, const char* n, int base) {
        auto* c = dynamic_cast<juce::AudioParameterChoice*>(par(bandId(i, n)));
        for (int k = 0; k < c->choices.size(); ++k) s.addItem(base + k, c->choices[k], true, c->getIndex() == k); };
    sub(type, "type", 100); sub(slope, "slope", 200); sub(place, "place", 300);
    m.addSubMenu("Tipo", type); m.addSubMenu("Pendiente (cortes)", slope); m.addSubMenu("Canal", place);
    m.addItem(1, "Bypass", true, proc.value(bandId(i, "byp")) > 0.5f);
    m.addItem(2, "Solo", true, proc.solo == i);
    m.addItem(3, String::fromUTF8("Dinámica"), true, proc.value(bandId(i, "dyn")) > 0.5f);
    m.addItem(4, "Duplicar");
    m.addItem(5, "Eliminar");
    m.showMenuAsync(juce::PopupMenu::Options().withDeletionCheck(*this), [this, i](int r) {
        auto flip = [&](const char* n) { set(bandId(i, n), proc.value(bandId(i, n)) > 0.5f ? 0.0f : 1.0f); };
        if (r >= 300) set(bandId(i, "place"), (float) (r - 300));
        else if (r >= 200) set(bandId(i, "slope"), (float) (r - 200));
        else if (r >= 100) set(bandId(i, "type"), (float) (r - 100));
        else if (r == 1) flip("byp");
        else if (r == 2) proc.solo = proc.solo == i ? -1 : i;
        else if (r == 3) flip("dyn");
        else if (r == 4) duplicateBand(i);
        else if (r == 5) { auto all = selection; all.insert(i); for (int b : all) removeBand(b); }
    });
}

// ---------- Ratón ----------
void View::mouseDown(const juce::MouseEvent& e) {
    const auto p = e.position;
    for (auto it = buttons.rbegin(); it != buttons.rend(); ++it)
        if (it->area.contains(p)) { auto f = it->action; f(); repaint(); return; }
    if (showSettings) { showSettings = false; return; }
    for (auto& k : knobs) {
        if (k.box.contains(p)) {
            entryParam = k.id; entry.setBounds(k.box.toNearestInt());
            entry.setText(par(k.id)->getCurrentValueAsText(), false);
            entry.setVisible(true); entry.grabKeyboardFocus(); entry.selectAll();
            return;
        }
        if (k.c.getDistanceFrom(p) <= k.r) {
            dragParam = k.id; dragStart = par(k.id)->getValue(); par(k.id)->beginChangeGesture(); return;
        }
    }
    for (int i = eq::kBands - 1; i >= 0; --i)
        if (used(i) && node(i).getDistanceFrom(p) < 17) {
            sel = i;
            if (e.mods.isPopupMenu()) { bandMenu(i); return; }
            if (e.mods.isShiftDown()) selection.insert(i);
            else if (!selection.count(i)) selection = {i};
            dragBand = i; starts.clear();
            for (int b : selection) {
                starts.push_back({b, proc.value(bandId(b, "freq")), proc.value(bandId(b, "gain"))});
                par(bandId(b, "freq"))->beginChangeGesture(); par(bandId(b, "gain"))->beginChangeGesture();
            }
            return;
        }
    selection.clear();
}
void View::mouseDrag(const juce::MouseEvent& e) {
    if (dragParam.isNotEmpty()) {
        const float fine = e.mods.isShiftDown() ? 1200.0f : 220.0f;
        par(dragParam)->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, dragStart - e.getDistanceFromDragStartY() / fine));
    } else if (dragBand >= 0) {
        const float ratio = (float) (fOf(e.position.x) / fOf(e.mouseDownPosition.x));
        const float dg = (float) (dbOf(e.position.y) - dbOf(e.mouseDownPosition.y));
        for (auto& s : starts) {
            set(bandId(s.band, "freq"), juce::jlimit(10.0f, 40000.0f, s.f * ratio));
            set(bandId(s.band, "gain"), juce::jlimit(-24.0f, 24.0f, s.g + dg));
        }
    }
}
void View::mouseUp(const juce::MouseEvent&) {
    if (dragParam.isNotEmpty()) par(dragParam)->endChangeGesture();
    if (dragBand >= 0)
        for (auto& s : starts) { par(bandId(s.band, "freq"))->endChangeGesture(); par(bandId(s.band, "gain"))->endChangeGesture(); }
    dragParam.clear(); dragBand = -1;
}
void View::mouseDoubleClick(const juce::MouseEvent& e) {
    const auto p = e.position;
    for (auto& k : knobs)
        if (k.c.getDistanceFrom(p) <= k.r) { par(k.id)->setValueNotifyingHost(par(k.id)->getDefaultValue()); return; }
    if (showSettings || !Rect(110, 217, 1274, 358).contains(p)) return;
    for (auto& b : buttons) if (b.area.contains(p)) return;
    for (int i = 0; i < eq::kBands; ++i) if (used(i) && node(i).getDistanceFrom(p) < 17) return;
    addBand((float) fOf(juce::jmax(128.0f, p.x)), (float) dbOf(p.y), eq::Bell);
}
void View::mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& w) {
    for (auto& k : knobs)
        if (k.c.getDistanceFrom(e.position) <= k.r) {
            par(k.id)->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, par(k.id)->getValue() + w.deltaY * 0.1f)); return; }
    if (sel >= 0 && e.position.y < 600)
        set(bandId(sel, "q"), juce::jlimit(0.1f, 30.0f, proc.value(bandId(sel, "q")) * std::pow(2.0f, w.deltaY)));
}

// ---------- Presets ----------
juce::File View::userDir() {
    auto d = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("EQ Perc Presets");
    d.createDirectory();
    return d;
}
void View::resetAll() {
    proc.solo = -1; sel = -1; selection.clear();
    for (auto* q : proc.getParameters())
        if (q != proc.getBypassParameter() && q != par("os")) q->setValueNotifyingHost(q->getDefaultValue());
}
void View::applyPreset(int i) {
    const int n = (int) std::size(kPresets);
    presetIndex = (i + n) % n;
    resetAll();
    presetName = kPresets[presetIndex].name;
    for (auto& band : juce::StringArray::fromTokens(kPresets[presetIndex].bands, ";", "")) {
        const auto v = juce::StringArray::fromTokens(band, ",", "");
        addBand(v[1].getFloatValue(), v[2].getFloatValue(), v[0].getIntValue());
        set(bandId(sel, "q"), v[3].getFloatValue());
        set(bandId(sel, "slope"), (float) v[4].getIntValue());
    }
    sel = -1; selection.clear();
}
void View::presetMenu(int cat) {
    juce::PopupMenu m;
    static const char* heads[7] = {"DRUMS & SPECIAL", "KICK", "TOMS", "SNARE", "PERCUSSION & CYMBALS", "SHAKER & CLAP", "TAMBOURINE"};
    for (int c = 0; c < 7; ++c) {
        if (cat >= 0 && c != cat) continue;
        m.addSectionHeader(heads[c]);
        for (int i = 0; i < (int) std::size(kPresets); ++i)
            if (kPresets[i].cat == c) m.addItem(i + 1, kPresets[i].name);
    }
    auto files = userDir().findChildFiles(juce::File::findFiles, false, "*.eqperc");
    if (cat < 0 || cat == 7) {
        juce::PopupMenu del;
        m.addSectionHeader("USER");
        for (int i = 0; i < files.size(); ++i) {
            m.addItem(1000 + i, files[i].getFileNameWithoutExtension());
            del.addItem(2000 + i, files[i].getFileNameWithoutExtension());
        }
        m.addSubMenu("Eliminar preset", del, !files.isEmpty());
    }
    m.showMenuAsync(juce::PopupMenu::Options().withDeletionCheck(*this), [this, files](int r) {
        if (r >= 2000) files[r - 2000].moveToTrash();
        else if (r >= 1000) loadFile(files[r - 1000]);
        else if (r > 0) applyPreset(r - 1);
    });
}
void View::savePreset() {
    chooser = std::make_unique<juce::FileChooser>("Guardar preset", userDir().getChildFile("Mi preset.eqperc"), "*.eqperc");
    chooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
        [this](const juce::FileChooser& fc) {
            const auto f = fc.getResult();
            if (f == juce::File()) return;
            if (auto xml = proc.apvts.copyState().createXml())
                if (xml->writeTo(f.withFileExtension("eqperc"))) presetName = f.getFileNameWithoutExtension();
        });
}
void View::loadPreset() {
    chooser = std::make_unique<juce::FileChooser>("Cargar preset", userDir(), "*.eqperc");
    chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [this](const juce::FileChooser& fc) { loadFile(fc.getResult()); });
}
void View::loadFile(const juce::File& f) {
    if (auto xml = juce::parseXML(f))
        if (xml->hasTagName("EQPERC")) {
            proc.apvts.replaceState(juce::ValueTree::fromXml(*xml));
            presetName = f.getFileNameWithoutExtension();
        }
}
