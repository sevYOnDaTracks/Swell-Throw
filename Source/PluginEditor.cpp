#include "PluginEditor.h"
#include "BinaryData.h"

namespace swellthrow
{
using namespace juce;

namespace
{
constexpr int W = 960, H = 660;
const Rectangle<int> heroArea { 28, 76, 904, 322 };
constexpr float mid = 184.0f, amp = 76.0f;      // ligne de base et hauteur max des formes d'onde dans le hero
constexpr float waveLeft = 24.0f, waveRight = 880.0f;
const char* const modeNames[] { "Reverb", "Delay", "Les deux" };

String commaNumber (float v, int decimals) { return String (v, decimals).replaceCharacter ('.', ','); }
float textWidth (const Font& f, const String& s) { return GlyphArrangement::getStringWidth (f, s); }

void drawChevron (Graphics& g, Point<float> c, float size, int direction, Colour colour)
{
    Path p;
    if (direction == 2) { p.startNewSubPath (c.x - size, c.y - size * 0.5f); p.lineTo (c.x, c.y + size * 0.5f); p.lineTo (c.x + size, c.y - size * 0.5f); }
    else { const float d = (float) direction; p.startNewSubPath (c.x - d * size * 0.5f, c.y - size); p.lineTo (c.x + d * size * 0.5f, c.y); p.lineTo (c.x - d * size * 0.5f, c.y + size); }
    g.setColour (colour);
    g.strokePath (p, PathStrokeType (1.6f, PathStrokeType::curved, PathStrokeType::rounded));
}
void drawGear (Graphics& g, Rectangle<float> r, Colour c)
{
    const auto centre = r.getCentre();
    const float outer = r.getWidth() * 0.5f;
    Path teeth;
    for (int i = 0; i < 8; ++i)
    {
        Path t;
        t.addRoundedRectangle (-outer * 0.16f, -outer, outer * 0.32f, outer * 0.5f, 1.2f);
        teeth.addPath (t, AffineTransform::rotation (MathConstants<float>::twoPi * (float) i / 8.0f).translated (centre));
    }
    g.setColour (c);
    g.fillPath (teeth);
    g.drawEllipse (Rectangle<float> (outer * 1.3f, outer * 1.3f).withCentre (centre), outer * 0.28f);
}

constexpr int sizePercents[] { 75, 100, 125, 150, 175 };
} // namespace

Font Fonts::ui (float height, bool bold) const
{
    auto tf = bold ? semibold : regular;
    return tf != nullptr ? Font (FontOptions (tf).withHeight (height)) : Font (FontOptions (height));
}

// ------------------------------------------------------------------ look and feel

LookAndFeel::LookAndFeel (const Fonts& f) : fonts (f)
{
    setColour (PopupMenu::backgroundColourId, colours::raised);
    setColour (PopupMenu::textColourId, colours::cream);
    setColour (PopupMenu::highlightedBackgroundColourId, colours::accent.withAlpha (0.16f));
    setColour (PopupMenu::highlightedTextColourId, colours::cream);
    setColour (AlertWindow::backgroundColourId, colours::raised);
    setColour (AlertWindow::textColourId, colours::cream);
    setColour (TextButton::buttonColourId, Colours::transparentBlack);
    setColour (TextButton::textColourOffId, colours::cream);
}

void LookAndFeel::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float start, float end, Slider& slider)
{
    const auto area = Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
    const float size = jmin (area.getWidth(), area.getHeight());
    const auto c = area.getCentre();
    const float ring = size * 0.435f;
    const float angle = start + pos * (end - start);
    const bool bipolar = slider.getProperties()["bipolar"];

    Path track, value;
    track.addCentredArc (c.x, c.y, ring, ring, 0.0f, start, end, true);
    const float from = bipolar ? (start + end) * 0.5f : start;
    value.addCentredArc (c.x, c.y, ring, ring, 0.0f, jmin (from, angle), jmax (from, angle), true);
    const PathStrokeType stroke (4.0f, PathStrokeType::curved, PathStrokeType::rounded);
    g.setColour (Colours::white.withAlpha (0.08f));
    g.strokePath (track, stroke);
    if (std::abs (angle - from) > 0.01f) { g.setColour (colours::accent); g.strokePath (value, stroke); }

    // capuchon blanc, bague sombre, ombre portée
    const float r = size * 0.36f;
    const auto cap = Rectangle<float> (r * 2, r * 2).withCentre (c);
    for (int i = 6; i > 0; --i)
    {
        g.setColour (Colours::black.withAlpha (0.06f));
        g.fillEllipse (cap.translated (0, 5.0f).expanded ((float) i * 1.6f));
    }
    g.setColour (Colour (0xff1b181a));
    g.fillEllipse (cap.expanded (6.0f));
    ColourGradient grad (Colours::white, cap.getX() + r * 0.84f, cap.getY() + r * 0.68f, Colour (0xffbfc4cc), cap.getRight(), cap.getBottom(), true);
    grad.addColour (0.4, Colour (0xffeef0f3));
    g.setGradientFill (grad);
    g.fillEllipse (cap);

    Path notch;
    notch.addRoundedRectangle (-1.5f, -r + 7.0f, 3.0f, r * 0.42f, 1.5f);
    g.setColour (Colour (0xff1c1d22));
    g.fillPath (notch, AffineTransform::rotation (angle).translated (c.x, c.y));
}

