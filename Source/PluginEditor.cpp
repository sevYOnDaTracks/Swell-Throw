#include "PluginEditor.h"
#include "BinaryData.h"

using namespace juce;

using swell::tr;

// ============================================================ Thème
namespace
{
    Colour gAccent { 0xffff7a3d };   // orange par défaut, modifiable dans Settings
}

Colour SwellColours::accent()  { return gAccent; }
void   SwellColours::setAccent (Colour c) { gAccent = c; }

const std::vector<SwellColours::Swatch>& SwellColours::swatches()
{
    static const std::vector<Swatch> s {
        { "Orange", "Orange", "Naranja", 0xffff7a3d }, { "Red",    "Rouge",  "Rojo",    0xffef4444 }, { "Pink",  "Rose",  "Rosa",   0xffec4899 },
        { "Purple", "Violet", "Morado",  0xff8b5cf6 }, { "Blue",   "Bleu",   "Azul",    0xff3b82f6 }, { "Cyan",  "Cyan",  "Cian",   0xff22d3ee },
        { "Green",  "Vert",   "Verde",   0xff22c55e }, { "Gold",   "Or",     "Dorado",  0xfff5b301 }, { "White", "Blanc", "Blanco", 0xffe8e6e1 },
    };
    return s;
}

PropertiesFile& SwellSettings::file()
{
    static PropertiesFile pf ([]
    {
        PropertiesFile::Options o;
        o.applicationName     = "Swell Throw";
        o.filenameSuffix      = ".settings";
        o.folderName          = "Swell Throw";
        o.osxLibrarySubFolder = "Application Support";
        o.millisecondsBeforeSaving = 0;   // sauvegarde immédiate
        return o;
    }());
    return pf;
}


// ============================================================ LookAndFeel
SwellLookAndFeel::SwellLookAndFeel() { refreshColours(); }

void SwellLookAndFeel::refreshColours()
{
    setColour (Slider::textBoxTextColourId,       SwellColours::text);
    setColour (Slider::textBoxOutlineColourId,    Colours::transparentBlack);
    setColour (Slider::textBoxBackgroundColourId, Colours::transparentBlack);
    setColour (Slider::textBoxHighlightColourId,  SwellColours::accent().withAlpha (0.4f));
    setColour (Label::textColourId,               SwellColours::dim);
    setColour (PopupMenu::backgroundColourId,     SwellColours::panel);
    setColour (PopupMenu::textColourId,           SwellColours::text);
    setColour (PopupMenu::headerTextColourId,     SwellColours::dim);
    setColour (PopupMenu::highlightedBackgroundColourId, SwellColours::track);
    setColour (PopupMenu::highlightedTextColourId, SwellColours::text);
    setColour (TextButton::buttonColourId,        SwellColours::panel);
    setColour (TextButton::textColourOffId,       SwellColours::text);
    setColour (TextButton::textColourOnId,        SwellColours::text);
    setColour (AlertWindow::backgroundColourId,   SwellColours::panel);
    setColour (AlertWindow::textColourId,         SwellColours::text);
    setColour (AlertWindow::outlineColourId,      SwellColours::track);
    setColour (TextEditor::backgroundColourId,    SwellColours::bg);
    setColour (TextEditor::textColourId,          SwellColours::text);
    setColour (TextEditor::outlineColourId,       SwellColours::track);
    setColour (TextEditor::focusedOutlineColourId, SwellColours::dim);
    setColour (TextEditor::highlightColourId,     SwellColours::accent().withAlpha (0.35f));
    setColour (ScrollBar::thumbColourId,          SwellColours::track.brighter (0.2f));
    setColour (TooltipWindow::backgroundColourId, SwellColours::panel.brighter (0.05f));
    setColour (TooltipWindow::textColourId,       SwellColours::text);
    setColour (TooltipWindow::outlineColourId,    SwellColours::track);
}

// Bouton rotatif : un arc fin, un point. Rien d'autre.
void SwellLookAndFeel::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos,
                                         float startAngle, float endAngle, Slider& s)
{
    const auto bounds = Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (4.0f);
    const float radius = jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto  centre = bounds.getCentre();
    const float lineW  = 2.5f;
    const float arcR   = radius - lineW;
    const float angle  = startAngle + pos * (endAngle - startAngle);
    const float alpha  = s.isEnabled() ? 1.0f : 0.3f;
    const bool  hover  = s.isMouseOverOrDragging() && s.isEnabled();

    Path bgArc;
    bgArc.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, startAngle, endAngle, true);
    g.setColour (SwellColours::track.withAlpha (alpha));
    g.strokePath (bgArc, PathStrokeType (lineW, PathStrokeType::curved, PathStrokeType::rounded));

    if (pos > 0.001f)
    {
        Path valArc;
        valArc.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, startAngle, angle, true);
        g.setColour (SwellColours::accent().withAlpha (alpha));
        g.strokePath (valArc, PathStrokeType (lineW, PathStrokeType::curved, PathStrokeType::rounded));
    }

    const float bodyR = arcR - 7.0f;
    g.setColour ((hover ? SwellColours::track.brighter (0.08f) : SwellColours::track).withAlpha (alpha));
    g.fillEllipse (centre.x - bodyR, centre.y - bodyR, bodyR * 2.0f, bodyR * 2.0f);

    const float dotDist = bodyR - 6.0f;
    const Point<float> dot (centre.x + dotDist * std::sin (angle), centre.y - dotDist * std::cos (angle));
    g.setColour (SwellColours::text.withAlpha (alpha));
    g.fillEllipse (dot.x - 2.2f, dot.y - 2.2f, 4.4f, 4.4f);
}

void SwellLookAndFeel::drawToggleButton (Graphics& g, ToggleButton& b, bool highlighted, bool)
{
    auto r = b.getLocalBounds().toFloat();
    const bool on = b.getToggleState();

    // Case à cocher (réglages)
    if (b.getProperties()["check"])
    {
        auto box = r.removeFromLeft (r.getHeight()).withSizeKeepingCentre (14.0f, 14.0f);
        g.setColour (on ? SwellColours::accent() : (highlighted ? SwellColours::dim : SwellColours::track.brighter (0.3f)));
        g.drawRoundedRectangle (box, 3.0f, 1.4f);
        if (on)
        {
            Path tick;
            tick.startNewSubPath (box.getX() + 3.0f, box.getCentreY());
            tick.lineTo (box.getX() + 6.0f, box.getBottom() - 3.5f);
            tick.lineTo (box.getRight() - 3.0f, box.getY() + 3.5f);
            g.strokePath (tick, PathStrokeType (1.8f, PathStrokeType::curved, PathStrokeType::rounded));
        }
        g.setColour (SwellColours::text);
        g.setFont (FontOptions (13.0f));
        g.drawText (b.getButtonText(), r.withTrimmedLeft (4.0f), Justification::centredLeft);
        return;
    }

    // Interrupteur texte (Sync, More) : un petit point + le mot
    const float d = 6.0f;
    auto dotArea = r.removeFromLeft (d + 8.0f);
    const auto dot = Rectangle<float> (d, d).withCentre ({ dotArea.getX() + d * 0.5f + 1.0f, r.getCentreY() });
    if (on)
    {
        g.setColour (SwellColours::accent());
        g.fillEllipse (dot);
    }
    else
    {
        g.setColour (SwellColours::dim);
        g.drawEllipse (dot.reduced (0.5f), 1.2f);
    }
    g.setColour (on || highlighted ? SwellColours::text : SwellColours::dim);
    g.setFont (FontOptions (13.0f));
    g.drawText (b.getButtonText(), r, Justification::centredLeft);
}

