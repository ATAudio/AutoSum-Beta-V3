#include "PluginEditor.h"

#include <algorithm>
#include <cmath>
#include <utility>

//==============================================================================
namespace ui
{
juce::Font uiFont (float height, bool bold)
{
    return juce::Font (juce::FontOptions ("Geneva", height, bold ? juce::Font::bold : juce::Font::plain));
}

void drawRaised (juce::Graphics& g, juce::Rectangle<int> r, bool pressed)
{
    g.setColour (face);
    g.fillRect (r);
    const auto topLeft  = pressed ? shadow : white;
    const auto botRight = pressed ? white  : dark;
    g.setColour (topLeft);
    g.fillRect (r.getX(), r.getY(), r.getWidth(), 1);
    g.fillRect (r.getX(), r.getY(), 1, r.getHeight());
    g.setColour (botRight);
    g.fillRect (r.getX(), r.getBottom() - 1, r.getWidth(), 1);
    g.fillRect (r.getRight() - 1, r.getY(), 1, r.getHeight());
    g.setColour (pressed ? face : light);
    g.fillRect (r.getX() + 1, r.getY() + 1, r.getWidth() - 2, 1);
    g.fillRect (r.getX() + 1, r.getY() + 1, 1, r.getHeight() - 2);
    g.setColour (pressed ? face : shadow);
    g.fillRect (r.getX() + 1, r.getBottom() - 2, r.getWidth() - 2, 1);
    g.fillRect (r.getRight() - 2, r.getY() + 1, 1, r.getHeight() - 2);
}

void drawSunken (juce::Graphics& g, juce::Rectangle<int> r, juce::Colour fill)
{
    g.setColour (fill);
    g.fillRect (r);
    g.setColour (shadow);
    g.fillRect (r.getX(), r.getY(), r.getWidth(), 1);
    g.fillRect (r.getX(), r.getY(), 1, r.getHeight());
    g.setColour (white);
    g.fillRect (r.getX(), r.getBottom() - 1, r.getWidth(), 1);
    g.fillRect (r.getRight() - 1, r.getY(), 1, r.getHeight());
    g.setColour (dark);
    g.fillRect (r.getX() + 1, r.getY() + 1, r.getWidth() - 2, 1);
    g.fillRect (r.getX() + 1, r.getY() + 1, 1, r.getHeight() - 2);
}
// Amberleg Technology Audio mark, traced from the company drawing on a 1200-unit grid
// centred on (600, 600): a ring with a T and a Y inside it. The path is the outer circle
// plus the six pieces cut out of it; filled with the even-odd rule, the pieces become holes,
// and stroked, it reproduces the original outline drawing.
static juce::Path makeCompanyMark()
{
    const float cx = 600.0f, cy = 600.0f, rOuter = 429.0f, rInner = 365.0f;
    juce::Path p;
    p.addEllipse (cx - rOuter, cy - rOuter, rOuter * 2.0f, rOuter * 2.0f);

    // Above the T's bar
    p.addCentredArc (cx, cy, rInner, rInner, 0.0f, -0.9634f, 0.9634f, true);
    p.closeSubPath();

    juce::Path left;
    left.startNewSubPath (338.0f, 455.0f);       // between the T's bar and the Y's left arm
    left.lineTo (570.0f, 455.0f);
    left.lineTo (570.0f, 677.0f);
    left.closeSubPath();
    left.startNewSubPath (260.5f, 465.8f);       // below the Y's left arm, beside its stem
    left.lineTo (570.0f, 762.0f);
    left.lineTo (570.0f, 963.8f);
    left.addCentredArc (cx, cy, rInner, rInner, 0.0f, 3.2239f, 5.0889f, false);
    left.closeSubPath();

    p.addPath (left);
    p.addPath (left, juce::AffineTransform::scale (-1.0f, 1.0f, cx, cy));   // mirror for the right side
    p.setUsingNonZeroWinding (false);
    return p;
}

void drawCompanyMark (juce::Graphics& g, juce::Rectangle<float> area, juce::Colour c, bool outline)
{
    static const juce::Path mark = makeCompanyMark();
    const float strokeUnits = 17.0f;                                   // line weight of the drawing
    const float extent = 2.0f * 429.0f + (outline ? strokeUnits : 0.0f);
    const float scale = juce::jmin (area.getWidth(), area.getHeight()) / extent;
    const auto t = juce::AffineTransform::translation (-600.0f, -600.0f)
                       .scaled (scale)
                       .translated (area.getCentreX(), area.getCentreY());
    g.setColour (c);
    if (outline) g.strokePath (mark, juce::PathStrokeType (strokeUnits * scale, juce::PathStrokeType::mitered), t);
    else         g.fillPath (mark, t);
}
} // namespace ui