void LookAndFeel::drawPopupMenuBackground (Graphics& g, int w, int h)
{
    g.fillAll (colours::raised);
    g.setColour (Colours::white.withAlpha (0.06f));
    g.drawRect (0, 0, w, h);
}

void LookAndFeel::drawPopupMenuItem (Graphics& g, const Rectangle<int>& area, bool isSeparator, bool isActive, bool isHighlighted,
                                     bool isTicked, bool, const String& text, const String&, const Drawable*, const Colour*)
{
    if (isSeparator)
    {
        g.setColour (Colours::white.withAlpha (0.07f));
        g.fillRect (area.reduced (12, 0).withHeight (1).withY (area.getCentreY()));
        return;
    }
    auto r = area.toFloat();
    if (isHighlighted && isActive)
    {
        g.setColour (colours::accent.withAlpha (0.16f));
        g.fillRoundedRectangle (r.reduced (4.0f, 1.0f), 6.0f);
    }
    if (isTicked)
    {
        g.setColour (colours::accent);
        g.fillEllipse (Rectangle<float> (6.0f, 6.0f).withCentre ({ r.getX() + 18.0f, r.getCentreY() }));
    }
    g.setColour (isActive ? colours::cream : colours::muted);
    g.setFont (fonts.ui (14.5f, isTicked));
    g.drawText (text, r.withTrimmedLeft (32.0f).withTrimmedRight (16.0f), Justification::centredLeft, true);
}

void LookAndFeel::getIdealPopupMenuItemSize (const String& text, bool isSeparator, int, int& w, int& h)
{
    if (isSeparator) { w = 50; h = 9; return; }
    w = roundToInt (textWidth (fonts.ui (14.5f, true), text)) + 64;
    h = 30;
}

// ------------------------------------------------------------------ hero

Scope::Scope (Processor& p, const Fonts& f)
    : proc (p), fonts (f), modeAttachment (*p.params.getParameter ("mode"), [this] (float) { repaint(); })
{
    setOpaque (true);
    startTimerHz (30);
}

Rectangle<float> Scope::modeBounds (int i) const
{
    const auto font = fonts.ui (13.5f, true);
    float x = 25.0f;
    for (int k = 0; k < i; ++k) x += textWidth (font, modeNames[k]) + 28.0f + 4.0f;
    return { x, 21.0f, textWidth (font, modeNames[i]) + 28.0f, 26.0f };
}