void SwellLookAndFeel::drawButtonBackground (Graphics& g, Button& b, const Colour& colour, bool highlighted, bool down)
{
    if (b.getProperties()["flat"])
    {
        if (highlighted || down)
        {
            g.setColour (SwellColours::track.withAlpha (down ? 0.9f : 0.6f));
            g.fillRoundedRectangle (b.getLocalBounds().toFloat(), 5.0f);
        }
        return;
    }
    auto c = colour;
    if (down)             c = c.brighter (0.12f);
    else if (highlighted) c = c.brighter (0.06f);
    g.setColour (c.withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.4f));
    g.fillRoundedRectangle (b.getLocalBounds().toFloat(), 6.0f);
}

void SwellLookAndFeel::drawButtonText (Graphics& g, TextButton& b, bool highlighted, bool)
{
    const bool flat = b.getProperties()["flat"];
    g.setFont (getTextButtonFont (b, b.getHeight()));
    g.setColour ((flat && ! highlighted ? SwellColours::label : SwellColours::text)
                     .withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.4f));
    g.drawText (b.getButtonText(), b.getLocalBounds().reduced (6, 0), Justification::centred, true);
}

Font SwellLookAndFeel::getTextButtonFont (TextButton& b, int)
{
    const float size = b.getProperties().contains ("fontSize") ? (float) b.getProperties()["fontSize"] : 13.0f;
    return FontOptions (size);
}

Font SwellLookAndFeel::getPopupMenuFont()
{
    return FontOptions (14.0f);
}

Rectangle<int> SwellLookAndFeel::getTooltipBounds (const String& tipText, Point<int> screenPos, Rectangle<int> parentArea)
{
    AttributedString s;
    s.append (tipText, FontOptions (13.0f), SwellColours::text);
    TextLayout tl;
    tl.createLayoutWithBalancedLineLengths (s, 240.0f);
    const int w = (int) tl.getWidth() + 20, h = (int) tl.getHeight() + 14;
    return Rectangle<int> (screenPos.x > parentArea.getCentreX() ? screenPos.x - (w + 12) : screenPos.x + 24,
                           screenPos.y > parentArea.getCentreY() ? screenPos.y - (h + 6)  : screenPos.y + 6,
                           w, h).constrainedWithin (parentArea);
}

void SwellLookAndFeel::drawTooltip (Graphics& g, const String& text, int w, int h)
{
    auto r = Rectangle<float> (0, 0, (float) w, (float) h);
    g.setColour (findColour (TooltipWindow::backgroundColourId));
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (SwellColours::track);
    g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);

    AttributedString s;
    s.setJustification (Justification::centredLeft);
    s.append (text, FontOptions (13.0f), SwellColours::text);
    TextLayout tl;
    tl.createLayoutWithBalancedLineLengths (s, 240.0f);
    tl.draw (g, r.reduced (10.0f, 7.0f));
}
// ============================================================ Boutons d'action
void ActionButton::paintButton (Graphics& g, bool highlighted, bool down)
{
    auto r = getLocalBounds().toFloat();
    const float alpha = isEnabled() ? 1.0f : 0.35f;

    Colour bg = SwellColours::panel, ink = SwellColours::text;
    if (recording)    { bg = SwellColours::rec;      ink = SwellColours::text; }
    else if (primary) { bg = SwellColours::accent(); ink = SwellColours::bg; }
    if (isEnabled())
    {
        if (down)             bg = bg.brighter (0.12f);
        else if (highlighted) bg = bg.brighter (0.06f);
    }
    g.setColour (bg.withMultipliedAlpha (alpha));
    g.fillRoundedRectangle (r, 6.0f);

    const Font f (FontOptions (13.0f, Font::bold));
    const float textW = GlyphArrangement::getStringWidth (f, getButtonText());
    const float iconW = 12.0f, gapW = 8.0f;
    const float startX = r.getCentreX() - (iconW + gapW + textW) * 0.5f;
    const auto icon = Rectangle<float> (startX, r.getCentreY() - iconW * 0.5f, iconW, iconW);

    switch (this->icon)
    {
        case Icon::record:
            g.setColour ((recording ? SwellColours::text : SwellColours::rec).withMultipliedAlpha (alpha));
            g.fillEllipse (icon.reduced (1.5f));
            break;
        case Icon::play:
            g.setColour (ink.withMultipliedAlpha (alpha));
            if (showsStop)
                g.fillRoundedRectangle (icon.reduced (2.0f), 1.5f);
            else
            {
                Path p;
                p.addTriangle (icon.getX() + 2.0f, icon.getY() + 1.0f, icon.getX() + 2.0f, icon.getBottom() - 1.0f,
                               icon.getRight() - 1.0f, icon.getCentreY());
                g.fillPath (p);
            }
            break;
        case Icon::drag:
            g.setColour (ink.withMultipliedAlpha (alpha));
            for (int row = 0; row < 3; ++row)
                for (int col = 0; col < 2; ++col)
                    g.fillEllipse (icon.getX() + 3.0f + (float) col * 4.5f, icon.getY() + 1.0f + (float) row * 4.5f, 2.4f, 2.4f);
            break;
    }

    g.setColour (ink.withMultipliedAlpha (alpha));
    g.setFont (f);
    g.drawText (getButtonText(), Rectangle<float> (icon.getRight() + gapW, r.getY(), textW + 4.0f, r.getHeight()),
                Justification::centredLeft);
}

void ActionButton::mouseDown (const MouseEvent& e)
{
    dragStarted = false;
    TextButton::mouseDown (e);
}

void ActionButton::mouseDrag (const MouseEvent& e)
{
    TextButton::mouseDrag (e);
    if (onDragOut && ! dragStarted && isEnabled() && e.getDistanceFromDragStart() > 6)
    {
        dragStarted = true;
        onDragOut();
    }
}

// ============================================================ Overlays
OverlayPanel::OverlayPanel (const String& t) : title (t)
{
    closeButton.getProperties().set ("flat", true);
    closeButton.onClick = [this] { if (onClose) onClose(); };
    addAndMakeVisible (closeButton);
    setWantsKeyboardFocus (true);
}

void OverlayPanel::mouseDown (const MouseEvent& e)
{
    if (! card.contains (e.getPosition()) && onClose)
        onClose();
}

void OverlayPanel::paint (Graphics& g)
{
    g.fillAll (Colours::black.withAlpha (0.55f));
    g.setColour (SwellColours::panel);
    g.fillRoundedRectangle (card.toFloat(), 10.0f);

    g.setColour (SwellColours::text);
    g.setFont (FontOptions (17.0f, Font::bold));
    g.drawText (title, card.reduced (22, 0).removeFromTop (54), Justification::centredLeft);
}

void OverlayPanel::resized()
{
    card = getLocalBounds().reduced (40, 36);
    if (cardHeight > 0)
        card = card.withSizeKeepingCentre (card.getWidth(), jmin (card.getHeight(), cardHeight));
    closeButton.setBounds (card.getRight() - 74, card.getY() + 13, 58, 28);
    content = card.reduced (22, 0).withTrimmedTop (54).withTrimmedBottom (20);
    layoutContent (content);
}