//==============================================================================
W95LookAndFeel::W95LookAndFeel()
{
    setColour (juce::ResizableWindow::backgroundColourId, ui::face);
    setColour (juce::Label::textColourId, ui::dark);
    setColour (juce::Slider::textBoxTextColourId, ui::dark);
    setColour (juce::Slider::textBoxBackgroundColourId, ui::white);
    setColour (juce::Slider::textBoxOutlineColourId, ui::shadow);
    setColour (juce::Slider::textBoxHighlightColourId, ui::green);
    setColour (juce::TextButton::buttonColourId, ui::face);
    setColour (juce::TextButton::textColourOffId, ui::dark);
    setColour (juce::TextButton::textColourOnId, ui::dark);
    setColour (juce::ComboBox::backgroundColourId, ui::white);
    setColour (juce::ComboBox::textColourId, ui::dark);
    setColour (juce::ComboBox::outlineColourId, ui::shadow);
    setColour (juce::ToggleButton::textColourId, ui::dark);
    setColour (juce::ToggleButton::tickColourId, ui::dark);
    setColour (juce::PopupMenu::backgroundColourId, ui::white);
    setColour (juce::PopupMenu::textColourId, ui::dark);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, ui::green);
    setColour (juce::PopupMenu::highlightedTextColourId, ui::white);
    setColour (juce::MidiKeyboardComponent::whiteNoteColourId, ui::white);
    setColour (juce::MidiKeyboardComponent::blackNoteColourId, ui::dark);
    setColour (juce::MidiKeyboardComponent::keySeparatorLineColourId, ui::shadow);
    setColour (juce::MidiKeyboardComponent::keyDownOverlayColourId, ui::green);
    setColour (juce::MidiKeyboardComponent::mouseOverKeyOverlayColourId, ui::green.withAlpha (0.35f));
    setColour (juce::MidiKeyboardComponent::textLabelColourId, ui::dark);
    setColour (juce::MidiKeyboardComponent::shadowColourId, juce::Colours::transparentBlack);
}

juce::Font W95LookAndFeel::getLabelFont (juce::Label&)                   { return ui::uiFont (12.0f); }
juce::Font W95LookAndFeel::getComboBoxFont (juce::ComboBox&)             { return ui::uiFont (12.0f); }
juce::Font W95LookAndFeel::getTextButtonFont (juce::TextButton&, int)    { return ui::uiFont (12.0f); }
juce::Font W95LookAndFeel::getPopupMenuFont()                            { return ui::uiFont (12.0f); }

void W95LookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&,
                                           bool, bool shouldDrawButtonAsDown)
{
    ui::drawRaised (g, b.getLocalBounds(), shouldDrawButtonAsDown || b.getToggleState());
}

void W95LookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float sliderPos,
                                       float, float, juce::Slider::SliderStyle, juce::Slider&)
{
    const juce::Rectangle<int> track (x, y + h / 2 - 3, w, 6);
    ui::drawSunken (g, track, ui::white);

    const int thumbW = 11, thumbH = juce::jmin (20, h);
    const int tx = juce::jlimit (x, x + w - thumbW, (int) std::lround (sliderPos) - thumbW / 2);
    ui::drawRaised (g, { tx, y + (h - thumbH) / 2, thumbW, thumbH });
}

void W95LookAndFeel::drawComboBox (juce::Graphics& g, int width, int height, bool,
                                   int, int, int, int, juce::ComboBox& box)
{
    ui::drawSunken (g, { 0, 0, width, height }, ui::white);
    const int arrowW = 17;
    const juce::Rectangle<int> btn (width - arrowW - 2, 2, arrowW, height - 4);
    ui::drawRaised (g, btn, box.isPopupActive());

    juce::Path p;
    const auto c = btn.getCentre().toFloat();
    p.addTriangle (c.x - 3.5f, c.y - 2.0f, c.x + 3.5f, c.y - 2.0f, c.x, c.y + 2.0f);
    g.setColour (ui::dark);
    g.fillPath (p);
}

void W95LookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setBounds (3, 2, box.getWidth() - 24, box.getHeight() - 4);
    label.setFont (ui::uiFont (12.0f));
}

void W95LookAndFeel::drawTickBox (juce::Graphics& g, juce::Component&, float x, float y, float w, float h,
                                  bool ticked, bool, bool, bool)
{
    const juce::Rectangle<int> box ((int) x, (int) (y + (h - 13.0f) * 0.5f), 13, 13);
    ui::drawSunken (g, box, ui::white);
    if (! ticked) return;

    g.setColour (ui::dark);
    juce::Path tick;
    const auto b = box.toFloat().reduced (3.0f);
    tick.startNewSubPath (b.getX(), b.getCentreY());
    tick.lineTo (b.getCentreX() - 0.5f, b.getBottom());
    tick.lineTo (b.getRight(), b.getY());
    g.strokePath (tick, juce::PathStrokeType (2.0f));
}