String Scope::caption (int state) const
{
    const auto s = proc.currentSettings();
    switch ((ThrowEngine::State) state)
    {
        case ThrowEngine::State::voice: return String::fromUTF8 ("Voix · sec");
        case ThrowEngine::State::waiting: return String::fromUTF8 ("Silence détecté…");
        case ThrowEngine::State::throwing:
            if (s.mode == 0) return String::fromUTF8 ("Throw · reverb ") + String::fromUTF8 (roomName (s.size)).toLowerCase();
            if (s.mode == 1) return String::fromUTF8 ("Throw · delay ") + String::fromUTF8 (divisionName (divisionIndex (s.size)));
            return String::fromUTF8 ("Throw · delay dans la reverb");
        case ThrowEngine::State::idle:
        default: return String::fromUTF8 ("En attente d'une voix");
    }
}

void Scope::paint (Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    g.fillAll (colours::background); // coins arrondis : le fond de la fenêtre
    Path clip;
    clip.addRoundedRectangle (bounds, 12.0f);
    g.reduceClipRegion (clip);
    g.fillAll (colours::hero);

    auto& e = proc.getEngine();
    const auto written = e.columnsWritten.load();
    constexpr int N = ThrowEngine::displayColumns - 1; // la case de la colonne en cours n'est pas affichée
    const float step = (waveRight - waveLeft) / (float) N;

    // gain d'affichage automatique, pour qu'une voix calme se voie autant qu'une voix forte
    float peak = 0.0f;
    for (int k = 0; k < N; ++k)
    {
        const int64 c = written - N + k;
        if (c < 0) continue;
        const auto slot = (size_t) (c % ThrowEngine::displayColumns);
        peak = jmax (peak, e.dispDry[slot].load(), e.dispWet[slot].load());
    }
    if (norm < 0.0f) norm = jmax (0.02f, peak); // première image : directement à la bonne échelle
    norm += (jmax (0.02f, peak) - norm) * (peak > norm ? 0.5f : 0.03f);

    g.setColour (Colours::white.withAlpha (0.05f));
    g.fillRect (waveLeft, mid, waveRight - waveLeft, 1.0f);

    auto height = [this] (float v) { return jmax (0.6f, std::pow (jlimit (0.0f, 1.0f, v / norm), 0.8f) * amp); };
    float runStart = -1.0f, runEnd = -1.0f, lastRunStart = -1.0f, lastRunEnd = -1.0f;
    for (int k = 0; k < N; ++k)
    {
        const int64 c = written - N + k;
        if (c < 0) continue;
        const auto slot = (size_t) (c % ThrowEngine::displayColumns);
        const float x = waveLeft + (float) k * step;
        const float dry = e.dispDry[slot].load(), wet = e.dispWet[slot].load();
        const bool thrown = e.dispFlag[slot].load() != 0;

        if (wet > 0.0005f)
        {
            const float h = height (wet);
            g.setColour (colours::accent.withAlpha (0.28f + 0.3f * jlimit (0.0f, 1.0f, wet / norm)));
            g.fillRect (x, mid - h, jmax (1.0f, step - 1.0f), h * 2.0f);
        }
        if (dry > 0.0005f)
        {
            const float h = height (dry);
            g.setColour (thrown ? colours::accent : colours::cream.withAlpha (0.78f));
            g.fillRect (x, mid - h, jmax (1.0f, step - 1.0f), h * 2.0f);
        }
        if (thrown) { if (runStart < 0.0f) runStart = x; runEnd = x + step; }
        else if (runStart >= 0.0f) { lastRunStart = runStart; lastRunEnd = runEnd; runStart = -1.0f; }
    }
    if (runStart >= 0.0f) { lastRunStart = runStart; lastRunEnd = runEnd; }

    // repère sous le dernier mot envoyé
    if (lastRunStart >= 0.0f && lastRunEnd - lastRunStart > 6.0f)
    {
        const float y = mid + amp + 16.0f;
        Path br;
        br.startNewSubPath (lastRunStart, y - 6.0f); br.lineTo (lastRunStart, y); br.lineTo (lastRunEnd, y); br.lineTo (lastRunEnd, y - 6.0f);
        g.setColour (colours::accent.withAlpha (0.7f));
        g.strokePath (br, PathStrokeType (1.0f));
        g.setFont (fonts.ui (12.0f, true));
        g.setColour (colours::accent);
        g.drawText ("dernier mot", Rectangle<float> ((lastRunStart + lastRunEnd) * 0.5f - 60.0f, y + 4.0f, 120.0f, 16.0f), Justification::centred, false);
    }

    if (peak < 0.001f)
    {
        g.setFont (fonts.ui (14.0f));
        g.setColour (colours::muted);
        g.drawText (String::fromUTF8 ("Joue une voix : le dernier mot de chaque phrase part dans le throw"),
                    Rectangle<float> (0.0f, mid - 40.0f, bounds.getWidth(), 20.0f), Justification::centred, false);
    }

    // sélecteur de mode
    const int mode = proc.currentSettings().mode;
    g.setColour (Colours::white.withAlpha (0.05f));
    g.fillRoundedRectangle (modeBounds (0).getUnion (modeBounds (2)).expanded (3.0f), 16.0f);
    for (int i = 0; i < 3; ++i)
    {
        const auto r = modeBounds (i);
        if (i == mode) { g.setColour (Colours::white.withAlpha (0.1f)); g.fillRoundedRectangle (r, 13.0f); }
        g.setFont (fonts.ui (13.5f, i == mode));
        g.setColour (i == mode || i == hoverMode ? colours::cream : colours::muted);
        g.drawText (modeNames[i], r, Justification::centred, false);
    }

    // légende
    const String cap = proc.audioIsRunning() ? caption (e.state.load()) : String::fromUTF8 ("En attente d'une voix");
    const int dot = cap.indexOf (String::fromUTF8 (" · "));
    const String a = dot > 0 ? cap.substring (0, dot) : cap, b = dot > 0 ? cap.substring (dot) : String();
    const auto bold = fonts.ui (14.0f, true), reg = fonts.ui (14.0f);
    const float wb = textWidth (reg, b);
    const float x1 = bounds.getRight() - 24.0f - wb;
    g.setFont (reg); g.setColour (colours::muted);
    g.drawText (b, Rectangle<float> (x1, 24.0f, wb + 2.0f, 20.0f), Justification::centredLeft, false);
    const float wa = textWidth (bold, a);
    g.setFont (bold); g.setColour (colours::cream);
    g.drawText (a, Rectangle<float> (x1 - wa, 24.0f, wa + 2.0f, 20.0f), Justification::centredLeft, false);

    // tempo, utile en delay
    if (mode != 0)
    {
        g.setFont (fonts.ui (12.5f));
        g.setColour (colours::muted.withAlpha (0.8f));
        g.drawText (String (roundToInt (proc.hostBpm())) + " BPM", Rectangle<float> (24.0f, bounds.getBottom() - 30.0f, 120.0f, 18.0f),
                    Justification::centredLeft, false);
    }
}