HelpOverlay::HelpOverlay() : OverlayPanel (tr ("How it works", "Mode d'emploi", "Cómo funciona"))
{
    text.setMultiLine (true, true);
    text.setReadOnly (true);
    text.setCaretVisible (false);
    text.setScrollbarsShown (true);
    text.setColour (TextEditor::backgroundColourId, SwellColours::panel);
    text.setColour (TextEditor::outlineColourId, Colours::transparentBlack);
    text.setBorder (BorderSize<int> (0));
    const String help = tr (
        "Swell Throw sends the last word of each phrase into a big reverb or a tempo delay. No automation.\n\n"
        "Make a clip\n"
        "Press Capture, then play your vocal in your DAW. Capture stops with playback.\n"
        "You can also drop a vocal sample on the big area, or click it to load one.\n"
        "Swell finds each phrase and throws its last word. The rest of the vocal stays dry.\n"
        "Want another word? Click it in the strip above the clip: it joins the throw (click again to take it out).\n"
        "Drag the clip into your playlist, in place of your vocal. Done.\n\n"
        "Reverb, Delay, Both\n"
        "Reverb: the word opens into a room. Delay: the word echoes in time. Both: the echoes go into the reverb.\n\n"
        "Knobs\n"
        "Size: room size (reverb). Time: delay time locked to your tempo (D = dotted).\n"
        "Decay: how long the throw rings, or how many echoes in Delay.\n"
        "Tone: darker or brighter. Mix: level of the throw (the dry vocal stays at 100 %).\n\n"
        "More\n"
        "Duck: the throw steps back when the vocal sings again. Gap: the silence that ends a phrase.\n"
        "Width: mono to wide. Rise: the throw rises into the word, like a reverse reverb.\n"
        "With Rise, the clip may start a few beats early: the status line tells you how many.\n"
        "Throw only: the clip holds the throw alone, for its own track under the vocal.\n\n"
        "Tips\n"
        "Every knob change makes a new clip by itself. Preview to listen.\n"
        "Double-click a knob to reset it. Clips are saved in Music/Swell Throw.",

        "Swell Throw envoie le dernier mot de chaque phrase dans une grande reverb ou un delay calé sur le tempo. Sans automation.\n\n"
        "Créer un clip\n"
        "Appuie sur Capturer, puis lance ta voix dans ton DAW. La capture s'arrête avec la lecture.\n"
        "Tu peux aussi déposer un sample de voix sur la grande zone, ou cliquer dessus pour en charger un.\n"
        "Swell trouve chaque phrase et envoie son dernier mot dans le throw. Le reste de la voix reste sec.\n"
        "Un autre mot ? Clique-le dans la bande au-dessus du clip : il rejoint le throw (clique encore pour le retirer).\n"
        "Glisse le clip dans ta playlist, à la place de ta voix. C'est fait.\n\n"
        "Reverb, Delay, Les deux\n"
        "Reverb : le mot s'ouvre dans une salle. Delay : le mot se répète en rythme. Les deux : les échos partent dans la reverb.\n\n"
        "Boutons\n"
        "Taille : taille de la salle (reverb). Temps : durée du delay calée sur ton tempo (D = pointé).\n"
        "Decay : durée du throw, ou nombre d'échos en Delay.\n"
        "Timbre : plus sombre ou plus brillant. Mix : niveau du throw (la voix sèche reste à 100 %).\n\n"
        "Plus\n"
        "Ducking : le throw s'efface quand la voix reprend. Pause : le silence qui termine une phrase.\n"
        "Largeur : de mono à large. Montée : le throw monte vers le mot, comme une reverb inversée.\n"
        "Avec Montée, le clip peut commencer quelques temps plus tôt : la ligne d'état t'indique combien.\n"
        "Throw seul : le clip ne contient que le throw, pour sa propre piste sous la voix.\n\n"
        "Astuces\n"
        "Chaque réglage crée tout seul un nouveau clip. Écoute-le avec Écouter.\n"
        "Double-clic sur un bouton pour le remettre à zéro. Les clips sont enregistrés dans Musique/Swell Throw.",

        "Swell Throw envía la última palabra de cada frase a una gran reverb o a un delay a tempo. Sin automatización.\n\n"
        "Crear un clip\n"
        "Pulsa Capturar y reproduce tu voz en tu DAW. La captura se detiene con la reproducción.\n"
        "También puedes soltar un sample de voz en la zona grande, o hacer clic en ella para cargar uno.\n"
        "Swell encuentra cada frase y lanza su última palabra. El resto de la voz queda seco.\n"
        "¿Otra palabra? Haz clic en ella en la banda sobre el clip: se une al throw (vuelve a hacer clic para quitarla).\n"
        "Arrastra el clip a tu playlist, en lugar de tu voz. Listo.\n\n"
        "Reverb, Delay, Ambos\n"
        "Reverb: la palabra se abre en una sala. Delay: la palabra se repite a tempo. Ambos: los ecos van a la reverb.\n\n"
        "Perillas\n"
        "Tamaño: tamaño de la sala (reverb). Tiempo: tiempo de delay ajustado a tu tempo (D = con puntillo).\n"
        "Decay: cuánto dura el throw, o cuántos ecos en Delay.\n"
        "Tono: más oscuro o más brillante. Mezcla: nivel del throw (la voz seca queda al 100 %).\n\n"
        "Más\n"
        "Ducking: el throw se aparta cuando la voz vuelve a cantar. Pausa: el silencio que cierra una frase.\n"
        "Anchura: de mono a ancho. Subida: el throw sube hacia la palabra, como una reverb invertida.\n"
        "Con Subida, el clip puede empezar unos tiempos antes: la línea de estado te dice cuántos.\n"
        "Solo throw: el clip contiene solo el throw, para su propia pista bajo la voz.\n\n"
        "Consejos\n"
        "Cada cambio de perilla crea un nuevo clip por sí solo. Escúchalo con Escuchar.\n"
        "Doble clic en una perilla para restablecerla. Los clips se guardan en Música/Swell Throw.");
    for (auto& line : StringArray::fromLines (help))
    {
        const bool heading = line.isNotEmpty() && line.length() < 18 && ! line.containsChar ('.');
        text.setFont (heading ? FontOptions (14.0f, Font::bold) : FontOptions (14.0f));
        text.setColour (TextEditor::textColourId, heading ? SwellColours::text : SwellColours::label);
        text.insertTextAtCaret (line + "\n");
    }
    text.moveCaretToTop (false);
    addAndMakeVisible (text);
}

SettingsOverlay::SettingsOverlay() : OverlayPanel (tr ("Settings", "Réglages", "Ajustes"))
{
    setCardHeight (330);
    for (auto& s : SwellColours::swatches())
    {
        auto* b = swatchButtons.add (new TextButton());
        const Colour c (s.argb);
        b->setTooltip (tr (s.en, s.fr, s.es));
        b->setColour (TextButton::buttonColourId, c);
        b->onClick = [this, c] { currentAccent = c; if (onAccent) onAccent (c); repaint(); };
        addAndMakeVisible (b);
    }
    for (float s : { 0.75f, 1.0f, 1.25f, 1.5f })
    {
        auto* b = scaleButtons.add (new TextButton (String (roundToInt (s * 100)) + " %"));
        b->onClick = [this, s] { currentScale = s; if (onScale) onScale (s); repaint(); };
        addAndMakeVisible (b);
    }
    tooltipToggle.getProperties().set ("check", true);
    tooltipToggle.onClick = [this] { if (onTooltips) onTooltips (tooltipToggle.getToggleState()); };
    addAndMakeVisible (tooltipToggle);
}

void SettingsOverlay::setCurrent (Colour a, float s, bool tips)
{
    currentAccent = a;
    currentScale = s;
    tooltipToggle.setToggleState (tips, dontSendNotification);
    repaint();
}