void W95LookAndFeel::drawGroupComponentOutline (juce::Graphics& g, int w, int h, const juce::String& text,
                                                const juce::Justification&, juce::GroupComponent&)
{
    const juce::Rectangle<int> r (0, 7, w - 1, h - 8);
    g.setColour (ui::shadow);
    g.drawRect (r, 1);
    g.setColour (ui::white);
    g.drawRect (r.translated (1, 1), 1);

    if (text.isEmpty()) return;
    const auto font = ui::uiFont (12.0f, true);
    const int tw = text.length() * 8 + 10;
    g.setColour (ui::face);
    g.fillRect (8, 1, tw, 13);
    g.setColour (ui::dark);
    g.setFont (font);
    g.drawText (text, 12, 0, tw, 15, juce::Justification::centredLeft);
}

void W95LookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int width, int height)
{
    g.fillAll (ui::white);
    g.setColour (ui::dark);
    g.drawRect (0, 0, width, height, 1);
}

//==============================================================================
void TrackStrip::setData (juce::String songName, double songSeconds, int songChannels,
                          std::shared_ptr<const autosum::Peaks> source,
                          std::shared_ptr<const autosum::Rendered> n)
{
    name = std::move (songName);
    seconds = songSeconds;
    chans = songChannels;
    src = std::move (source);
    note = std::move (n);
    repaint();
}

void TrackStrip::setSelection (float start, float end)
{
    if (selA == start && selB == end) return;
    selA = start;
    selB = end;
    repaint();
}

void TrackStrip::setSectionOn (bool on)
{
    if (sectionOn == on) return;
    sectionOn = on;
    repaint();
}

juce::Rectangle<int> TrackStrip::waveArea() const
{
    // the two waveform rows, to the right of the track headers
    auto a = getLocalBounds().reduced (2);
    a.removeFromTop (16);
    a.removeFromLeft (150);
    return a;
}

float TrackStrip::xToPos (int x) const
{
    const auto a = waveArea();
    if (a.getWidth() <= 0) return 0.0f;
    return juce::jlimit (0.0f, 1.0f, (float) (x - a.getX()) / (float) a.getWidth());
}

int TrackStrip::posToX (float pos) const
{
    const auto a = waveArea();
    return a.getX() + (int) (pos * a.getWidth());
}

int TrackStrip::edgeUnderMouse (int x) const
{
    if (std::abs (x - posToX (selA)) <= 5) return 1;
    if (std::abs (x - posToX (selB)) <= 5) return 2;
    return 0;
}

void TrackStrip::mouseMove (const juce::MouseEvent& e)
{
    const bool onEdge = waveArea().contains (e.getPosition()) && edgeUnderMouse (e.x) != 0;
    setMouseCursor (onEdge ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
}

void TrackStrip::mouseDown (const juce::MouseEvent& e)
{
    if (! waveArea().contains (e.getPosition()) || seconds <= 0.0) return;

    if (onDragStarted) onDragStarted();
    gestureOn = true;
    moved = false;
    prevA = selA;
    prevB = selB;

    if (! sectionOn)
    {
        sectionOn = true;                      // dragging switches Section on
        if (onSectionWanted) onSectionWanted();
    }

    const int edge = edgeUnderMouse (e.x);
    if (edge != 0)
    {
        dragEdge = edge;                       // grab an existing edge
    }
    else
    {
        selA = selB = xToPos (e.x);            // start a new section
        dragEdge = 2;
        repaint();
    }
}

void TrackStrip::mouseDrag (const juce::MouseEvent& e)
{
    if (dragEdge == 0) return;
    moved = true;

    const float minLen = seconds > 0.0 ? (float) juce::jmin (0.5, seconds * 0.5) / (float) seconds : 0.05f;
    float pos = xToPos (e.x);

    if (dragEdge == 1) selA = pos; else selB = pos;
    if (selB < selA) { std::swap (selA, selB); dragEdge = dragEdge == 1 ? 2 : 1; }
    if (selB - selA < minLen)
    {
        if (dragEdge == 1) selA = juce::jmax (0.0f, selB - minLen);
        else               selB = juce::jmin (1.0f, selA + minLen);
    }

    repaint();
    if (onSelectionChanged) onSelectionChanged (selA, selB);
}

void TrackStrip::mouseUp (const juce::MouseEvent&)
{
    if (! gestureOn) return;
    dragEdge = 0;
    if (moved)
    {
        if (onSelectionChanged) onSelectionChanged (selA, selB);
    }
    else
    {
        selA = prevA;              // a click without a drag keeps the section as it was
        selB = prevB;
        repaint();
    }
    gestureOn = false;
    if (onDragEnded) onDragEnded();
}

void TrackStrip::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (! waveArea().contains (e.getPosition())) return;
    if (! gestureOn)
    {
        if (onDragStarted) onDragStarted();
        gestureOn = true;
    }
    selA = 0.0f;
    selB = 1.0f;
    dragEdge = 0;
    moved = true;              // mouseUp commits the reset and ends the gesture
    repaint();
}

