#include "PluginEditor.h"

namespace
{
juce::String fr (const char* s) { return juce::String::fromUTF8 (s); }

juce::String num (float v, int decimals, bool plus = false)
{
    if (std::abs (v) < 0.5f * std::pow (10.0f, (float) -decimals)) v = 0.0f;
    auto s = juce::String (std::abs (v), decimals).replaceCharacter ('.', ',');
    if (v < 0) return fr ("\xe2\x88\x92") + s;
    return (plus && v > 0 ? "+" : "") + s;
}

const char* charName[4] = { "Net", "Ferme", "Doux", "Rond" };
const char* charText[4] = {
    "Net. Coude franc, dans l'esprit d'une diode silicium : rien ne bouge jusqu'au seuil, puis les crêtes sont coupées nettement. "
    "Le plus transparent sur des crêtes courtes et rares ; peut durcir les aigus si le seuil est bas.",
    "Ferme. Coude rapide mais arrondi, dans l'esprit d'une diode Schottky : précis et propre, avec juste assez de rondeur pour ne pas claquer. "
    "Bien pour les mix percussifs.",
    "Doux. Modèle d'échelle de diodes comme sur le G21 : germanium, puis Schottky, puis silicium entrent en jeu l'un après l'autre. "
    "Chaleur discrète avant le seuil, crêtes arrondies sans dureté ; contient un peu moins les pics que Net et Ferme.",
    "Rond. Modèle de diodes germanium seules : le plus progressif, apporte de la chaleur dès l'approche du seuil et arrondit "
    "les crêtes en douceur. Le plus analogique ; le moins efficace pour contenir les pics."
};
const char* slopeName[3] = { "Blanc", "Rose", "Rouge" };
const char* slopeText[3] = {
    "Blanc. Même seuil à toutes les fréquences (Clip Range White sur le G21).",
    "Rose. Le seuil baisse de 3 dB/oct entre 500 Hz et 4 kHz : chaque zone est traitée selon son niveau naturel, les aigus sont contenus un peu plus tôt.",
    "Rouge. Le seuil baisse de 5 dB/oct entre 500 Hz et 4 kHz : aigus contenus nettement plus tôt, pour adoucir une source brillante ou agressive."
};
}