void SettingsOverlay::layoutContent (Rectangle<int> area)
{
    colourLabel = area.removeFromTop (22);
    auto row = area.removeFromTop (30);
    for (auto* b : swatchButtons)
    {
        b->setBounds (row.removeFromLeft (30));
        row.removeFromLeft (10);
    }
    area.removeFromTop (20);

    scaleLabel = area.removeFromTop (22);
    row = area.removeFromTop (30);
    for (auto* b : scaleButtons)
    {
        b->setBounds (row.removeFromLeft (70));
        row.removeFromLeft (8);
    }
    area.removeFromTop (20);
    tooltipToggle.setBounds (area.removeFromTop (28).removeFromLeft (180));
}

void SettingsOverlay::paint (Graphics& g)
{
    OverlayPanel::paint (g);
    g.setColour (SwellColours::dim);
    g.setFont (FontOptions (13.0f));
    g.drawText (tr ("Colour", "Couleur", "Color"), colourLabel, Justification::centredLeft);
    g.drawText (tr ("Window size", "Taille de la fenêtre", "Tamaño de la ventana"), scaleLabel, Justification::centredLeft);

    // repère de la sélection courante
    g.setColour (SwellColours::text);
    for (int i = 0; i < swatchButtons.size(); ++i)
        if (Colour (SwellColours::swatches()[(size_t) i].argb) == currentAccent)
            g.drawRoundedRectangle (swatchButtons[i]->getBounds().toFloat().expanded (3.0f), 8.0f, 1.5f);
    for (int i = 0; i < scaleButtons.size(); ++i)
        if (std::abs (currentScale - (0.75f + 0.25f * (float) i)) < 0.01f)
            g.drawRoundedRectangle (scaleButtons[i]->getBounds().toFloat().expanded (2.0f), 8.0f, 1.2f);

    g.setColour (SwellColours::dim);
    g.setFont (FontOptions (12.0f));
    auto bottom = getContentArea().removeFromBottom (36);
    g.drawText ("Swell Throw  v" + String (SWELL_VERSION) + tr ("  ·  by @sevyondatracks", "  ·  par @sevyondatracks", "  ·  por @sevyondatracks"), bottom, Justification::centredLeft);
}

// ============================================================ Zone du clip
bool ClipView::isThrown (int i) const
{
    return std::find (info.thrown.begin(), info.thrown.end(), i) != info.thrown.end();
}

void ClipView::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (SwellColours::panel);
    g.fillRoundedRectangle (r, 10.0f);

    auto wave = r.reduced (22.0f, 30.0f);
    if (! info.words.empty())
    {
        wave.setTop (wordLane().getBottom() + 14.0f);

        // Bande des mots : la voix entière, chaque mot cliquable, les mots envoyés dans le throw en couleur.
        const auto lane = wordLane();
        for (int i = 0; i < (int) info.words.size(); ++i)
        {
            const auto box = wordBox (i);
            const bool sel = isThrown (i), over = i == hoverWord;
            g.setColour (sel ? SwellColours::accent().withAlpha (wordPlaying && over ? 0.34f : 0.22f)
                             : SwellColours::track.withAlpha (over ? 0.9f : 0.45f));
            g.fillRoundedRectangle (box, 4.0f);
            if (sel)
            {
                g.setColour (SwellColours::accent());
                g.drawRoundedRectangle (box.reduced (0.5f), 4.0f, 1.2f);
            }
        }
        const auto& sp = info.sourcePeaks;
        const int scols = (int) sp.size() / 2;
        if (scols > 1)
        {
            const float mid = lane.getCentreY(), half = lane.getHeight() * 0.42f;
            const int px = jmax (1, (int) lane.getWidth());
            for (int x = 0; x < px; ++x)
            {
                const int c0 = x * scols / px, c1 = jmax (c0 + 1, (x + 1) * scols / px);
                float mn = 0.0f, mx = 0.0f;
                for (int i = c0; i < c1 && i < scols; ++i) { mn = jmin (mn, sp[(size_t) i * 2]); mx = jmax (mx, sp[(size_t) i * 2 + 1]); }
                const float frac = (float) x / (float) px;
                bool inSel = false;
                for (int w : info.thrown)
                    if (isPositiveAndBelow (w, (int) info.words.size()))
                        inSel = inSel || (frac >= info.words[(size_t) w].first && frac < info.words[(size_t) w].second);
                g.setColour (inSel ? SwellColours::text : SwellColours::label.withAlpha (0.5f));
                const float top = mid - jmin (1.0f, mx) * half, bottom = mid - jmax (-1.0f, mn) * half;
                g.fillRect (lane.getX() + (float) x, top, 1.0f, jmax (1.0f, bottom - top));
            }
        }
    }
    const auto& pk = info.peaks;
    const int cols = (int) pk.size() / 2;

    if (hasClip() && cols > 1)
    {
        const float mid = wave.getCentreY(), half = wave.getHeight() * 0.5f;
        const int px = jmax (1, (int) wave.getWidth());
        const Colour hot = SwellColours::accent(), cold = SwellColours::label.withAlpha (0.55f);

        // Vraie forme d'onde : un trait min -> max par colonne de pixels ; les throws en couleur
        for (int x = 0; x < px; ++x)
        {
            const int c0 = x * cols / px, c1 = jmax (c0 + 1, (x + 1) * cols / px);
            float mn = 0.0f, mx = 0.0f;
            for (int i = c0; i < c1 && i < cols; ++i)
            {
                mn = jmin (mn, pk[(size_t) i * 2]);
                mx = jmax (mx, pk[(size_t) i * 2 + 1]);
            }
            const float frac = (float) x / (float) px;
            bool inThrow = false;
            for (auto [a, b] : info.regions)
                inThrow = inThrow || (frac >= a && frac < b);
            g.setColour (inThrow ? hot : cold);
            const float top = mid - jmin (1.0f, mx) * half, bottom = mid - jmax (-1.0f, mn) * half;
            g.fillRect (wave.getX() + (float) x, top, 1.0f, jmax (1.0f, bottom - top));
        }
        g.setColour (SwellColours::track);
        g.fillRect (wave.getX(), mid - 0.5f, wave.getWidth(), 1.0f);

        // Un repère discret au début de chaque throw
        g.setColour (SwellColours::text.withAlpha (0.18f));
        for (auto [a, b] : info.regions)
            g.fillRect (wave.getX() + wave.getWidth() * a - 0.5f, wave.getY() - 8.0f, 1.0f, wave.getHeight() + 16.0f);

        if (playhead >= 0.0f)
        {
            g.setColour (SwellColours::text);
            g.fillRect (wave.getX() + wave.getWidth() * playhead - 0.75f, r.getY() + 12.0f, 1.5f, r.getHeight() - 24.0f);
        }
    }
    else
    {
        g.setColour (SwellColours::text);
        g.setFont (FontOptions (15.0f));
        g.drawText (tr ("Capture a vocal", "Capture une voix", "Captura una voz"), r.withTrimmedBottom (r.getHeight() * 0.5f - 2.0f).withTrimmedTop (r.getHeight() * 0.5f - 22.0f),
                    Justification::centred);
        g.setColour (SwellColours::dim);
        g.setFont (FontOptions (13.0f));
        g.drawText (tr ("or drop a sample here, or click to load one", "ou dépose un sample ici, ou clique pour en charger un",
                        "o suelta un sample aquí, o haz clic para cargar uno"), r.withTrimmedTop (r.getHeight() * 0.5f + 2.0f).withHeight (20.0f),
                    Justification::centred);
    }

    if (info.status.isNotEmpty())
    {
        g.setColour (SwellColours::dim);
        g.setFont (FontOptions (12.0f));
        g.drawText (info.busy ? tr ("Rendering…", "Rendu en cours…", "Renderizando…") : info.status, r.reduced (14.0f, 7.0f).removeFromBottom (16.0f),
                    Justification::centredLeft);
    }

    if (highlight)
    {
        g.setColour (SwellColours::accent());
        g.drawRoundedRectangle (r.reduced (1.0f), 10.0f, 1.5f);
    }
}

