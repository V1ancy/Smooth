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

const char* modeText[3] = {
    "Seuil linéaire et écrêtage net : le plus transparent, idéal quand le mix est déjà équilibré.",
    "Seuil rose (−3 dB/oct) et écrêtage doux : chaque zone est traitée selon son niveau naturel.",
    "Seuil rouge (−5 dB/oct) et écrêtage arrondi : aigus contenus plus tôt, rendu plus chaud et rond."
};
}

SmoothView::SmoothView (SmoothProcessor& p) : proc (p)
{
    setLookAndFeel (&lnf);

    setupKnob (smoothKnob, "smooth", "SMOOTH",
               fr ("Quantité de lissage. Les crêtes passent d'abord par la rotation de phase, puis sont écrêtées en douceur "
                   "seulement si nécessaire. Le seuil suit le niveau du morceau : le même réglage se comporte pareil sur un bus "
                   "ou sur le master. 0 % : rien n'est écrêté."));
    setupKnob (ceilKnob, "ceiling", "CEILING",
               fr ("Plafond de sortie, écrêté en douceur et suréchantillonné. Tout en haut : Off (sur un bus, par exemple)."));
    setupKnob (outKnob, "output", "OUTPUT", fr ("Gain de sortie, appliqué avant le Ceiling."));
    setupKnob (bandKnob[0], "low", "LOW",
               fr ("Seuil du grave (sous 110 Hz), relatif au seuil général. Le grave n'est pas écrêté : il est contenu par un gain "
                   "qui anticipe chaque crête et varie sur la durée d'un cycle, sans distorsion d'intermodulation. Valeur positive : "
                   "le grave est moins contenu."));
    setupKnob (bandKnob[1], "mid", "MID", fr ("Seuil du médium (110 Hz à 4 kHz), relatif au seuil général. Valeur positive : moins d'écrêtage."));
    setupKnob (bandKnob[2], "high", "HIGH", fr ("Seuil de l'aigu (au-dessus de 4 kHz), relatif au seuil général. Valeur négative : les aigus sont contenus plus tôt."));
    setupKnob (tightKnob, "tight", "TIGHT",
               fr ("Resserre le grave : raccourcit la queue des kicks et des basses qui traînent, sans toucher à l'attaque. "
                   "Les notes qui résonnent (détectées par un banc de filtres) sont aussi atténuées avec des filtres en cloche "
                   "dynamiques. Agit plus fort quand le grave est haut par rapport au seuil."));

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

    phaseBtn.setButtonText ("Rotation de phase");
    phaseBtn.setTooltip (fr ("Rotation de phase automatique, comme sur le Gyraf G21 : rend les formes d'onde asymétriques (voix, cuivres, kicks) "
                             "plus symétriques, ce qui abaisse leurs crêtes sans rien écrêter. Laisse-la active."));
    addAndMakeVisible (phaseBtn);
    phaseAtt = std::make_unique<ButtonAtt> (proc.apvts, "phase", phaseBtn);

    const char* hpfName[3] = { "Off", "30", "60" };
    for (int i = 0; i < 3; ++i)
    {
        hpfBtn[i].setButtonText (hpfName[i]);
        hpfBtn[i].setTooltip (fr ("Coupe-bas de détection : le sub sous cette fréquence ne déclenche pas l'écrêtage (il reste contenu par la bande LOW)."));
        hpfBtn[i].setConnectedEdges ((i > 0 ? juce::Button::ConnectedOnLeft : 0) | (i < 2 ? juce::Button::ConnectedOnRight : 0));
        hpfBtn[i].onClick = [this, i] { setParam ("hpf", (float) i); };
        addAndMakeVisible (hpfBtn[i]);
    }

    osBtn.setButtonText ("Oversampling");
    osBtn.setTooltip (fr ("Écrêtage et Ceiling suréchantillonnés ×4 : pas de repliement, crêtes inter-échantillons contenues. "
                          "Désactivé : plus léger pour le processeur, même latence."));
    addAndMakeVisible (osBtn);
    osAtt = std::make_unique<ButtonAtt> (proc.apvts, "oversampling", osBtn);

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

    // soft clip modes
    const char* modeName[3] = { "Clair", "Équilibré", "Rond" };
    for (int i = 0; i < 3; ++i)
    {
        modeBtn[i].setButtonText (fr (modeName[i]));
        modeBtn[i].setTooltip (fr (modeText[i]));
        modeBtn[i].onClick = [this, i] { setParam ("mode", (float) i); };
        addAndMakeVisible (modeBtn[i]);
    }

    gainMatchBtn.setButtonText ("Gain match");
    gainMatchBtn.setTooltip (fr ("Compense lentement la perte de niveau due au lissage, pour comparer à niveau égal avec le Bypass. N'affecte pas Output."));
    addAndMakeVisible (gainMatchBtn);
    gainMatchAtt = std::make_unique<ButtonAtt> (proc.apvts, "gainmatch", gainMatchBtn);

    deltaBtn.setButtonText (fr ("Delta (écouter ce qui est retiré)"));
    deltaBtn.setTooltip (fr ("N'écoute que ce que Smooth retire : écrêtage, grave contenu, Tight et résonances. Doit rester discret."));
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
    place (osBtn, 112, 14);
    for (int i = 2; i >= 0; --i) place (hpfBtn[i], 38, i > 0 ? 0 : 6);
    hpfLabel = { x - 62, hy, 62, hh }; x -= 62 + 16;
    place (phaseBtn, 146, 16);
    place (copyBtn, 58, 8);
    place (abBtn[1], 32, 6);
    place (abBtn[0], 32, 10);
    place (presetBox, 124, 0);

    // ---- panels
    lissagePanel = { 20, 70, 262, 326 };
    analysePanel = { 296, 70, 804, 326 };
    avancePanel = { 20, 410, 1080, 260 };
    display = { 312, 98, 772, 282 };

    smoothKnob.slider.setBounds (76, 112, 150, 150);
    ceilKnob.slider.setBounds (93 - 31, 304, 62, 62);
    outKnob.slider.setBounds (209 - 31, 304, 62, 62);

    // advanced columns
    bandCol = { 36, 446, 445, 214 };
    softCol = { 509, 446, 304, 214 };
    outCol = { 841, 446, 243, 214 };
    for (int b = 0; b < 3; ++b)
    {
        bandArea[b] = { bandCol.getX() + b * 148, bandCol.getY(), 148, 140 };
        bandKnob[b].slider.setBounds (bandArea[b].getCentreX() - 32, 486, 64, 64);
    }
    tightArea = { bandArea[0].getX(), 586, 148, 80 };
    tightKnob.slider.setBounds (tightArea.getCentreX() - 24, 603, 48, 48);

    const int bw = (softCol.getWidth() - 8) / 3;
    for (int i = 0; i < 3; ++i) modeBtn[i].setBounds (softCol.getX() + i * (bw + 4), 488, bw, 28);

    gainMatchBtn.setBounds (outCol.getX(), 466, outCol.getWidth(), 26);
    deltaBtn.setBounds (outCol.getX(), 494, outCol.getWidth(), 26);
}