void Scope::mouseMove (const MouseEvent& ev)
{
    int h = -1;
    for (int i = 0; i < 3; ++i)
        if (modeBounds (i).contains (ev.position)) h = i;
    if (h != hoverMode) { hoverMode = h; setMouseCursor (h >= 0 ? MouseCursor::PointingHandCursor : MouseCursor::NormalCursor); repaint(); }
}

void Scope::mouseUp (const MouseEvent& ev)
{
    for (int i = 0; i < 3; ++i)
        if (modeBounds (i).contains (ev.position)) modeAttachment.setValueAsCompleteGesture ((float) i);
}

// ------------------------------------------------------------------ réglages texte

InlineValue::InlineValue (Processor& p, const String& id, const String& l, const Fonts& f)
    : param (*p.params.getParameter (id)), label (l), fonts (f),
      attachment (param, [this] (float) { repaint(); })
{
    attachment.sendInitialUpdate();
    setMouseCursor (MouseCursor::PointingHandCursor);
}

String InlineValue::valueText() const
{
    if (auto* choice = dynamic_cast<AudioParameterChoice*> (&param)) return choice->getCurrentChoiceName();
    const float v = param.convertFrom0to1 (param.getValue());
    return (v > 0.04f ? "+" : "") + commaNumber (std::abs (v) < 0.05f ? 0.0f : v, 1) + " dB";
}

