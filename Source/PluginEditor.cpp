#include "PluginEditor.h"
#include "BinaryData.h"
#include "Gems.h"
#include "Help.h"

using namespace loadout;

namespace
{
    // Shared across looks: white borders, parchment text, gold cursor.
    const juce::Colour border    { 0xfff4f3ef };
    const juce::Colour text      { 0xfff1efe8 };
    const juce::Colour highlight { 0xfff2d27a };

    juce::Typeface::Ptr titleFace()
    {
        static auto tf = juce::Typeface::createSystemTypefaceFor (BinaryData::SilkscreenRegular_ttf,
                                                                  BinaryData::SilkscreenRegular_ttfSize);
        return tf;
    }

    juce::Typeface::Ptr bodyFace()
    {
        static auto tf = juce::Typeface::createSystemTypefaceFor (BinaryData::VT323Regular_ttf,
                                                                  BinaryData::VT323Regular_ttfSize);
        return tf;
    }

    constexpr int dragThreshold = 4;
    const float rotStart = juce::MathConstants<float>::pi * 1.25f;
    const float rotEnd   = juce::MathConstants<float>::pi * 2.75f;
}

const Theme& loadout::modernTheme()
{
    static const Theme t { juce::Colour (0xff17181b), juce::Colour (0xff70737b), juce::Colour (0xff2a2c31),
                           juce::Colour (0xffa9acb4), juce::Colour (0xffc9cbd1), juce::Colour (0xff80838c),
                           juce::Colour (0xff2c2e34), juce::Colour (0xff3a3c43), juce::Colour (0xff111215), 0.08f };
    return t;
}

const Theme& loadout::classicTheme()
{
    static const Theme t { juce::Colour (0xff070a1c), juce::Colour (0xff2b3f9e), juce::Colour (0xff111c5c),
                           juce::Colour (0xff7d8bd0), juce::Colour (0xffaab4e0), juce::Colour (0xff4152a8),
                           juce::Colour (0xff141c55), juce::Colour (0xff1a2668), juce::Colour (0xff05071a), 0.12f };
    return t;
}

juce::Font Fonts::title (float h) { return juce::Font (juce::FontOptions (titleFace()).withHeight (h)); }
juce::Font Fonts::body (float h)  { return juce::Font (juce::FontOptions (bodyFace()).withHeight (h)); }

//==============================================================================
void loadout::drawWindow (juce::Graphics& g, juce::Rectangle<float> r, const Theme& th, const juce::String& tab)
{
    const auto outer = r;
    if (tab.isNotEmpty())
        r = r.withTrimmedTop (10.0f);   // room for the tab inside the component bounds

    juce::Path shape;
    shape.addRoundedRectangle (r, 6.0f);

    g.setGradientFill (juce::ColourGradient (th.winTop, r.getTopLeft(), th.winBottom, r.getBottomLeft(), false));
    g.fillPath (shape);

    // Very subtle stone grain, tiled; offset per window so panels don't match exactly
    {
        juce::Graphics::ScopedSaveState save (g);
        g.reduceClipRegion (shape);
        g.setTiledImageFill (gems::stoneTexture(), (int) (r.getX() * 3.7f), (int) (r.getY() * 2.3f), 1.0f);
        g.fillPath (shape);
    }

    // Faint scanlines
    g.setColour (juce::Colours::black.withAlpha (th.scanAlpha));
    for (float y = r.getY() + 2.0f; y < r.getBottom() - 2.0f; y += 3.0f)
        g.fillRect (r.getX() + 3.0f, y, r.getWidth() - 6.0f, 1.0f);

    g.setColour (border);
    g.drawRoundedRectangle (r.reduced (1.0f), 6.0f, 2.0f);
    g.setColour (th.borderIn.withAlpha (0.6f));
    g.drawRoundedRectangle (r.reduced (4.5f), 4.0f, 1.0f);

    if (tab.isNotEmpty())
    {
        auto f = Fonts::title (13.0f);
        const float w = juce::GlyphArrangement::getStringWidth (f, tab) + 18.0f;
        juce::Rectangle<float> t (r.getX() + 14.0f, outer.getY() + 1.0f, w, 18.0f);
        g.setColour (th.winBottom);
        g.fillRoundedRectangle (t, 3.0f);
        g.setColour (border);
        g.drawRoundedRectangle (t, 3.0f, 1.5f);
        g.setFont (f);
        g.setColour (highlight);
        g.drawText (tab, t, juce::Justification::centred);
    }
}

// A stone's picture: the PNG from Resources/stones if one was built in
// (e.g. ember.png), otherwise the built-in procedural render.
static const juce::Image& stoneImage (int type)
{
    static std::map<int, juce::Image> cache;
    auto it = cache.find (type);
    if (it != cache.end()) return it->second;

    juce::Image img;
    const auto resource = juce::String (coreInfo (type).name).toLowerCase() + "_png";
    int size = 0;
    if (const char* data = BinaryData::getNamedResource (resource.toRawUTF8(), size))
        img = juce::ImageFileFormat::loadFrom (data, (size_t) size);
    if (! img.isValid())
        img = gems::image (type);
    return cache.emplace (type, img).first->second;
}

static void drawSparkle (juce::Graphics& g, juce::Point<float> c, float size, float alpha)
{
    if (alpha <= 0.01f) return;
    juce::Path p;
    const float w = size * 0.18f;
    p.startNewSubPath (c.x, c.y - size);
    p.quadraticTo (c.x + w, c.y - w, c.x + size, c.y);
    p.quadraticTo (c.x + w, c.y + w, c.x, c.y + size);
    p.quadraticTo (c.x - w, c.y + w, c.x - size, c.y);
    p.quadraticTo (c.x - w, c.y - w, c.x, c.y - size);
    p.closeSubPath();
    g.setColour (juce::Colours::white.withAlpha (alpha));
    g.fillPath (p);
    g.setColour (juce::Colours::white.withAlpha (alpha * 0.35f));
    g.fillEllipse (c.x - size * 0.45f, c.y - size * 0.45f, size * 0.9f, size * 0.9f);
}

void loadout::drawGem (juce::Graphics& g, juce::Point<float> c, float r, int type, float phase)
{
    if (type == None) return;
    const auto col = coreColour (type);
    const float glow = 0.5f + 0.5f * std::sin (phase * 1.3f + (float) type);

    // Soft halo of inner light that breathes
    juce::ColourGradient halo (col.withAlpha (0.10f + 0.12f * glow), c.x, c.y,
                               col.withAlpha (0.0f), c.x + r * 1.7f, c.y, true);
    g.setGradientFill (halo);
    g.fillEllipse (c.x - r * 1.7f, c.y - r * 1.7f, r * 3.4f, r * 3.4f);

    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    g.setOpacity (1.0f);
    g.drawImage (stoneImage (type), juce::Rectangle<float> (c.x - r, c.y - r, r * 2.0f, r * 2.0f));

    // Slow drifting glimmer deep inside the stone
    const float dx = std::sin (phase * 0.37f + (float) type) * r * 0.25f;
    const float dy = std::cos (phase * 0.29f + (float) type * 2.0f) * r * 0.2f;
    g.setGradientFill (juce::ColourGradient (col.brighter (1.2f).withAlpha (0.10f + 0.08f * glow), c.x + dx, c.y + dy,
                                             col.withAlpha (0.0f), c.x + dx + r * 0.6f, c.y + dy, true));
    g.fillEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f);

    // Occasional twinkles on the surface
    if (r >= 14.0f)
    {
        for (int i = 0; i < 2; ++i)
        {
            const float seed = (float) (type * 3 + i);
            const float ang = seed * 2.39996f;
            const float rad = r * (0.35f + 0.25f * (float) i);
            const juce::Point<float> p (c.x + std::cos (ang) * rad * 0.8f - r * 0.15f,
                                        c.y + std::sin (ang) * rad * 0.8f - r * 0.2f);
            const float tw = std::pow (juce::jmax (0.0f, std::sin (phase * (0.45f + 0.2f * (float) i) + seed * 1.7f)), 24.0f);
            drawSparkle (g, p, r * 0.16f, tw * 0.9f);
        }
    }
}

void loadout::drawCursor (juce::Graphics& g, juce::Point<float> tip, float s, juce::Colour col)
{
    juce::Path p;
    p.startNewSubPath (tip);
    p.lineTo (tip.x - s, tip.y - s * 0.7f);
    p.lineTo (tip.x - s, tip.y + s * 0.7f);
    p.closeSubPath();
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.fillPath (p, juce::AffineTransform::translation (1.5f, 1.5f));
    g.setColour (col);
    g.fillPath (p);
}

//==============================================================================
LoadoutLookAndFeel::LoadoutLookAndFeel()
{
    setColour (juce::Label::textColourId, text);
    setColour (juce::Slider::textBoxTextColourId, text);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff202226));
    setColour (juce::TextEditor::textColourId, text);
}

juce::Label* LoadoutLookAndFeel::createSliderTextBox (juce::Slider& s)
{
    auto* l = LookAndFeel_V4::createSliderTextBox (s);
    l->setFont (Fonts::body ((bool) s.getProperties()["compact"] ? 17.0f : 21.0f));
    l->setMinimumHorizontalScale (0.7f);
    l->setJustificationType (juce::Justification::centred);
    return l;
}

void LoadoutLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                                           float start, float end, juce::Slider& s)
{
    const auto accent = s.findColour (juce::Slider::rotarySliderFillColourId);
    const auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (4.0f);
    const float r = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto c = bounds.getCentre();
    const float angle = start + pos * (end - start);
    const bool on = s.isEnabled();
    const float stroke = juce::jlimit (3.0f, 5.0f, r * 0.14f);

    const int segs = 24;
    for (int i = 0; i < segs; ++i)
    {
        const float a0 = start + (end - start) * ((float) i / segs);
        const float a1 = start + (end - start) * (((float) i + 0.7f) / segs);
        juce::Path seg;
        seg.addCentredArc (c.x, c.y, r - stroke * 0.6f, r - stroke * 0.6f, 0.0f, a0, a1, true);
        const bool lit = on && ((float) i / segs) < pos;
        g.setColour (lit ? accent : theme->borderIn.withAlpha (on ? 0.55f : 0.25f));
        g.strokePath (seg, juce::PathStrokeType (stroke));
    }

    const float fr = r * 0.66f;
    g.setGradientFill (juce::ColourGradient (theme->knobTop, c.x, c.y - fr, theme->knobBottom, c.x, c.y + fr, false));
    g.fillEllipse (c.x - fr, c.y - fr, fr * 2.0f, fr * 2.0f);
    g.setColour (border.withAlpha (on ? 0.9f : 0.3f));
    g.drawEllipse (c.x - fr, c.y - fr, fr * 2.0f, fr * 2.0f, 1.5f);

    juce::Path ptr;
    ptr.addRoundedRectangle (-2.0f, -fr + 4.0f, 4.0f, fr * 0.5f, 1.5f);
    g.setColour (on ? highlight : theme->dimText);
    g.fillPath (ptr, juce::AffineTransform::rotation (angle).translated (c.x, c.y));
}

void LoadoutLookAndFeel::applyTheme()
{
    setColour (juce::ComboBox::textColourId, text);
    setColour (juce::PopupMenu::backgroundColourId, theme->winBottom);
    setColour (juce::PopupMenu::textColourId, text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, theme->borderIn.withAlpha (0.45f));
    setColour (juce::PopupMenu::highlightedTextColourId, highlight);
}

void LoadoutLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool hi, bool)
{
    auto r = b.getLocalBounds().toFloat().reduced (2.0f);
    const bool on = b.getToggleState();
    const bool isChoice = (bool) b.getProperties()["choice"];
    const auto accent = b.findColour (juce::ToggleButton::tickColourId);

    if ((bool) b.getProperties()["tab"])
    {
        g.setFont (Fonts::title (11.0f));
        g.setColour (on ? highlight : (hi ? text : theme->dimText));
        g.drawText (b.getButtonText(), b.getLocalBounds().toFloat(), juce::Justification::centred);
        if (on)
        {
            g.fillRect (r.getX() + 6.0f, r.getBottom() - 1.0f, r.getWidth() - 12.0f, 2.0f);
        }
        return;
    }

    if (isChoice)
    {
        g.setColour (theme->recess.withAlpha (0.85f));
        g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
        g.setColour (border.withAlpha (hi ? 1.0f : 0.7f));
        g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 1.2f);
        g.setColour (text);
    }
    else if (on)
    {
        g.setColour (accent);
        g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
        g.setColour (border);
        g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 1.2f);
        g.setColour (juce::Colour (0xff15161a));
    }
    else
    {
        g.setColour (theme->recess.withAlpha (0.5f));
        g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
        g.setColour (theme->borderIn.withAlpha (hi ? 1.0f : 0.8f));
        g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 1.2f);
        g.setColour (theme->dimText);
    }

    g.setFont (Fonts::title (11.0f));
    g.drawText (b.getButtonText(), r, juce::Justification::centred);
}