void TrackStrip::paintTrack (juce::Graphics& g, juce::Rectangle<int> row, const juce::String& trackName,
                             const juce::String& detail, const autosum::Peaks* peaks)
{
    auto header = row.removeFromLeft (150);
    ui::drawRaised (g, header);
    g.setColour (ui::dark);
    g.setFont (ui::uiFont (11.0f, true));
    g.drawText (trackName, header.reduced (6, 0).removeFromTop (row.getHeight() / 2), juce::Justification::bottomLeft);
    g.setFont (ui::uiFont (10.0f));
    g.drawText (detail, header.reduced (6, 0).removeFromBottom (row.getHeight() / 2), juce::Justification::topLeft);

    g.setColour (ui::white);
    g.fillRect (row);
    g.setColour (ui::green.withAlpha (0.25f));
    g.fillRect (row.getX(), row.getCentreY(), row.getWidth(), 1);

    if (peaks == nullptr || peaks->mn.empty()) return;

    g.setColour (ui::green);
    const int cols = (int) peaks->mn.size();
    const float mid = (float) row.getCentreY(), amp = row.getHeight() * 0.45f;
    for (int px = 0; px < row.getWidth(); ++px)
    {
        const int k0 = px * cols / row.getWidth();
        const int k1 = juce::jmax (k0 + 1, (px + 1) * cols / row.getWidth());
        float lo = 0.0f, hi = 0.0f;
        for (int k = k0; k < k1 && k < cols; ++k)
        {
            lo = juce::jmin (lo, peaks->mn[(size_t) k]);
            hi = juce::jmax (hi, peaks->mx[(size_t) k]);
        }
        g.fillRect ((float) (row.getX() + px), mid - hi * amp, 1.0f, juce::jmax (1.0f, (hi - lo) * amp));
    }
}

void TrackStrip::paint (juce::Graphics& g)
{
    auto area = getLocalBounds();
    ui::drawSunken (g, area, ui::face);
    area = area.reduced (2);

    // Time ruler
    auto rulerRow = area.removeFromTop (16);
    g.setColour (ui::face);
    g.fillRect (rulerRow.removeFromLeft (150));
    g.setColour (ui::ruler);
    g.fillRect (rulerRow);
    if (seconds > 1.0)
    {
        g.setFont (ui::uiFont (10.0f));
        const int step = seconds > 300 ? 60 : (seconds > 60 ? 30 : 10);
        for (int t = 0; t <= (int) seconds; t += step)
        {
            const int x = rulerRow.getX() + (int) (t / seconds * rulerRow.getWidth());
            g.setColour (ui::dark);
            g.fillRect (x, rulerRow.getY(), 1, rulerRow.getHeight());
            g.drawText (juce::String (t / 60) + ":" + juce::String (t % 60).paddedLeft ('0', 2),
                        x + 3, rulerRow.getY(), 44, rulerRow.getHeight(), juce::Justification::centredLeft);
        }
    }

    g.setColour (ui::shadow);
    g.fillRect (area.getX(), area.getY(), area.getWidth(), 1);

    const int half = area.getHeight() / 2;
    const auto waves = area;
    auto top = area.removeFromTop (half);
    paintTrack (g, top, name.isEmpty() ? "(no song)" : name,
                seconds > 0.0 ? juce::String ((int) seconds / 60) + ":" + juce::String ((int) seconds % 60).paddedLeft ('0', 2) + (chans == 1 ? ", mono" : ", stereo")
                              : "Drop an audio file here",
                src.get());
    g.setColour (ui::shadow);
    g.fillRect (area.getX(), area.getY(), area.getWidth(), 1);
    paintTrack (g, area, juce::String::fromUTF8 ("\xe2\x88\x91 Summed note"),
                note != nullptr ? juce::String (note->left.size() / note->sampleRate, 2) + " s" : "",
                note != nullptr ? &note->peaks : nullptr);

    // No song yet: the company mark, faint, in the empty tracks
    if (seconds <= 0.0)
    {
        const auto wa = waveArea().toFloat();
        const float side = juce::jmin (wa.getHeight() - 12.0f, 180.0f);
        if (side > 24.0f)
            ui::drawCompanyMark (g, wa.withSizeKeepingCentre (side, side), ui::green.withAlpha (0.16f), true);
        return;
    }

    // Highlighted section: dim what isn't summed, tint what is
    if (! sectionOn)
    {
        g.setColour (ui::dark);
        g.setFont (ui::uiFont (10.0f, true));
        g.drawText ("Switch on Section, or drag across the song, to sum just part of it",
                    waveArea().getX(), getLocalBounds().getY() + 3, waveArea().getWidth() - 6, 12,
                    juce::Justification::centredRight);
        return;
    }
    auto wa = waves.withLeft (waveArea().getX());
    const int x1 = posToX (selA), x2 = posToX (selB);
    if (selA > 0.0f || selB < 1.0f)
    {
        g.setColour (ui::white.withAlpha (0.62f));
        g.fillRect (wa.withRight (x1));
        g.fillRect (wa.withLeft (x2));
    }
    g.setColour (ui::green.withAlpha (0.14f));
    g.fillRect (wa.withLeft (x1).withRight (x2));
    g.setColour (ui::green);
    g.fillRect (x1, wa.getY(), 2, wa.getHeight());
    g.fillRect (x2 - 2, wa.getY(), 2, wa.getHeight());

    auto secs = [] (double t) { return juce::String ((int) t / 60) + ":" + juce::String ((int) t % 60).paddedLeft ('0', 2); };
    g.setColour (ui::dark);
    g.setFont (ui::uiFont (10.0f, true));
    g.drawText (selA > 0.0f || selB < 1.0f
                    ? "Section " + secs (selA * seconds) + " to " + secs (selB * seconds) + "   (double-click to reset)"
                    : "Whole song   (drag across it to pick a section)",
                wa.getX(), getLocalBounds().getY() + 3, wa.getWidth() - 6, 12, juce::Justification::centredRight);
}

