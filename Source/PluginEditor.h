#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"

namespace loadout
{
struct Theme
{
    juce::Colour bg, winTop, winBottom, borderIn, dimText, knobTop, knobBottom, linkFill, recess;
    float scanAlpha;
};

const Theme& modernTheme();
const Theme& classicTheme();

struct Fonts
{
    static juce::Font title (float h);   // blocky pixel caps for headings
    static juce::Font body (float h);    // terminal-style pixel text
};

class LoadoutLookAndFeel : public juce::LookAndFeel_V4
{
public:
    LoadoutLookAndFeel();
    const Theme* theme = &modernTheme();

    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;
    juce::Label* createSliderTextBox (juce::Slider&) override;
    juce::Font getLabelFont (juce::Label& l) override { return l.getFont(); }   // every label sets its own pixel font

    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override { return Fonts::body (21.0f); }
    juce::Font getPopupMenuFont() override { return Fonts::body (21.0f); }
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    void drawScrollbar (juce::Graphics&, juce::ScrollBar&, int x, int y, int w, int h, bool vertical,
                        int thumbStart, int thumbSize, bool over, bool down) override;
    int getDefaultScrollbarWidth() override { return 8; }
    void applyTheme();
};

void drawWindow (juce::Graphics&, juce::Rectangle<float> r, const Theme&, const juce::String& tab = {});
void drawGem (juce::Graphics&, juce::Point<float> centre, float radius, int type, float phase);
void drawCursor (juce::Graphics&, juce::Point<float> tip, float size, juce::Colour);

//==============================================================================
class InventoryList : public juce::Component
{
public:
    std::function<void (int)> onPick, onHover;
    float phase = 0.0f;
    const Theme* theme = &modernTheme();

    int idealHeight() const;
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    juce::Rectangle<float> tileBounds (int type) const;
    float sectionY (bool modifiers) const;
    int typeAt (juce::Point<float>) const;
    int hovered = 0, pressed = 0;
    bool dragging = false;
};

// The Inventory window: a scrolling grid of every stone
class Inventory : public juce::Component
{
public:
    Inventory();
    InventoryList list;
    const Theme* theme = &modernTheme();

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    juce::Viewport viewport;
};

//==============================================================================
class EquipPanel : public juce::Component, public juce::DragAndDropTarget
{
public:
    explicit EquipPanel (LoadoutProcessor& p) : proc (p) {}

    std::function<void (int)> onSelect;
    std::function<void (const juce::String&)> onHoverText;
    std::function<void (int slot, int type)> onReplaceRequest;   // dropping onto a filled slot asks first
    int selected = 0;
    float phase = 0.0f;
    const Theme* theme = &modernTheme();

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

    bool isInterestedInDragSource (const SourceDetails&) override;
    void itemDragMove (const SourceDetails&) override;
    void itemDragExit (const SourceDetails&) override;
    void itemDropped (const SourceDetails&) override;

private:
    juce::Point<float> slotCentre (int slot) const;
    float slotRadius() const;
    int slotAt (juce::Point<float>) const;
    juce::Rectangle<float> chainBounds (int pair) const;
    int chainAt (juce::Point<float>) const;

    LoadoutProcessor& proc;
    int dropHover = -1, pressedSlot = -1, hoverChain = -1;
    bool dragging = false;
};

//==============================================================================
// A 16-step editor. Bits mode: one parameter holds 16 on/off steps (Tide's gate).
// Values mode: 16 parameters, each a bar from -100% to +100% (Flux's Steps shape).
class StepEditor : public juce::Component
{
public:
    void attachBits (juce::RangedAudioParameter&);
    void attachValues (std::array<juce::RangedAudioParameter*, 16>);
    void detach();
    juce::Colour accent { 0xffa86bf0 };
    const Theme* theme = &modernTheme();
    float playhead = -1.0f;   // 0..1, drawn as a moving marker when >= 0

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    void edit (juce::Point<float>, bool first);
    int stepAt (float x) const;
    bool bitsMode = true, paintOn = true;
    int bits = 0;
    std::array<float, 16> values {};
    std::unique_ptr<juce::ParameterAttachment> bitsAtt;
    std::array<std::unique_ptr<juce::ParameterAttachment>, 16> valueAtts;
};

//==============================================================================
// One control from a core's bank: a knob (also used for stepped choices) or a switch
class ControlCell : public juce::Component
{
public:
    ControlCell();
    void configure (const ControlDef* def, juce::Colour accent, bool large);
    void attach (juce::AudioProcessorValueTreeState&, const juce::String& paramId);
    void detach();
    void resized() override;

    std::function<void()> onTouched;   // used by Flux's touch-to-assign
    juce::Slider knob;
    juce::ToggleButton toggle;
    juce::Label caption;
    StepEditor steps;
    bool isPattern() const { return pattern; }

private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> sliderAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> buttonAtt;
    bool isToggle = false, large = false, pattern = false;
};

//==============================================================================
// "Are you sure?" box drawn in the plug-in's own style
class ConfirmOverlay : public juce::Component
{
public:
    ConfirmOverlay();
    void ask (const juce::String& message, const juce::String& yesText, std::function<void()> onYes);
    void paint (juce::Graphics&) override;
    void resized() override;
    const Theme* theme = &modernTheme();

private:
    juce::String message;
    std::function<void()> yesAction;
    juce::ToggleButton yes, no;
    juce::Rectangle<float> box;
};

//==============================================================================
// Two-position switch in the title bar: Modern <-> Classic
class LookSwitch : public juce::Component
{
public:
    bool classic = false;
    std::function<void (bool)> onChange;
    const Theme* theme = &modernTheme();

    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
};
} // namespace loadout