SmoothView::SmoothView (SmoothProcessor& p) : proc (p)
{
    setLookAndFeel (&lnf);

    setupKnob (smoothKnob, "smooth", "SMOOTH",
               fr ("Seuil de lissage, en dB sous 0 dBFS. Seules les crêtes qui le dépassent sont adoucies (après la rotation de "
                   "phase) : les passages plus calmes restent intacts. Place la ligne pointillée de l'Analyse juste sous les crêtes "
                   "des passages forts. Sur un bus moins fort, descends le seuil. Tout à gauche : Off."));
    setupKnob (outKnob, "output", "OUTPUT", fr ("Gain de sortie, comme le trim du G21 : pour comparer à niveau égal ou ajuster ce qui entre dans le limiteur."));

    // header
    presetBox.addItemList (SmoothProcessor::presetNames(), 1);
    presetBox.setTextWhenNothingSelected ("Presets");
    presetBox.setTooltip (fr ("Presets d'usine : points de départ. Tips et Bypass sont conservés."));
    presetBox.onChange = [this]
    {
        const int id = presetBox.getSelectedId();
        if (id > 0) proc.applyPreset (id - 1);
        presetBox.setSelectedId (0, juce::dontSendNotification);
    };
    addAndMakeVisible (presetBox);

    for (int s = 0; s < 2; ++s)
    {
        abBtn[s].setButtonText (s == 0 ? "A" : "B");
        abBtn[s].setTooltip (fr ("Comparateur A/B : deux mémoires de réglages. Le réglage en cours est mémorisé quand tu bascules."));
        abBtn[s].onClick = [this, s] { proc.selectAB (s); };
        addAndMakeVisible (abBtn[s]);
    }
    copyBtn.setButtonText (fr ("A \xe2\x86\x92 B"));
    copyBtn.setTooltip (fr ("Copie le réglage en cours dans l'autre mémoire."));
    copyBtn.onClick = [this] { proc.copyToOtherSlot(); };
    addAndMakeVisible (copyBtn);

    const char* hpfName[5] = { "Off", "25", "35", "60", "100" };
    for (int i = 0; i < 5; ++i)
    {
        hpfBtn[i].setButtonText (hpfName[i]);
        hpfBtn[i].setTooltip (fr ("Coupe-bas de détection (12 dB/oct) : ce qui est sous cette fréquence reste propre, le reste est lissé. Off : le grave est écrêté comme le reste, et peut saturer. 25 ou 35 Hz épargnent la sub, 60 Hz aussi la fondamentale du kick et de la 808, 100 Hz tout le grave."));
        hpfBtn[i].setConnectedEdges ((i > 0 ? juce::Button::ConnectedOnLeft : 0) | (i < 4 ? juce::Button::ConnectedOnRight : 0));
        hpfBtn[i].onClick = [this, i] { setParam ("hpf", (float) i); };
        addAndMakeVisible (hpfBtn[i]);
    }


    bypassBtn.setClickingTogglesState (true);
    bypassBtn.setColour (juce::TextButton::buttonOnColourId, ui::bypassOn);
    bypassBtn.setColour (juce::TextButton::textColourOnId, juce::Colours::white);
    bypassBtn.setTooltip (fr ("Bypass : signal d'origine, latence compensée et sans clic."));
    addAndMakeVisible (bypassBtn);
    bypassAtt = std::make_unique<ButtonAtt> (proc.apvts, "bypass", bypassBtn);

    tipsBtn.setButtonText ("Tips");
    tipsBtn.setTooltip (fr ("Affiche les info-bulles."));
    addAndMakeVisible (tipsBtn);
    tipsAtt = std::make_unique<ButtonAtt> (proc.apvts, "tips", tipsBtn);

    // clip character (like the G21's diode selector) and threshold slope (Clip Range)
    for (int i = 0; i < 4; ++i)
    {
        charBtn[i].setButtonText (charName[i]);
        charBtn[i].setTooltip (fr (charText[i]));
        charBtn[i].onClick = [this, i] { setParam ("character", (float) i); };
        addAndMakeVisible (charBtn[i]);
    }
    for (int i = 0; i < 3; ++i)
    {
        slopeBtn[i].setButtonText (slopeName[i]);
        slopeBtn[i].setTooltip (fr (slopeText[i]));
        slopeBtn[i].onClick = [this, i] { setParam ("slope", (float) i); };
        addAndMakeVisible (slopeBtn[i]);
    }

    gainMatchBtn.setButtonText ("Gain match");
    gainMatchBtn.setTooltip (fr ("Baisse le signal en Bypass au niveau du son lissé, pour comparer à niveau égal. Ne touche jamais au son traité."));
    addAndMakeVisible (gainMatchBtn);
    gainMatchAtt = std::make_unique<ButtonAtt> (proc.apvts, "gainmatch", gainMatchBtn);

    deltaBtn.setButtonText (fr ("Delta (écouter ce qui est retiré)"));
    deltaBtn.setTooltip (fr ("N'écoute que ce que Smooth retire. Doit rester discret : des claquements et du souffle, sans musique reconnaissable."));
    addAndMakeVisible (deltaBtn);
    deltaAtt = std::make_unique<ButtonAtt> (proc.apvts, "delta", deltaBtn);

    setSize (baseW, baseH);
    startTimerHz (30);
}

SmoothView::~SmoothView()
{
    stopTimer();
    tooltipWindow.reset();
    setLookAndFeel (nullptr);
}

void SmoothView::setupKnob (Knob& k, const juce::String& paramId, const juce::String& title, const juce::String& tip)
{
    k.paramId = paramId; k.title = title;
    k.slider.setRotaryParameters (juce::MathConstants<float>::pi * -0.75f, juce::MathConstants<float>::pi * 0.75f, true);
    k.slider.setTooltip (tip);
    k.slider.setMouseDragSensitivity (220);
    k.slider.setVelocityBasedMode (false);
    addAndMakeVisible (k.slider);
    k.att = std::make_unique<SliderAtt> (proc.apvts, paramId, k.slider);
    if (auto* prm = dynamic_cast<juce::RangedAudioParameter*> (proc.apvts.getParameter (paramId)))
        k.slider.setDoubleClickReturnValue (true, prm->convertFrom0to1 (prm->getDefaultValue()));
    k.slider.onValueChange = [this] { repaint(); };
}