//==============================================================================
AutoSumEditor::AutoSumEditor (AutoSumProcessor& p)
    : AudioProcessorEditor (&p), proc (p),
      keyboard (p.keyboardState, juce::MidiKeyboardComponent::horizontalKeyboard)
{
    setLookAndFeel (&lnf);

    auto addLabel = [this] (juce::Label& l, const juce::String& text, bool bold = false, float size = 12.0f)
    {
        l.setText (text, juce::dontSendNotification);
        l.setFont (ui::uiFont (size, bold));
        l.setColour (juce::Label::textColourId, ui::dark);
        addAndMakeVisible (l);
    };

    addLabel (nameBoxLabel, "Song");
    addLabel (formulaLabel, "=AUTOSUM()");
    formulaLabel.setFont (juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 12.0f, juce::Font::plain)));
    addLabel (statusLabel, "Drop a song onto this window");
    addLabel (modeStatusLabel, "Essence");
    addLabel (pitchLabel, "C3 plays original pitch");
    addLabel (modeLabel, "Mode:");
    addLabel (lockToLabel, "Lock to:");
    addLabel (tlDirLabel, "Direction:");
    addLabel (buildOnLabel, "Build on:");
    addLabel (scanDirLabel, "Direction:");

    addAndMakeVisible (sectionToggle);
    sectionAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "useSection", sectionToggle);

    addAndMakeVisible (openButton);
    openButton.onClick = [this] { chooseFile(); };

    addAndMakeVisible (strip);
    strip.onSectionWanted = [this] { sectionToggle.setToggleState (true, juce::sendNotificationSync); };
    strip.onDragStarted = [this]
    {
        for (auto* id : { "selStart", "selEnd" })
            if (auto* p = proc.apvts.getParameter (id)) p->beginChangeGesture();
    };
    strip.onDragEnded = [this]
    {
        for (auto* id : { "selStart", "selEnd" })
            if (auto* p = proc.apvts.getParameter (id)) p->endChangeGesture();
    };
    strip.onSelectionChanged = [this] (float a, float b)
    {
        if (auto* p = proc.apvts.getParameter ("selStart")) p->setValueNotifyingHost (a);
        if (auto* p = proc.apvts.getParameter ("selEnd"))   p->setValueNotifyingHost (b);
    };

    sumGroup.setText ("Sum");
    playGroup.setText ("Play");
    addAndMakeVisible (sumGroup);
    addAndMakeVisible (playGroup);

    modeBox.addItemList ({ "Essence", "Time-lapse", "Scan" }, 1);
    addAndMakeVisible (modeBox);
    modeAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, "mode", modeBox);

    lockToBox.addItemList ({ "The song's own notes", "The song's main chord", "C (always in tune)" }, 1);
    addAndMakeVisible (lockToBox);
    lockToAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, "lockTo", lockToBox);

    for (auto* box : { &tlDirBox, &scanDirBox })
    {
        box->addItemList ({ "Forward", "Backward", "Ping-pong" }, 1);
        addAndMakeVisible (*box);
    }
    tlDirAtt   = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, "tlDirection", tlDirBox);
    scanDirAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, "scanDirection", scanDirBox);
    buildOnBox.addItemList ({ "The song's key", "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, 1);
    addAndMakeVisible (buildOnBox);
    buildOnAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, "buildOn", buildOnBox);

    setupRow (lock, "lock", "Harmonic lock");
    setupRow (focus, "focus", "Focus");
    setupRow (width, "width", "Width");
    setupRow (motion, "motion", "Motion");
    setupRow (motionTime, "motionTime", "Motion time");
    setupRow (pulse, "pulse", "Pulse");
    setupRow (length, "length", "Length");
    setupRow (grain, "grain", "Grain size");
    setupRow (bright, "bright", "Brightness");
    setupRow (scanTime, "scanTime", "Scan time");
    setupRow (density, "density", "Density");
    setupRow (scatter, "scatter", "Scatter");
    setupRow (tlWidth, "tlWidth", "Width");
    setupRow (tlPulse, "tlPulse", "Pulse");
    setupRow (glide, "glide", "Glide");
    setupRow (scanWidth, "scanWidth", "Width");

    addAndMakeVisible (followToggle);
    followToggle.setColour (juce::ToggleButton::textColourId, ui::dark);
    followAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "follow", followToggle);

    setupRow (attack, "attack", "Attack");
    setupRow (decay, "decay", "Decay");
    setupRow (sustain, "sustain", "Sustain");
    setupRow (release, "release", "Release");
    setupRow (gain, "gain", "Output");

    addAndMakeVisible (loopToggle);
    loopToggle.setColour (juce::ToggleButton::textColourId, ui::dark);
    loopAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "loop", loopToggle);

    keyboard.setOctaveForMiddleC (3);       // matches Logic: MIDI 60 = C3
    keyboard.setAvailableRange (24, 108);
    keyboard.setLowestVisibleKey (36);
    keyboard.setKeyWidth (19.0f);
    addAndMakeVisible (keyboard);

    setSize (860, 660);
    updateModeVisibility();
    startTimerHz (15);
}