Rectangle<float> ClipView::wordLane() const
{
    return getLocalBounds().toFloat().reduced (22.0f, 0.0f).withTrimmedTop (16.0f).withHeight (34.0f);
}

Rectangle<float> ClipView::wordBox (int i) const
{
    const auto lane = wordLane();
    if (! isPositiveAndBelow (i, (int) info.words.size()))
        return {};
    const auto [a, b] = info.words[(size_t) i];
    const float x0 = lane.getX() + lane.getWidth() * a, x1 = lane.getX() + lane.getWidth() * b;
    return { x0 - 1.0f, lane.getY(), jmax (5.0f, x1 - x0 + 2.0f), lane.getHeight() };
}

int ClipView::wordAt (Point<float> p) const
{
    if (! wordLane().expanded (0.0f, 4.0f).contains (p))
        return -1;
    int best = -1;
    float bestDist = 1.0e9f;
    for (int i = 0; i < (int) info.words.size(); ++i)
    {
        const auto box = wordBox (i);
        if (box.contains (p.x, box.getCentreY())) return i;
        const float d = jmin (std::abs (p.x - box.getX()), std::abs (p.x - box.getRight()));
        if (d < bestDist) { bestDist = d; best = i; }
    }
    return bestDist < 10.0f ? best : -1;
}

void ClipView::mouseDown (const MouseEvent& e)
{
    dragging = false;
    pressInLane = ! info.words.empty() && wordLane().expanded (0.0f, 4.0f).contains (e.position);
    if (pressInLane)
        if (const int w = wordAt (e.position); w >= 0 && onWordClicked)
            onWordClicked (w);
}

void ClipView::mouseMove (const MouseEvent& e)
{
    const int w = info.words.empty() ? -1 : wordAt (e.position);
    if (w != hoverWord) { hoverWord = w; repaint(); }
    setMouseCursor (w >= 0 ? MouseCursor::PointingHandCursor : MouseCursor::NormalCursor);
}

void ClipView::mouseExit (const MouseEvent&)
{
    if (hoverWord >= 0) { hoverWord = -1; repaint(); }
}

void ClipView::startDrag()
{
    if (! hasClip())
        return;
    if (onDragStarted)
        onDragStarted();
    DragAndDropContainer::performExternalDragDropOfFiles ({ info.file.getFullPathName() }, false, this);
}

void ClipView::mouseDrag (const MouseEvent& e)
{
    if (pressInLane || dragging || ! hasClip() || e.getDistanceFromDragStart() < 6)
        return;
    dragging = true;
    startDrag();
}

void ClipView::mouseUp (const MouseEvent& e)
{
    if (! pressInLane && ! dragging && ! hasClip() && e.getDistanceFromDragStart() < 4 && onClickEmpty)
        onClickEmpty();
}

// ============================================================ Reverb / Delay / Both
static const StringArray& modeNames()
{
    static const StringArray names = tr ({ { "Reverb", "Reverb", "Reverb" }, { "Delay", "Delay", "Delay" }, { "Both", "Les deux", "Ambos" } });
    return names;
}

ModeTabs::ModeTabs (RangedAudioParameter& p)
    : attachment (p, [this] (float v) { current = roundToInt (v); repaint(); })
{
    attachment.sendInitialUpdate();
}

Rectangle<float> ModeTabs::tab (int i) const
{
    const Font f (FontOptions (14.0f));
    float x = 0.0f;
    for (int k = 0; k < i; ++k) x += GlyphArrangement::getStringWidth (f, modeNames()[k]) + 32.0f;
    return { x, 0.0f, GlyphArrangement::getStringWidth (f, modeNames()[i]) + 10.0f, (float) getHeight() };
}

void ModeTabs::paint (Graphics& g)
{
    for (int i = 0; i < 3; ++i)
    {
        const auto r = tab (i);
        const bool on = i == current;
        g.setFont (FontOptions (14.0f, on ? Font::bold : Font::plain));
        g.setColour (on || i == hover ? SwellColours::text : SwellColours::dim);
        g.drawText (modeNames()[i], r, Justification::centredLeft);
        if (on)
        {
            const float w = GlyphArrangement::getStringWidth (g.getCurrentFont(), modeNames()[i]);
            g.setColour (SwellColours::accent());
            g.fillRoundedRectangle (r.getX(), r.getBottom() - 3.0f, w, 2.0f, 1.0f);
        }
    }
}

void ModeTabs::mouseMove (const MouseEvent& e)
{
    int h = -1;
    for (int i = 0; i < 3; ++i)
        if (tab (i).contains (e.position)) h = i;
    if (h != hover) { hover = h; setMouseCursor (h >= 0 ? MouseCursor::PointingHandCursor : MouseCursor::NormalCursor); repaint(); }
}

void ModeTabs::mouseUp (const MouseEvent& e)
{
    for (int i = 0; i < 3; ++i)
        if (tab (i).contains (e.position)) attachment.setValueAsCompleteGesture ((float) i);
}