void LoadoutLookAndFeel::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) w, (float) h).reduced (1.0f);
    g.setColour (theme->recess.withAlpha (0.85f));
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour (border.withAlpha (box.isMouseOver (true) ? 1.0f : 0.7f));
    g.drawRoundedRectangle (r, 4.0f, 1.2f);

    juce::Path arrow;
    const float ax = (float) w - 16.0f, ay = (float) h * 0.5f;
    arrow.addTriangle (ax - 5.0f, ay - 3.0f, ax + 5.0f, ay - 3.0f, ax, ay + 4.0f);
    g.setColour (highlight);
    g.fillPath (arrow);
}

void LoadoutLookAndFeel::drawScrollbar (juce::Graphics& g, juce::ScrollBar&, int x, int y, int w, int h, bool vertical,
                                        int thumbStart, int thumbSize, bool over, bool down)
{
    juce::Rectangle<float> thumb = vertical ? juce::Rectangle<float> ((float) x + 2.0f, (float) thumbStart, (float) w - 4.0f, (float) thumbSize)
                                            : juce::Rectangle<float> ((float) thumbStart, (float) y + 2.0f, (float) thumbSize, (float) h - 4.0f);
    g.setColour (theme->recess.withAlpha (0.5f));
    g.fillRoundedRectangle (juce::Rectangle<float> ((float) x + 2.0f, (float) y, (float) w - 4.0f, (float) h), 3.0f);
    g.setColour (border.withAlpha (down ? 0.9f : over ? 0.7f : 0.45f));
    g.fillRoundedRectangle (thumb, 3.0f);
}

void LoadoutLookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setBounds (8, 0, box.getWidth() - 30, box.getHeight());
    label.setFont (getComboBoxFont (box));
}

//==============================================================================
// Inventory: a scrolling grid of every stone, cores first, then modifiers
//==============================================================================
namespace
{
    constexpr float tileH = 34.0f, headerH = 20.0f;
    std::vector<int> effectTypes()   { std::vector<int> v; for (int t = 1; t < NumCoreTypes; ++t) if (isEffect (t)) v.push_back (t); return v; }
    std::vector<int> modifierTypes() { std::vector<int> v; for (int t = 1; t < NumCoreTypes; ++t) if (isModifier (t)) v.push_back (t); return v; }
}

float InventoryList::sectionY (bool modifiers) const
{
    if (! modifiers) return 0.0f;
    const int rows = ((int) effectTypes().size() + 1) / 2;
    return headerH + (float) rows * tileH + 8.0f;
}

int InventoryList::idealHeight() const
{
    const int rows = ((int) modifierTypes().size() + 1) / 2;
    return (int) (sectionY (true) + headerH + (float) rows * tileH + 6.0f);
}

juce::Rectangle<float> InventoryList::tileBounds (int type) const
{
    const bool mod = isModifier (type);
    const auto list = mod ? modifierTypes() : effectTypes();
    const int index = (int) (std::find (list.begin(), list.end(), type) - list.begin());
    const float colW = (float) getWidth() / 2.0f;
    return { colW * (float) (index % 2), sectionY (mod) + headerH + tileH * (float) (index / 2), colW, tileH };
}

int InventoryList::typeAt (juce::Point<float> p) const
{
    for (int t = 1; t < NumCoreTypes; ++t)
        if (tileBounds (t).contains (p)) return t;
    return 0;
}

void InventoryList::paint (juce::Graphics& g)
{
    for (int sec = 0; sec < 2; ++sec)
    {
        const auto line = juce::Rectangle<float> (2.0f, sectionY (sec == 1), (float) getWidth() - 4.0f, headerH - 4.0f);
        g.setFont (Fonts::title (9.0f));
        g.setColour (theme->dimText);
        g.drawText (sec == 0 ? "CORES" : "MODIFIERS", line, juce::Justification::centredLeft);
        g.setColour (theme->borderIn.withAlpha (0.5f));
        g.drawHorizontalLine ((int) line.getCentreY(), line.getX() + (sec == 0 ? 50.0f : 78.0f), line.getRight());
    }

    for (int t = 1; t < NumCoreTypes; ++t)
    {
        const auto r = tileBounds (t);
        if (t == hovered)
        {
            g.setColour (border.withAlpha (0.08f));
            g.fillRoundedRectangle (r.reduced (2.0f), 3.0f);
            drawCursor (g, { r.getX() + 11.0f, r.getCentreY() }, 8.0f, highlight);
        }
        drawGem (g, { r.getX() + 26.0f, r.getCentreY() }, 11.0f, t, phase);
        g.setFont (Fonts::body (23.0f));
        g.setColour (text);
        g.drawText (juce::String (coreInfo (t).name), r.withTrimmedLeft (44.0f), juce::Justification::centredLeft);
    }
}

void InventoryList::mouseMove (const juce::MouseEvent& e)
{
    const int t = typeAt (e.position);
    if (t != hovered) { hovered = t; if (onHover) onHover (t); }
}

void InventoryList::mouseExit (const juce::MouseEvent&)
{
    hovered = 0;
    if (onHover) onHover (-1);
}

void InventoryList::mouseDown (const juce::MouseEvent& e)
{
    pressed = typeAt (e.position);
    dragging = false;
}

void InventoryList::mouseDrag (const juce::MouseEvent& e)
{
    if (pressed == 0 || dragging || e.getDistanceFromDragStart() < dragThreshold) return;
    if (auto* container = juce::DragAndDropContainer::findParentDragContainerFor (this))
    {
        dragging = true;
        juce::Image img (juce::Image::ARGB, 56, 56, true);
        {
            juce::Graphics ig (img);
            drawGem (ig, { 28.0f, 28.0f }, 16.0f, pressed, phase);
        }
        container->startDragging ("core:" + juce::String (pressed), this, juce::ScaledImage (img), true);
    }
}

void InventoryList::mouseUp (const juce::MouseEvent& e)
{
    if (! dragging && pressed != 0 && pressed == typeAt (e.position) && onPick)
        onPick (pressed);
    pressed = 0;
    dragging = false;
}

Inventory::Inventory()
{
    viewport.setViewedComponent (&list, false);
    viewport.setScrollBarsShown (true, false);
    addAndMakeVisible (viewport);
}

void Inventory::paint (juce::Graphics& g)
{
    drawWindow (g, getLocalBounds().toFloat(), *theme, "INVENTORY");
}

void Inventory::resized()
{
    viewport.setBounds (getLocalBounds().reduced (12, 0).withTrimmedTop (30).withTrimmedBottom (10));
    list.setSize (viewport.getWidth() - viewport.getScrollBarThickness() - 2, list.idealHeight());
}

//==============================================================================
// Equip panel: eight slots in four pairs; click a chain to link a pair
//==============================================================================
float EquipPanel::slotRadius() const { return juce::jmin (27.0f, (float) getHeight() * 0.16f); }

juce::Point<float> EquipPanel::slotCentre (int slot) const
{
    const float margin = 70.0f;
    const float pairWidth = ((float) getWidth() - margin * 2.0f) / (float) numPairs;
    const float inPair = pairWidth * 0.55f;
    const float pairCentre = margin + pairWidth * ((float) pairOf (slot) + 0.5f);
    const float x = pairCentre + (slot % 2 == 0 ? -0.5f : 0.5f) * inPair;
    return { x, 8.0f + (float) getHeight() * 0.46f };
}

juce::Rectangle<float> EquipPanel::chainBounds (int pair) const
{
    const auto a = slotCentre (pair * 2), b = slotCentre (pair * 2 + 1);
    const float r = slotRadius() * 1.18f;
    return { a.x + r, a.y - 12.0f, (b.x - r) - (a.x + r), 24.0f };
}

int EquipPanel::slotAt (juce::Point<float> p) const
{
    for (int s = 0; s < numSlots; ++s)
        if (p.getDistanceFrom (slotCentre (s)) <= slotRadius() * 1.2f)
            return s;
    return -1;
}

int EquipPanel::chainAt (juce::Point<float> p) const
{
    for (int pr = 0; pr < numPairs; ++pr)
        if (chainBounds (pr).expanded (2.0f, 6.0f).contains (p))
            return pr;
    return -1;
}