AutoSumEditor::~AutoSumEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void AutoSumEditor::setupRow (Row& r, const juce::String& paramID, const juce::String& name)
{
    r.label.setText (name, juce::dontSendNotification);
    r.label.setFont (ui::uiFont (12.0f));
    addAndMakeVisible (r.label);

    r.slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 66, 20);
    addAndMakeVisible (r.slider);

    r.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, paramID, r.slider);
}

void AutoSumEditor::layoutRow (Row& r, juce::Rectangle<int> area, int labelWidth)
{
    r.label.setBounds (area.removeFromLeft (labelWidth));
    r.slider.setBounds (area);
}

void AutoSumEditor::updateModeVisibility()
{
    const int mode = (int) proc.apvts.getRawParameterValue ("mode")->load();
    if (mode == shownMode) return;
    shownMode = mode;

    auto show = [] (Row& r, bool v) { r.label.setVisible (v); r.slider.setVisible (v); };
    show (lock, mode == 0);
    for (auto* r : { &focus, &width, &motion, &motionTime, &pulse }) show (*r, mode == 0);
    lockToBox.setVisible (mode == 0);
    lockToLabel.setVisible (mode == 0);
    for (auto* r : { &length, &grain, &density, &scatter, &tlWidth, &tlPulse }) show (*r, mode == 1);
    tlDirBox.setVisible (mode == 1);
    tlDirLabel.setVisible (mode == 1);
    for (auto* r : { &bright, &scanTime, &glide, &scanWidth }) show (*r, mode == 2);
    for (juce::Component* c : { (juce::Component*) &buildOnBox, (juce::Component*) &buildOnLabel,
                                (juce::Component*) &scanDirBox, (juce::Component*) &scanDirLabel,
                                (juce::Component*) &followToggle })
        c->setVisible (mode == 2);
    resized();
}