void SmoothView::setParam (const juce::String& id, float value)
{
    if (auto* prm = proc.apvts.getParameter (id))
    {
        prm->beginChangeGesture();
        prm->setValueNotifyingHost (prm->convertTo0to1 (value));
        prm->endChangeGesture();
    }
}

float SmoothView::param (const juce::String& id) const { return proc.apvts.getRawParameterValue (id)->load(); }

juce::String SmoothView::paramText (const juce::String& id) const
{
    if (auto* prm = proc.apvts.getParameter (id)) return prm->getCurrentValueAsText();
    return {};
}

void SmoothView::resized()
{
    // ---- header (right to left)
    const int hy = 14, hh = 28;
    int x = baseW - 20;
    auto place = [&] (juce::Component& c, int w, int gap) { x -= w; c.setBounds (x, hy, w, hh); x -= gap; };
    place (tipsBtn, 54, 12);
    place (bypassBtn, 78, 14);
    for (int i = 4; i >= 0; --i) place (hpfBtn[i], i == 4 ? 42 : 36, i > 0 ? 0 : 6);
    hpfLabel = { x - 62, hy, 62, hh }; x -= 62 + 16;
    place (copyBtn, 58, 8);
    place (abBtn[1], 32, 6);
    place (abBtn[0], 32, 10);
    place (presetBox, 124, 0);

    // ---- panels
    lissagePanel = { 20, 70, 262, 326 };
    analysePanel = { 296, 70, 804, 326 };
    avancePanel = { 20, 410, 1080, 122 };
    display = { 312, 98, 772, 282 };

    smoothKnob.slider.setBounds (76, 112, 150, 150);
    outKnob.slider.setBounds (151 - 31, 304, 62, 62);

    // bottom panel: character, slope, output
    charCol = { 36, 446, 380, 80 };
    slopeCol = { 452, 446, 252, 80 };
    outCol = { 744, 446, 340, 80 };

    for (int i = 0; i < 4; ++i) charBtn[i].setBounds (charCol.getX() + i * 96, 466, 92, 28);
    for (int i = 0; i < 3; ++i) slopeBtn[i].setBounds (slopeCol.getX() + i * 84, 466, 80, 28);

    gainMatchBtn.setBounds (outCol.getX(), 466, 170, 26);
    deltaBtn.setBounds (outCol.getX(), 494, outCol.getWidth(), 26);
}

void SmoothView::timerCallback()
{
    const int chr = juce::jlimit (0, 3, (int) param ("character")), slp = juce::jlimit (0, 2, (int) param ("slope")),
              hpf = juce::jlimit (0, 4, (int) param ("hpf"));
    for (int i = 0; i < 4; ++i) charBtn[i].setToggleState (i == chr, juce::dontSendNotification);
    for (int i = 0; i < 3; ++i) slopeBtn[i].setToggleState (i == slp, juce::dontSendNotification);
    for (int i = 0; i < 5; ++i) hpfBtn[i].setToggleState (i == hpf, juce::dontSendNotification);
    abBtn[0].setToggleState (proc.currentAB == 0, juce::dontSendNotification);
    abBtn[1].setToggleState (proc.currentAB == 1, juce::dontSendNotification);

    const bool tips = param ("tips") > 0.5f;
    if (tips && tooltipWindow == nullptr) tooltipWindow = std::make_unique<juce::TooltipWindow> (this, 600);
    else if (! tips && tooltipWindow != nullptr) tooltipWindow.reset();

    auto follow = [] (float& v, float target) { v = target > v ? target : v + 0.35f * (target - v); };
    follow (meterIn, proc.engine.meterInDb.load());
    follow (meterOut, proc.engine.meterOutDb.load());
    // zone LEDs: light at once, fade over ~0.3 s
    for (int z = 0; z < sm::Engine::numZones; ++z)
        zoneLed[z] = std::max (proc.engine.zoneNowDb[z].load(), zoneLed[z] * 0.8f);
    repaint();
}

void SmoothView::mouseDown (const juce::MouseEvent& e)
{
    // click on a MAX value: reset the held maxima
    for (auto& r : zoneMaxRect)
        if (r.contains (e.getPosition())) { proc.engine.zoneResetMax = true; return; }
}