int InlineValue::idealWidth() const
{
    return roundToInt (textWidth (fonts.ui (14.0f), label + " ") + textWidth (fonts.ui (14.0f), valueText()) + 6.0f);
}

void InlineValue::paint (Graphics& g)
{
    const auto f = fonts.ui (14.0f);
    g.setFont (f);
    const String l = label + " ";
    const float lw = textWidth (f, l);
    g.setColour (colours::muted);
    g.drawText (l, Rectangle<float> (0.0f, 0.0f, lw + 1.0f, (float) getHeight()), Justification::centredLeft, false);
    g.setColour (isMouseOverOrDragging() ? colours::accent : colours::cream);
    g.drawText (valueText(), Rectangle<float> (lw, 0.0f, (float) getWidth() - lw, (float) getHeight()), Justification::centredLeft, false);
}

void InlineValue::mouseDown (const MouseEvent&)
{
    dragStart = param.getValue();
    dragging = false;
}

void InlineValue::mouseDrag (const MouseEvent& e)
{
    if (dynamic_cast<AudioParameterChoice*> (&param) != nullptr || e.getDistanceFromDragStart() < 3) return;
    if (! dragging) { dragging = true; attachment.beginGesture(); }
    const float range = param.getNormalisableRange().getRange().getLength();
    const float delta = (float) -e.getDistanceFromDragStartY() * (e.mods.isShiftDown() ? 0.02f : 0.1f) / range;
    attachment.setValueAsPartOfGesture (param.convertFrom0to1 (jlimit (0.0f, 1.0f, dragStart + delta)));
}

void InlineValue::mouseUp (const MouseEvent&)
{
    if (dragging) { attachment.endGesture(); dragging = false; return; }
    if (auto* choice = dynamic_cast<AudioParameterChoice*> (&param))
    {
        PopupMenu menu;
        menu.setLookAndFeel (&getLookAndFeel());
        for (int i = 0; i < choice->choices.size(); ++i)
            menu.addItem (i + 1, choice->choices[i], true, i == choice->getIndex());
        menu.showMenuAsync (PopupMenu::Options().withTargetComponent (this), [this] (int r)
        {
            if (r > 0) attachment.setValueAsCompleteGesture ((float) (r - 1));
        });
    }
}

void InlineValue::mouseDoubleClick (const MouseEvent&)
{
    if (dynamic_cast<AudioParameterChoice*> (&param) == nullptr)
        attachment.setValueAsCompleteGesture (param.convertFrom0to1 (param.getDefaultValue()));
}

// ------------------------------------------------------------------ éditeur