void AutoSumEditor::paint (juce::Graphics& g)
{
    g.fillAll (ui::face);
    auto area = getLocalBounds();
    ui::drawRaised (g, area);
    area = area.reduced (3);

    // Title bar
    auto title = area.removeFromTop (22);
    g.setColour (ui::green);
    g.fillRect (title);
    auto mark = title.removeFromLeft (22).reduced (3);
    g.setColour (ui::white);
    g.fillRect (mark);
    g.setColour (ui::green);
    g.setFont (juce::Font (juce::FontOptions (juce::Font::getDefaultSerifFontName(), 15.0f, juce::Font::bold)));
    g.drawText (juce::String::fromUTF8 ("\xe2\x88\x91"), mark, juce::Justification::centred);
    g.setColour (ui::white);
    g.setFont (ui::uiFont (12.0f, true));
    g.drawText ("AutoSum", title.reduced (6, 0), juce::Justification::centredLeft);
    // Maker's mark on the right of the title bar
    auto maker = title.reduced (6, 0);
    ui::drawCompanyMark (g, maker.removeFromRight (18).toFloat().withSizeKeepingCentre (18.0f, 18.0f), ui::white, false);
    maker.removeFromRight (6);
    g.setFont (ui::uiFont (11.0f));
    g.drawText ("Amberleg Technology Audio", maker, juce::Justification::centredRight);

    // Logo tile beside the formula bar
    area.removeFromTop (6);
    auto header = area.removeFromTop (50);
    auto logo = header.removeFromLeft (46).withSizeKeepingCentre (46, 46);
    ui::drawRaised (g, logo);
    g.setColour (ui::green);
    g.setFont (juce::Font (juce::FontOptions (juce::Font::getDefaultSerifFontName(), 34.0f, juce::Font::bold)));
    g.drawText (juce::String::fromUTF8 ("\xe2\x88\x91"), logo, juce::Justification::centred);

    // Sunken frames behind the name box, formula field and status cells
    ui::drawSunken (g, nameBoxLabel.getBounds().expanded (2), ui::white);
    ui::drawSunken (g, formulaLabel.getBounds().expanded (2), ui::white);
    g.setColour (ui::dark);
    g.setFont (juce::Font (juce::FontOptions (juce::Font::getDefaultSerifFontName(), 14.0f, juce::Font::italic)));
    g.drawText ("fx", nameBoxLabel.getRight() + 4, nameBoxLabel.getY(), 22, nameBoxLabel.getHeight(), juce::Justification::centred);

    for (auto* l : { &statusLabel, &modeStatusLabel, &pitchLabel })
    {
        auto r = l->getBounds().expanded (2);
        g.setColour (ui::shadow);
        g.drawRect (r, 1);
        g.setColour (ui::white);
        g.drawRect (r.translated (1, 1), 1);
    }
}

void AutoSumEditor::resized()
{
    auto area = getLocalBounds().reduced (3);
    area.removeFromTop (22 + 6);                     // title bar

    auto header = area.removeFromTop (50);
    header.removeFromLeft (46 + 10);                 // logo
    openButton.setBounds (header.removeFromRight (120).withSizeKeepingCentre (120, 30));
    header.removeFromRight (8);
    sectionToggle.setBounds (header.removeFromRight (90).withSizeKeepingCentre (90, 24));
    header.removeFromRight (8);
    auto formulaRow = header.removeFromTop (26).reduced (0, 2);
    nameBoxLabel.setBounds (formulaRow.removeFromLeft (70));
    formulaRow.removeFromLeft (30);                  // fx
    formulaLabel.setBounds (formulaRow);

    area.removeFromTop (6);

    // Bottom up: status bar, keyboard, control groups; the track strip takes what's left.
    auto statusRow = area.removeFromBottom (20);
    pitchLabel.setBounds (statusRow.removeFromRight (180).reduced (2));
    modeStatusLabel.setBounds (statusRow.removeFromRight (150).reduced (2));
    statusLabel.setBounds (statusRow.reduced (2));

    area.removeFromBottom (6);
    keyboard.setBounds (area.removeFromBottom (84));
    area.removeFromBottom (6);

    auto groups = area.removeFromBottom (250);
    auto left = groups.removeFromLeft (groups.getWidth() / 2);
    left.removeFromRight (5);
    groups.removeFromLeft (5);
    sumGroup.setBounds (left);
    playGroup.setBounds (groups);

    area.removeFromBottom (6);
    strip.setBounds (area);

    // Rows inside the groups
    auto sumArea = left.reduced (10, 0);
    sumArea.removeFromTop (18);
    const int labelW = 92, rowH = 24;
    auto modeRow = sumArea.removeFromTop (rowH);
    modeLabel.setBounds (modeRow.removeFromLeft (labelW));
    modeBox.setBounds (modeRow.removeFromLeft (190).withSizeKeepingCentre (190, 22));
    sumArea.removeFromTop (4);

    if (shownMode == 0)
    {
        auto r = sumArea.removeFromTop (rowH);
        lockToLabel.setBounds (r.removeFromLeft (labelW));
        lockToBox.setBounds (r.removeFromLeft (190).withSizeKeepingCentre (190, 22));
        for (auto* row : { &lock, &focus, &width, &motion, &motionTime, &pulse })
        {
            sumArea.removeFromTop (4);
            layoutRow (*row, sumArea.removeFromTop (rowH), labelW);
        }
    }
    else if (shownMode == 1)
    {
        for (auto* row : { &length, &grain, &density, &scatter })
        {
            layoutRow (*row, sumArea.removeFromTop (rowH), labelW);
            sumArea.removeFromTop (4);
        }
        auto r = sumArea.removeFromTop (rowH);
        tlDirLabel.setBounds (r.removeFromLeft (labelW));
        tlDirBox.setBounds (r.removeFromLeft (190).withSizeKeepingCentre (190, 22));
        for (auto* row : { &tlWidth, &tlPulse })
        {
            sumArea.removeFromTop (4);
            layoutRow (*row, sumArea.removeFromTop (rowH), labelW);
        }
    }
    else
    {
        for (auto [label, box] : { std::pair<juce::Label*, juce::ComboBox*> { &buildOnLabel, &buildOnBox },
                                   std::pair<juce::Label*, juce::ComboBox*> { &scanDirLabel, &scanDirBox } })
        {
            auto r = sumArea.removeFromTop (rowH);
            label->setBounds (r.removeFromLeft (labelW));
            box->setBounds (r.removeFromLeft (190).withSizeKeepingCentre (190, 22));
            sumArea.removeFromTop (4);
        }
        for (auto* row : { &bright, &scanTime, &glide, &scanWidth })
        {
            layoutRow (*row, sumArea.removeFromTop (rowH), labelW);
            sumArea.removeFromTop (4);
        }
        followToggle.setBounds (sumArea.removeFromTop (rowH));
    }

    auto playArea = groups.reduced (10, 0);
    playArea.removeFromTop (18);
    const int envLabelW = 70;
    for (auto* r : { &attack, &decay, &sustain, &release, &gain })
    {
        layoutRow (*r, playArea.removeFromTop (rowH), envLabelW);
        playArea.removeFromTop (2);
    }
    loopToggle.setBounds (playArea.removeFromTop (rowH));
}