// ============================================================ Vue principale
ThrowMainView::ThrowMainView (ThrowAudioProcessor& p, SwellLookAndFeel& l)
    : proc (p), lnf (l), modeTabs (*p.apvts.getParameter (ParamID::mode))
{
    logoS = ImageCache::getFromMemory (BinaryData::logo_s_png, BinaryData::logo_s_pngSize);

    setupKnob (size,   ParamID::size,   tr ("Size", "Taille", "Tamaño"),
               tr ("Size of the room the word is thrown into.", "Taille de la salle où part le mot.", "Tamaño de la sala a la que se lanza la palabra."));
    setupKnob (time,   ParamID::time,   tr ("Time", "Temps", "Tiempo"),
               tr ("Delay time, locked to your tempo. D = dotted.", "Durée du delay, calée sur ton tempo. D = pointé.", "Tiempo de delay, ajustado a tu tempo. D = con puntillo."));
    setupKnob (decay,  ParamID::decay,  tr ("Decay", "Decay", "Decay"),
               tr ("How long the throw rings (reverb), or how many echoes (delay).", "Durée du throw (reverb), ou nombre d'échos (delay).",
                   "Cuánto dura el throw (reverb), o cuántos ecos (delay)."));
    setupKnob (tone,   ParamID::tone,   tr ("Tone", "Timbre", "Tono"),
               tr ("Darker or brighter throw.", "Throw plus sombre ou plus brillant.", "Throw más oscuro o más brillante."));
    setupKnob (mix,    ParamID::mix,    tr ("Mix", "Mix", "Mezcla"),
               tr ("Level of the throw. The dry vocal always stays at 100 %.", "Niveau du throw. La voix sèche reste toujours à 100 %.",
                   "Nivel del throw. La voz seca siempre queda al 100 %."));
    setupKnob (delayMix,  ParamID::delayMix,  tr ("Delay mix", "Mix delay", "Mezcla delay"),
               tr ("Both: level of the echoes.", "Les deux : niveau des échos.", "Ambos: nivel de los ecos."));
    setupKnob (reverbMix, ParamID::reverbMix, tr ("Reverb mix", "Mix reverb", "Mezcla reverb"),
               tr ("Both: level of the reverb the echoes go into.", "Les deux : niveau de la reverb où partent les échos.",
                   "Ambos: nivel de la reverb a la que van los ecos."));
    setupKnob (duck,   ParamID::duck,   tr ("Duck", "Ducking", "Ducking"),
               tr ("The throw steps back while the vocal sings again, and blooms in the gaps.", "Le throw s'efface quand la voix reprend, et s'épanouit dans les blancs.",
                   "El throw se aparta cuando la voz vuelve a cantar, y florece en los huecos."));
    setupKnob (gap,    ParamID::gap,    tr ("Gap", "Pause", "Pausa"),
               tr ("Silence that ends a phrase. Shorter: more phrases, so more throws.", "Silence qui termine une phrase. Plus court : plus de phrases, donc plus de throws.",
                   "Silencio que cierra una frase. Más corto: más frases, y por tanto más throws."));
    setupKnob (width,  ParamID::width,  tr ("Width", "Largeur", "Anchura"),
               tr ("Mono to wide. In delay, the echoes bounce left and right.", "De mono à large. En delay, les échos rebondissent à gauche et à droite.",
                   "De mono a ancho. En delay, los ecos rebotan a izquierda y derecha."));
    setupKnob (rise,   ParamID::rise,   tr ("Rise", "Montée", "Subida"),
               tr ("Reverse: the throw rises into the word. Rise + tail keeps the normal throw after it.",
                   "Reverse : le throw monte vers le mot. Montée+queue garde le throw normal après.",
                   "Reverse: el throw sube hacia la palabra. Subida + cola mantiene el throw normal después."));
    setupKnob (output, ParamID::output, tr ("Output", "Sortie", "Salida"), tr ("Level of the clip.", "Niveau du clip.", "Nivel del clip."));

    addAndMakeVisible (modeTabs);
    modeTabs.setTooltip (tr ("Throw the word into a reverb, a tempo delay, or the delay into the reverb.",
                             "Envoie le mot dans une reverb, un delay calé sur le tempo, ou le delay dans la reverb.",
                             "Lanza la palabra a una reverb, a un delay a tempo, o el delay a la reverb."));
    throwOnlyButton.setTooltip (tr ("The clip holds the throw only, to put on its own track under your vocal.",
                                    "Le clip ne contient que le throw, à poser sur sa propre piste sous ta voix.",
                                    "El clip contiene solo el throw, para ponerlo en su propia pista bajo tu voz."));
    throwOnlyAttachment = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, ParamID::throwOnly, throwOnlyButton);
    addAndMakeVisible (throwOnlyButton);

    moreButton.setClickingTogglesState (true);
    moreButton.setTooltip (tr ("Duck, gap, width, rise and output.", "Ducking, pause, largeur, montée et sortie.", "Ducking, pausa, anchura, subida y salida."));
    moreButton.onClick = [this] { setMoreOpen (moreButton.getToggleState()); };
    addAndMakeVisible (moreButton);

    menuButton.setButtonText (String (CharPointer_UTF8 ("\xe2\x80\xa2\xe2\x80\xa2\xe2\x80\xa2")));
    menuButton.getProperties().set ("flat", true);
    menuButton.getProperties().set ("fontSize", 10.0f);
    menuButton.setTooltip (tr ("Load a sample, words, clips folder, help, settings", "Charger un sample, mots, dossier des clips, aide, réglages",
                                 "Cargar un sample, palabras, carpeta de clips, ayuda, ajustes"));
    menuButton.onClick = [this] { showMainMenu(); };
    addAndMakeVisible (menuButton);

    presetButton.getProperties().set ("flat", true);
    presetButton.setTooltip (tr ("Presets. Save your own settings with Save preset.", "Presets. Enregistre tes propres réglages avec Enregistrer le preset.",
                                   "Presets. Guarda tus propios ajustes con Guardar preset."));
    presetButton.onClick = [this] { showPresetMenu(); };
    addAndMakeVisible (presetButton);

    addAndMakeVisible (clip);
    clip.onClickEmpty  = [this] { chooseFile(); };
    clip.onDragStarted = [this] { proc.markDragged(); };
    clip.onWordClicked = [this] (int w) { proc.toggleWord (w); };
    captureButton.onClick = [this] { proc.toggleCapture(); };
    captureButton.setTooltip (tr ("Arm, then press play in your DAW. Recording starts on the first sound and stops with playback.",
                                    "Arme, puis lance la lecture dans ton DAW. L'enregistrement démarre au premier son et s'arrête avec la lecture.",
                                    "Arma y pulsa play en tu DAW. La grabación empieza con el primer sonido y se detiene con la reproducción."));
    playButton.onClick = [this] { proc.togglePreview(); };
    playButton.setTooltip (tr ("Listen to the clip.", "Écoute le clip.", "Escucha el clip."));
    dragButton.setPrimary (true);
    dragButton.onDragOut = [this] { clip.startDrag(); };
    dragButton.setTooltip (tr ("Drag this into your playlist.", "Glisse-le dans ta playlist.", "Arrástralo a tu playlist."));
    for (auto* b : { &captureButton, &playButton, &dragButton })
        addAndMakeVisible (b);

    setMoreOpen (false);
    setSize (designW, designH);
    timerCallback();
    startTimerHz (30);
}

ThrowMainView::~ThrowMainView() { stopTimer(); }

void ThrowMainView::setupKnob (Knob& k, const String& paramId, const String& name, const String& tip)
{
    k.slider.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
    k.slider.setTextBoxStyle (Slider::TextBoxBelow, false, 100, 18);
    k.slider.setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
    k.slider.setColour (Slider::textBoxTextColourId, SwellColours::text);
    k.slider.setRotaryParameters (MathConstants<float>::pi * 1.25f, MathConstants<float>::pi * 2.75f, true);
    k.slider.setTooltip (tip);
    addAndMakeVisible (k.slider);

    k.label.setText (name, dontSendNotification);
    k.label.setJustificationType (Justification::centred);
    k.label.setFont (FontOptions (13.0f));
    k.label.setColour (Label::textColourId, SwellColours::dim);
    k.label.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (k.label);

    k.attachment = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, paramId, k.slider);
    if (auto* param = proc.apvts.getParameter (paramId))
        k.slider.setDoubleClickReturnValue (true, param->convertFrom0to1 (param->getDefaultValue()));
}

// Le delay n'a pas de salle, la reverb n'a pas de tempo : le bouton qui ne sert pas s'éteint.
void ThrowMainView::updateForMode()
{
    const int m = proc.getMode();
    size.slider.setEnabled (m != ThrowEngine::delayMode);
    time.slider.setEnabled (m != ThrowEngine::reverbMode);
    size.label.setAlpha (m != ThrowEngine::delayMode ? 1.0f : 0.35f);
    time.label.setAlpha (m != ThrowEngine::reverbMode ? 1.0f : 0.35f);
    const bool delay = m == ThrowEngine::delayMode;
    decay.label.setText (delay ? tr ("Repeats", "Répétitions", "Repeticiones") : tr ("Decay", "Decay", "Decay"), dontSendNotification);
    decay.slider.textFromValueFunction = [delay] (double v)
    {
        return delay ? String (ThrowEngine::repeatsFor ((float) v)) + String (CharPointer_UTF8 (" \xc3\x97"))
                     : String (ThrowEngine::reverbSeconds ((float) v), 1) + " s";
    };
    decay.slider.updateText();
    layoutKnobs();
}

std::vector<ThrowMainView::Knob*> ThrowMainView::mainKnobs() const
{
    auto* self = const_cast<ThrowMainView*> (this);
    if (proc.getMode() == ThrowEngine::bothMode)
        return { &self->size, &self->time, &self->decay, &self->tone, &self->delayMix, &self->reverbMix };
    return { &self->size, &self->time, &self->decay, &self->tone, &self->mix };
}