Editor::Editor (Processor& p)
    : AudioProcessorEditor (p), proc (p),
      look ((fonts.regular = Typeface::createSystemTypefaceFor (BinaryData::geist_regular_ttf, BinaryData::geist_regular_ttfSize),
             fonts.semibold = Typeface::createSystemTypefaceFor (BinaryData::geist_semibold_ttf, BinaryData::geist_semibold_ttfSize),
             fonts)),
      scope (p, fonts),
      trigger (p, "trigger", String::fromUTF8 ("Déclenche"), fonts), reverse (p, "reverse", "Reverse", fonts),
      stereo (p, "stereo", String::fromUTF8 ("Stéréo"), fonts), output (p, "output", "Sortie", fonts),
      badge (colours::muted, colours::cream)
{
    setLookAndFeel (&look);
    logo = ImageCache::getFromMemory (BinaryData::swell_mark_png, BinaryData::swell_mark_pngSize);
    addAndMakeVisible (scope);

    const std::initializer_list<std::pair<const char*, bool>> defs { { "sens", false }, { "tone", false }, { "size", true }, { "decay", false }, { "mix", false } };
    for (auto& [id, big] : defs)
    {
        Knob k { id, big, std::make_unique<Slider> (Slider::RotaryVerticalDrag, Slider::NoTextBox), nullptr };
        k.slider->setRotaryParameters (MathConstants<float>::pi * 1.25f, MathConstants<float>::pi * 2.75f, true);
        k.slider->setMouseDragSensitivity (220);
        if (String (id) == "tone") k.slider->getProperties().set ("bipolar", true);
        k.slider->onValueChange = [this] { repaint (toScreen ({ 0.0f, 400.0f, (float) W, 220.0f })); };
        addAndMakeVisible (*k.slider);
        k.attachment = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (proc.params, id, *k.slider);
        if (auto* prm = proc.params.getParameter (id))
            k.slider->setDoubleClickReturnValue (true, prm->convertFrom0to1 (prm->getDefaultValue()));
        knobs.push_back (std::move (k));
    }

    for (auto* c : std::initializer_list<Component*> { &trigger, &reverse, &stereo, &output })
        addChildComponent (c);
    addAndMakeVisible (badge);

    // Fenêtre redimensionnable, proportions gardées ; la taille choisie est retenue avec le projet.
    // On lit la largeur retenue AVANT setResizeLimits, qui recadre l'éditeur encore vide sur la taille minimale.
    const int savedWidth = proc.editorWidth;
    setResizable (true, true);
    setResizeLimits (roundToInt (W * 0.6), roundToInt (H * 0.6), roundToInt (W * 1.8), roundToInt (H * 1.8));
    if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) W / (double) H);
    const int w = jlimit (roundToInt (W * 0.6), roundToInt (W * 1.8), savedWidth);
    setSize (w, roundToInt (w * (double) H / W));
    startTimerHz (15);
}

Editor::~Editor() { setLookAndFeel (nullptr); }

int Editor::mode() const { return proc.currentSettings().mode; }

void Editor::timerCallback()
{
    // les libellés des potards et la ligne « Plus » suivent le mode
    if (mode() != shownMode)
    {
        shownMode = mode();
        layoutMore();
        repaint();
    }
}

void Editor::resized()
{
    scale = (float) getWidth() / (float) W;
    proc.editorWidth = getWidth();
    scope.setBounds (heroArea);

    const float centres[] { 139.0f, 309.5f, 480.0f, 650.5f, 821.0f };
    const int bottomDial = 416 + 18 + 8 + 116;
    for (size_t i = 0; i < knobs.size(); ++i)
    {
        const int size = knobs[i].big ? 116 : 92;
        knobs[i].slider->setBounds (Rectangle<int> (size, size).withCentre ({ roundToInt (centres[i]), bottomDial - size / 2 }));
    }
    badge.setBounds (W - 28 - 260, 620, 260, 24);
    layoutMore();

    const auto t = AffineTransform::scale (scale);
    for (auto* c : std::initializer_list<Component*> { &scope, &trigger, &reverse, &stereo, &output, &badge })
        c->setTransform (t);
    for (auto& k : knobs)
        k.slider->setTransform (t);
}

void Editor::layoutMore()
{
    const int m = mode();
    int x = 116;
    for (auto* v : { &trigger, &reverse, &stereo, &output })
    {
        const bool relevant = (v != &reverse || m != 1) && (v != &stereo || m != 0);
        v->setVisible (moreOpen && relevant);
        if (! relevant) continue;
        const int w = v->idealWidth() + 4;
        v->setBounds (x, 620, w, 24);
        x += w + 24;
    }
}