void EquipPanel::paint (juce::Graphics& g)
{
    const auto area = getLocalBounds().toFloat();
    drawWindow (g, area, *theme, "EQUIP");

    const float r = slotRadius();
    const float cy = slotCentre (0).y;
    const int selPair = pairOf (selected);
    const bool selLinked = proc.isLinked (selPair);

    // Signal path
    const float x0 = 30.0f, x1 = area.getRight() - 30.0f;
    g.setColour (theme->borderIn.withAlpha (0.7f));
    g.fillRect (x0, cy - 2.0f, x1 - x0, 4.0f);

    for (int i = 0; i < 7; ++i)
    {
        const float t = std::fmod (phase * 0.06f + (float) i / 7.0f, 1.0f);
        const float px = x0 + (x1 - x0) * t;
        g.setColour (highlight.withAlpha (0.45f * std::sin (t * juce::MathConstants<float>::pi)));
        g.fillEllipse (px - 3.0f, cy - 3.0f, 6.0f, 6.0f);
    }

    g.setFont (Fonts::body (20.0f));
    g.setColour (theme->dimText);
    g.drawText ("IN", juce::Rectangle<float> (x0 - 4.0f, cy - 34.0f, 30.0f, 20.0f), juce::Justification::centredLeft);
    g.drawText ("OUT", juce::Rectangle<float> (x1 - 30.0f, cy - 34.0f, 34.0f, 20.0f), juce::Justification::centredRight);

    // Chains between pairs: whole and glowing when linked, broken when not
    for (int pr = 0; pr < numPairs; ++pr)
    {
        const auto cb = chainBounds (pr);
        const bool linked = proc.isLinked (pr);
        const int ta = proc.getSlotType (pr * 2), tb = proc.getSlotType (pr * 2 + 1);
        const auto ca = ta != None ? coreColour (ta) : theme->dimText;
        const auto cbCol = tb != None ? coreColour (tb) : theme->dimText;
        const bool hot = pr == hoverChain;

        if (linked)
        {
            // One continuous dumbbell: both rims and the bridge are a single piece of metal
            // with a single unbroken outline, and the colour bleeds through a channel inside.
            const auto pa = slotCentre (pr * 2), pb = slotCentre (pr * 2 + 1);
            auto dumbbell = [&] (float grow)
            {
                const float R = r * 1.18f + grow, H = r * 1.05f + grow * 2.0f;
                juce::Path d;
                d.setUsingNonZeroWinding (true);
                d.addEllipse (pa.x - R, pa.y - R, R * 2.0f, R * 2.0f);
                d.addEllipse (pb.x - R, pb.y - R, R * 2.0f, R * 2.0f);
                d.addRectangle (pa.x, pa.y - H * 0.5f, pb.x - pa.x, H);
                return d;
            };

            const bool sel = selLinked && pr == selPair;
            g.setColour (sel ? highlight : border.withAlpha (hot ? 1.0f : 0.85f));
            g.fillPath (dumbbell (sel ? 2.2f : 1.6f));                       // the outline
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xffc4c6d0), pa.x, pa.y - r * 1.2f,
                                                     juce::Colour (0xff3b3e48), pa.x, pa.y + r * 1.2f, false));
            g.fillPath (dumbbell (0.0f));                                    // the metal body

            // Inner channel with the colour bleed
            const float ch = r * 0.62f;
            const juce::Rectangle<float> channel (pa.x, pa.y - ch * 0.5f, pb.x - pa.x, ch);
            g.setColour (theme->recess);
            g.fillRect (channel);
            const float pulse = 0.6f + 0.4f * std::sin (phase * 2.2f + (float) pr);
            g.setGradientFill (juce::ColourGradient (ca.withAlpha (0.6f * pulse), cb.getX(), channel.getCentreY(),
                                                     cbCol.withAlpha (0.6f * pulse), cb.getRight(), channel.getCentreY(), false));
            g.fillRect (channel);

            for (float lx = cb.getX() + 6.0f; lx < cb.getRight() - 10.0f; lx += 11.0f)
            {
                g.setColour (border.withAlpha (0.75f));
                g.drawEllipse (lx, channel.getCentreY() - 3.0f, 9.0f, 6.0f, 1.3f);
            }
        }
        else
        {
            // Two stubs with a gap: unlinked
            g.setColour (theme->linkFill);
            const float stub = cb.getWidth() * 0.32f;
            g.fillRoundedRectangle (cb.getX(), cb.getCentreY() - 5.0f, stub, 10.0f, 4.0f);
            g.fillRoundedRectangle (cb.getRight() - stub, cb.getCentreY() - 5.0f, stub, 10.0f, 4.0f);
            g.setColour (hot ? highlight : theme->dimText.withAlpha (0.7f));
            for (float lx = cb.getX() + 4.0f; lx < cb.getX() + stub - 8.0f; lx += 11.0f)
                g.drawEllipse (lx, cb.getCentreY() - 3.0f, 9.0f, 6.0f, 1.2f);
            for (float lx = cb.getRight() - stub + 4.0f; lx < cb.getRight() - 8.0f; lx += 11.0f)
                g.drawEllipse (lx, cb.getCentreY() - 3.0f, 9.0f, 6.0f, 1.2f);
        }

        if (hot)
        {
            g.setFont (Fonts::title (9.0f));
            g.setColour (highlight);
            g.drawText (linked ? "UNLINK" : "LINK", cb.withY (cb.getY() - 16.0f).withHeight (12.0f),
                        juce::Justification::centred);
        }
    }

    // Slots
    for (int s = 0; s < numSlots; ++s)
    {
        const auto c = slotCentre (s);
        const int type = proc.getSlotType (s);
        const bool isSelected = s == selected || (selLinked && pairOf (s) == selPair);

        if (! proc.isLinked (pairOf (s)))   // linked pairs already have their dumbbell rim
        {
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xffc4c6d0), c.x, c.y - r * 1.2f,
                                                     juce::Colour (0xff3b3e48), c.x, c.y + r * 1.2f, false));
            g.fillEllipse (c.x - r * 1.18f, c.y - r * 1.18f, r * 2.36f, r * 2.36f);
        }
        g.setColour (theme->recess);
        g.fillEllipse (c.x - r * 1.02f, c.y - r * 1.02f, r * 2.04f, r * 2.04f);

        drawGem (g, c, r * 0.9f, type, phase + (float) s * 0.7f);

        if (s == dropHover)
        {
            g.setColour (highlight.withAlpha (0.8f));
            g.drawEllipse (c.x - r * 1.3f, c.y - r * 1.3f, r * 2.6f, r * 2.6f, 2.0f);
        }

        if (isSelected && ! proc.isLinked (pairOf (s)))
        {
            g.setColour (highlight);
            g.drawEllipse (c.x - r * 1.22f, c.y - r * 1.22f, r * 2.44f, r * 2.44f, 2.0f);
        }

        g.setFont (Fonts::body (21.0f));
        g.setColour (type == None ? theme->dimText : text);
        g.drawText (type == None ? "- - -" : juce::String (coreInfo (type).name),
                    juce::Rectangle<float> (c.x - 55.0f, c.y + r * 1.28f, 110.0f, 22.0f), juce::Justification::centred);

        g.setFont (Fonts::title (10.0f));
        g.setColour (theme->dimText);
        g.drawText (juce::String (s + 1), juce::Rectangle<float> (c.x - 20.0f, c.y - r * 1.72f, 40.0f, 12.0f),
                    juce::Justification::centred);
    }

    // Cursor: over the single slot, or over the middle of a linked pair
    const float bob = 3.0f * std::sin (phase * 4.0f);
    if (selLinked)
    {
        const auto cb = chainBounds (selPair);
        drawCursor (g, { cb.getCentreX() + 6.0f + bob, cy - r * 1.45f }, 12.0f, highlight);
        g.setFont (Fonts::title (9.0f));
        g.setColour (highlight);
        g.drawText ("LINKED", juce::Rectangle<float> (cb.getCentreX() - 40.0f, cy + r * 1.28f + 22.0f, 80.0f, 12.0f),
                    juce::Justification::centred);
    }
    else
    {
        const auto c = slotCentre (selected);
        drawCursor (g, { c.x - r * 1.35f + bob, c.y - r * 1.35f }, 12.0f, highlight);
    }
}

void EquipPanel::mouseDown (const juce::MouseEvent& e)
{
    dragging = false;
    pressedSlot = slotAt (e.position);

    if (pressedSlot < 0)
    {
        const int chain = chainAt (e.position);
        if (chain >= 0)
        {
            proc.setLinked (chain, ! proc.isLinked (chain));
            if (onSelect) onSelect (chain * 2);
        }
        return;
    }

    if (e.mods.isPopupMenu())
    {
        proc.setSlotType (pressedSlot, None);
        pressedSlot = -1;
        return;
    }

    if (onSelect) onSelect (pressedSlot);
}

void EquipPanel::mouseDrag (const juce::MouseEvent& e)
{
    if (pressedSlot < 0 || dragging || e.getDistanceFromDragStart() < dragThreshold) return;
    const int type = proc.getSlotType (pressedSlot);
    if (type == None) return;

    if (auto* container = juce::DragAndDropContainer::findParentDragContainerFor (this))
    {
        dragging = true;
        juce::Image img (juce::Image::ARGB, 72, 72, true);
        {
            juce::Graphics ig (img);
            drawGem (ig, { 36.0f, 36.0f }, 24.0f, type, phase);
        }
        container->startDragging ("slot:" + juce::String (pressedSlot), this, juce::ScaledImage (img), true);
    }
}

void EquipPanel::mouseUp (const juce::MouseEvent&)
{
    pressedSlot = -1;
    dragging = false;
}

void EquipPanel::mouseDoubleClick (const juce::MouseEvent& e)
{
    const int s = slotAt (e.position);
    if (s >= 0) proc.setSlotType (s, None);
}

void EquipPanel::mouseMove (const juce::MouseEvent& e)
{
    const int chain = chainAt (e.position);
    hoverChain = chain;

    if (! onHoverText) return;

    const int s = slotAt (e.position);
    if (s >= 0 && proc.getSlotType (s) != None)
        onHoverText ("Click to see " + juce::String (coreInfo (proc.getSlotType (s)).name)
                     + "'s controls. Drag it to another slot to move it, or double-click to remove it.");
    else if (s >= 0)
        onHoverText ("Empty slot. Drag a stone here from your inventory.");
    else if (chain >= 0)
        onHoverText (proc.isLinked (chain)
                        ? "Slots " + juce::String (chain * 2 + 1) + " and " + juce::String (chain * 2 + 2) + " are linked. Click the chain to unlink them."
                        : "Click the chain to link slots " + juce::String (chain * 2 + 1) + " and " + juce::String (chain * 2 + 2) + " so the two stones work together.");
    else
        onHoverText ({});
}

void EquipPanel::mouseExit (const juce::MouseEvent&)
{
    hoverChain = -1;
    if (onHoverText) onHoverText ({});
}

bool EquipPanel::isInterestedInDragSource (const SourceDetails& d)
{
    const auto desc = d.description.toString();
    return desc.startsWith ("core:") || desc.startsWith ("slot:");
}

void EquipPanel::itemDragMove (const SourceDetails& d)
{
    dropHover = slotAt (d.localPosition.toFloat());
}

void EquipPanel::itemDragExit (const SourceDetails&)
{
    dropHover = -1;
}

void EquipPanel::itemDropped (const SourceDetails& d)
{
    const int target = slotAt (d.localPosition.toFloat());
    dropHover = -1;
    if (target < 0) return;

    const auto desc = d.description.toString();
    if (desc.startsWith ("core:"))
    {
        const int type = desc.fromFirstOccurrenceOf (":", false, false).getIntValue();
        const int current = proc.getSlotType (target);
        if (current != None && current != type && onReplaceRequest)
        {
            onReplaceRequest (target, type);   // ask first: the slot's settings would be lost
            return;
        }
        proc.setSlotType (target, type);
    }
    else if (desc.startsWith ("slot:"))
        proc.swapSlots (desc.fromFirstOccurrenceOf (":", false, false).getIntValue(), target);

    if (onSelect) onSelect (target);
}

//==============================================================================
ConfirmOverlay::ConfirmOverlay()
{
    for (auto* b : { &yes, &no })
    {
        b->getProperties().set ("choice", true);
        b->setClickingTogglesState (false);
        addAndMakeVisible (*b);
    }
    no.setButtonText ("KEEP");
    no.onClick = [this] { setVisible (false); };
    yes.onClick = [this] { setVisible (false); if (yesAction) yesAction(); };
}

void ConfirmOverlay::ask (const juce::String& m, const juce::String& yesText, std::function<void()> onYes)
{
    message = m;
    yes.setButtonText (yesText);
    yesAction = std::move (onYes);
    setVisible (true);
    toFront (true);
    repaint();
}

void ConfirmOverlay::resized()
{
    box = getLocalBounds().toFloat().withSizeKeepingCentre (440.0f, 170.0f);
    auto buttons = box.reduced (40.0f, 26.0f).removeFromBottom (32.0f);
    yes.setBounds (buttons.removeFromLeft (buttons.getWidth() * 0.5f).reduced (10.0f, 0.0f).toNearestInt());
    no.setBounds (buttons.reduced (10.0f, 0.0f).toNearestInt());
}

void ConfirmOverlay::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colours::black.withAlpha (0.55f));   // dims the plug-in and catches stray clicks
    drawWindow (g, box, *theme);
    g.setFont (Fonts::body (24.0f));
    g.setColour (text);
    g.drawFittedText (message, box.reduced (26.0f, 22.0f).withTrimmedBottom (44.0f).toNearestInt(), juce::Justification::centred, 3);
}

//==============================================================================
void LookSwitch::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    const auto track = juce::Rectangle<float> (0.0f, 0.0f, 40.0f, 20.0f).withCentre (r.getCentre().translated (-4.0f, 0.0f));

    g.setFont (Fonts::title (10.0f));
    g.setColour (classic ? theme->dimText : text);
    g.drawText ("MODERN", r.withRight (track.getX() - 6.0f), juce::Justification::centredRight);
    g.setColour (classic ? text : theme->dimText);
    g.drawText ("CLASSIC", r.withLeft (track.getRight() + 6.0f), juce::Justification::centredLeft);

    g.setColour (theme->recess);
    g.fillRoundedRectangle (track, 10.0f);
    g.setColour (border);
    g.drawRoundedRectangle (track, 10.0f, 1.5f);

    const float kx = classic ? track.getRight() - 17.0f : track.getX() + 3.0f;
    g.setColour (classic ? juce::Colour (0xff6f86ff) : juce::Colour (0xffb9bcc4));
    g.fillEllipse (kx, track.getY() + 3.0f, 14.0f, 14.0f);
}

void LookSwitch::mouseUp (const juce::MouseEvent& e)
{
    if (! getLocalBounds().contains (e.getPosition())) return;
    classic = ! classic;
    if (onChange) onChange (classic);
    repaint();
}


//==============================================================================
// StepEditor
//==============================================================================
void StepEditor::attachBits (juce::RangedAudioParameter& prm)
{
    detach();
    bitsMode = true;
    bitsAtt = std::make_unique<juce::ParameterAttachment> (prm, [this] (float v)
    {
        bits = juce::roundToInt (v * 65535.0f);
        repaint();
    });
    bitsAtt->sendInitialUpdate();
}

void StepEditor::attachValues (std::array<juce::RangedAudioParameter*, 16> prms)
{
    detach();
    bitsMode = false;
    for (int i = 0; i < 16; ++i)
    {
        valueAtts[(size_t) i] = std::make_unique<juce::ParameterAttachment> (*prms[(size_t) i], [this, i] (float v)
        {
            values[(size_t) i] = v;
            repaint();
        });
        valueAtts[(size_t) i]->sendInitialUpdate();
    }
}

void StepEditor::detach()
{
    bitsAtt.reset();
    for (auto& a : valueAtts) a.reset();
}

int StepEditor::stepAt (float x) const
{
    return juce::jlimit (0, 15, (int) (x / (float) getWidth() * 16.0f));
}