std::vector<ThrowMainView::Knob*> ThrowMainView::allKnobs()
{
    return { &size, &time, &decay, &tone, &mix, &delayMix, &reverbMix, &duck, &gap, &width, &rise, &output };
}

void ThrowMainView::setMoreOpen (bool open)
{
    moreOpen = open;
    moreButton.setToggleState (open, dontSendNotification);
    layoutKnobs();
}

// La rangée de potards : 5 (ou 6 en Both) répartis sur la largeur ; les autres sont cachés.
void ThrowMainView::layoutKnobs()
{
    for (auto* k : allKnobs()) { k->slider.setVisible (false); k->label.setVisible (false); }
    std::vector<Knob*> row;
    if (moreOpen) row.assign (moreKnobs.begin(), moreKnobs.end());
    else row = mainKnobs();
    if (knobArea.isEmpty()) return;
    const int cw = knobArea.getWidth() / (int) row.size();
    auto area = knobArea;
    for (auto* k : row)
    {
        auto cell = area.removeFromLeft (cw);
        k->label.setBounds (cell.removeFromTop (18));
        k->slider.setBounds (cell.withSizeKeepingCentre (cw, jmin (cell.getHeight(), 92)));
        k->slider.setVisible (true);
        k->label.setVisible (true);
    }
}

void ThrowMainView::showMainMenu()
{
    PopupMenu m;
    m.setLookAndFeel (&lnf);
    m.addItem (1, tr ("Load a sample", "Charger un sample", "Cargar un sample"));
    m.addItem (5, tr ("Last word of each phrase", "Dernier mot de chaque phrase", "Última palabra de cada frase"), proc.hasCustomWords());
    m.addItem (2, tr ("Open clips folder", "Ouvrir le dossier des clips", "Abrir la carpeta de clips"));
    m.addSeparator();
    m.addItem (3, tr ("How it works", "Mode d'emploi", "Cómo funciona"));
    m.addItem (4, tr ("Settings", "Réglages", "Ajustes"));
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (menuButton), [this] (int id)
    {
        switch (id)
        {
            case 1: chooseFile(); break;
            case 2: { auto f = ThrowAudioProcessor::getRenderFolder(); f.createDirectory(); f.revealToUser(); break; }
            case 3: showHelp(); break;
            case 4: showSettings(); break;
            case 5: proc.resetWords(); break;
            default: break;
        }
    });
}

void ThrowMainView::refreshPresetLabel()
{
    auto name = proc.getPresetName();
    if (name.isEmpty()) name = tr ("Presets", "Presets", "Presets");
    else if (proc.isPresetModified()) name += "*";
    if (name != presetLabel)
    {
        presetLabel = name;
        presetButton.setButtonText (name + String (CharPointer_UTF8 ("  \xe2\x96\xbe")));
    }
}

// Menu des presets : ceux d'usine, puis les tiens, puis Enregistrer / Supprimer.
void ThrowMainView::showPresetMenu()
{
    const auto list = proc.getPresets();
    const auto current = proc.getPresetName();
    PopupMenu m, del;
    m.setLookAndFeel (&lnf);
    bool anyUser = false;
    for (int i = 0; i < (int) list.size(); ++i)
    {
        if (! list[(size_t) i].factory && ! anyUser)
        {
            m.addSeparator();
            m.addSectionHeader (tr ("My presets", "Mes presets", "Mis presets"));
            anyUser = true;
        }
        m.addItem (1 + i, list[(size_t) i].name, true, list[(size_t) i].name == current);
        if (! list[(size_t) i].factory)
            del.addItem (1001 + i, list[(size_t) i].name);
    }
    m.addSeparator();
    m.addItem (2000, tr ("Save preset…", "Enregistrer le preset…", "Guardar preset…"));
    if (anyUser)
        m.addSubMenu (tr ("Delete preset", "Supprimer un preset", "Eliminar preset"), del);
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (presetButton), [this] (int id)
    {
        if (id >= 1 && id < 1000)        proc.loadPreset (id - 1);
        else if (id > 1000 && id < 2000) proc.deleteUserPreset (id - 1001);
        else if (id == 2000)             askPresetName();
        refreshPresetLabel();
    });
}

void ThrowMainView::askPresetName()
{
    auto* w = new AlertWindow (tr ("Save preset", "Enregistrer le preset", "Guardar preset"),
                              tr ("Name your preset.", "Donne un nom à ton preset.", "Ponle nombre a tu preset."), MessageBoxIconType::NoIcon, this);
    w->setLookAndFeel (&lnf);
    const auto current = proc.getPresetName();
    bool isUser = false;
    for (auto& p : proc.getPresets())
        isUser = isUser || (! p.factory && p.name == current);
    w->addTextEditor ("name", isUser ? current : String(), {});
    w->addButton (tr ("Save", "Enregistrer", "Guardar"), 1, KeyPress (KeyPress::returnKey));
    w->addButton (tr ("Cancel", "Annuler", "Cancelar"), 0, KeyPress (KeyPress::escapeKey));
    w->enterModalState (true, ModalCallbackFunction::create ([this, w] (int result)
    {
        if (result == 1)
            proc.saveUserPreset (w->getTextEditorContents ("name"));
        refreshPresetLabel();
    }), true);
}

void ThrowMainView::chooseFile()
{
    chooser = std::make_unique<FileChooser> (tr ("Choose a vocal", "Choisir une voix", "Elegir una voz"), File(), "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.m4a;*.ogg");
    chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc)
    {
        auto f = fc.getResult();
        if (f.existsAsFile())
            proc.renderFromFile (f);
    });
}

void ThrowMainView::showHelp()
{
    help = std::make_unique<HelpOverlay>();
    help->onClose = [this] { Component::SafePointer<ThrowMainView> sp (this); MessageManager::callAsync ([sp] { if (sp) sp->help.reset(); }); };
    addAndMakeVisible (*help);
    help->setBounds (getLocalBounds());
}

void ThrowMainView::showSettings()
{
    settings = std::make_unique<SettingsOverlay>();
    auto& pf = SwellSettings::file();
    settings->setCurrent (SwellColours::accent(), (float) pf.getDoubleValue ("uiScale", 1.0), pf.getBoolValue ("tooltips", true));
    settings->onAccent   = [this] (Colour c) { applyAccent (c); };
    settings->onScale    = [this] (float s) { if (onScaleChange) onScaleChange (s); };
    settings->onTooltips = [this] (bool b) { if (onTooltipsChange) onTooltipsChange (b); };
    settings->onClose = [this] { Component::SafePointer<ThrowMainView> sp (this); MessageManager::callAsync ([sp] { if (sp) sp->settings.reset(); }); };
    addAndMakeVisible (*settings);
    settings->setBounds (getLocalBounds());
}

void ThrowMainView::applyAccent (Colour c)
{
    SwellColours::setAccent (c);
    SwellSettings::file().setValue ("accent", c.toString());
    lnf.refreshColours();
    std::function<void (Component&)> refresh = [&] (Component& comp) { comp.sendLookAndFeelChange(); comp.repaint(); };
    refresh (getTopLevelComponent() != nullptr ? *getTopLevelComponent() : *this);
}

static bool isAudioFile (const String& f) { return File (f).hasFileExtension ("wav;aif;aiff;flac;mp3;m4a;ogg"); }

bool ThrowMainView::isInterestedInFileDrag (const StringArray& files)
{
    for (auto& f : files)
        if (isAudioFile (f))
            return true;
    return false;
}

void ThrowMainView::filesDropped (const StringArray& files, int, int)
{
    clip.setHighlight (false);
    for (auto& f : files)
        if (isAudioFile (f)) { proc.renderFromFile (File (f)); break; }
}

