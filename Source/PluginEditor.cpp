#include "PluginEditor.h"

namespace
{
using ui::fr; using ui::num;

const char* charName[4] = { "net", "ferme", "doux", "rond" };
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
const char* slopeName[3] = { "blanc", "rose", "rouge" };
const char* slopeText[3] = {
    "Blanc. Même seuil à toutes les fréquences (Clip Range White sur le G21).",
    "Rose. Le seuil baisse de 3 dB/oct entre 500 Hz et 4 kHz : chaque zone est traitée selon son niveau naturel, les aigus sont contenus un peu plus tôt.",
    "Rouge. Le seuil baisse de 5 dB/oct entre 500 Hz et 4 kHz : aigus contenus nettement plus tôt, pour adoucir une source brillante ou agressive."
};
}

SmoothView::SmoothView (SmoothProcessor& p) : proc (p)
{
    setLookAndFeel (&lnf);

    setupKnob (smoothKnob, "smooth", "smooth",
               fr ("Seuil de lissage, en dB sous 0 dBFS. Seules les crêtes qui le dépassent sont adoucies (après la rotation de "
                   "phase) : les passages plus calmes restent intacts. Descends-le jusqu'à ce que les disques réagissent sur les crêtes "
                   "des passages forts. Sur un bus moins fort, descends le seuil. Tout à gauche : Off."));
    setupKnob (outKnob, "output", "sortie", fr ("Gain de sortie, comme le trim du G21 : pour comparer à niveau égal ou ajuster ce qui entre dans le limiteur."));

    setupKnob (lowKnob, "low", "grave",
               fr ("Grave : dose ce que l'écrêtage fait au kick et à la 808. À gauche, le grave est protégé et reste propre. À 0, il est écrêté "
                   "comme le reste. À droite, il est poussé dans l'écrêtage et sature davantage. Le niveau du grave ne change pas en soi : "
                   "seule sa part d'écrêtage change."));
    lowKnob.slider.getProperties().set ("bi", true);
    outKnob.slider.getProperties().set ("bi", true);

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
        abBtn[s].setButtonText (s == 0 ? "a" : "b");
        abBtn[s].setTooltip (fr ("Comparateur A/B : deux mémoires de réglages. Le réglage en cours est mémorisé quand tu bascules."));
        abBtn[s].onClick = [this, s] { proc.selectAB (s); };
        addAndMakeVisible (abBtn[s]);
    }
    copyBtn.setButtonText (fr ("a \xe2\x86\x92 b"));
    copyBtn.setTooltip (fr ("Copie le réglage en cours dans l'autre mémoire."));
    copyBtn.onClick = [this] { proc.copyToOtherSlot(); };
    addAndMakeVisible (copyBtn);

    bypassBtn.setClickingTogglesState (true);
    bypassBtn.setColour (juce::TextButton::buttonOnColourId, ui::deep);
    bypassBtn.setColour (juce::TextButton::textColourOnId, juce::Colours::white);
    bypassBtn.setTooltip (fr ("Bypass : signal d'origine, latence compensée et sans clic."));
    addAndMakeVisible (bypassBtn);
    bypassAtt = std::make_unique<ButtonAtt> (proc.apvts, "bypass", bypassBtn);

    tipsBtn.setButtonText ("tips");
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

    gainMatchBtn.setButtonText ("gain match");
    gainMatchBtn.setTooltip (fr ("Baisse le signal en Bypass au niveau du son lissé, pour comparer à niveau égal. Ne touche jamais au son traité."));
    addAndMakeVisible (gainMatchBtn);
    gainMatchAtt = std::make_unique<ButtonAtt> (proc.apvts, "gainmatch", gainMatchBtn);

    deltaBtn.setButtonText ("delta");
    deltaBtn.setTooltip (fr ("N'écoute que ce que Smooth retire. Doit rester discret : des claquements et du souffle, sans musique reconnaissable."));
    addAndMakeVisible (deltaBtn);
    deltaAtt = std::make_unique<ButtonAtt> (proc.apvts, "delta", deltaBtn);

    setOpaque (true);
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
    ui::placeTopBar (baseW, { &abBtn[0], &abBtn[1], &copyBtn }, &presetBox, { &bypassBtn, &tipsBtn });

    ui::placeKnob (smoothKnob.slider, 140, 262, 60);
    ui::placeKnob (outKnob.slider, 300, 150, 27);
    ui::placeKnob (lowKnob.slider, 300, 300, 27);

    const ui::Buttons chars { &charBtn[0], &charBtn[1], &charBtn[2], &charBtn[3] }, slopes { &slopeBtn[0], &slopeBtn[1], &slopeBtn[2] };
    const int gw = ui::segmentWidth ({ &gainMatchBtn }), dw = ui::segmentWidth ({ &deltaBtn });
    const int x0 = 24, x3 = baseW - 24 - gw - 6 - dw, cw = ui::segmentWidth (chars), sw = ui::segmentWidth (slopes);
    charTrack = ui::placeSegment (chars, x0, 422);
    slopeTrack = ui::placeSegment (slopes, (x0 + cw + x3 - sw) / 2, 422);
    outTrack = ui::placeSegment ({ &gainMatchBtn }, x3, 422);
    ui::placeSegment ({ &deltaBtn }, x3 + gw + 6, 422);

    const float zw = 110.0f;
    for (int z = 0; z < 3; ++z)
        zoneMaxRect[z] = juce::Rectangle<float> ((float) display.getCentreX() + (float) (z - 1) * 116.0f - zw * 0.5f, 246.0f, zw, 24.0f).toNearestInt();
}