// ---------------------------------------------------------------- painting
void SmoothView::drawLed (juce::Graphics& g, juce::Point<float> c, bool on, float d)
{
    using namespace juce;
    auto led = Rectangle<float> (d, d).withCentre (c);
    if (on)
    {
        g.setColour (ui::amber.withAlpha (0.30f));
        g.fillEllipse (led.expanded (3.0f));
        g.setGradientFill (ColourGradient (ui::amber.brighter (0.6f), c.x, c.y - 1.0f, ui::amber.darker (0.1f), c.x, led.getBottom(), true));
    }
    else
        g.setGradientFill (ColourGradient (ui::ledOff.brighter (0.15f), c.x, led.getY(), ui::ledOff.darker (0.25f), c.x, led.getBottom(), false));
    g.fillEllipse (led);
    g.setColour (Colour (0xff5f5b55).withAlpha (0.9f));
    g.drawEllipse (led, 0.8f);
}

void SmoothView::drawPanel (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& title, const juce::String& sub)
{
    auto rf = r.toFloat();
    g.setColour (ui::faceHi.withAlpha (0.55f));
    g.fillRoundedRectangle (rf, 5.0f);
    g.setColour (ui::line.withAlpha (0.75f));
    g.drawRoundedRectangle (rf.reduced (0.5f), 5.0f, 1.0f);
    g.setColour (juce::Colours::white.withAlpha (0.6f));
    g.drawLine (rf.getX() + 5.0f, rf.getY() + 1.5f, rf.getRight() - 5.0f, rf.getY() + 1.5f, 1.0f);

    g.setColour (ui::ink);
    g.setFont (ui::font (12.0f, 3, 0.22f));
    const int tx = r.getX() + 16, ty = r.getY() + 10;
    g.drawText (title, tx, ty, 300, 16, juce::Justification::centredLeft);
    if (sub.isNotEmpty())
    {
        const int tw = (int) std::ceil (juce::GlyphArrangement::getStringWidth (ui::font (12.0f, 3, 0.22f), title));
        g.setColour (ui::sub);
        g.setFont (ui::font (11.5f, 1));
        g.drawText (sub, tx + tw + 10, ty, 600, 16, juce::Justification::centredLeft);
    }
}

static void caption (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& text)
{
    const auto f = ui::font (9.5f, 3, 0.18f);
    const int w = (int) std::ceil (juce::GlyphArrangement::getStringWidth (f, text));
    g.setColour (ui::sub);
    g.setFont (f);
    g.drawText (text, r.getX(), r.getY(), w + 2, 14, juce::Justification::centredLeft);
    g.setColour (ui::lineSoft);
    g.drawHorizontalLine (r.getY() + 7, (float) (r.getX() + w + 8), (float) r.getRight());
}

void SmoothView::drawKnobCaption (juce::Graphics& g, const Knob& k, int titleSize, int valueSize, bool valueBold)
{
    auto b = k.slider.getBounds();
    g.setColour (ui::sub);
    g.setFont (ui::font ((float) titleSize, 3, 0.13f));
    g.drawText (k.title, b.getCentreX() - 60, b.getY() - titleSize - 6, 120, titleSize + 4, juce::Justification::centred);
    g.setColour (ui::ink);
    g.setFont (ui::font ((float) valueSize, valueBold ? 2 : 2));
    g.drawText (paramText (k.paramId), b.getCentreX() - 60, b.getBottom() + 1, 120, valueSize + 6, juce::Justification::centred);
}

void SmoothView::drawMeterBar (juce::Graphics& g, juce::Rectangle<float> r, float db, const juce::String& label)
{
    g.setColour (ui::dispSub);
    g.setFont (ui::font (9.0f, 3, 0.1f));
    g.drawText (label, r.withHeight (12).translated (0, -16).expanded (12, 0), juce::Justification::centred);
    auto bar = r.withSizeKeepingCentre (10.0f, r.getHeight());
    g.setColour (ui::dispLine);
    g.fillRect (bar);
    const float norm = juce::jlimit (0.0f, 1.0f, (db + 48.0f) / 48.0f);
    auto fill = bar.withTop (bar.getBottom() - bar.getHeight() * norm);
    g.setGradientFill (juce::ColourGradient (ui::amber, 0, bar.getY(), ui::dispInk, 0, bar.getBottom(), false));
    g.fillRect (fill);
    g.setColour (ui::dispSub);
    g.setFont (ui::font (10.0f, 2));
    g.drawText (db < -99 ? fr ("\xe2\x88\x92\xe2\x88\x9e") : num (db, 1), r.withY (r.getBottom() + 4).withHeight (14).expanded (14, 0), juce::Justification::centred);
}

