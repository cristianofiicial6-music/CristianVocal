#include "CP_Editor.h"
#include <cmath>

using APVTS = juce::AudioProcessorValueTreeState;

namespace
{
const juce::Colour kBg    (0xff14171b);
const juce::Colour kPanel (0xff1c2026);
const juce::Colour kAccent(0xff3d9bff);
const juce::Colour kText  (0xffd5dbe3);
const juce::Colour kDim   (0xff7f8a98);

const juce::Colour bandCol[cp::kBands] = {
    juce::Colour (0xffff5d73), juce::Colour (0xffff9f43), juce::Colour (0xffffd24a), juce::Colour (0xff5ee37a),
    juce::Colour (0xff3de0d0), juce::Colour (0xff3d9bff), juce::Colour (0xffa07bff), juce::Colour (0xffff7bd8) };

const char* noteNames[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

juce::Font fontOf (float h, bool bold = false)
{
    return juce::Font (juce::FontOptions (h, bold ? juce::Font::bold : juce::Font::plain));
}

void styleCombo (juce::ComboBox& c, APVTS& s, const juce::String& id,
                 std::unique_ptr<APVTS::ComboBoxAttachment>& att)
{
    if (auto* ch = dynamic_cast<juce::AudioParameterChoice*> (s.getParameter (id)))
        c.addItemList (ch->choices, 1);
    att = std::make_unique<APVTS::ComboBoxAttachment> (s, id, c);
}

void sectionLabel (juce::Graphics& g, const juce::String& t, int x, int y, int w)
{
    g.setColour (kDim);
    g.setFont (fontOf (12.0f, true));
    g.drawText (t, x, y, w, 16, juce::Justification::centredLeft);
}
} // namespace

// ------------------------------------------------------------------ look and feel
CPLookAndFeel::CPLookAndFeel()
{
    setColourScheme (juce::LookAndFeel_V4::getMidnightColourScheme());
    setColour (juce::TextButton::buttonColourId, kPanel);
    setColour (juce::TextButton::buttonOnColourId, kAccent);
    setColour (juce::TextButton::textColourOffId, kDim);
    setColour (juce::TextButton::textColourOnId, juce::Colours::white);
    setColour (juce::ComboBox::backgroundColourId, juce::Colour (0xff262c34));
    setColour (juce::ComboBox::outlineColourId, juce::Colour (0xff3a424d));
}

void CPLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                                      float startAngle, float endAngle, juce::Slider& s)
{
    auto b = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (4.0f);
    const float d = juce::jmin (b.getWidth(), b.getHeight());
    const auto c = b.getCentre();
    const float r = d * 0.5f;
    const float angle = startAngle + pos * (endAngle - startAngle);

    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillEllipse (c.x - r + 1.0f, c.y - r + 3.0f, d, d);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3a424d), c.x, c.y - r,
                                             juce::Colour (0xff1a1f25), c.x, c.y + r, false));
    g.fillEllipse (c.x - r, c.y - r, d, d);
    const float r2 = r * 0.84f;
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff232a32), c.x, c.y - r2,
                                             juce::Colour (0xff0f1317), c.x, c.y + r2, false));
    g.fillEllipse (c.x - r2, c.y - r2, r2 * 2.0f, r2 * 2.0f);

    const float ar = r * 0.93f;
    const float thick = juce::jmax (2.0f, r * 0.07f);
    juce::Path track;
    track.addCentredArc (c.x, c.y, ar, ar, 0.0f, startAngle, endAngle, true);
    g.setColour (juce::Colours::white.withAlpha (0.08f));
    g.strokePath (track, juce::PathStrokeType (thick, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    juce::Path val;
    val.addCentredArc (c.x, c.y, ar, ar, 0.0f, startAngle, angle, true);
    g.setColour (kAccent);
    g.strokePath (val, juce::PathStrokeType (thick, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // pointer
    juce::Path ptr;
    ptr.addRoundedRectangle (-1.5f, -r2 * 0.88f, 3.0f, r2 * 0.32f, 1.5f);
    g.setColour (juce::Colours::white);
    g.fillPath (ptr, juce::AffineTransform::rotation (angle).translated (c.x, c.y));

    g.setColour (kAccent.brighter (0.3f));
    g.setFont (fontOf (juce::jmax (11.0f, r * 0.30f)));
    g.drawText (s.getTextFromValue (s.getValue()),
                juce::Rectangle<int> ((int) (c.x - r2), (int) (c.y + r2 * 0.1f), (int) (r2 * 2.0f), (int) (r2 * 0.5f)),
                juce::Justification::centred);
}

void CPLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& t, bool, bool)
{
    auto b = t.getLocalBounds().toFloat().reduced (1.0f);
    const bool on = t.getToggleState();
    g.setColour (on ? kAccent : juce::Colour (0xff262c34));
    g.fillRoundedRectangle (b, b.getHeight() * 0.5f);
    g.setColour (juce::Colours::white.withAlpha (0.12f));
    g.drawRoundedRectangle (b, b.getHeight() * 0.5f, 1.0f);
    g.setColour (on ? juce::Colours::white : kDim);
    g.setFont (fontOf (12.0f, true));
    g.drawText (t.getButtonText(), t.getLocalBounds(), juce::Justification::centred);
}

// ------------------------------------------------------------------ knob component
class KnobComp : public juce::Component
{
public:
    KnobComp (APVTS& s, const juce::String& id, const juce::String& text, int decimals = 0) : apvts (s)
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.2f,
                                    juce::MathConstants<float>::pi * 2.8f, true);
        slider.setNumDecimalPlacesToDisplay (decimals);
        addAndMakeVisible (slider);
        label.setText (text, juce::dontSendNotification);
        label.setJustificationType (juce::Justification::centred);
        label.setFont (fontOf (12.0f, true));
        label.setColour (juce::Label::textColourId, kText);
        addAndMakeVisible (label);
        rebind (id);
    }
    void rebind (const juce::String& id)
    {
        att.reset();
        att = std::make_unique<APVTS::SliderAttachment> (apvts, id, slider);
        if (auto* p = apvts.getParameter (id))
            slider.setDoubleClickReturnValue (true, (double) p->convertFrom0to1 (p->getDefaultValue()));
    }
    void resized() override
    {
        auto r = getLocalBounds();
        label.setBounds (r.removeFromBottom (18));
        slider.setBounds (r);
    }
    juce::Slider slider;
    juce::Label label;
private:
    APVTS& apvts;
    std::unique_ptr<APVTS::SliderAttachment> att;
};