void ThrowMainView::timerCallback()
{
    if (const int v = proc.getRenderVersion(); v != lastRenderVersion)
    {
        lastRenderVersion = v;
        const auto info = proc.getRenderInfo();
        clip.setInfo (info);
        const bool ready = info.file.existsAsFile();
        clip.setTooltip (ready ? tr ("Click a word in the strip to add it to the throw or take it out. Drag the clip into your playlist.",
                                     "Clique un mot dans la bande pour l'ajouter au throw ou l'en retirer. Glisse le clip dans ta playlist.",
                                     "Haz clic en una palabra de la banda para añadirla al throw o quitarla. Arrastra el clip a tu playlist.")
                              : String());
        playButton.setEnabled (ready);
        dragButton.setEnabled (ready);
    }

    if (proc.getMode() != shownMode)
    {
        shownMode = proc.getMode();
        updateForMode();
    }
    refreshPresetLabel();

    if (proc.getHostBpm() != lastBpm)
    {
        lastBpm = proc.getHostBpm();
        repaint (0, 0, getWidth(), 60);
    }

    const bool playing = proc.isPreviewPlaying();
    const bool showStop = playing && ! proc.isWordPlaying();
    const String playText = showStop ? tr ("Stop", "Stop", "Parar") : tr ("Preview", "Écouter", "Escuchar");
    if (playButton.getButtonText() != playText)
        playButton.setButtonText (playText);
    playButton.setShowsStop (showStop);
    clip.setPlayhead (playing && ! proc.isWordPlaying() ? proc.getPreviewProgress() : -1.0f);
    clip.setWordPlaying (proc.isWordPlaying());

    ++blink;
    String capText = tr ("Capture", "Capturer", "Capturar");
    bool recording = false;
    switch (proc.getCaptureState())
    {
        case ThrowAudioProcessor::CaptureState::idle:      break;
        case ThrowAudioProcessor::CaptureState::armed:     capText = (blink / 12) % 2 ? tr ("Waiting for play…", "Attente de lecture…", "Esperando el play…")
                                                                                  : tr ("Press play…", "Lance la lecture…", "Pulsa play…"); break;
        case ThrowAudioProcessor::CaptureState::recording: capText = tr ("Stop  ", "Stop  ", "Parar  ") + String (proc.getCaptureSeconds(), 1) + " s"; recording = true; break;
    }
    if (captureButton.getButtonText() != capText)
        captureButton.setButtonText (capText);
    captureButton.setRecording (recording);
}

void ThrowMainView::paint (Graphics& g)
{
    g.fillAll (SwellColours::bg);

    auto header = getLocalBounds().removeFromTop (60).reduced (24, 0);
    if (logoS.isValid())
    {
        g.drawImage (logoS, header.removeFromLeft (26).withSizeKeepingCentre (26, 24).toFloat(), RectanglePlacement::centred);
        header.removeFromLeft (10);
    }
    const Font title (FontOptions (19.0f, Font::bold));
    g.setColour (SwellColours::text);
    g.setFont (title);
    g.drawText ("Swell", header.removeFromLeft ((int) GlyphArrangement::getStringWidth (title, "Swell") + 2), Justification::centredLeft);
    header.removeFromLeft (8);
    g.setColour (SwellColours::dim);
    g.setFont (FontOptions (15.0f));
    g.drawText ("Throw", header.translated (0, 1), Justification::centredLeft);

    // Tempo suivi, discret, à gauche du menu
    g.setFont (FontOptions (13.0f));
    g.drawText (String (proc.getHostBpm(), proc.getHostBpm() == std::floor (proc.getHostBpm()) ? 0 : 1) + " BPM",
                getLocalBounds().removeFromTop (60).reduced (24, 0).withTrimmedRight (48), Justification::centredRight);
}

void ThrowMainView::resized()
{
    auto area = getLocalBounds().reduced (24, 0);

    auto header = area.removeFromTop (60);
    menuButton.setBounds (header.removeFromRight (34).withSizeKeepingCentre (34, 30));
    presetButton.setBounds (header.withSizeKeepingCentre (190, 30));

    auto tabs = area.removeFromTop (34).withTrimmedBottom (8);
    throwOnlyButton.setBounds (tabs.removeFromRight (104));
    modeTabs.setBounds (tabs);

    clip.setBounds (area.removeFromTop (200));
    area.removeFromTop (12);

    auto actions = area.removeFromTop (40);
    const int bw = (actions.getWidth() - 20) / 3;
    captureButton.setBounds (actions.removeFromLeft (bw));
    actions.removeFromLeft (10);
    playButton.setBounds (actions.removeFromLeft (bw));
    actions.removeFromLeft (10);
    dragButton.setBounds (actions);

    auto footer = area.removeFromBottom (36);
    moreButton.setBounds (footer.removeFromLeft (90).withSizeKeepingCentre (90, 24));

    area.removeFromTop (14);
    knobArea = area;
    layoutKnobs();

    if (help != nullptr)     help->setBounds (getLocalBounds());
    if (settings != nullptr) settings->setBounds (getLocalBounds());
}

// ============================================================ Éditeur
ThrowAudioProcessorEditor::ThrowAudioProcessorEditor (ThrowAudioProcessor& p)
    : AudioProcessorEditor (&p), view ([&]() -> ThrowAudioProcessor&
      {
          auto saved = SwellSettings::file().getValue ("accent");
          if (saved.isNotEmpty())
              SwellColours::setAccent (Colour::fromString (saved));
          lnf.refreshColours();
          return p;
      }(), lnf)
{
    setLookAndFeel (&lnf);
    addAndMakeVisible (view);
    view.onScaleChange    = [this] (float s) { setUIScale (s); };
    view.onTooltipsChange = [this] (bool b) { SwellSettings::file().setValue ("tooltips", b); setTooltipsEnabled (b); };
    setTooltipsEnabled (SwellSettings::file().getBoolValue ("tooltips", true));

    setResizable (true, true);
    if (auto* c = getConstrainer())
    {
        c->setFixedAspectRatio ((double) ThrowMainView::designW / ThrowMainView::designH);
        c->setSizeLimits (ThrowMainView::designW * 3 / 4, ThrowMainView::designH * 3 / 4,
                          ThrowMainView::designW * 2,     ThrowMainView::designH * 2);
    }
    const float s = jlimit (0.75f, 2.0f, (float) SwellSettings::file().getDoubleValue ("uiScale", 1.0));
    setSize (roundToInt (ThrowMainView::designW * s), roundToInt (ThrowMainView::designH * s));
}

ThrowAudioProcessorEditor::~ThrowAudioProcessorEditor()
{
    tooltipWindow.reset();
    setLookAndFeel (nullptr);
}

void ThrowAudioProcessorEditor::setTooltipsEnabled (bool b)
{
    if (b && tooltipWindow == nullptr)
    {
        tooltipWindow = std::make_unique<TooltipWindow> (this, 800);
        tooltipWindow->setLookAndFeel (&lnf);
    }
    else if (! b)
        tooltipWindow.reset();
}

void ThrowAudioProcessorEditor::setUIScale (float s)
{
    setSize (roundToInt (ThrowMainView::designW * s), roundToInt (ThrowMainView::designH * s));
}

void ThrowAudioProcessorEditor::resized()
{
    const float s = (float) getWidth() / (float) ThrowMainView::designW;
    view.setBounds (0, 0, ThrowMainView::designW, ThrowMainView::designH);
    view.setTransform (AffineTransform::scale (s));
    SwellSettings::file().setValue ("uiScale", s);
}