void StepEditor::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    g.setColour (theme->recess.withAlpha (0.7f));
    g.fillRoundedRectangle (r, 5.0f);
    g.setColour (theme->borderIn.withAlpha (0.8f));
    g.drawRoundedRectangle (r, 5.0f, 1.0f);

    const auto inner = r.reduced (5.0f, 6.0f);
    const float w = inner.getWidth() / 16.0f;
    if (! bitsMode)
    {
        g.setColour (theme->borderIn.withAlpha (0.5f));
        g.drawHorizontalLine ((int) inner.getCentreY(), inner.getX(), inner.getRight());
    }
    for (int i = 0; i < 16; ++i)
    {
        auto cell = juce::Rectangle<float> (inner.getX() + w * (float) i, inner.getY(), w, inner.getHeight()).reduced (1.5f, 0.0f);
        const bool beat = i % 4 == 0;
        if (bitsMode)
        {
            const bool lit = (bits >> i) & 1;
            g.setColour (lit ? accent : theme->borderIn.withAlpha (beat ? 0.45f : 0.25f));
            g.fillRoundedRectangle (cell, 2.0f);
        }
        else
        {
            const float v = values[(size_t) i];
            const float cy = inner.getCentreY();
            const float y = cy - v * inner.getHeight() * 0.5f;
            g.setColour (theme->borderIn.withAlpha (beat ? 0.25f : 0.12f));
            g.fillRect (cell);
            g.setColour (accent);
            g.fillRect (cell.withY (juce::jmin (y, cy)).withHeight (juce::jmax (1.5f, std::abs (y - cy))));
        }
    }

    if (playhead >= 0.0f)
    {
        g.setColour (highlight);
        const float x = inner.getX() + (float) (int) (playhead * 16.0f) * w;
        g.drawRect (juce::Rectangle<float> (x, inner.getY() - 2.0f, w, inner.getHeight() + 4.0f), 1.5f);
    }
}

void StepEditor::edit (juce::Point<float> p, bool first)
{
    const int i = stepAt (p.x);
    if (bitsMode)
    {
        if (bitsAtt == nullptr) return;
        if (first) paintOn = ! ((bits >> i) & 1);
        const int nb = paintOn ? (bits | (1 << i)) : (bits & ~(1 << i));
        if (nb != bits) { bits = nb; bitsAtt->setValueAsPartOfGesture ((float) bits / 65535.0f); repaint(); }
    }
    else
    {
        if (valueAtts[(size_t) i] == nullptr) return;
        const auto inner = getLocalBounds().toFloat().reduced (5.0f, 6.0f);
        const float v = juce::jlimit (-1.0f, 1.0f, (inner.getCentreY() - p.y) / (inner.getHeight() * 0.5f));
        values[(size_t) i] = v;
        valueAtts[(size_t) i]->setValueAsCompleteGesture (v);
        repaint();
    }
}

void StepEditor::mouseDown (const juce::MouseEvent& e)
{
    if (bitsMode && bitsAtt != nullptr) bitsAtt->beginGesture();
    edit (e.position, true);
}

void StepEditor::mouseDrag (const juce::MouseEvent& e) { edit (e.position, false); }

void StepEditor::mouseUp (const juce::MouseEvent&)
{
    if (bitsMode && bitsAtt != nullptr) bitsAtt->endGesture();
}

//==============================================================================
// ControlCell
//==============================================================================
ControlCell::ControlCell()
{
    knob.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    knob.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 90, 22);
    knob.setRotaryParameters (rotStart, rotEnd, true);
    knob.onDragStart = [this] { if (onTouched) onTouched(); };
    toggle.onClick = [this] { if (onTouched) onTouched(); };
    caption.setJustificationType (juce::Justification::centred);
    caption.setFont (Fonts::body (22.0f));
    addAndMakeVisible (knob);
    addChildComponent (toggle);
    addAndMakeVisible (caption);
    addChildComponent (steps);
}

void ControlCell::configure (const ControlDef* def, juce::Colour accent, bool isLarge)
{
    toggle.onClick = nullptr;   // a previous use (Morph's Save buttons) may have set one
    large = isLarge;
    isToggle = def != nullptr && def->kind == ControlDef::Toggle;
    pattern = def != nullptr && def->kind == ControlDef::Pattern;
    steps.setVisible (pattern);
    steps.accent = accent;
    knob.setVisible (! isToggle && ! pattern);
    toggle.setVisible (isToggle);
    caption.setVisible (! isToggle);
    caption.setText (def != nullptr ? juce::String (def->name).toUpperCase() : juce::String ("-"), juce::dontSendNotification);
    caption.setFont (Fonts::body (large ? 24.0f : 20.0f));
    caption.setColour (juce::Label::textColourId, def != nullptr ? text : juce::Colour (0xff8a8c94));
    toggle.setButtonText (def != nullptr ? juce::String (def->name).toUpperCase() : juce::String());
    knob.setColour (juce::Slider::rotarySliderFillColourId, accent);
    toggle.setColour (juce::ToggleButton::tickColourId, accent);
    if ((bool) knob.getProperties()["compact"] != ! large)
    {
        knob.getProperties().set ("compact", ! large);   // smaller readouts where knobs sit close together
        knob.sendLookAndFeelChange();
    }
    knob.setEnabled (def != nullptr);
    if (def == nullptr)
    {
        // Placeholder for an empty slot: no number, just a dash
        knob.textFromValueFunction = [] (double) { return juce::String ("-"); };
        knob.setValue (0.0, juce::dontSendNotification);
        knob.updateText();
    }
    resized();
}

void ControlCell::attach (juce::AudioProcessorValueTreeState& state, const juce::String& id)
{
    detach();
    if (pattern)       { if (auto* prm = state.getParameter (id)) steps.attachBits (*prm); }
    else if (isToggle) buttonAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (state, id, toggle);
    else               sliderAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, id, knob);
    knob.updateText();
}

void ControlCell::detach()
{
    sliderAtt.reset();
    buttonAtt.reset();
    steps.detach();
}

void ControlCell::resized()
{
    auto r = getLocalBounds();
    if (isToggle)
    {
        toggle.setBounds (r.withSizeKeepingCentre (juce::jmin (r.getWidth() - 4, 110), 26));
        return;
    }
    caption.setBounds (r.removeFromTop (large ? 18 : 15));
    if (pattern)
    {
        steps.setBounds (r.withSizeKeepingCentre (r.getWidth() - 6, juce::jmin (r.getHeight() - 10, 60)));
        return;
    }
    knob.setTextBoxStyle (juce::Slider::TextBoxBelow, false, r.getWidth(), large ? 24 : 20);
    knob.setBounds (r.withSizeKeepingCentre (r.getWidth(), juce::jmin (r.getHeight(), large ? 140 : 100)));
}