// ------------------------------------------------------------------ pitch panel
class PitchPanel : public juce::Component, private juce::Timer
{
public:
    explicit PitchPanel (CPProcessor& p)
        : proc (p), speed (p.apvts, "pcSpeed", "RETUNE SPEED", 0)
    {
        addAndMakeVisible (onBtn);
        onBtn.setButtonText ("AUTO-TUNE ON");
        onAtt = std::make_unique<APVTS::ButtonAttachment> (p.apvts, "pcOn", onBtn);
        styleCombo (keyBox, p.apvts, "pcKey", keyAtt);
        styleCombo (scaleBox, p.apvts, "pcScale", scaleAtt);
        styleCombo (rangeBox, p.apvts, "pcRange", rangeAtt);
        addAndMakeVisible (keyBox); addAndMakeVisible (scaleBox); addAndMakeVisible (rangeBox);
        addAndMakeVisible (speed);
        startTimerHz (30);
    }

    void resized() override
    {
        onBtn.setBounds (30, 24, 150, 28);
        keyBox.setBounds (30, 92, 100, 28);
        scaleBox.setBounds (145, 92, 130, 28);
        rangeBox.setBounds (290, 92, 150, 28);
        speed.setBounds (50, 190, 170, 190);
    }

    void paint (juce::Graphics& g) override
    {
        sectionLabel (g, "KEY", 30, 72, 100);
        sectionLabel (g, "SCALE", 145, 72, 100);
        sectionLabel (g, "VOICE RANGE", 290, 72, 150);

        const float cx = 520.0f, cy = 290.0f, R = 140.0f;
        g.setColour (juce::Colour (0xff22282f));
        g.fillEllipse (cx - R, cy - R, R * 2.0f, R * 2.0f);
        g.setColour (juce::Colour (0xff0f1216));
        g.fillEllipse (cx - R + 16.0f, cy - R + 16.0f, (R - 16.0f) * 2.0f, (R - 16.0f) * 2.0f);

        const float det = proc.detectedMidi.load(), cor = proc.correctedMidi.load();
        const bool voiced = det > 0.0f;
        const float cents = voiced ? juce::jlimit (-100.0f, 100.0f, (cor - det) * 100.0f) : 0.0f;

        juce::Path track;
        track.addCentredArc (cx, cy, R - 8.0f, R - 8.0f, 0.0f, -2.2f, 2.2f, true);
        g.setColour (juce::Colours::white.withAlpha (0.10f));
        g.strokePath (track, juce::PathStrokeType (5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        const float ang = cents / 100.0f * 2.2f;
        juce::Path val;
        val.addCentredArc (cx, cy, R - 8.0f, R - 8.0f, 0.0f, juce::jmin (0.0f, ang), juce::jmax (0.0f, ang), true);
        g.setColour (kAccent);
        g.strokePath (val, juce::PathStrokeType (6.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        juce::String note = "-";
        juce::String sub = proc.apvts.getRawParameterValue ("pcOn")->load() > 0.5f ? "sin voz" : "desactivado";
        if (voiced)
        {
            const int m = (int) std::lround (cor);
            note = noteNames[((m % 12) + 12) % 12];
            sub = "oct " + juce::String (m / 12 - 1) + "   " + juce::String ((int) std::lround (cents)) + " cents";
        }
        g.setColour (voiced ? kAccent.brighter (0.4f) : kDim);
        g.setFont (fontOf (96.0f));
        g.drawText (note, (int) cx - 100, (int) cy - 70, 200, 110, juce::Justification::centred);
        g.setColour (kDim);
        g.setFont (fontOf (14.0f));
        g.drawText (sub, (int) cx - 100, (int) cy + 50, 200, 20, juce::Justification::centred);

        // scale notes
        const int key = (int) proc.apvts.getRawParameterValue ("pcKey")->load();
        const int scale = (int) proc.apvts.getRawParameterValue ("pcScale")->load();
        const int x0 = 140, bw = 52;
        for (int i = 0; i < 12; ++i)
        {
            const bool allowed = cp::noteAllowed (i, key, scale);
            auto r = juce::Rectangle<float> ((float) (x0 + i * bw), 460.0f, (float) bw - 4.0f, 40.0f);
            g.setColour (allowed ? kAccent.withAlpha (0.85f) : juce::Colour (0xff262c34));
            g.fillRoundedRectangle (r, 5.0f);
            g.setColour (allowed ? juce::Colours::white : kDim);
            g.setFont (fontOf (13.0f, true));
            g.drawText (noteNames[i], r.toNearestInt(), juce::Justification::centred);
        }
        sectionLabel (g, "NOTAS PERMITIDAS", 140, 440, 200);
    }

private:
    void timerCallback() override { repaint(); }

    CPProcessor& proc;
    juce::ToggleButton onBtn;
    std::unique_ptr<APVTS::ButtonAttachment> onAtt;
    juce::ComboBox keyBox, scaleBox, rangeBox;
    std::unique_ptr<APVTS::ComboBoxAttachment> keyAtt, scaleAtt, rangeAtt;
    KnobComp speed;
};

// ------------------------------------------------------------------ EQ panel
class EqPanel : public juce::Component, private juce::Timer
{
public:
    explicit EqPanel (CPProcessor& p)
        : proc (p),
          fKnob (p.apvts, "eq1Freq", "FREQ", 0),
          gKnob (p.apvts, "eq1Gain", "GAIN", 1),
          qKnob (p.apvts, "eq1Q", "Q", 2)
    {
        fftData.assign (4096, 0.0f);
        spec.fill (-120.0f);
        styleCombo (typeBox, p.apvts, "eq1Type", typeAtt);
        addAndMakeVisible (typeBox);
        addAndMakeVisible (onBtn);
        onBtn.setButtonText ("BAND ON");
        addAndMakeVisible (fKnob); addAndMakeVisible (gKnob); addAndMakeVisible (qKnob);
        select (0);
        startTimerHz (30);
    }

    void resized() override
    {
        graph = juce::Rectangle<int> (20, 16, getWidth() - 40, getHeight() - 175);
        const int y = graph.getBottom() + 16;
        onBtn.setBounds (30, y + 10, 100, 26);
        typeBox.setBounds (30, y + 50, 130, 28);
        fKnob.setBounds (220, y, 100, 120);
        gKnob.setBounds (340, y, 100, 120);
        qKnob.setBounds (460, y, 100, 120);
    }

    void paint (juce::Graphics& g) override
    {
        const auto gr = graph.toFloat();
        g.setColour (juce::Colour (0xff0f1216));
        g.fillRoundedRectangle (gr, 6.0f);

        g.saveState();
        g.reduceClipRegion (graph);

        // grid
        g.setFont (fontOf (10.0f));
        const float freqs[] = { 50, 100, 200, 500, 1000, 2000, 5000, 10000 };
        for (float f : freqs)
        {
            const float x = xOf (f);
            g.setColour (juce::Colours::white.withAlpha (0.06f));
            g.drawVerticalLine ((int) x, gr.getY(), gr.getBottom());
            g.setColour (kDim);
            g.drawText (f >= 1000 ? juce::String (f / 1000.0f, 0) + "k" : juce::String ((int) f),
                        (int) x + 2, graph.getBottom() - 14, 40, 12, juce::Justification::left);
        }
        for (int db = -18; db <= 18; db += 6)
        {
            g.setColour (juce::Colours::white.withAlpha (db == 0 ? 0.18f : 0.06f));
            g.drawHorizontalLine ((int) yOf ((float) db), gr.getX(), gr.getRight());
            g.setColour (kDim);
            g.drawText (juce::String (db), graph.getX() + 3, (int) yOf ((float) db) - 6, 30, 12, juce::Justification::left);
        }

        // spectrum
        juce::Path sp;
        const double sr = juce::jmax (8000.0, proc.getSampleRate());
        bool started = false;
        for (int x = graph.getX(); x <= graph.getRight(); x += 2)
        {
            const float f = fOf ((float) x);
            const int bin = juce::jlimit (0, 1023, (int) (f / (sr * 0.5) * 1024.0));
            float db = spec[(size_t) bin] + 4.5f * std::log2 (f / 1000.0f);
            const float y = gr.getBottom() - juce::jlimit (0.0f, 1.0f, (db + 90.0f) / 85.0f) * gr.getHeight();
            if (! started) { sp.startNewSubPath ((float) x, gr.getBottom()); sp.lineTo ((float) x, y); started = true; }
            else sp.lineTo ((float) x, y);
        }
        sp.lineTo (gr.getRight(), gr.getBottom());
        sp.closeSubPath();
        g.setGradientFill (juce::ColourGradient (kAccent.withAlpha (0.55f), 0.0f, gr.getY(),
                                                 kAccent.withAlpha (0.05f), 0.0f, gr.getBottom(), false));
        g.fillPath (sp);

        // combined curve
        std::array<juce::dsp::IIR::Coefficients<float>::Ptr, cp::kBands> coeffs;
        for (int b = 0; b < cp::kBands; ++b)
            if (getP (b, "On") > 0.5f)
                coeffs[(size_t) b] = cp::makeBand ((int) getP (b, "Type"), sr, getP (b, "Freq"), getP (b, "Gain"), getP (b, "Q"));
        juce::Path curve;
        for (int x = graph.getX(); x <= graph.getRight(); x += 2)
        {
            const float f = fOf ((float) x);
            double mag = 1.0;
            for (auto& c : coeffs) if (c != nullptr) mag *= c->getMagnitudeForFrequency ((double) f, sr);
            const float db = juce::Decibels::gainToDecibels ((float) mag, -60.0f);
            const float y = yOf (juce::jlimit (-18.0f, 18.0f, db));
            if (x == graph.getX()) curve.startNewSubPath ((float) x, y); else curve.lineTo ((float) x, y);
        }
        g.setColour (juce::Colours::white.withAlpha (0.9f));
        g.strokePath (curve, juce::PathStrokeType (2.0f));

        // nodes
        for (int b = 0; b < cp::kBands; ++b)
        {
            if (getP (b, "On") < 0.5f) continue;
            const auto pt = nodePos (b);
            g.setColour (bandCol[b].withAlpha (0.3f));
            g.fillEllipse (pt.x - 11.0f, pt.y - 11.0f, 22.0f, 22.0f);
            g.setColour (bandCol[b]);
            g.fillEllipse (pt.x - 7.0f, pt.y - 7.0f, 14.0f, 14.0f);
            if (b == selected)
            {
                g.setColour (juce::Colours::white);
                g.drawEllipse (pt.x - 10.0f, pt.y - 10.0f, 20.0f, 20.0f, 1.5f);
            }
            g.setColour (juce::Colours::black);
            g.setFont (fontOf (9.0f, true));
            g.drawText (juce::String (b + 1), (int) pt.x - 7, (int) pt.y - 6, 14, 12, juce::Justification::centred);
        }
        g.restoreState();

        g.setColour (kDim);
        g.setFont (fontOf (11.0f));
        g.drawText ("Doble clic en el grafico: nueva banda  |  Doble clic en un nodo: quitar  |  Rueda: Q",
                    graph.getX() + 40, graph.getY() + 4, 560, 14, juce::Justification::left);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        dragging = hit (e.x, e.y);
        if (dragging >= 0)
        {
            select (dragging);
            for (auto* s : { "Freq", "Gain" }) proc.apvts.getParameter (pid (dragging, s))->beginChangeGesture();
        }
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (dragging < 0) return;
        setP (dragging, "Freq", juce::jlimit (20.0f, 20000.0f, fOf ((float) e.x)));
        const int t = (int) getP (dragging, "Type");
        if (t != cp::HighPass && t != cp::LowPass)
            setP (dragging, "Gain", juce::jlimit (-18.0f, 18.0f, gOf ((float) e.y)));
    }
    void mouseUp (const juce::MouseEvent&) override
    {
        if (dragging >= 0)
            for (auto* s : { "Freq", "Gain" }) proc.apvts.getParameter (pid (dragging, s))->endChangeGesture();
        dragging = -1;
    }
    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        const int h = hit (e.x, e.y);
        if (h >= 0) { setP (h, "On", 0.0f); repaint(); return; }
        if (! graph.contains (e.x, e.y)) return;
        for (int b = 0; b < cp::kBands; ++b)
        {
            if (getP (b, "On") > 0.5f) continue;
            setP (b, "Type", 0.0f);
            setP (b, "Freq", juce::jlimit (20.0f, 20000.0f, fOf ((float) e.x)));
            setP (b, "Gain", juce::jlimit (-18.0f, 18.0f, gOf ((float) e.y)));
            setP (b, "Q", 1.0f);
            setP (b, "On", 1.0f);
            select (b);
            return;
        }
    }
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        int b = hit (e.x, e.y);
        if (b < 0) b = selected;
        if (getP (b, "On") < 0.5f) return;
        const float q = getP (b, "Q") * std::exp (w.deltaY * 0.8f);
        setP (b, "Q", juce::jlimit (0.1f, 18.0f, q));
    }

private:
    juce::String pid (int b, const char* s) const { return "eq" + juce::String (b + 1) + s; }
    float getP (int b, const char* s) const { return proc.apvts.getRawParameterValue (pid (b, s))->load(); }
    void setP (int b, const char* s, float v)
    {
        if (auto* p = proc.apvts.getParameter (pid (b, s)))
            p->setValueNotifyingHost (p->convertTo0to1 (v));
    }
    float xOf (float f) const { return (float) graph.getX() + (float) graph.getWidth() * std::log (f / 20.0f) / std::log (1000.0f); }
    float fOf (float x) const { return 20.0f * std::pow (1000.0f, (x - (float) graph.getX()) / (float) graph.getWidth()); }
    float yOf (float db) const { return (float) graph.getY() + (float) graph.getHeight() * (0.5f - db / 36.0f); }
    float gOf (float y) const { return (0.5f - (y - (float) graph.getY()) / (float) graph.getHeight()) * 36.0f; }
    juce::Point<float> nodePos (int b) const
    {
        const int t = (int) getP (b, "Type");
        const float g = (t == cp::HighPass || t == cp::LowPass) ? 0.0f : getP (b, "Gain");
        return { xOf (getP (b, "Freq")), yOf (g) };
    }
    int hit (int x, int y) const
    {
        int best = -1; float bd = 14.0f;
        for (int b = 0; b < cp::kBands; ++b)
        {
            if (getP (b, "On") < 0.5f) continue;
            const float d = nodePos (b).getDistanceFrom ({ (float) x, (float) y });
            if (d < bd) { bd = d; best = b; }
        }
        return best;
    }
    void select (int b)
    {
        selected = b;
        typeAtt.reset(); onAtt.reset();
        typeAtt = std::make_unique<APVTS::ComboBoxAttachment> (proc.apvts, pid (b, "Type"), typeBox);
        onAtt = std::make_unique<APVTS::ButtonAttachment> (proc.apvts, pid (b, "On"), onBtn);
        fKnob.rebind (pid (b, "Freq"));
        gKnob.rebind (pid (b, "Gain"));
        qKnob.rebind (pid (b, "Q"));
        repaint();
    }
    void timerCallback() override
    {
        const int pos = proc.scopePos.load (std::memory_order_relaxed);
        for (int i = 0; i < 2048; ++i)
            fftData[(size_t) i] = proc.scope[(size_t) ((pos + i) & 2047)];
        std::fill (fftData.begin() + 2048, fftData.end(), 0.0f);
        window.multiplyWithWindowingTable (fftData.data(), 2048);
        fft.performFrequencyOnlyForwardTransform (fftData.data());
        for (int k = 0; k < 1024; ++k)
        {
            const float db = juce::Decibels::gainToDecibels (fftData[(size_t) k] / 512.0f, -120.0f);
            spec[(size_t) k] = juce::jmax (db, spec[(size_t) k] - 2.0f);
        }
        repaint();
    }

    CPProcessor& proc;
    juce::Rectangle<int> graph;
    int selected = 0, dragging = -1;
    juce::dsp::FFT fft { 11 };
    juce::dsp::WindowingFunction<float> window { 2048, juce::dsp::WindowingFunction<float>::hann };
    std::vector<float> fftData;
    std::array<float, 1024> spec;
    juce::ComboBox typeBox;
    juce::ToggleButton onBtn;
    std::unique_ptr<APVTS::ComboBoxAttachment> typeAtt;
    std::unique_ptr<APVTS::ButtonAttachment> onAtt;
    KnobComp fKnob, gKnob, qKnob;
};

// ------------------------------------------------------------------ FX panel (reverb + delay)
class FxPanel : public juce::Component
{
public:
    explicit FxPanel (CPProcessor& p)
        : rvMix (p.apvts, "rvMix", "MIX", 0), rvSize (p.apvts, "rvSize", "SIZE", 0),
          rvDamp (p.apvts, "rvDamp", "DAMP", 0), rvPre (p.apvts, "rvPre", "PRE-DELAY", 0),
          dlMix (p.apvts, "dlMix", "MIX", 0), dlFb (p.apvts, "dlFb", "FEEDBACK", 0),
          dlTone (p.apvts, "dlTone", "TONE", 0)
    {
        for (auto* k : { &rvMix, &rvSize, &rvDamp, &rvPre, &dlMix, &dlFb, &dlTone }) addAndMakeVisible (*k);
        styleCombo (divBox, p.apvts, "dlDiv", divAtt);
        addAndMakeVisible (divBox);
        addAndMakeVisible (pingBtn);
        pingBtn.setButtonText ("PING-PONG");
        pingAtt = std::make_unique<APVTS::ButtonAttachment> (p.apvts, "dlPing", pingBtn);
    }
    void resized() override
    {
        const int y = 120, s = 100;
        int x = 40;
        for (auto* k : { &rvMix, &rvSize, &rvDamp, &rvPre }) { k->setBounds (x, y, s, 140); x += 105; }
        x = 500;
        for (auto* k : { &dlMix, &dlFb, &dlTone }) { k->setBounds (x, y, s, 140); x += 105; }
        divBox.setBounds (500, 300, 130, 28);
        pingBtn.setBounds (650, 300, 120, 28);
    }
    void paint (juce::Graphics& g) override
    {
        g.setColour (kPanel);
        g.fillRoundedRectangle (20.0f, 30.0f, 440.0f, 280.0f, 10.0f);
        g.fillRoundedRectangle (480.0f, 30.0f, 400.0f, 330.0f, 10.0f);
        g.setColour (kText);
        g.setFont (fontOf (18.0f, true));
        g.drawText ("REVERB", 40, 44, 200, 24, juce::Justification::left);
        g.drawText ("DELAY  (sync con el tempo)", 500, 44, 360, 24, juce::Justification::left);
        sectionLabel (g, "TIEMPO", 500, 280, 100);
    }
private:
    KnobComp rvMix, rvSize, rvDamp, rvPre, dlMix, dlFb, dlTone;
    juce::ComboBox divBox;
    juce::ToggleButton pingBtn;
    std::unique_ptr<APVTS::ComboBoxAttachment> divAtt;
    std::unique_ptr<APVTS::ButtonAttachment> pingAtt;
};

// ------------------------------------------------------------------ timing panel
class TimingPanel : public juce::Component, private juce::Timer
{
public:
    explicit TimingPanel (CPProcessor& p) : proc (p), strength (p.apvts, "tsStrength", "STRENGTH", 0)
    {
        addAndMakeVisible (onBtn);
        onBtn.setButtonText ("TIMING SNAP ON");
        onAtt = std::make_unique<APVTS::ButtonAttachment> (p.apvts, "tsOn", onBtn);
        styleCombo (gridBox, p.apvts, "tsGrid", gridAtt);
        addAndMakeVisible (gridBox);
        addAndMakeVisible (strength);
        startTimerHz (15);
    }
    void resized() override
    {
        onBtn.setBounds (40, 40, 180, 30);
        gridBox.setBounds (40, 130, 130, 28);
        strength.setBounds (260, 100, 130, 150);
    }
    void paint (juce::Graphics& g) override
    {
        sectionLabel (g, "REJILLA (GRID)", 40, 110, 130);
        g.setColour (kAccent.brighter (0.3f));
        g.setFont (fontOf (44.0f));
        g.drawText (juce::String (proc.lastSnapMs.load(), 1) + " ms", 520, 90, 340, 60, juce::Justification::centred);
        sectionLabel (g, "ULTIMO AJUSTE DE FRASE", 520, 150, 340);
        g.setColour (kText);
        g.setFont (fontOf (14.0f));
        g.drawFittedText (
            "Cuando empieza cada frase, el plugin la mueve a la linea de tempo mas cercana de Logic "
            "(maximo +-110 ms). Solo ajusta el inicio de cada frase; no estira el audio.\n\n"
            "Necesita que Logic este reproduciendo (usa su tempo). Anade 120 ms de latencia, que Logic compensa "
            "solo al reproducir. Para cantar encima con monitor, usa el modo de baja latencia o desactiva este plugin "
            "mientras grabas.",
            juce::Rectangle<int> (40, 290, 820, 160), juce::Justification::topLeft, 8);
    }
private:
    void timerCallback() override { repaint(); }
    CPProcessor& proc;
    juce::ToggleButton onBtn;
    std::unique_ptr<APVTS::ButtonAttachment> onAtt;
    juce::ComboBox gridBox;
    std::unique_ptr<APVTS::ComboBoxAttachment> gridAtt;
    KnobComp strength;
};

// ------------------------------------------------------------------ editor
CPEditor::CPEditor (CPProcessor& p) : AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&laf);

