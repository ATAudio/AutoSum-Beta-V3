#pragma once

#include "PluginProcessor.h"

// Windows 95 / Excel palette
namespace ui
{
const juce::Colour face   { 0xffc0c0c0 };
const juce::Colour light  { 0xffdfdfdf };
const juce::Colour white  { 0xffffffff };
const juce::Colour shadow { 0xff808080 };
const juce::Colour dark   { 0xff000000 };
const juce::Colour green  { 0xff217346 };  // brand accent
const juce::Colour ruler  { 0xffd4d0c8 };

juce::Font uiFont (float height, bool bold = false);
void drawRaised (juce::Graphics&, juce::Rectangle<int>, bool pressed = false);
void drawSunken (juce::Graphics&, juce::Rectangle<int>, juce::Colour fill);

/** The Amberleg Technology Audio mark, centred in area. Solid for small sizes (under about 40 px),
    outline (as in the original drawing) for large ones. */
void drawCompanyMark (juce::Graphics&, juce::Rectangle<float> area, juce::Colour, bool outline);
}

class W95LookAndFeel : public juce::LookAndFeel_V4
{
public:
    W95LookAndFeel();

    juce::Font getLabelFont (juce::Label&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;
    juce::Font getPopupMenuFont() override;

    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float sliderPos,
                           float minSliderPos, float maxSliderPos, juce::Slider::SliderStyle, juce::Slider&) override;
    void drawComboBox (juce::Graphics&, int width, int height, bool, int, int, int, int, juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    void drawTickBox (juce::Graphics&, juce::Component&, float x, float y, float w, float h,
                      bool ticked, bool isEnabled, bool isHighlighted, bool isDown) override;
    void drawGroupComponentOutline (juce::Graphics&, int w, int h, const juce::String& text,
                                    const juce::Justification&, juce::GroupComponent&) override;
    void drawPopupMenuBackground (juce::Graphics&, int width, int height) override;
};

/** Slim two-track display in the style of an audio editor: the song, and the summed note. */
class TrackStrip : public juce::Component
{
public:
    void setData (juce::String songName, double songSeconds, int songChannels,
                  std::shared_ptr<const autosum::Peaks> source,
                  std::shared_ptr<const autosum::Rendered> note);
    void setSelection (float start, float end);
    void setSectionOn (bool);
    void paint (juce::Graphics&) override;

    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

    /** Called while the user drags a section out on the song. */
    std::function<void (float, float)> onSelectionChanged;
    /** Fired when the user drags a section while Section is switched off. */
    std::function<void()> onSectionWanted;
    /** Bracket every section edit, so Logic records it as one automation gesture. */
    std::function<void()> onDragStarted, onDragEnded;
    bool isDragging() const { return gestureOn; }

private:
    juce::Rectangle<int> waveArea() const;
    float xToPos (int x) const;
    int posToX (float pos) const;
    int edgeUnderMouse (int x) const;
    void paintTrack (juce::Graphics&, juce::Rectangle<int>, const juce::String& trackName,
                     const juce::String& detail, const autosum::Peaks*);

    juce::String name;
    double seconds = 0.0;
    int chans = 0;
    float selA = 0.0f, selB = 1.0f;
    bool sectionOn = false;
    int dragEdge = 0;          // 0 none, 1 start, 2 end
    bool gestureOn = false, moved = false;
    float prevA = 0.0f, prevB = 1.0f;   // restored if the mouse is clicked without dragging
    std::shared_ptr<const autosum::Peaks> src;
    std::shared_ptr<const autosum::Rendered> note;
};

class AutoSumEditor : public juce::AudioProcessorEditor,
                           public juce::FileDragAndDropTarget,
                           private juce::Timer
{
public:
    explicit AutoSumEditor (AutoSumProcessor&);
    ~AutoSumEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;

private:
    struct Row
    {
        juce::Label label;
        juce::Slider slider { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };

    void timerCallback() override;
    void setupRow (Row&, const juce::String& paramID, const juce::String& name);
    static void layoutRow (Row&, juce::Rectangle<int>, int labelWidth);
    void updateModeVisibility();
    void chooseFile();

    AutoSumProcessor& proc;
    W95LookAndFeel lnf;   // declared first so it outlives every component

    juce::Label formulaLabel, nameBoxLabel, statusLabel, modeStatusLabel, pitchLabel, modeLabel;
    juce::TextButton openButton { "Open song..." };
    juce::ToggleButton sectionToggle { "Section" };
    TrackStrip strip;

    juce::GroupComponent sumGroup, playGroup;
    juce::ComboBox modeBox, lockToBox, tlDirBox, buildOnBox, scanDirBox;
    juce::Label lockToLabel, tlDirLabel, buildOnLabel, scanDirLabel;
    Row lock, focus, width, motion, motionTime, pulse;                    // Essence
    Row length, grain, density, scatter, tlWidth, tlPulse;                // Time-lapse
    Row bright, scanTime, glide, scanWidth;                               // Scan
    juce::ToggleButton followToggle { "Follow the song's volume" };

    Row attack, decay, sustain, release, gain;
    juce::ToggleButton loopToggle { "Sustain while held" };

    juce::MidiKeyboardComponent keyboard;

    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> modeAtt, lockToAtt, tlDirAtt, buildOnAtt, scanDirAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> followAtt, loopAtt, sectionAtt;
    std::unique_ptr<juce::FileChooser> chooser;

    std::shared_ptr<const autosum::Rendered> shownNote;
    std::shared_ptr<const autosum::Peaks> shownPeaks;
    juce::String shownSong;
    int shownMode = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AutoSumEditor)
};