//==============================================================================
// LoadoutView
//==============================================================================
LoadoutView::LoadoutView (LoadoutProcessor& p)
    : proc (p), equip (p)
{
    setLookAndFeel (&lnf);

    addAndMakeVisible (equip);
    addAndMakeVisible (inventory);
    addAndMakeVisible (lookSwitch);

    lookSwitch.onChange = [this] (bool classic)
    {
        proc.apvts.state.setProperty ("look", classic ? "classic" : "modern", nullptr);
        applyLook (classic);
    };

    equip.onSelect = [this] (int s) { selectSlot (s); };
    equip.onHoverText = [this] (const juce::String& t)
    {
        hovering = t.isNotEmpty();
        showDescription (hovering ? t : selectionText());
    };

    // Stones are equipped by drag and drop only. Hovering one just says how.
    inventory.list.onHover = [this] (int t)
    {
        hovering = t > 0;
        showDescription (t > 0 ? "Drag " + juce::String (coreInfo (t).name) + " onto a slot to use it." : selectionText());
    };

    // Dropping a stone onto a filled slot asks before replacing it
    addChildComponent (confirm);
    equip.onReplaceRequest = [this] (int slot, int type)
    {
        const auto oldName = juce::String (coreInfo (proc.getSlotType (slot)).name);
        const auto newName = juce::String (coreInfo (type).name);
        confirm.ask ("Replace " + oldName + " in slot " + juce::String (slot + 1) + " with " + newName + "?\n"
                     + oldName + "'s settings will be lost.", "REPLACE",
                     [this, slot, type] { proc.setSlotType (slot, type); selectSlot (slot); });
    };

    // Control banks
    for (auto* cells : { &cellsA, &cellsB })
        for (auto& c : *cells) addChildComponent (c);

    // Flux touch-to-assign: while TOUCH is lit, the next control you move on
    // the partner becomes Flux's target.
    for (int i = 0; i < numControls; ++i)
        cellsA[(size_t) i].onTouched = [this, i]
        {
            if (view != View::Flux || ! fluxLearn.getToggleState()) return;
            if (auto* prm = proc.apvts.getParameter (LoadoutProcessor::modId (pairOf (fxSlot), "flux_target")))
            {
                prm->beginChangeGesture();
                prm->setValueNotifyingHost (prm->convertTo0to1 ((float) i));
                prm->endChangeGesture();
            }
            fluxLearn.setToggleState (false, juce::dontSendNotification);
            showDescription ("Flux now drives " + juce::String (coreInfo (proc.getSlotType (fxSlot)).name) + "'s "
                             + coreControls (proc.getSlotType (fxSlot))[(size_t) i].name + ".");
        };

    auto setupKnob = [this] (juce::Slider& s, int boxW)
    {
        s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, boxW, 24);
        s.setRotaryParameters (rotStart, rotEnd, true);
        addChildComponent (s);
    };
    auto setupLabel = [this] (juce::Label& l, const juce::String& t, float size)
    {
        l.setText (t, juce::dontSendNotification);
        l.setJustificationType (juce::Justification::centred);
        l.setFont (Fonts::body (size * 1.85f));
        addChildComponent (l);
    };

    for (int k = 0; k < numKnobs; ++k)
    {
        fusionKnobs[(size_t) k].getProperties().set ("compact", true);
        setupKnob (fusionKnobs[(size_t) k], 90);
        fusionKnobs[(size_t) k].setColour (juce::Slider::rotarySliderFillColourId, highlight);
        setupLabel (fusionLabels[(size_t) k], juce::String (fusionKnobName (k)).toUpperCase(), 10.0f);
    }

    // Tabs
    for (int i = 0; i < 3; ++i)
    {
        auto& t = tabs[(size_t) i];
        t.getProperties().set ("tab", true);
        t.setRadioGroupId (77);
        t.setClickingTogglesState (true);
        t.onClick = [this, i] { setPage ((Page) i); };
        addChildComponent (t);
    }

    // Flux
    fluxTarget.addItemList (fluxTargets(), 1);
    fluxShape.addItemList (fluxShapes(), 1);
    addChildComponent (fluxTarget);
    addChildComponent (fluxShape);
    fluxSync.setColour (juce::ToggleButton::tickColourId, coreColour (Flux));
    fluxSync.onStateChange = [this]
    {
        const bool flux = view == View::Flux && page == Page::Main;
        fluxRate.setVisible (flux && ! fluxSync.getToggleState());
        fluxDiv.setVisible (flux && fluxSync.getToggleState());
        fluxRateLabel.setText (fluxSync.getToggleState() ? "DIVISION" : "RATE", juce::dontSendNotification);
    };
    addChildComponent (fluxSync);
    fluxLearn.setColour (juce::ToggleButton::tickColourId, highlight);
    fluxLearn.setClickingTogglesState (true);
    fluxLearn.onClick = [this]
    {
        if (fluxLearn.getToggleState())
            showDescription ("Touch: move any control on " + juce::String (coreInfo (proc.getSlotType (fxSlot)).name)
                             + " (here or on its own tab) and Flux will drive it.");
    };
    addChildComponent (fluxLearn);
    for (auto* s : { &fluxRate, &fluxDiv, &fluxDepth })
    {
        setupKnob (*s, 100);
        s->setColour (juce::Slider::rotarySliderFillColourId, coreColour (Flux));
    }
    setupLabel (fluxRateLabel, "RATE", 12.0f);
    setupLabel (fluxDepthLabel, "DEPTH", 12.0f);

    fluxMode.addItemList ({ "LFO", "Follower" }, 1);
    auto t2 = fluxTargets(); t2.insert (0, "None");
    fluxTarget2.addItemList (t2, 1);
    addChildComponent (fluxMode);
    addChildComponent (fluxTarget2);
    fluxRetrig.setColour (juce::ToggleButton::tickColourId, coreColour (Flux));
    addChildComponent (fluxRetrig);
    for (auto* s : { &fluxDepth2, &fluxSmooth })
    {
        setupKnob (*s, 90);
        s->setColour (juce::Slider::rotarySliderFillColourId, coreColour (Flux));
    }
    setupLabel (fluxDepth2Label, "DEPTH 2", 11.0f);
    setupLabel (fluxSmoothLabel, "SMOOTH", 11.0f);
    fluxSteps.accent = coreColour (Flux);
    addChildComponent (fluxSteps);
    fluxShape.onChange = [this] { layoutDetail(); repaint (detailArea.toNearestInt()); };

    // Aura: eight powers
    const char* auraNames[] = { "SPLIT", "SPREAD", "INVERT", "GATE", "ECHO", "AMPLIFY", "MID/SIDE", "WET SOLO" };
    const char* auraKnobNames[] = { "CROSSOVER", "WIDTH", "SENSITIVITY", "THRESHOLD", "TIME", "AMOUNT", "", "" };
    for (int i = 0; i < numPowers; ++i)
    {
        auto& b = auraOn[(size_t) i];
        b.setButtonText (auraNames[i]);
        b.setColour (juce::ToggleButton::tickColourId, coreColour (Aura));
        b.onStateChange = [this] { updateAuraDimming(); };
        addChildComponent (b);
        setupKnob (auraKnobs[(size_t) i], 84);
        auraKnobs[(size_t) i].setColour (juce::Slider::rotarySliderFillColourId, coreColour (Aura));
        setupLabel (auraLabels[(size_t) i], auraKnobNames[i], 9.0f);
    }
    for (auto* b : { &auraBand, &auraGateMode, &auraMsMode })
    {
        b->getProperties().set ("choice", true);
        addChildComponent (*b);
    }
    auraBand.onStateChange     = [this] { auraBand.setButtonText (auraBand.getToggleState() ? "HIGHS" : "LOWS"); };
    auraGateMode.onStateChange = [this] { auraGateMode.setButtonText (auraGateMode.getToggleState() ? "TAILS" : "HITS"); };
    auraMsMode.onStateChange   = [this] { auraMsMode.setButtonText (auraMsMode.getToggleState() ? "SIDE" : "MID"); };
    auraBand.setButtonText ("LOWS");
    auraGateMode.setButtonText ("HITS");
    auraMsMode.setButtonText ("MID");

    // Title bar
    outputKnob.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    outputKnob.setTextBoxStyle (juce::Slider::TextBoxRight, false, 80, 24);
    outputKnob.setColour (juce::Slider::rotarySliderFillColourId, highlight);
    outputKnob.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    outputKnob.setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    outputKnob.setRotaryParameters (rotStart, rotEnd, true);
    outputAttachment = std::make_unique<Attachment> (proc.apvts, "output", outputKnob);
    addAndMakeVisible (outputKnob);
    outputKnob.sendLookAndFeelChange();   // rebuild its readout with the pixel font

    panicButton.getProperties().set ("choice", true);
    panicButton.setClickingTogglesState (false);
    panicButton.onClick = [this] { proc.panic(); showDescription ("All tails, echoes and feedback cleared."); };
    addAndMakeVisible (panicButton);

    sizeButton.getProperties().set ("choice", true);
    sizeButton.setClickingTogglesState (false);
    sizeButton.onClick = [this]
    {
        // 100% -> 125% -> 150% -> 100%; any dragged size snaps back to 100%
        const float next = std::abs (scalePct - 100) <= 2 ? 1.25f : std::abs (scalePct - 125) <= 2 ? 1.5f : 1.0f;
        if (onScaleRequest) onScaleRequest (next);
    };
    addAndMakeVisible (sizeButton);

    qualityButton.getProperties().set ("choice", true);
    qualityButton.setClickingTogglesState (false);
    qualityButton.onClick = [this]
    {
        proc.setQuality ((proc.getQuality() + 1) % 3);   // Eco -> 2x -> 4x
        updateQualityText();
        showDescription (proc.getQuality() == 0 ? "Quality: Eco. Lightest on your computer. Heavy distortion can sound a little harsher."
                       : proc.getQuality() == 1 ? "Quality: 2x. Ember, Shroud, Spark and Lens run at twice the sample rate for cleaner distortion."
                                                : "Quality: 4x. The cleanest distortion. Uses more of your computer's power.");
    };
    updateQualityText();
    addAndMakeVisible (qualityButton);

    outputLabel.setText ("OUT", juce::dontSendNotification);
    outputLabel.setFont (Fonts::body (22.0f));
    outputLabel.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (outputLabel);

    // ---- Hover help (plain instructions in the bottom bar) ----
    setHelp (qualityButton, "Quality: how cleanly Ember, Shroud, Spark and Lens distort. Click to switch between Eco, 2x and 4x.");
    setHelp (sizeButton, "Window size: click to switch between 100%, 125% and 150%. You can also drag the bottom-right corner.");
    setHelp (panicButton, "Panic: instantly clears all echoes, tails and feedback.");
    setHelp (outputKnob, "Out: the overall output level.");
    setHelp (lookSwitch, "Look: switch between the Modern and Classic colours.");
    for (auto& t : tabs) setHelp (t, "Tabs: switch between this panel's pages.");
    for (int k = 0; k < numKnobs; ++k) setHelp (fusionKnobs[(size_t) k], help::fusionKnob (k));
    for (int i = 0; i < numControls; ++i) { cellsA[(size_t) i].addMouseListener (this, true); cellsB[(size_t) i].addMouseListener (this, true); }

    setHelp (fluxTarget, "Target: the control on the linked stone that Flux moves.");
    setHelp (fluxShape, "Shape: the shape of the movement. Choose Steps to draw your own.");
    setHelp (fluxMode, "Mode: LFO moves on its own. Follower moves with how loud you play.");
    setHelp (fluxLearn, "Touch: press it, then move any control on the linked stone to make Flux drive that control.");
    setHelp (fluxSync, "Sync: locks the speed to your project's tempo.");
    setHelp (fluxRetrig, "Retrig: restarts the movement on each hit.");
    setHelp (fluxRate, "Rate: how fast Flux moves.");
    setHelp (fluxDiv, "Division: the length of one cycle when Sync is on.");
    setHelp (fluxDepth, "Depth: how far Flux moves the control. Below zero moves it the other way.");
    setHelp (fluxTarget2, "Target 2: a second control for Flux to move.");
    setHelp (fluxDepth2, "Depth 2: how far Flux moves the second control.");
    setHelp (fluxSmooth, "Smooth: rounds off the movement, from sharp to gliding.");
    setHelp (fluxSteps, "Steps: drag up and down to draw the 16 steps. Used when Shape is set to Steps.");

    const char* powerHelp[] = {
        "Split: the linked stone only affects the lows, or only the highs.",
        "Spread: the effect lands a moment later on the right, for width.",
        "Invert: the effect backs off while you play and returns in the gaps.",
        "Gate: the effect only acts on hits, or only on the tails.",
        "Echo: adds a delayed copy of the effect.",
        "Amplify: pushes the linked stone further than its controls normally go.",
        "Mid/Side: keeps the effect in the centre only, or at the sides only.",
        "Wet Solo: hear only the effect, without your original sound." };
    const char* powerKnobHelp[] = {
        "Crossover: where the lows and highs are split.",
        "Width: how far apart left and right are.",
        "Sensitivity: how strongly your playing pushes the effect back.",
        "Threshold: how loud a sound must be to count.",
        "Time: the gap before the copy.",
        "Amount: how far the stone is pushed.", "", "" };
    for (int i = 0; i < numPowers; ++i)
    {
        setHelp (auraOn[(size_t) i], powerHelp[i]);
        if (*powerKnobHelp[i]) setHelp (auraKnobs[(size_t) i], powerKnobHelp[i]);
    }
    setHelp (auraBand, "Lows / Highs: which part the stone affects. Click to switch.");
    setHelp (auraGateMode, "Hits / Tails: where the effect acts. Click to switch.");
    setHelp (auraMsMode, "Mid / Side: where the effect is kept. Click to switch.");

    setSize (baseW, baseH);
    applyLook (proc.apvts.state.getProperty ("look", "modern").toString() == "classic");
    selectSlot (0);
    startTimerHz (30);
}

LoadoutView::~LoadoutView()
{
    stopTimer();
    for (auto* cells : { &cellsA, &cellsB })
        for (auto& c : *cells) c.detach();
    setLookAndFeel (nullptr);
}

void LoadoutView::applyLook (bool classic)
{
    theme = classic ? &classicTheme() : &modernTheme();
    lnf.theme = equip.theme = inventory.theme = inventory.list.theme = lookSwitch.theme = fluxSteps.theme = confirm.theme = theme;
    for (auto* cells : { &cellsA, &cellsB }) for (auto& c : *cells) c.steps.theme = theme;
    lnf.applyTheme();
    lookSwitch.classic = classic;
    refreshDetail (true);
    repaint();
}

void LoadoutView::selectSlot (int slot)
{
    if (pairOf (slot) != pairOf (selectedSlot) || ! proc.isLinked (pairOf (slot)))
        page = Page::Main;
    selectedSlot = slot;
    equip.selected = slot;
    refreshDetail (true);
}

void LoadoutView::setPage (Page p)
{
    page = p;
    refreshDetail (true);
}

int LoadoutView::mainCount (int type) const
{
    int n = 0;
    for (auto& c : coreControls (type)) if (c.main) ++n;
    return juce::jmin (n, numMain);
}

juce::String LoadoutView::selectionText() const
{
    const int type = proc.getSlotType (selectedSlot);
    const auto name = juce::String (coreInfo (type).name);
    const auto fxName = juce::String (coreInfo (proc.getSlotType (fxSlot)).name);
    const int pair = pairOf (selectedSlot);
    const auto slots = juce::String (pair * 2 + 1) + " and " + juce::String (pair * 2 + 2);

    switch (view)
    {
        case View::Fusion:
            return "Slots " + slots + " are linked. The Fusion controls set how the two stones work together. Hover over any control to see what it does.";
        case View::Flux:
        case View::Aura:
        case View::Generic:
        {
            const auto modName = juce::String (coreInfo (proc.getSlotType (modSlot)).name);
            if (proc.getSlotType (fxSlot) == None)
                return modName + " changes the stone it is linked to. Drag a stone into the other slot.";
            return modName + " is changing " + fxName + ". Hover over any control to see what it does.";
        }
        case View::Idle:
            if (proc.isLinked (pair))
                return "Two modifiers can't work on each other. Put an effect stone in one of these slots.";
            return name + " changes the stone it is linked to. Click the chain to link it with slot " + juce::String (partnerOf (selectedSlot) + 1) + ".";
        case View::Single:
        default:
            if (type == None)
                return "Drag a stone from your inventory onto a slot to start.";
            return name + " is in slot " + juce::String (selectedSlot + 1) + ". Hover over a control to see what it does.";
    }
}

void LoadoutView::hideCells (std::array<ControlCell, numControls>& cells)
{
    for (auto& c : cells) { c.detach(); c.setVisible (false); }
}

void LoadoutView::setupCells (std::array<ControlCell, numControls>& cells, int slot, bool mainOnly, bool large)
{
    const int type = proc.getSlotType (slot);
    const auto& bank = coreControls (type);
    const int count = mainOnly ? mainCount (type) : (int) bank.size();

    for (int i = 0; i < numControls; ++i)
    {
        auto& c = cells[(size_t) i];
        if (i < count)
        {
            c.getProperties().set ("help", help::control (type, bank[(size_t) i].name));
            c.configure (&bank[(size_t) i], coreColour (type), large);
            c.attach (proc.apvts, LoadoutProcessor::knobId (slot, i));
            c.setVisible (true);
        }
        else if (mainOnly && i < 3 && count == 0)
        {
            // Empty slot: show three greyed placeholders so the panel isn't blank
            c.detach();
            c.configure (nullptr, coreColour (None), large);
            c.setVisible (true);
        }
        else
        {
            c.detach();
            c.setVisible (false);
        }
    }
}