    pitchPanel  = std::make_unique<PitchPanel> (p);
    eqPanel     = std::make_unique<EqPanel> (p);
    fxPanel     = std::make_unique<FxPanel> (p);
    timingPanel = std::make_unique<TimingPanel> (p);
    addChildComponent (*pitchPanel); addChildComponent (*eqPanel);
    addChildComponent (*fxPanel);    addChildComponent (*timingPanel);

    const char* names[4] = { "PITCH", "EQ", "REVERB / DELAY", "TIMING" };
    for (int i = 0; i < 4; ++i)
    {
        tabs[i].setButtonText (names[i]);
        tabs[i].setClickingTogglesState (true);
        tabs[i].setRadioGroupId (101);
        tabs[i].onClick = [this, i] { showTab (i); };
        addAndMakeVisible (tabs[i]);
    }

    auto setup = [this, &p] (juce::Slider& s, juce::Label& l, const char* text, const char* id,
                             std::unique_ptr<APVTS::SliderAttachment>& att)
    {
        s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        s.setRotaryParameters (juce::MathConstants<float>::pi * 1.2f, juce::MathConstants<float>::pi * 2.8f, true);
        s.setNumDecimalPlacesToDisplay (1);
        addAndMakeVisible (s);
        att = std::make_unique<APVTS::SliderAttachment> (p.apvts, id, s);
        s.setDoubleClickReturnValue (true, 0.0);
        l.setText (text, juce::dontSendNotification);
        l.setJustificationType (juce::Justification::centred);
        l.setFont (fontOf (11.0f, true));
        l.setColour (juce::Label::textColourId, kDim);
        addAndMakeVisible (l);
    };
    setup (inSlider, inLabel, "IN", "inGain", inAtt);
    setup (outSlider, outLabel, "OUT", "outGain", outAtt);