//==============================================================================
// The whole interface at its base size (1040 x 720). The plug-in window scales it.
class LoadoutView : public juce::Component,
                    public juce::DragAndDropContainer,
                    private juce::Timer
{
public:
    explicit LoadoutView (LoadoutProcessor&);
    ~LoadoutView() override;

    static constexpr int baseW = 1040, baseH = 720;
    std::function<void (float)> onScaleRequest;
    void setScalePercent (int pct) { sizeButton.setButtonText (juce::String (pct) + "%"); scalePct = pct; }

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseEnter (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

private:
    enum class View { Single, Fusion, Flux, Aura, Generic, Idle };
    void setHelp (juce::Component&, const juce::String& text);
    loadout::ConfirmOverlay confirm;
    std::array<loadout::ControlDef, 2> senseDefs;   // Sense's target menus, named after the linked stone   // Generic = Fate, Heart, Mirror
    enum class Page { Main, CoreA, CoreB };

    void timerCallback() override;
    void selectSlot (int slot);
    void refreshDetail (bool force = false);
    void layoutDetail();
    void showDescription (const juce::String& text);
    void applyLook (bool classic);
    juce::String selectionText() const;
    void setupCells (std::array<loadout::ControlCell, loadout::numControls>& cells, int slot, bool mainOnly, bool large);
    void hideCells (std::array<loadout::ControlCell, loadout::numControls>& cells);
    void layoutGrid (std::array<loadout::ControlCell, loadout::numControls>& cells, int count, juce::Rectangle<float> area);
    void layoutRow (std::array<loadout::ControlCell, loadout::numControls>& cells, int count, juce::Rectangle<float> area, float maxKnob);
    void paintModifier (juce::Graphics&);
    void updateAuraDimming();
    void setPage (Page);
    int mainCount (int type) const;

    using Attachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ComboAttachment = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;

    LoadoutProcessor& proc;
    loadout::LoadoutLookAndFeel lnf;

    loadout::EquipPanel equip;
    loadout::Inventory inventory;
    loadout::LookSwitch lookSwitch;
    const loadout::Theme* theme = &loadout::modernTheme();

    // Control banks for core A (or the single core) and core B
    std::array<loadout::ControlCell, loadout::numControls> cellsA, cellsB;

    // Fusion knobs
    std::array<juce::Slider, loadout::numKnobs> fusionKnobs;
    std::array<juce::Label, loadout::numKnobs> fusionLabels;

    // Page tabs in the panel header
    std::array<juce::ToggleButton, 3> tabs;
    Page page = Page::Main;

    // Flux controls
    juce::ComboBox fluxTarget, fluxShape, fluxMode, fluxTarget2;
    juce::ToggleButton fluxSync { "SYNC" }, fluxLearn { "TOUCH" }, fluxRetrig { "RETRIG" };
    juce::Slider fluxRate, fluxDiv, fluxDepth, fluxDepth2, fluxSmooth;
    juce::Label fluxRateLabel, fluxDepthLabel, fluxDepth2Label, fluxSmoothLabel;
    loadout::StepEditor fluxSteps;

    // Aura powers: Split, Spread, Invert, Gate, Echo, Amplify, Mid/Side, Wet solo
    static constexpr int numPowers = 8;
    std::array<juce::ToggleButton, numPowers> auraOn;
    std::array<juce::Slider, numPowers> auraKnobs;
    std::array<juce::Label, numPowers> auraLabels;
    juce::ToggleButton auraBand, auraGateMode, auraMsMode;

    std::vector<std::unique_ptr<Attachment>> modSliders;
    std::vector<std::unique_ptr<ComboAttachment>> modCombos;
    std::vector<std::unique_ptr<ButtonAttachment>> modButtons;

    juce::ToggleButton panicButton { "PANIC" }, sizeButton { "100%" }, qualityButton { "HQ 2X" };
    void updateQualityText();
    juce::Slider outputKnob;
    juce::Label outputLabel;
    std::unique_ptr<Attachment> outputAttachment;

    int scalePct = 100;
    int selectedSlot = 0;
    View view = View::Single;
    int fxSlot = 0, modSlot = -1;
    juce::String shownKey;
    bool hovering = false;
    juce::String description;
    int revealed = 0;
    float phase = 0.0f;

    juce::Rectangle<float> titleArea, equipArea, inventoryArea, detailArea, descArea;
    std::array<juce::Rectangle<float>, 3> groupAreas;
    juce::Rectangle<float> modArea, fluxPreview, fluxTargetCaption, fluxShapeCaption, fluxModeCaption, fluxTarget2Caption;
    std::array<juce::Rectangle<float>, numPowers> auraCols;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LoadoutView)
};

//==============================================================================
class LoadoutEditor : public juce::AudioProcessorEditor
{
public:
    explicit LoadoutEditor (LoadoutProcessor&);
    void resized() override;

private:
    LoadoutProcessor& proc;
    LoadoutView view;
    bool ready = false;   // don't save the size until construction has finished

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LoadoutEditor)
};