void SmoothView::drawAnalysis (juce::Graphics& g, juce::Rectangle<int> d)
{
    using namespace juce;
    ui::drawDisplay (g, d.toFloat(), 4.0f);
    auto& e = proc.engine;

    drawMeterBar (g, { (float) d.getX() + 14, (float) d.getY() + 28, 30, (float) d.getHeight() - 60 }, meterIn, "IN");
    drawMeterBar (g, { (float) d.getRight() - 44, (float) d.getY() + 28, 30, (float) d.getHeight() - 60 }, meterOut, "OUT");

    const float gx = (float) d.getX() + 58, gw = (float) d.getWidth() - 116;

    // ---- three zones: LED, average shaving while it works, held max (click to reset)
    struct Z { const char* name; const char* range; };
    const Z zn[3] = { { "GRAVE", "< 200 Hz" }, { "MÉDIUM", "200 Hz – 3 kHz" }, { "AIGU", "> 3 kHz" } };
    const float zw = gw / 3.0f, zy = (float) d.getY() + 22;
    auto dbText = [] (float v) { return v < 0.05f ? String (fr ("—")) : num (-v, 1) + " dB"; };
    for (int z = 0; z < 3; ++z)
    {
        const float x = gx + zw * (float) z, cx = x + zw * 0.5f;
        if (z > 0)
        {
            g.setColour (ui::dispLine);
            g.drawVerticalLine ((int) x, zy, zy + 168);
        }
        g.setColour (ui::dispInk);
        g.setFont (ui::font (11.0f, 3, 0.18f));
        g.drawText (fr (zn[z].name), Rectangle<float> (x, zy, zw, 14), Justification::centred);
        g.setColour (ui::dispSub);
        g.setFont (ui::font (9.0f, 2, 0.05f));
        g.drawText (fr (zn[z].range), Rectangle<float> (x, zy + 16, zw, 12), Justification::centred);

        // LED: brightness follows how much is being shaved right now (full at 3 dB)
        const float lvl = jlimit (0.0f, 1.0f, zoneLed[z] / 3.0f);
        const Point<float> c (cx, zy + 58);
        auto led = Rectangle<float> (18, 18).withCentre (c);
        if (lvl > 0.02f)
        {
            g.setColour (ui::amber.withAlpha (0.12f + 0.3f * lvl));
            g.fillEllipse (led.expanded (4.0f + 6.0f * lvl));
            const Colour on = ui::ledOff.interpolatedWith (ui::amber, 0.35f + 0.65f * lvl);
            g.setGradientFill (ColourGradient (on.brighter (0.5f), c.x, c.y - 2.0f, on.darker (0.15f), c.x, led.getBottom(), true));
        }
        else
            g.setGradientFill (ColourGradient (ui::ledOff.brighter (0.15f), c.x, led.getY(), ui::ledOff.darker (0.25f), c.x, led.getBottom(), false));
        g.fillEllipse (led);
        g.setColour (Colour (0xff5f5b55).withAlpha (0.9f));
        g.drawEllipse (led, 0.8f);

        // average and held max
        const float avg = e.zoneAvgDb[z].load(), mx = e.zoneMaxDb[z].load();
        g.setColour (ui::dispSub);
        g.setFont (ui::font (9.0f, 3, 0.12f));
        g.drawText (fr ("MOYENNE"), Rectangle<float> (x, zy + 86, zw, 12), Justification::centred);
        g.setColour (ui::dispInk);
        g.setFont (ui::font (18.0f, 2));
        g.drawText (dbText (avg), Rectangle<float> (x, zy + 99, zw, 24), Justification::centred);
        g.setColour (ui::dispSub);
        g.setFont (ui::font (9.0f, 3, 0.12f));
        g.drawText ("MAX", Rectangle<float> (x, zy + 130, zw, 12), Justification::centred);
        g.setColour (mx > 0.05f ? ui::amber : ui::dispSub);
        g.setFont (ui::font (14.0f, 2));
        g.drawText (dbText (mx), Rectangle<float> (x, zy + 143, zw, 20), Justification::centred);
        zoneMaxRect[z] = Rectangle<float> (x + zw * 0.25f, zy + 128, zw * 0.5f, 38).toNearestInt();
    }
    g.setColour (ui::dispSub.withAlpha (0.7f));
    g.setFont (ui::font (8.5f, 2, 0.04f));
    g.drawText (fr ("Clic sur un MAX pour remettre à zéro"), Rectangle<float> (gx, zy + 172, gw, 12), Justification::centred);
    const float stripBottom = zy + 186;

    // readouts
    struct R { const char* label; String value; Colour col; };
    auto dbr = [] (float v) { return num (-v, 1) + " dB"; };
    const R rd[4] = { { "CRÊTES", dbr (e.peakRedDb.load()), ui::amber },
                      { "ROTATION", dbr (e.rotationDb.load()), ui::dispInk },
                      { "ÉCRÊTAGE", dbr (e.clipDb.load()), ui::dispInk },
                      { "CREST OUT", num (e.crestOutDb.load(), 1) + " dB", ui::dispInk } };
    const float cw = gw / 4.0f, ry = stripBottom + 22;
    for (int i = 0; i < 4; ++i)
    {
        const float x = gx + cw * (float) i;
        g.setColour (ui::dispSub);
        g.setFont (ui::font (9.0f, 3, 0.12f));
        g.drawText (fr (rd[i].label), (int) x, (int) ry, (int) cw, 12, Justification::centredLeft);
        g.setColour (rd[i].col);
        g.setFont (ui::font (16.0f, 2));
        g.drawText (rd[i].value, (int) x, (int) ry + 13, (int) cw, 22, Justification::centredLeft);
    }
}