void AutoSumEditor::timerCallback()
{
    updateModeVisibility();

    auto note  = proc.getNoteForUI();
    auto peaks = proc.getSourcePeaksForUI();
    const auto song = proc.getSongName();
    if (note != shownNote || peaks != shownPeaks || song != shownSong)
    {
        shownNote = note;
        shownPeaks = peaks;
        shownSong = song;
        strip.setData (song, proc.getSongSeconds(), proc.getSongChannels(), peaks, note);
        pitchLabel.setText (juce::MidiMessage::getMidiNoteName (note != nullptr ? note->originalKey : 60, true, true, 3)
                                + " plays original pitch", juce::dontSendNotification);
        formulaLabel.setText (song.isEmpty() ? "=AUTOSUM()" : "=AUTOSUM('" + song + "')", juce::dontSendNotification);
    }

    strip.setSectionOn (proc.apvts.getRawParameterValue ("useSection")->load() > 0.5f);
    if (! strip.isDragging())
        strip.setSelection (proc.apvts.getRawParameterValue ("selStart")->load(),
                            proc.apvts.getRawParameterValue ("selEnd")->load());

    juce::String modeText = shownMode == 0 ? "Essence" : (shownMode == 1 ? "Time-lapse" : "Scan");
    if (shownMode == 0 && shownNote != nullptr && shownNote->bpm > 0.0)
        modeText << "  " << juce::roundToInt (shownNote->bpm) << " BPM";
    if (modeStatusLabel.getText() != modeText) modeStatusLabel.setText (modeText, juce::dontSendNotification);

    const auto st = proc.getStatus();
    if (statusLabel.getText() != st) statusLabel.setText (st, juce::dontSendNotification);
}

//==============================================================================
bool AutoSumEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    return files.size() > 0;
}

void AutoSumEditor::filesDropped (const juce::StringArray& files, int, int)
{
    const juce::File f (files[0]);
    if (f.existsAsFile()) proc.loadSong (f);
}

void AutoSumEditor::chooseFile()
{
    chooser = std::make_unique<juce::FileChooser> ("Choose a song",
                                                   juce::File::getSpecialLocation (juce::File::userMusicDirectory),
                                                   "*.wav;*.aif;*.aiff;*.mp3;*.m4a;*.flac;*.ogg");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this] (const juce::FileChooser& fc)
                          {
                              const auto f = fc.getResult();
                              if (f.existsAsFile()) proc.loadSong (f);
                          });
}