String Editor::labelFor (const Knob& k) const
{
    const bool delay = mode() == 1;
    if (k.id == "sens") return String::fromUTF8 ("Sensibilité");
    if (k.id == "tone") return "Ton";
    if (k.id == "size") return delay ? "Temps" : "Taille";
    if (k.id == "decay") return String::fromUTF8 (delay ? "Répétitions" : "Durée");
    return "Mix";
}

String Editor::valueText (const Knob& k) const
{
    const float v = (float) k.slider->getValue();
    const bool delay = mode() == 1;
    if (k.id == "sens") return String (roundToInt (silenceMs (v * 0.01f))) + " ms";
    if (k.id == "tone") return (v > 0.04f ? "+" : "") + commaNumber (std::abs (v) < 0.05f ? 0.0f : v, 1);
    if (k.id == "size") return String::fromUTF8 (delay ? divisionName (divisionIndex (v * 0.01f)) : roomName (v * 0.01f));
    if (k.id == "decay") return delay ? String (repeatsFor (v * 0.01f)) : commaNumber (reverbSeconds (v * 0.01f), 1) + " s";
    return String (roundToInt (v)) + " %";
}

void Editor::paint (Graphics& g)
{
    g.fillAll (colours::background);
    g.addTransform (AffineTransform::scale (scale));

    if (logo.isValid())
        g.drawImage (logo, Rectangle<float> (28.0f, 23.0f, 34.0f, 30.0f), RectanglePlacement::centred);
    g.setColour (colours::cream);
    g.setFont (fonts.ui (15.0f, true).withExtraKerningFactor (0.42f));
    g.drawText ("SWELL", Rectangle<float> (74.0f, 26.0f, 120.0f, 24.0f), Justification::centredLeft, false);
    g.setColour (colours::muted);
    g.setFont (fonts.ui (15.0f));
    g.drawText ("Throw", Rectangle<float> (164.0f, 26.0f, 80.0f, 24.0f), Justification::centredLeft, false);

    const auto pill = pillBounds();
    g.setColour (Colours::white.withAlpha (hover == 2 ? 0.09f : 0.06f));
    g.fillRoundedRectangle (pill, pill.getHeight() * 0.5f);
    drawChevron (g, { pill.getX() + 20.0f, pill.getCentreY() }, 5.0f, -1, hover == 1 ? colours::cream : colours::muted);
    drawChevron (g, { pill.getRight() - 20.0f, pill.getCentreY() }, 5.0f, 1, hover == 3 ? colours::cream : colours::muted);
    const auto pf = fonts.ui (14.5f, true);
    const String pname = proc.getProgramName (proc.getCurrentProgram());
    const float pw = textWidth (pf, pname);
    g.setColour (colours::cream);
    g.setFont (pf);
    g.drawText (pname, Rectangle<float> (pill.getCentreX() - (pw + 14.0f) * 0.5f, pill.getY(), pw + 2.0f, pill.getHeight()), Justification::centredLeft, false);
    drawChevron (g, { pill.getCentreX() + (pw + 14.0f) * 0.5f - 3.0f, pill.getCentreY() + 1.0f }, 3.5f, 2, colours::muted);

    drawGear (g, gearBounds().withSizeKeepingCentre (20.0f, 20.0f), hover == 4 ? colours::cream : colours::cream.withAlpha (0.75f));

    for (auto& k : knobs)
    {
        const auto b = k.slider->getBounds().toFloat();
        g.setFont (k.big ? fonts.ui (15.0f, true) : fonts.ui (15.0f));
        g.setColour (k.big ? colours::cream : colours::muted);
        g.drawText (labelFor (k), Rectangle<float> (b.getCentreX() - 70.0f, b.getY() - 26.0f, 140.0f, 18.0f), Justification::centred, false);
        g.setFont (fonts.ui (17.0f));
        g.setColour (colours::cream);
        g.drawText (valueText (k), Rectangle<float> (b.getCentreX() - 80.0f, b.getBottom() + 8.0f, 160.0f, 22.0f), Justification::centred, false);
    }

    const auto plus = plusBounds();
    const auto dot = Rectangle<float> (12.0f, 12.0f).withCentre ({ plus.getX() + 6.0f, plus.getCentreY() });
    if (moreOpen) { g.setColour (colours::accent); g.fillEllipse (dot); }
    else { g.setColour (hover == 5 ? colours::cream : colours::muted); g.drawEllipse (dot.reduced (1.0f), 2.0f); }
    g.setColour (hover == 5 ? colours::cream : colours::muted);
    g.setFont (fonts.ui (14.0f));
    g.drawText ("Plus", plus.withTrimmedLeft (21.0f), Justification::centredLeft, false);
}