void LoadoutView::refreshDetail (bool force)
{
    const int pair = pairOf (selectedSlot);
    const bool linked = proc.isLinked (pair);
    const int a = pair * 2, b = a + 1;
    const int ta = proc.getSlotType (a), tb = proc.getSlotType (b);

    View v = View::Single;
    int fx = selectedSlot, mod = -1;

    if (! linked)
        v = isModifier (proc.getSlotType (selectedSlot)) ? View::Idle : View::Single;
    else if (isModifier (ta) != isModifier (tb))
    {
        mod = isModifier (ta) ? a : b;
        fx = partnerOf (mod);
        const int mt = proc.getSlotType (mod);
        v = mt == Flux ? View::Flux : mt == Aura ? View::Aura : View::Generic;
    }
    else if (isModifier (ta) && isModifier (tb))
        v = View::Idle;
    else
    {
        v = View::Fusion;
        fx = a;
    }

    const auto key = juce::String ((int) v) + ":" + juce::String (selectedSlot) + ":" + juce::String (ta) + ":" + juce::String (tb)
                   + ":" + juce::String ((int) linked) + ":" + juce::String ((int) page);
    if (! force && key == shownKey) return;

    // Validate the page for this view
    const int selType = proc.getSlotType (selectedSlot);
    if (v == View::Idle) page = Page::Main;
    if (v == View::Single && page == Page::CoreB) page = Page::Main;
    if (v == View::Single && numControlsFor (selType) <= mainCount (selType)) page = Page::Main;
    if ((v == View::Flux || v == View::Aura || v == View::Generic) && page == Page::CoreB) page = Page::Main;

    shownKey = juce::String ((int) v) + ":" + juce::String (selectedSlot) + ":" + juce::String (ta) + ":" + juce::String (tb)
             + ":" + juce::String ((int) linked) + ":" + juce::String ((int) page);

    view = v;
    fxSlot = fx;
    modSlot = mod;

    // Tear everything down
    modSliders.clear(); modCombos.clear(); modButtons.clear();
    hideCells (cellsA);
    hideCells (cellsB);
    for (int k = 0; k < numKnobs; ++k) { fusionKnobs[(size_t) k].setVisible (false); fusionLabels[(size_t) k].setVisible (false); }
    for (juce::Component* c : { (juce::Component*) &fluxTarget, (juce::Component*) &fluxShape, (juce::Component*) &fluxSync,
                                (juce::Component*) &fluxLearn, (juce::Component*) &fluxRate, (juce::Component*) &fluxDiv,
                                (juce::Component*) &fluxDepth, (juce::Component*) &fluxRateLabel, (juce::Component*) &fluxDepthLabel,
                                (juce::Component*) &fluxMode, (juce::Component*) &fluxTarget2, (juce::Component*) &fluxRetrig,
                                (juce::Component*) &fluxDepth2, (juce::Component*) &fluxSmooth, (juce::Component*) &fluxDepth2Label,
                                (juce::Component*) &fluxSmoothLabel, (juce::Component*) &fluxSteps,
                                (juce::Component*) &auraBand, (juce::Component*) &auraGateMode, (juce::Component*) &auraMsMode })
        c->setVisible (false);
    fluxSteps.detach();
    for (int i = 0; i < numPowers; ++i) { auraOn[(size_t) i].setVisible (false); auraKnobs[(size_t) i].setVisible (false); auraLabels[(size_t) i].setVisible (false); }
    std::vector<std::unique_ptr<Attachment>> fusionAtts;

    // Tabs
    juce::StringArray tabNames;
    switch (view)
    {
        case View::Single:
            if (numControlsFor (selType) > mainCount (selType)) tabNames = { "MAIN", "MORE" };
            break;
        case View::Fusion: tabNames = { "FUSION", juce::String (coreInfo (ta).name).toUpperCase(), juce::String (coreInfo (tb).name).toUpperCase() }; break;
        case View::Flux:   tabNames = { "FLUX",   juce::String (coreInfo (proc.getSlotType (fx)).name).toUpperCase() }; break;
        case View::Aura:   tabNames = { "CHARM",   juce::String (coreInfo (proc.getSlotType (fx)).name).toUpperCase() }; break;
        case View::Generic: tabNames = { juce::String (coreInfo (proc.getSlotType (mod)).name).toUpperCase(),
                                         juce::String (coreInfo (proc.getSlotType (fx)).name).toUpperCase() }; break;
        case View::Idle:   break;
    }
    for (int i = 0; i < 3; ++i)
    {
        auto& t = tabs[(size_t) i];
        const bool show = i < tabNames.size();
        t.setVisible (show);
        if (show) t.setButtonText (tabNames[i]);
        t.setToggleState (show && i == (int) page, juce::dontSendNotification);
        if (show && view == View::Fusion && i > 0)
            t.setEnabled (isEffect (i == 1 ? ta : tb));
        else
            t.setEnabled (true);
    }

    switch (view)
    {
        case View::Single:
            setupCells (cellsA, selectedSlot, page == Page::Main, page == Page::Main);
            break;

        case View::Fusion:
            if (page == Page::Main)
            {
                setupCells (cellsA, a, true, false);
                setupCells (cellsB, b, true, false);
                for (int k = 0; k < numKnobs; ++k)
                {
                    modSliders.push_back (std::make_unique<Attachment> (proc.apvts, LoadoutProcessor::fusionId (pair, k), fusionKnobs[(size_t) k]));
                    fusionKnobs[(size_t) k].setVisible (true);
                    fusionLabels[(size_t) k].setVisible (true);
                }
            }
            else setupCells (cellsA, page == Page::CoreA ? a : b, false, false);
            break;

        case View::Flux:
        case View::Aura:
        {
            if (page != Page::Main) { setupCells (cellsA, fx, false, false); break; }
            auto id = [pair] (const char* n) { return LoadoutProcessor::modId (pair, n); };

            if (view == View::Flux)
            {
                // Target menus use the partner's own control names
                const auto& bank = coreControls (proc.getSlotType (fx));
                for (int k = 0; k < numControls; ++k)
                {
                    const bool exists = k < (int) bank.size();
                    const auto name = exists ? juce::String (bank[(size_t) k].name) : "Control " + juce::String (k + 1);
                    fluxTarget.changeItemText (k + 1, name);   fluxTarget.setItemEnabled (k + 1, exists);
                    fluxTarget2.changeItemText (k + 2, name);  fluxTarget2.setItemEnabled (k + 2, exists);
                }
                modCombos.push_back (std::make_unique<ComboAttachment> (proc.apvts, id ("flux_target"), fluxTarget));
                modCombos.push_back (std::make_unique<ComboAttachment> (proc.apvts, id ("flux_target2"), fluxTarget2));
                modCombos.push_back (std::make_unique<ComboAttachment> (proc.apvts, id ("flux_shape"), fluxShape));
                modCombos.push_back (std::make_unique<ComboAttachment> (proc.apvts, id ("flux_mode"), fluxMode));
                modButtons.push_back (std::make_unique<ButtonAttachment> (proc.apvts, id ("flux_sync"), fluxSync));
                modButtons.push_back (std::make_unique<ButtonAttachment> (proc.apvts, id ("flux_retrig"), fluxRetrig));
                modSliders.push_back (std::make_unique<Attachment> (proc.apvts, id ("flux_rate"), fluxRate));
                modSliders.push_back (std::make_unique<Attachment> (proc.apvts, id ("flux_div"), fluxDiv));
                modSliders.push_back (std::make_unique<Attachment> (proc.apvts, id ("flux_depth"), fluxDepth));
                modSliders.push_back (std::make_unique<Attachment> (proc.apvts, id ("flux_depth2"), fluxDepth2));
                modSliders.push_back (std::make_unique<Attachment> (proc.apvts, id ("flux_smooth"), fluxSmooth));
                std::array<juce::RangedAudioParameter*, 16> steps {};
                for (int i = 0; i < 16; ++i)
                    steps[(size_t) i] = proc.apvts.getParameter (LoadoutProcessor::modId (pair, ("flux_step" + juce::String (i + 1)).toRawUTF8()));
                fluxSteps.attachValues (steps);
                for (juce::Component* c : { (juce::Component*) &fluxTarget, (juce::Component*) &fluxShape, (juce::Component*) &fluxSync,
                                            (juce::Component*) &fluxLearn, (juce::Component*) &fluxDepth, (juce::Component*) &fluxMode,
                                            (juce::Component*) &fluxTarget2, (juce::Component*) &fluxRetrig, (juce::Component*) &fluxDepth2,
                                            (juce::Component*) &fluxSmooth, (juce::Component*) &fluxRateLabel, (juce::Component*) &fluxDepthLabel,
                                            (juce::Component*) &fluxDepth2Label, (juce::Component*) &fluxSmoothLabel })
                    c->setVisible (true);
                fluxSync.onStateChange();
            }
            else
            {
                const char* toggles[] = { "aura_split", "aura_spread", "aura_invert", "aura_gate", "aura_echo", "aura_amp", "aura_ms", "aura_solo" };
                const char* dials[]   = { "aura_xover", "aura_width", "aura_sens", "aura_thresh", "aura_etime", "aura_amount", nullptr, nullptr };
                for (int i = 0; i < numPowers; ++i)
                {
                    modButtons.push_back (std::make_unique<ButtonAttachment> (proc.apvts, id (toggles[i]), auraOn[(size_t) i]));
                    auraOn[(size_t) i].setVisible (true);
                    if (dials[i] != nullptr)
                    {
                        modSliders.push_back (std::make_unique<Attachment> (proc.apvts, id (dials[i]), auraKnobs[(size_t) i]));
                        auraKnobs[(size_t) i].setVisible (true);
                        auraLabels[(size_t) i].setVisible (true);
                    }
                }
                modButtons.push_back (std::make_unique<ButtonAttachment> (proc.apvts, id ("aura_band"), auraBand));
                modButtons.push_back (std::make_unique<ButtonAttachment> (proc.apvts, id ("aura_gmode"), auraGateMode));
                modButtons.push_back (std::make_unique<ButtonAttachment> (proc.apvts, id ("aura_msmode"), auraMsMode));
                for (auto* b : { &auraBand, &auraGateMode, &auraMsMode }) { b->setVisible (true); b->onStateChange(); }
                updateAuraDimming();
            }
            break;
        }

        case View::Generic:
        {
            if (page != Page::Main) { setupCells (cellsA, fx, false, false); break; }
            const auto& params = modifierParams (proc.getSlotType (mod));
            for (int i = 0; i < numControls; ++i)
            {
                auto& c = cellsB[(size_t) i];
                if (i < (int) params.size())
                {
                    const int modType = proc.getSlotType (mod);
                    const juce::String pid (params[(size_t) i].id);
                    const ControlDef* def = &params[(size_t) i].def;

                    // Sense: show the linked stone's own control names in its target menus
                    if (pid == "sense_target" || pid == "sense_target2")
                    {
                        auto& d = senseDefs[pid == "sense_target" ? 0 : 1];
                        d = *def;
                        const auto& fxBank = coreControls (proc.getSlotType (fx));
                        juce::StringArray names;
                        if (pid == "sense_target2") names.add ("Off");
                        for (int j = 0; j < numControls; ++j) names.add (j < (int) fxBank.size() ? juce::String (fxBank[(size_t) j].name) : "-");
                        if (pid == "sense_target") names.add ("All main");
                        d.options = names;
                        def = &d;
                    }

                    c.getProperties().set ("help", help::control (modType, def->name));
                    c.configure (def, coreColour (modType), params.size() <= 5);   // compact cells when there are two rows
                    if (pid.contains ("_save"))
                    {
                        // Morph's Save A / Save B: buttons that store the linked stone's current settings
                        const int which = pid.endsWith ("A") ? 0 : 1;
                        c.detach();
                        c.toggle.setToggleState (proc.morphHas (pair, which), juce::dontSendNotification);
                        c.toggle.onClick = [this, &c, pair, which]
                        {
                            proc.morphSave (pair, which);
                            c.toggle.setToggleState (true, juce::dontSendNotification);
                            showDescription (juce::String ("Saved the current settings as ") + (which == 0 ? "A." : "B.")
                                             + " Turn Morph to move between A and B.");
                        };
                    }
                    else
                    {
                        c.attach (proc.apvts, LoadoutProcessor::modId (pair, params[(size_t) i].id));
                        if (pid == "sense_target" || pid == "sense_target2")
                        {
                            // Show the linked stone's own names rather than "Control 1"
                            const auto names = def->options;
                            c.knob.textFromValueFunction = [names] (double v) { return names[juce::jlimit (0, names.size() - 1, juce::roundToInt (v))]; };
                            c.knob.updateText();
                        }
                    }
                    c.setVisible (true);
                }
            }
            break;
        }

        case View::Idle:
            break;
    }

    layoutDetail();
    if (! hovering) showDescription (selectionText());
    equip.repaint();
    repaint (detailArea.toNearestInt());
}

void LoadoutView::updateAuraDimming()
{
    // A power that's switched off stays adjustable but fades back
    for (int i = 0; i < numPowers; ++i)
    {
        const float alpha = auraOn[(size_t) i].getToggleState() ? 1.0f : 0.45f;
        auraKnobs[(size_t) i].setAlpha (alpha);
        auraLabels[(size_t) i].setAlpha (alpha);
    }
    auraBand.setAlpha (auraOn[0].getToggleState() ? 1.0f : 0.45f);
    auraGateMode.setAlpha (auraOn[3].getToggleState() ? 1.0f : 0.45f);
    auraMsMode.setAlpha (auraOn[6].getToggleState() ? 1.0f : 0.45f);
}