void SmoothView::paint (juce::Graphics& g)
{
    using namespace juce;
    g.setGradientFill (ColourGradient (Colour (0xffdedcd7), 0, 0, Colour (0xffd1cfca), 0, (float) baseH, false));
    g.fillAll();

    // header
    g.setColour (ui::ink);
    g.setFont (ui::font (15.0f, 3, 0.3f));
    g.drawText ("SMOOTH", 20, 14, 120, 28, Justification::centredLeft);
    const int tw = (int) std::ceil (GlyphArrangement::getStringWidth (ui::font (15.0f, 3, 0.3f), "SMOOTH"));
    g.setColour (ui::sub);
    g.setFont (ui::font (11.0f, 2));
    g.drawText ("Dietcoke audio", 20 + tw + 8, 15, 120, 28, Justification::centredLeft);
    g.setColour (ui::lineSoft);
    g.drawHorizontalLine (56, 20.0f, (float) baseW - 20.0f);
    g.setColour (Colours::white.withAlpha (0.6f));
    g.drawHorizontalLine (57, 20.0f, (float) baseW - 20.0f);
    g.setColour (ui::sub);
    g.setFont (ui::font (11.0f, 2));
    g.drawText ("Coupe-bas", hpfLabel, Justification::centredRight);

    // LISSAGE
    drawPanel (g, lissagePanel, "LISSAGE");
    {
        auto b = smoothKnob.slider.getBounds();
        g.setColour (ui::sub);
        g.setFont (ui::font (10.0f, 3, 0.14f));
        g.drawText ("SMOOTH", b.getCentreX() - 60, b.getY() - 14, 120, 12, Justification::centred);
        g.setColour (ui::ink);
        g.setFont (ui::font (16.0f, 2));
        g.drawText (paramText ("smooth"), b.getCentreX() - 60, b.getBottom() - 2, 120, 22, Justification::centred);
        drawKnobCaption (g, outKnob, 10, 12);
    }

    // ANALYSE
    drawPanel (g, analysePanel, "ANALYSE");
    drawAnalysis (g, display);

    // AVANCÉ
    drawPanel (g, avancePanel, fr ("ÉCRÊTAGE"));
    caption (g, charCol.withHeight (14), fr ("CARACTÈRE"));
    caption (g, slopeCol.withHeight (14), "PENTE");

    caption (g, outCol.withHeight (14), "SORTIE");
    if (param ("gainmatch") > 0.5f)
    {
        g.setColour (ui::sub);
        g.setFont (ui::font (11.0f, 2));
        g.drawText (fr ("Bypass : ") + num (-proc.engine.gainMatchDb.load(), 1, true) + " dB", outCol.getX() + 180, 472, 200, 14, Justification::centredLeft);
    }
}