void SmoothView::timerCallback()
{
    const int chr = juce::jlimit (0, 3, (int) param ("character")), slp = juce::jlimit (0, 2, (int) param ("slope"));
    for (int i = 0; i < 4; ++i) charBtn[i].setToggleState (i == chr, juce::dontSendNotification);
    for (int i = 0; i < 3; ++i) slopeBtn[i].setToggleState (i == slp, juce::dontSendNotification);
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
    repaint (display);
    repaint (outTrack.getX(), outTrack.getY() - 24, 200, 20);
}

void SmoothView::mouseDown (const juce::MouseEvent& e)
{
    // click on a MAX value: reset the held maxima
    for (auto& r : zoneMaxRect)
        if (r.contains (e.getPosition())) { proc.engine.zoneResetMax = true; return; }
}

// ---------------------------------------------------------------- painting
void SmoothView::drawAnalysis (juce::Graphics& g)
{
    using namespace juce;
    const auto centred = Justification::centred;
    auto& e = proc.engine;
    ui::drawPanel (g, display);

    // ---- levels, on both sides
    auto level = [&] (float cx, float db, const char* label)
    {
        ui::text (g, label, { cx - 20, 78, 40, 18 }, 13.0f, 1, centred);
        const Rectangle<float> bar (cx - 4, 102, 8, 172);
        g.setColour (ui::off);
        g.fillRoundedRectangle (bar, 4.0f);
        const float h = bar.getHeight() * jlimit (0.0f, 1.0f, (db + 48.0f) / 48.0f);
        g.setColour (ui::deep);
        if (h > 1.0f) g.fillRoundedRectangle (bar.withTop (bar.getBottom() - jmax (8.0f, h)), 4.0f);
        ui::text (g, db < -99 ? fr ("\xe2\x88\x92\xe2\x88\x9e") : num (db, 1), { cx - 24, 278, 48, 18 }, 12.0f, 2, centred);
    };
    level ((float) display.getX() + 30, meterIn, "in");
    level ((float) display.getRight() - 30, meterOut, "out");

    // ---- three zones: a disc that grows with what is being shaved right now, the average while it works, the held maximum
    struct Z { const char* name; const char* range; };
    const Z zn[3] = { { "grave", "< 200 Hz" }, { "médium", "0,2 – 3 kHz" }, { "aigu", "> 3 kHz" } };
    auto dbText = [] (float v) { return v < 0.05f ? String (fr ("–")) : num (-v, 1) + " dB"; };
    for (int z = 0; z < 3; ++z)
    {
        const float cx = (float) zoneMaxRect[z].getCentreX(), x = cx - 58;
        ui::text (g, fr (zn[z].name), { x, 74, 116, 22 }, 16.0f, 2, centred);
        ui::text (g, fr (zn[z].range), { x, 95, 116, 17 }, 13.0f, 1, centred);
        const float k = jlimit (0.0f, 1.0f, zoneLed[z] / 3.0f), d = 22.0f + 52.0f * k;       // full at 3 dB
        g.setColour (ui::deep.withAlpha (0.4f + 0.6f * k));
        g.fillEllipse (Rectangle<float> (d, d).withCentre ({ cx, 155 }));
        ui::text (g, "moyenne", { x, 197, 116, 16 }, 12.0f, 1, centred);
        ui::text (g, dbText (e.zoneAvgDb[z].load()), { x, 212, 116, 32 }, 24.0f, 2, centred);
        ui::text (g, "max " + dbText (e.zoneMaxDb[z].load()), zoneMaxRect[z].toFloat(), 14.0f, 2, centred, ui::deep);   // click to reset
    }

    // ---- readouts
    struct Rd { const char* label; String value; };
    const Rd rd[4] = { { "crêtes", num (-e.peakRedDb.load(), 1) + " dB" }, { "rotation", num (-e.rotationDb.load(), 1) + " dB" },
                       { "écrêtage", num (-e.clipDb.load(), 1) + " dB" }, { "crest out", num (e.crestOutDb.load(), 1) + " dB" } };
    g.setColour (ui::ink.withAlpha (0.14f));
    g.fillRect ((float) display.getX() + 18, 306.0f, (float) display.getWidth() - 36, 1.0f);
    for (int i = 0; i < 4; ++i)
    {
        const Rectangle<float> c ((float) display.getX() + 14 + 102.0f * (float) i, 316, 102, 17);
        ui::text (g, fr (rd[i].label), c, 13.0f, 1, centred);
        ui::text (g, rd[i].value, c.translated (0, 18).withHeight (24), 17.0f, 2, centred, i == 0 ? ui::deep : ui::ink);
    }
}

void SmoothView::paint (juce::Graphics& g)
{
    ui::drawBackground (g, getLocalBounds().toFloat());
    ui::wordmark (g, "smooth");
    for (auto* k : { &smoothKnob, &outKnob, &lowKnob })
        ui::knobCaption (g, k->slider, k->title, paramText (k->paramId).replace ("Off", "off"));
    drawAnalysis (g);
    ui::segment (g, charTrack, fr ("caractère"));
    ui::segment (g, slopeTrack, "pente");
    ui::segment (g, outTrack, fr ("écoute"), false);
    if (param ("gainmatch") > 0.5f)
        ui::text (g, "bypass " + num (-proc.engine.gainMatchDb.load(), 1, true) + " dB", { (float) outTrack.getX() + 50, (float) outTrack.getY() - 23, 100, 18 }, 13.0f);
}