void SmoothView::timerCallback()
{
    const int mode = juce::jlimit (0, 2, (int) param ("mode")), hpf = juce::jlimit (0, 2, (int) param ("hpf"));
    for (int i = 0; i < 3; ++i)
    {
        modeBtn[i].setToggleState (i == mode, juce::dontSendNotification);
        hpfBtn[i].setToggleState (i == hpf, juce::dontSendNotification);
    }
    abBtn[0].setToggleState (proc.currentAB == 0, juce::dontSendNotification);
    abBtn[1].setToggleState (proc.currentAB == 1, juce::dontSendNotification);

    const bool tips = param ("tips") > 0.5f;
    if (tips && tooltipWindow == nullptr) tooltipWindow = std::make_unique<juce::TooltipWindow> (this, 600);
    else if (! tips && tooltipWindow != nullptr) tooltipWindow.reset();

    auto follow = [] (float& v, float target) { v = target > v ? target : v + 0.35f * (target - v); };
    follow (meterIn, proc.engine.meterInDb.load());
    follow (meterOut, proc.engine.meterOutDb.load());
    repaint();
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
    auto wave = Rectangle<float> (gx, (float) d.getY() + 14, gw, 150);
    const float mid = wave.getCentreY(), half = wave.getHeight() * 0.5f * 0.92f;

    g.setColour (ui::dispLine);
    g.drawHorizontalLine ((int) mid, wave.getX(), wave.getRight());

    const int N = sm::Engine::scopeCols, w0 = e.scope.writeCol.load();
    const float colW = gw / (float) N;
    auto yOf = [&] (float v) { return mid - jlimit (-1.0f, 1.0f, v) * half; };
    for (int i = 0; i < N; ++i)
    {
        const int c = (w0 + i) % N;
        const float x = wave.getX() + (float) i * colW;
        const float oh = e.scope.outHi[c], ol = e.scope.outLo[c], ih = e.scope.inHi[c], il = e.scope.inLo[c];
        // processed: cream above the centre line, darker below
        g.setColour (ui::dispInk.withAlpha (0.92f));
        if (oh > 0) g.fillRect (x, yOf (oh), colW + 0.4f, mid - yOf (oh));
        g.setColour (ui::dispSub.withAlpha (0.55f));
        if (ol < 0) g.fillRect (x, mid, colW + 0.4f, yOf (ol) - mid);
        // what was removed: amber
        g.setColour (ui::amber.withAlpha (0.9f));
        if (ih > oh && ih > 0) g.fillRect (x, yOf (ih), colW + 0.4f, yOf (std::max (oh, 0.0f)) - yOf (ih));
        if (il < ol && il < 0) g.fillRect (x, yOf (std::min (ol, 0.0f)), colW + 0.4f, yOf (il) - yOf (std::min (ol, 0.0f)));
    }

    // programme threshold (as seen by the low end)
    const float thr = Decibels::decibelsToGain (e.thresholdDb.load());
    if (thr < 1.05f && param ("smooth") > 0.5f)
    {
        const float ty = yOf (thr);
        g.setColour (ui::amber.withAlpha (0.55f));
        for (float x = wave.getX(); x < wave.getRight(); x += 7.0f)
            g.drawLine (x, ty, std::min (x + 3.0f, wave.getRight()), ty, 1.0f);
    }

    g.setColour (ui::dispSub);
    g.setFont (ui::font (9.0f, 3, 0.14f));
    g.drawText (fr ("RÉDUCTION DES CRÊTES"), (int) gx, (int) wave.getBottom() + 8, 300, 12, Justification::centredLeft);
    auto strip = Rectangle<float> (gx, wave.getBottom() + 24, gw, 24);
    g.setColour (Colour (0xff202124));
    g.fillRoundedRectangle (strip, 2.0f);
    g.setColour (ui::amber);
    for (int i = 0; i < N; ++i)
    {
        const float r = e.scope.red[(w0 + i) % N];
        if (r > 0.05f) g.fillRect (strip.getX() + (float) i * colW, strip.getY(), colW + 0.4f, strip.getHeight() * jlimit (0.0f, 1.0f, r / 6.0f));
    }

    // readouts
    struct R { const char* label; String value; Colour col; };
    auto dbr = [] (float v) { return num (-v, 1) + " dB"; };
    const R rd[4] = { { "CRÊTES", dbr (e.peakRedDb.load()), ui::amber },
                      { "ROTATION", dbr (e.rotationDb.load()), ui::dispInk },
                      { "ÉCRÊTAGE", dbr (e.clipDb.load()), ui::dispInk },
                      { "CREST OUT", num (e.crestOutDb.load(), 1) + " dB", ui::dispInk } };
    const float cw = gw / 4.0f, ry = strip.getBottom() + 12;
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
        const bool ceilOff = param ("ceiling") >= -0.05f;
        ceilKnob.slider.setAlpha (ceilOff ? 0.55f : 1.0f);
        drawKnobCaption (g, ceilKnob, 10, 12);
        drawKnobCaption (g, outKnob, 10, 12);
    }

    // ANALYSE
    drawPanel (g, analysePanel, "ANALYSE");
    drawAnalysis (g, display);

    // AVANCÉ
    drawPanel (g, avancePanel, fr ("AVANCÉ"), fr ("réglages fins, à laisser par défaut la plupart du temps"));
    caption (g, bandCol.withHeight (14), fr ("ÉCRÊTAGE PAR BANDE"));
    const char* bandTitle[3] = { "LOW", "MID", "HIGH" };
    const char* bandRange[3] = { "< 110 Hz", "110 Hz – 4 kHz", "> 4 kHz" };
    const bool active[3] = { proc.engine.lowRedDb.load() > 0.2f, proc.engine.midActive.load(), proc.engine.highActive.load() };
    for (int b = 0; b < 3; ++b)
    {
        auto a = bandArea[b];
        const auto f = ui::font (10.0f, 3, 0.12f);
        const float tw2 = GlyphArrangement::getStringWidth (f, bandTitle[b]);
        const float cx = (float) a.getCentreX() + 7.0f;
        drawLed (g, { cx - tw2 * 0.5f - 9.0f, 477.0f }, active[b] && param ("bypass") < 0.5f);
        g.setColour (ui::ink);
        g.setFont (f);
        g.drawText (bandTitle[b], (int) (cx - tw2 * 0.5f) - 1, 470, (int) tw2 + 4, 14, Justification::centredLeft);
        auto kb = bandKnob[b].slider.getBounds();
        g.setFont (ui::font (11.5f, 2));
        g.drawText (paramText (bandKnob[b].paramId), kb.getCentreX() - 70, kb.getBottom() + 1, 140, 16, Justification::centred);
        g.setColour (ui::sub);
        g.setFont (ui::font (10.5f, 1));
        g.drawText (fr (bandRange[b]), kb.getCentreX() - 70, kb.getBottom() + 18, 140, 14, Justification::centred);
    }
    g.setColour (Colour (0xffc9c6c0));
    g.drawHorizontalLine (tightArea.getY(), (float) tightArea.getX() + 10, (float) tightArea.getRight() - 10);
    {
        auto kb = tightKnob.slider.getBounds();
        g.setColour (ui::sub);
        g.setFont (ui::font (10.0f, 3, 0.12f));
        g.drawText ("TIGHT", kb.getCentreX() - 40, tightArea.getY() + 4, 80, 12, Justification::centred);
        g.setColour (ui::ink);
        g.setFont (ui::font (11.5f, 2));
        g.drawText (paramText ("tight"), kb.getCentreX() - 40, kb.getBottom(), 80, 15, Justification::centred);
    }

    caption (g, softCol.withHeight (14), "SOFT CLIP");
    g.setColour (ui::sub);
    g.setFont (ui::font (11.0f, 2));
    g.drawText ("Mode", softCol.getX(), 468, 100, 14, Justification::centredLeft);
    {
        const int mode = jlimit (0, 2, (int) param ("mode"));
        AttributedString s;
        s.append (fr (modeText[mode]), ui::font (11.0f, 2), ui::sub);
        s.setLineSpacing (3.0f);
        TextLayout tl; tl.createLayout (s, (float) softCol.getWidth());
        tl.draw (g, { (float) softCol.getX(), 526.0f, (float) softCol.getWidth(), 60.0f });
    }

    caption (g, outCol.withHeight (14), "SORTIE");
    if (param ("gainmatch") > 0.5f)
    {
        g.setColour (ui::sub);
        g.setFont (ui::font (11.0f, 2));
        g.drawText (fr ("Compensation : ") + num (proc.engine.gainMatchDb.load(), 1, true) + " dB", outCol.getX() + 17, 526, outCol.getWidth(), 14, Justification::centredLeft);
    }
}