void LoadoutView::layoutRow (std::array<ControlCell, numControls>& cells, int count, juce::Rectangle<float> area, float maxKnob)
{
    count = juce::jmax (1, count);
    const float w = area.getWidth() / (float) count;
    for (int i = 0; i < count; ++i)
    {
        auto cell = area.removeFromLeft (w).reduced (2.0f, 0.0f);
        cells[(size_t) i].setBounds (cell.withSizeKeepingCentre (cell.getWidth(), juce::jmin (cell.getHeight(), maxKnob + 40.0f)).toNearestInt());
    }
}

void LoadoutView::layoutGrid (std::array<ControlCell, numControls>& cells, int count, juce::Rectangle<float> area)
{
    if (count <= 0) return;
    const int rows = count > 8 ? 2 : 1;
    const int cols = (count + rows - 1) / rows;
    const float w = area.getWidth() / (float) juce::jmax (cols, 4);
    if (rows == 1) area = area.withSizeKeepingCentre (area.getWidth(), juce::jmin (area.getHeight(), 140.0f));
    const float h = area.getHeight() / (float) rows;
    for (int i = 0; i < count; ++i)
    {
        const int r = i / cols, c = i % cols;
        float cw = w;
        if (cells[(size_t) i].isPattern())
            cw = area.getRight() - (area.getX() + w * (float) c);   // step grids need width
        const auto cell = juce::Rectangle<float> (area.getX() + w * (float) c, area.getY() + h * (float) r, cw, h).reduced (3.0f, 2.0f);
        cells[(size_t) i].setBounds (cell.toNearestInt());
    }
}

void LoadoutView::layoutDetail()
{
    // Tabs on the right of the panel header
    auto head = detailArea.reduced (22.0f, 14.0f).withTrimmedTop (10.0f).removeFromTop (40.0f);
    for (int i = 2; i >= 0; --i)
        if (tabs[(size_t) i].isVisible())
        {
            const float w = juce::GlyphArrangement::getStringWidth (Fonts::title (11.0f), tabs[(size_t) i].getButtonText()) + 24.0f;
            tabs[(size_t) i].setBounds (head.removeFromRight (w).reduced (0.0f, 6.0f).toNearestInt());
        }

    auto area = detailArea.reduced (20.0f, 0.0f).withTrimmedTop (64.0f).withTrimmedBottom (12.0f);
    groupAreas = {};
    modArea = {};

    const int typeA = proc.getSlotType (view == View::Fusion ? pairOf (selectedSlot) * 2 : fxSlot);

    if (page != Page::Main)
    {
        const int slot = view == View::Fusion ? (page == Page::CoreA ? pairOf (selectedSlot) * 2 : pairOf (selectedSlot) * 2 + 1)
                                              : (view == View::Single ? selectedSlot : fxSlot);
        layoutGrid (cellsA, numControlsFor (proc.getSlotType (slot)), area.withTrimmedTop (4.0f));
        return;
    }

    if (view == View::Single || view == View::Idle)
    {
        const int n = juce::jmax (3, mainCount (proc.getSlotType (selectedSlot)));
        layoutRow (cellsA, n, area.withTrimmedTop (10.0f).reduced (10.0f, 0.0f), 130.0f);
        return;
    }

    if (view == View::Fusion)
    {
        const int typeB = proc.getSlotType (pairOf (selectedSlot) * 2 + 1);
        const float groupW = area.getWidth() / 3.0f;
        for (int grp = 0; grp < 3; ++grp)
        {
            auto g = area.removeFromLeft (groupW).reduced (6.0f, 0.0f);
            groupAreas[(size_t) grp] = g;
            g.removeFromTop (24.0f);
            if (grp == 0) layoutRow (cellsA, juce::jmax (3, mainCount (typeA)), g, 92.0f);
            if (grp == 2) layoutRow (cellsB, juce::jmax (3, mainCount (typeB)), g, 92.0f);
            if (grp == 1)
            {
                const float w = g.getWidth() / (float) numKnobs;
                for (int k = 0; k < numKnobs; ++k)
                {
                    // Same vertical placement as the core cells beside it
                    auto cell = g.removeFromLeft (w).reduced (2.0f, 0.0f);
                    cell = cell.withSizeKeepingCentre (cell.getWidth(), juce::jmin (cell.getHeight(), 132.0f));
                    fusionLabels[(size_t) k].setBounds (cell.removeFromTop (15.0f).toNearestInt());
                    fusionKnobs[(size_t) k].setTextBoxStyle (juce::Slider::TextBoxBelow, false, (int) cell.getWidth(), 20);
                    fusionKnobs[(size_t) k].setBounds (cell.withSizeKeepingCentre (cell.getWidth(), juce::jmin (cell.getHeight(), 100.0f)).toNearestInt());
                }
            }
        }
        return;
    }

    if (view == View::Generic)
    {
        const int count = (int) modifierParams (proc.getSlotType (modSlot)).size();
        auto a = area.withTrimmedTop (10.0f).reduced (10.0f, 0.0f);
        if (count <= 5) { layoutRow (cellsB, count, a, 120.0f); return; }
        // Two rows
        const int top = (count + 1) / 2;
        auto upper = a.removeFromTop (a.getHeight() * 0.5f);
        const float w = a.getWidth() / (float) top;
        for (int i = 0; i < count; ++i)
        {
            auto& r = i < top ? upper : a;
            const int col = i < top ? i : i - top;
            auto cell = juce::Rectangle<float> (r.getX() + w * (float) col, r.getY(), w, r.getHeight()).reduced (2.0f, 0.0f);
            cellsB[(size_t) i].setBounds (cell.withSizeKeepingCentre (cell.getWidth(), juce::jmin (cell.getHeight(), 128.0f)).toNearestInt());
        }
        return;
    }

    // Modifier views use the full width; the partner core has its own tab
    modArea = area.reduced (6.0f, 0.0f);
    auto m = modArea.withTrimmedTop (22.0f);

    if (view == View::Flux)
    {
        // Row 1: target, shape, mode, and the three switches
        auto row = m.removeFromTop (48.0f);
        auto c1 = row.removeFromLeft (170.0f).reduced (4.0f, 0.0f);
        auto c2 = row.removeFromLeft (130.0f).reduced (4.0f, 0.0f);
        auto c3 = row.removeFromLeft (124.0f).reduced (4.0f, 0.0f);
        fluxTargetCaption = c1.removeFromTop (16.0f);
        fluxShapeCaption  = c2.removeFromTop (16.0f);
        fluxModeCaption   = c3.removeFromTop (16.0f);
        fluxTarget.setBounds (c1.toNearestInt());
        fluxShape.setBounds (c2.toNearestInt());
        fluxMode.setBounds (c3.toNearestInt());
        row.removeFromTop (16.0f);
        const float bw = row.getWidth() / 3.0f;
        fluxLearn.setBounds (row.removeFromLeft (bw).reduced (3.0f, 0.0f).toNearestInt());
        fluxSync.setBounds (row.removeFromLeft (bw).reduced (3.0f, 0.0f).toNearestInt());
        fluxRetrig.setBounds (row.reduced (3.0f, 0.0f).toNearestInt());

        // Row 2: rate, depth, second target, smooth, then the preview / step editor
        m.removeFromTop (10.0f);
        auto place = [] (juce::Slider& k, juce::Label& l, juce::Rectangle<float> r)
        {
            l.setBounds (r.removeFromTop (16.0f).toNearestInt());
            k.setTextBoxStyle (juce::Slider::TextBoxBelow, false, (int) r.getWidth(), 22);
            k.setBounds (r.withSizeKeepingCentre (r.getWidth(), juce::jmin (r.getHeight(), 110.0f)).toNearestInt());
        };
        auto k1 = m.removeFromLeft (88.0f);
        place (fluxRate, fluxRateLabel, k1);
        fluxDiv.setTextBoxStyle (juce::Slider::TextBoxBelow, false, (int) k1.getWidth(), 22);
        fluxDiv.setBounds (fluxRate.getBounds());
        place (fluxDepth, fluxDepthLabel, m.removeFromLeft (88.0f));
        auto t2 = m.removeFromLeft (124.0f).reduced (4.0f, 0.0f);
        fluxTarget2Caption = t2.removeFromTop (16.0f);
        fluxTarget2.setBounds (t2.removeFromTop (30.0f).toNearestInt());
        t2.removeFromTop (4.0f);
        place (fluxDepth2, fluxDepth2Label, t2);
        place (fluxSmooth, fluxSmoothLabel, m.removeFromLeft (84.0f));

        fluxPreview = m.reduced (6.0f, 10.0f);
        fluxSteps.setBounds (fluxPreview.toNearestInt());
        fluxSteps.setVisible (view == View::Flux && page == Page::Main && fluxShape.getSelectedItemIndex() == fluxStepsShape);
        return;
    }

    // Aura: two rows of four powers
    const float colW = m.getWidth() / 4.0f, rowH = m.getHeight() / 2.0f;
    for (int i = 0; i < numPowers; ++i)
    {
        auto cell = juce::Rectangle<float> (m.getX() + colW * (float) (i % 4), m.getY() + rowH * (float) (i / 4), colW, rowH).reduced (6.0f, 3.0f);
        auraCols[(size_t) i] = cell;
        auraOn[(size_t) i].setBounds (cell.removeFromTop (24.0f).reduced (8.0f, 0.0f).toNearestInt());
        cell.removeFromTop (4.0f);
        auto knobArea = cell.removeFromLeft (cell.getWidth() * 0.58f);
        auraLabels[(size_t) i].setBounds (knobArea.removeFromTop (13.0f).toNearestInt());
        auraKnobs[(size_t) i].setTextBoxStyle (juce::Slider::TextBoxBelow, false, (int) knobArea.getWidth(), 20);
        auraKnobs[(size_t) i].setBounds (knobArea.toNearestInt());
        auto pill = cell.withSizeKeepingCentre (cell.getWidth() - 4.0f, 24.0f).toNearestInt();
        if (i == 0) auraBand.setBounds (pill);
        if (i == 3) auraGateMode.setBounds (pill);
        if (i == 6) auraMsMode.setBounds (auraCols[6].withSizeKeepingCentre (auraCols[6].getWidth() * 0.6f, 26.0f).toNearestInt());
    }
}

void LoadoutView::setHelp (juce::Component& c, const juce::String& t)
{
    c.getProperties().set ("help", t);
    c.addMouseListener (this, true);
}

void LoadoutView::mouseEnter (const juce::MouseEvent& e)
{
    // Find the nearest component (or parent) that carries help text
    for (auto* c = e.eventComponent; c != nullptr && c != this; c = c->getParentComponent())
        if (c->getProperties().contains ("help"))
        {
            const auto t = c->getProperties()["help"].toString();
            if (t.isNotEmpty()) { hovering = true; showDescription (t); }
            return;
        }
}

void LoadoutView::mouseExit (const juce::MouseEvent& e)
{
    for (auto* c = e.eventComponent; c != nullptr && c != this; c = c->getParentComponent())
        if (c->getProperties().contains ("help"))
        {
            hovering = false;
            showDescription (selectionText());
            return;
        }
}

void LoadoutView::showDescription (const juce::String& t)
{
    if (t == description) return;
    description = t;
    revealed = 0;
}

void LoadoutView::timerCallback()
{
    phase += 0.1f;
    equip.phase = phase;
    inventory.list.phase = phase;
    equip.repaint();
    inventory.list.repaint();

    refreshDetail();

    if (revealed < description.length())
    {
        revealed = juce::jmin (description.length(), revealed + 2);
        repaint (descArea.toNearestInt());
    }

    repaint (detailArea.toNearestInt().removeFromTop (64));
    for (auto& ga : groupAreas) if (! ga.isEmpty()) repaint (ga.toNearestInt().removeFromTop (26));
    if (view == View::Flux && page == Page::Main)
    {
        repaint (fluxPreview.toNearestInt().expanded (4));
        fluxSteps.playhead = std::fmod (phase * 0.08f, 1.0f);
        fluxSteps.repaint();
    }
}