void Editor::mouseMove (const MouseEvent& e)
{
    const auto p = e.position / scale;
    const auto pill = pillBounds();
    int h = 0;
    if (pill.contains (p)) h = p.x < pill.getX() + 44.0f ? 1 : p.x > pill.getRight() - 44.0f ? 3 : 2;
    else if (gearBounds().contains (p)) h = 4;
    else if (plusBounds().contains (p)) h = 5;
    if (h != hover) { hover = h; setMouseCursor (h ? MouseCursor::PointingHandCursor : MouseCursor::NormalCursor); repaint(); }
}

void Editor::mouseUp (const MouseEvent&)
{
    switch (hover)
    {
        case 1: stepPreset (-1); break;
        case 3: stepPreset (1); break;
        case 2: showPresetMenu(); break;
        case 4: showMoreMenu(); break;
        case 5: setMoreOpen (! moreOpen); break;
        default: break;
    }
}

void Editor::setMoreOpen (bool open)
{
    moreOpen = open;
    layoutMore();
    repaint();
}

void Editor::stepPreset (int delta)
{
    const int n = proc.getNumPrograms();
    proc.setCurrentProgram ((proc.getCurrentProgram() + delta + n) % n);
    repaint();
}

void Editor::showPresetMenu()
{
    PopupMenu menu;
    menu.setLookAndFeel (&look);
    for (int i = 0; i < proc.getNumPrograms(); ++i)
        menu.addItem (i + 1, proc.getProgramName (i), true, i == proc.getCurrentProgram());
    const auto pill = toScreen (pillBounds());
    menu.showMenuAsync (PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (pill)).withMinimumWidth (pill.getWidth()),
                        [this] (int r) { if (r > 0) { proc.setCurrentProgram (r - 1); repaint(); } });
}

void Editor::showMoreMenu()
{
    PopupMenu menu;
    menu.setLookAndFeel (&look);
    PopupMenu sizes;
    const int current = roundToInt (100.0f * (float) getWidth() / (float) W);
    for (int p : sizePercents)
        sizes.addItem (100 + p, String (p) + " %", true, std::abs (current - p) <= 2);
    menu.addSubMenu (String::fromUTF8 ("Taille de la fenêtre"), sizes);
    menu.addSeparator();
    menu.addItem (1, String::fromUTF8 ("À propos de Swell Throw"));
    menu.addItem (2, "swell-audio.fr");
    menu.addSeparator();
    menu.addItem (99, "Swell Throw " SWELL_VERSION, false);
    menu.showMenuAsync (PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (toScreen (gearBounds()))),
                        [safe = Component::SafePointer<Editor> (this)] (int r)
    {
        if (r > 100 && safe != nullptr)
            safe->setSize (W * (r - 100) / 100, H * (r - 100) / 100);
        else if (r == 1)
            AlertWindow::showMessageBoxAsync (MessageBoxIconType::NoIcon, "Swell Throw " SWELL_VERSION,
                String::fromUTF8 ("Reverb et delay throws automatiques, de Swell Audio.\n\n"
                                  "Le plugin repère la fin de chaque phrase et n'envoie que le dernier mot dans la reverb "
                                  "ou le delay. Sans automation."));
        else if (r == 2)
            URL ("https://swell-audio.fr").launchInDefaultBrowser();
    });
}
} // namespace swellthrow