    tabs[0].setToggleState (true, juce::dontSendNotification);
    showTab (0);

    setSize (900, 600);   // al final, cuando ya existen todos los paneles
}

CPEditor::~CPEditor() { setLookAndFeel (nullptr); }

void CPEditor::showTab (int i)
{
    pitchPanel->setVisible (i == 0);
    eqPanel->setVisible (i == 1);
    fxPanel->setVisible (i == 2);
    timingPanel->setVisible (i == 3);
}

void CPEditor::paint (juce::Graphics& g)
{
    g.fillAll (kBg);
    g.setColour (juce::Colour (0xff0f1216));
    g.fillRect (0, 0, getWidth(), 64);
    g.setColour (kText);
    g.setFont (fontOf (24.0f));
    g.drawText ("Cristian", 20, 14, 100, 34, juce::Justification::centredLeft);
    g.setColour (kAccent);
    g.fillRect (112, 18, 2, 26);
    g.setFont (fontOf (24.0f, true));
    g.drawText ("Vocal Suite", 122, 14, 160, 34, juce::Justification::centredLeft);
}

void CPEditor::resized()
{
    if (pitchPanel == nullptr || eqPanel == nullptr || fxPanel == nullptr || timingPanel == nullptr)
        return;

    for (int i = 0; i < 4; ++i)
        tabs[i].setBounds (300 + i * 120 - (i == 2 ? 0 : 0), 16, i == 2 ? 130 : 110, 30);
    tabs[3].setBounds (300 + 3 * 120 + 10, 16, 110, 30);
    inSlider.setBounds (760, 8, 40, 40);   inLabel.setBounds (760, 46, 40, 14);
    outSlider.setBounds (820, 8, 40, 40);  outLabel.setBounds (820, 46, 40, 14);
    auto area = getLocalBounds().withTrimmedTop (64);
    for (auto* c : { (juce::Component*) pitchPanel.get(), (juce::Component*) eqPanel.get(),
                     (juce::Component*) fxPanel.get(), (juce::Component*) timingPanel.get() })
        c->setBounds (area);
}