void LoadoutView::paintModifier (juce::Graphics& g)
{
    const int modType = proc.getSlotType (modSlot);
    const auto col = coreColour (modType);

    juce::ignoreUnused (col);

    if (view == View::Flux)
    {
        g.setFont (Fonts::title (10.0f));
        g.setColour (theme->dimText);
        g.drawText ("TARGET", fluxTargetCaption, juce::Justification::centredLeft);
        g.drawText ("SHAPE", fluxShapeCaption, juce::Justification::centredLeft);
        g.drawText ("MODE", fluxModeCaption, juce::Justification::centredLeft);
        g.drawText ("TARGET 2", fluxTarget2Caption, juce::Justification::centredLeft);
        if (fluxSteps.isVisible()) return;   // the step editor replaces the preview

        const auto r = fluxPreview;
        g.setColour (theme->recess.withAlpha (0.7f));
        g.fillRoundedRectangle (r, 5.0f);
        g.setColour (theme->borderIn.withAlpha (0.8f));
        g.drawRoundedRectangle (r, 5.0f, 1.0f);
        g.drawHorizontalLine ((int) r.getCentreY(), r.getX() + 6.0f, r.getRight() - 6.0f);

        if (fluxMode.getSelectedItemIndex() == 1)
        {
            g.setFont (Fonts::body (20.0f));
            g.setColour (theme->dimText);
            g.drawFittedText ("Follower: the louder you play,\nthe further Flux moves its target.", r.reduced (10.0f).toNearestInt(), juce::Justification::centred, 3);
            return;
        }
        const int shape = fluxShape.getSelectedItemIndex();
        const float depth = (float) fluxDepth.getValue();
        auto wave = [shape] (float x)
        {
            static const float steps[] = { 0.6f, -0.3f, 0.9f, -0.8f, 0.1f, 0.5f, -0.6f, 0.3f };
            const int i = (int) (x * 4.0f) % 8, j = (i + 1) % 8;
            const float fx = x * 4.0f - std::floor (x * 4.0f);
            switch (shape)
            {
                case 0:  return std::sin (x * 2.0f * juce::MathConstants<float>::twoPi);
                case 1:  { const float t = std::fmod (x * 2.0f, 1.0f); return 1.0f - 4.0f * std::abs (t - 0.5f); }
                case 2:  return std::fmod (x * 2.0f, 1.0f) * 2.0f - 1.0f;
                case 3:  return 1.0f - std::fmod (x * 2.0f, 1.0f) * 2.0f;
                case 4:  return std::fmod (x * 2.0f, 1.0f) < 0.5f ? 1.0f : -1.0f;
                case 5:  return steps[i];
                default: { const float t = fx * fx * (3.0f - 2.0f * fx); return steps[i] + (steps[j] - steps[i]) * t; }
            }
        };

        juce::Path path;
        const auto inner = r.reduced (8.0f, 10.0f);
        for (int px = 0; px <= (int) inner.getWidth(); ++px)
        {
            const float x = (float) px / inner.getWidth();
            const float y = inner.getCentreY() - wave (x) * depth * inner.getHeight() * 0.5f;
            if (px == 0) path.startNewSubPath (inner.getX(), y); else path.lineTo (inner.getX() + (float) px, y);
        }
        g.setColour (col.withAlpha (0.35f));
        g.strokePath (path, juce::PathStrokeType (5.0f));
        g.setColour (col.brighter (0.4f));
        g.strokePath (path, juce::PathStrokeType (1.8f));

        const float mx = std::fmod (phase * 0.08f, 1.0f);
        const float my = inner.getCentreY() - wave (mx) * depth * inner.getHeight() * 0.5f;
        g.setColour (highlight);
        g.fillEllipse (inner.getX() + mx * inner.getWidth() - 4.0f, my - 4.0f, 8.0f, 8.0f);
    }
    else
    {
        // Faint frames around each power
        for (int i = 0; i < numPowers; ++i)
        {
            g.setColour (theme->borderIn.withAlpha (auraOn[(size_t) i].getToggleState() ? 0.55f : 0.22f));
            g.drawRoundedRectangle (auraCols[(size_t) i].expanded (3.0f, 2.0f), 5.0f, 1.0f);
        }
    }
}

void LoadoutView::paint (juce::Graphics& g)
{
    g.fillAll (theme->bg);

    drawWindow (g, titleArea, *theme);
    g.setFont (Fonts::title (30.0f));
    g.setColour (highlight);
    g.drawText ("LOADOUT", titleArea.reduced (22.0f, 0.0f), juce::Justification::centredLeft);

    // BdV maker's mark, signed just after the name
    {
        static const auto sig = juce::ImageCache::getFromMemory (BinaryData::signature_png, BinaryData::signature_pngSize);
        const float nameEnd = titleArea.getX() + 22.0f + juce::GlyphArrangement::getStringWidth (Fonts::title (30.0f), "LOADOUT");
        const float cy = titleArea.getCentreY();

        // thin divider
        const float divX = nameEnd + 14.0f;
        g.setColour (theme->borderIn.withAlpha (0.8f));
        g.fillRect (divX, cy - 11.0f, 1.5f, 22.0f);

        // signature
        const float h = 28.0f;
        const float w = h * (float) sig.getWidth() / (float) juce::jmax (1, sig.getHeight());
        g.setColour (text.withAlpha (0.75f));
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        g.drawImage (sig, juce::Rectangle<float> (divX + 12.0f, cy - h * 0.5f, w, h), juce::RectanglePlacement::centred, true);
    }

    const juce::String tab = view == View::Fusion ? "FUSION" : view == View::Flux ? "FLUX" : view == View::Aura ? "CHARM"
                           : view == View::Generic ? juce::String (coreInfo (proc.getSlotType (modSlot)).name).toUpperCase() : "CORE";
    drawWindow (g, detailArea, *theme, tab);
    const auto head = detailArea.reduced (22.0f, 14.0f).withTrimmedTop (10.0f).removeFromTop (40.0f);
    const int pair = pairOf (selectedSlot);
    const int a = pair * 2, b = a + 1;
    const int ta = proc.getSlotType (a), tb = proc.getSlotType (b);

    // Thin rule under the header
    g.setColour (theme->borderIn.withAlpha (0.35f));
    g.drawHorizontalLine ((int) head.getBottom() + 2, head.getX(), head.getRight());

    auto groupHeading = [&] (int grp, int type)
    {
        const auto hr = groupAreas[(size_t) grp].withHeight (20.0f);
        g.setFont (Fonts::title (11.0f));
        g.setColour (type == None ? theme->dimText : coreColour (type).interpolatedWith (text, 0.35f));
        g.drawText (type == None ? "EMPTY" : juce::String (coreInfo (type).name).toUpperCase(), hr, juce::Justification::centred);
    };

    if (view == View::Fusion || view == View::Flux || view == View::Aura || view == View::Generic)
    {
        const int first  = view == View::Fusion ? ta : proc.getSlotType (modSlot);
        const int second = view == View::Fusion ? tb : proc.getSlotType (fxSlot);
        drawGem (g, { head.getX() + 14.0f, head.getCentreY() }, 13.0f, first, phase);
        drawGem (g, { head.getX() + 40.0f, head.getCentreY() }, 13.0f, second, phase + 1.0f);

        juce::String title;
        if (view == View::Fusion) title = pairTitle (ta, tb).toUpperCase();
        else title = juce::String (coreInfo (first).name).toUpperCase() + "  >  "
                   + (second == None ? juce::String ("EMPTY") : juce::String (coreInfo (second).name).toUpperCase());

        g.setFont (Fonts::title (17.0f));
        g.setColour (highlight);
        g.drawText (title, head.withTrimmedLeft (66.0f), juce::Justification::centredLeft);

        if (page == Page::Main)
        {
            if (view == View::Fusion)
            {
                groupHeading (0, ta);
                g.setFont (Fonts::title (11.0f));
                g.setColour (highlight);
                g.drawText ("FUSION", groupAreas[1].withHeight (20.0f), juce::Justification::centred);
                groupHeading (2, tb);
                for (int grp = 1; grp < 3; ++grp)
                {
                    g.setColour (theme->borderIn.withAlpha (0.5f));
                    g.drawVerticalLine ((int) groupAreas[(size_t) grp].getX() - 6, groupAreas[(size_t) grp].getY() + 4.0f, groupAreas[(size_t) grp].getBottom() - 4.0f);
                }
            }
            else if (view != View::Generic)
                paintModifier (g);
        }
    }
    else
    {
        const int type = proc.getSlotType (selectedSlot);
        if (type != None)
            drawGem (g, { head.getX() + 16.0f, head.getCentreY() }, 14.0f, type, phase);
        g.setFont (Fonts::title (17.0f));
        g.setColour (text);
        g.drawText ("SLOT " + juce::String (selectedSlot + 1) + "   " + juce::String (coreInfo (type).name).toUpperCase(),
                    head.withTrimmedLeft (42.0f), juce::Justification::centredLeft);

        if (! tabs[0].isVisible())
        {
            g.setFont (Fonts::body (20.0f));
            g.setColour (theme->dimText);
            g.drawText (proc.isLinked (pair) ? "Slots " + juce::String (a + 1) + " + " + juce::String (b + 1) + "  -  linked"
                                             : "Unlinked  -  click the chain to link with slot " + juce::String (partnerOf (selectedSlot) + 1),
                        head, juce::Justification::centredRight);
        }

        if (view == View::Idle)
        {
            g.setFont (Fonts::body (24.0f));
            g.setColour (theme->dimText);
            g.drawFittedText (proc.isLinked (pair) ? "Two modifiers, nothing to modify.\nLink a modifier to a core instead."
                                                   : juce::String (coreInfo (type).name) + " is a modifier. It makes no sound alone.\nLink this slot to a core to put it to work.",
                              detailArea.reduced (40.0f, 0.0f).withTrimmedTop (70.0f).toNearestInt(), juce::Justification::centred, 3);
        }
    }

    drawWindow (g, descArea, *theme);
    g.setFont (Fonts::body (24.0f));
    g.setColour (text);
    g.drawFittedText (description.substring (0, revealed), descArea.reduced (22.0f, 8.0f).toNearestInt(),
                      juce::Justification::centredLeft, 2);
}

void LoadoutView::resized()
{
    auto r = getLocalBounds().toFloat().reduced (12.0f);

    titleArea = r.removeFromTop (56.0f);
    r.removeFromTop (14.0f);
    equipArea = r.removeFromTop (196.0f);
    r.removeFromTop (14.0f);
    descArea = r.removeFromBottom (64.0f);
    r.removeFromBottom (12.0f);
    inventoryArea = r.removeFromLeft (290.0f);
    r.removeFromLeft (12.0f);
    detailArea = r;

    equip.setBounds (equipArea.toNearestInt());
    inventory.setBounds (inventoryArea.toNearestInt());
    confirm.setBounds (getLocalBounds());

    auto bar = titleArea.toNearestInt().reduced (14, 6);
    lookSwitch.setBounds (bar.removeFromRight (170));
    bar.removeFromRight (24);
    outputKnob.setBounds (bar.removeFromRight (130));
    outputLabel.setBounds (bar.removeFromRight (46));
    bar.removeFromRight (18);
    panicButton.setBounds (bar.removeFromRight (84).reduced (0, 8));
    bar.removeFromRight (10);
    sizeButton.setBounds (bar.removeFromRight (72).reduced (0, 8));
    bar.removeFromRight (10);
    qualityButton.setBounds (bar.removeFromRight (72).reduced (0, 8));

    layoutDetail();
}

void LoadoutView::updateQualityText()
{
    static const char* names[] = { "ECO", "HQ 2X", "HQ 4X" };
    qualityButton.setButtonText (names[proc.getQuality()]);
}

//==============================================================================
// The plug-in window: scales the whole interface
//==============================================================================
LoadoutEditor::LoadoutEditor (LoadoutProcessor& p)
    : AudioProcessorEditor (&p), proc (p), view (p)
{
    const float scale = juce::jlimit (0.75f, 1.75f, (float) (double) proc.apvts.state.getProperty ("uiScale", 1.0));

    addAndMakeVisible (view);
    view.onScaleRequest = [this] (float s)
    {
        setSize (juce::roundToInt (LoadoutView::baseW * s), juce::roundToInt (LoadoutView::baseH * s));
    };

    setResizable (true, true);
    setResizeLimits (LoadoutView::baseW * 3 / 4, LoadoutView::baseH * 3 / 4, LoadoutView::baseW * 7 / 4, LoadoutView::baseH * 7 / 4);
    if (auto* c = getConstrainer())
        c->setFixedAspectRatio ((double) LoadoutView::baseW / (double) LoadoutView::baseH);

    setSize (juce::roundToInt (LoadoutView::baseW * scale), juce::roundToInt (LoadoutView::baseH * scale));
    ready = true;
    resized();
}

void LoadoutEditor::resized()
{
    const float scale = (float) getWidth() / (float) LoadoutView::baseW;
    view.setTransform (juce::AffineTransform::scale (scale));
    view.setBounds (0, 0, LoadoutView::baseW, LoadoutView::baseH);
    if (ready) proc.apvts.state.setProperty ("uiScale", scale, nullptr);
    view.setScalePercent (juce::roundToInt (scale * 100.0f));
}
