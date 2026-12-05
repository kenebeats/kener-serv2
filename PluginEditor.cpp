#include "PluginEditor.h"

namespace col = kene::col;
using kene::uiFont;
using namespace juce;

namespace { const float selectionPresets[] = { 0.30f, 0.60f, 1.00f, 2.00f, 4.00f }; }

KeneVocalRiserAudioProcessorEditor::KeneVocalRiserAudioProcessorEditor (KeneVocalRiserAudioProcessor& p)
    : AudioProcessorEditor (&p), proc (p), display (p),
      recBtn     ("rec",     "REC",     kene::KeneButton::Icon::led),
      manualBtn  ("manual",  "MANUAL",  kene::KeneButton::Icon::none),
      onPlayBtn  ("onplay",  "ON PLAY", kene::KeneButton::Icon::led),
      captureBtn ("capture", "CAPTURE", kene::KeneButton::Icon::none),
      playBtn    ("play",    "PLAY",    kene::KeneButton::Icon::play),
      dragBtn    ("drag",    "DRAG",    kene::KeneButton::Icon::folder),
      optionsBtn ("options", "OPTIONS", kene::KeneButton::Icon::gear),
      swellAtt (p.apvts, kene::ids::swell, swellKnob),
      spaceAtt (p.apvts, kene::ids::space, spaceKnob),
      recAtt   (*p.apvts.getParameter (kene::ids::rec), recBtn),
      modeAtt  (*p.apvts.getParameter (kene::ids::mode), [this] (float v) { updateModeButtons (v); })
{
    setLookAndFeel (&lnf);
    setWantsKeyboardFocus (true);
    addMouseListener (this, true);

    addAndMakeVisible (display);

    // ---- knobs ----
    for (auto* k : { &swellKnob, &spaceKnob })
    {
        k->setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
        k->setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
        k->setRotaryParameters (1.25f * MathConstants<float>::pi, 2.75f * MathConstants<float>::pi, true);
        k->setWantsKeyboardFocus (false);
        k->setMouseDragSensitivity (180);
        addAndMakeVisible (*k);
    }
    swellKnob.setDoubleClickReturnValue (true, 2.0);
    spaceKnob.setDoubleClickReturnValue (true, 70.0);
    swellKnob.setTooltip ("SWELL: total riser length in bars (tempo-synced to the host BPM)");
    spaceKnob.setTooltip ("SPACE: amount of reverse reverb");

    auto updateTexts = [this]
    {
        auto* sp = proc.apvts.getParameter (kene::ids::swell);
        auto* ap = proc.apvts.getParameter (kene::ids::space);
        swellText = sp->getText (sp->convertTo0to1 ((float) swellKnob.getValue()), 0);
        spaceText = ap->getText (ap->convertTo0to1 ((float) spaceKnob.getValue()), 0);
        repaint();
    };
    swellKnob.onValueChange = updateTexts;
    spaceKnob.onValueChange = updateTexts;
    updateTexts();

    // ---- buttons ----
    recBtn.setClickingTogglesState (true);          // toggled + stored through recAtt
    recBtn.setTooltip ("REC: keep recording the input into the circular buffer (off = SPACE/CAPTURE disabled)");

    manualBtn.setTooltip ("MANUAL: the riser only plays when you press PLAY or hold the riser preview");
    onPlayBtn.setTooltip ("ON PLAY: the riser also starts automatically when the host transport starts");
    manualBtn.onClick = [this] { modeAtt.setValueAsCompleteGesture (0.0f); };
    onPlayBtn.onClick = [this] { modeAtt.setValueAsCompleteGesture (1.0f); };
    modeAtt.sendInitialUpdate();

    captureBtn.setAccent (true);
    captureBtn.onClick = [this] { proc.requestCaptureUi(); };

    playBtn.onClick = [this] { if (proc.isPlaying()) proc.stopPlayback(); else proc.startPlayback(); };

    dragBtn.onClick = [this] { exportDialog(); };
    dragBtn.onDragOut = [this]
    {
        proc.stopPlayback();
        const auto f = proc.createDragFile();
        if (f.existsAsFile())
            DragAndDropContainer::performExternalDragDropOfFiles (StringArray { f.getFullPathName() }, false, &dragBtn, nullptr);
    };

    optionsBtn.onClick = [this] { showOptionsMenu(); };

    for (auto* b : { (Component*) &recBtn, (Component*) &manualBtn, (Component*) &onPlayBtn, (Component*) &captureBtn,
                     (Component*) &playBtn, (Component*) &dragBtn, (Component*) &optionsBtn })
        addAndMakeVisible (b);

    setResizable (true, true);
    setResizeLimits (480, 480, 1254, 1254);
    getConstrainer()->setFixedAspectRatio (1.0);
    setSize (760, 760);

    updateEnabledStates();
    startTimerHz (30);
}

KeneVocalRiserAudioProcessorEditor::~KeneVocalRiserAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

//==============================================================================
void KeneVocalRiserAudioProcessorEditor::updateModeButtons (float v)
{
    const bool onPlay = v >= 0.5f;
    manualBtn.setToggleState (! onPlay, dontSendNotification);
    onPlayBtn.setToggleState (onPlay,   dontSendNotification);
}

// PLAY / DRAG only make sense once a riser exists, CAPTURE only while REC is on.
// Disabled buttons are dimmed and explain themselves in their tooltip instead of silently doing nothing.
void KeneVocalRiserAudioProcessorEditor::updateEnabledStates()
{
    const bool has = proc.hasRiser(), rec = proc.isRecordEnabled();
    if (enabledInitialised && has == lastHasRiser && rec == lastRecOn) return;
    enabledInitialised = true; lastHasRiser = has; lastRecOn = rec;

    playBtn.setEnabled (has);
    dragBtn.setEnabled (has);
    captureBtn.setEnabled (rec);
    playBtn.setAlpha (has ? 1.0f : 0.45f);
    dragBtn.setAlpha (has ? 1.0f : 0.45f);
    captureBtn.setAlpha (rec ? 1.0f : 0.45f);

    playBtn.setTooltip (has ? "Play the generated riser through the plugin output"
                            : "Nothing to play yet - press SPACE or CAPTURE first");
    dragBtn.setTooltip (has ? "Drag into your DAW or a folder to drop the riser as a WAV. Click to export."
                            : "Nothing to export yet - press SPACE or CAPTURE first");
    captureBtn.setTooltip (rec ? "Capture the audio that just played (same as SPACE). Use this if the host blocks the keyboard."
                               : "REC is off - switch REC on to capture");
}

void KeneVocalRiserAudioProcessorEditor::timerCallback()
{
    updateEnabledStates();
    playBtn.setToggleState (proc.isPlaying(), dontSendNotification);
    captureBtn.setToggleState (Time::getMillisecondCounter() - proc.getLastCaptureMs() < 250, dontSendNotification);
    display.refresh();
}

bool KeneVocalRiserAudioProcessorEditor::keyPressed (const KeyPress& k)
{
    if (k == KeyPress::spaceKey)
    {
        proc.requestCaptureUi();          // ignores OS key-repeat while SPACE is held
        return true;
    }
    return false;
}

void KeneVocalRiserAudioProcessorEditor::mouseEnter (const MouseEvent&)
{
    if (! hasKeyboardFocus (true))
        grabKeyboardFocus();
}

//==============================================================================
void KeneVocalRiserAudioProcessorEditor::showOptionsMenu()
{
    const float curLen = proc.apvts.getRawParameterValue (kene::ids::sellen)->load();
    const bool  norm   = proc.apvts.getRawParameterValue (kene::ids::normalize)->load() > 0.5f;

    PopupMenu lens;
    for (int i = 0; i < 5; ++i)
        lens.addItem (100 + i, String (selectionPresets[i], 2) + " s", true, std::abs (curLen - selectionPresets[i]) < 0.006f);

    PopupMenu menu;
    menu.addItem (1, "Capture now   (Space)", proc.isRecordEnabled());
    menu.addSeparator();
    menu.addSubMenu ("Selection length", lens);
    menu.addItem (2, "Normalize riser to -1 dBFS", true, norm);
    menu.addSeparator();
    menu.addItem (3, "Export WAV...", proc.hasRiser());

    SafePointer<KeneVocalRiserAudioProcessorEditor> safe (this);
    menu.showMenuAsync (PopupMenu::Options().withTargetComponent (&optionsBtn),
                        [safe] (int r) { if (safe != nullptr && r != 0) safe->handleMenu (r); });
}

void KeneVocalRiserAudioProcessorEditor::handleMenu (int r)
{
    if (r == 1) { proc.requestCaptureUi(); }
    else if (r == 2)
    {
        auto* p = proc.apvts.getParameter (kene::ids::normalize);
        const bool now = p->getValue() > 0.5f;
        p->beginChangeGesture();
        p->setValueNotifyingHost (now ? 0.0f : 1.0f);
        p->endChangeGesture();
    }
    else if (r == 3) { exportDialog(); }
    else if (r >= 100 && r < 105)
    {
        const float end = proc.apvts.getRawParameterValue (kene::ids::selend)->load();
        proc.setSelection (selectionPresets[r - 100], end, true);
    }
}

void KeneVocalRiserAudioProcessorEditor::exportDialog()
{
    if (! proc.hasRiser()) return;

    chooser = std::make_unique<FileChooser> ("Export riser as WAV",
                File::getSpecialLocation (File::userMusicDirectory).getChildFile ("KENE_Riser.wav"), "*.wav");

    const auto chooserFlags = FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles
                     | FileBrowserComponent::warnAboutOverwriting;

    chooser->launchAsync (chooserFlags, [&p = proc] (const FileChooser& fc)
    {
        auto f = fc.getResult();
        if (f == File()) return;
        f = f.withFileExtension ("wav");
        if (! p.exportWav (f))
            AlertWindow::showAsync (MessageBoxOptions().withIconType (MessageBoxIconType::WarningIcon)
                                                       .withTitle ("Export failed")
                                                       .withMessage ("Could not write " + f.getFullPathName())
                                                       .withButton ("OK"), nullptr);
    });
}

//==============================================================================
void KeneVocalRiserAudioProcessorEditor::paint (Graphics& g)
{
    g.fillAll (Colour (0xff08080a));
    g.addTransform (AffineTransform::scale (uiScale()));

    const Rectangle<float> panel (6.0f, 6.0f, 1242.0f, 1242.0f);
    g.setGradientFill (ColourGradient (Colour (0xff1d1c22), 0.0f, 0.0f, Colour (0xff111114), 0.0f, 1254.0f, false));
    g.fillRoundedRectangle (panel, 70.0f);
    for (int i = 0; i < 6; ++i)
    {
        g.setColour (col::purple.withAlpha (0.30f - (float) i * 0.045f));
        g.drawRoundedRectangle (panel.reduced ((float) i * 2.5f), 70.0f - (float) i * 2.5f, 2.5f);
    }

    // ---- header ----
    g.setGradientFill (ColourGradient (Colour (0xfff2f2f7), 0.0f, 55.0f, Colour (0xff6d6d79), 0.0f, 125.0f, false));
    g.setFont (uiFont (92.0f, true, 0.0f, true));
    g.drawText ("KENE", Rectangle<int> (100, 38, 300, 95), Justification::centredLeft, false);

    g.setColour (Colour (0xff3a3844));
    g.fillRect (409.0f, 55.0f, 2.0f, 65.0f);

    g.setColour (col::textDim);
    g.setFont (uiFont (32.0f, false, 0.7f));
    g.drawText ("VOCAL RISER", Rectangle<int> (455, 58, 700, 58), Justification::centredLeft, false);

    // ---- knob labels ----
    g.setColour (col::text);
    g.setFont (uiFont (26.0f, true, 0.18f));
    g.drawText ("SWELL", Rectangle<int> (320, 660, 200, 44), Justification::centred, false);
    g.drawText ("SPACE", Rectangle<int> (752, 660, 200, 44), Justification::centred, false);

    g.setFont (uiFont (30.0f, false, 0.05f));
    g.drawText (swellText, Rectangle<int> (320, 900, 200, 50), Justification::centred, false);
    g.drawText (spaceText, Rectangle<int> (752, 900, 200, 50), Justification::centred, false);

    g.setColour (col::textDim);
    g.setFont (uiFont (17.0f, false, 0.2f));
    g.drawText ("OR PRESS SPACE", Rectangle<int> (527, 850, 200, 26), Justification::centred, false);

    // ---- divider ----
    ColourGradient gr (Colours::transparentBlack, 85.0f, 0.0f, Colours::transparentBlack, 1170.0f, 0.0f, false);
    gr.addColour (0.5, col::purple.withAlpha (0.4f));
    g.setGradientFill (gr);
    g.fillRect (85.0f, 972.0f, 1085.0f, 2.0f);

    // ---- footer ----
    g.setColour (col::purple.withAlpha (0.55f));
    g.fillRect (100.0f, 1154.0f, 470.0f, 2.0f);
    g.fillRect (685.0f, 1154.0f, 470.0f, 2.0f);

    Path crown;
    crown.startNewSubPath (-26.0f, 10.0f);
    crown.lineTo (-31.0f, -12.0f);
    crown.lineTo (-14.0f, -2.0f);
    crown.lineTo (0.0f, -18.0f);
    crown.lineTo (14.0f, -2.0f);
    crown.lineTo (31.0f, -12.0f);
    crown.lineTo (26.0f, 10.0f);
    crown.closeSubPath();
    crown.addRectangle (-26.0f, 14.0f, 52.0f, 3.0f);
    crown.applyTransform (AffineTransform::translation (627.0f, 1148.0f));
    g.setColour (col::purple);
    g.strokePath (crown, PathStrokeType (2.5f));

    g.setColour (col::textDim);
    g.setFont (uiFont (22.0f, false, 0.9f));
    g.drawText ("KENE AUDIO", Rectangle<int> (427, 1175, 400, 38), Justification::centred, false);
}

void KeneVocalRiserAudioProcessorEditor::resized()
{
    const float s = uiScale();
    auto R = [s] (float x, float y, float w, float h)
    {
        return Rectangle<int> ((int) std::round (x * s), (int) std::round (y * s),
                               (int) std::round (w * s), (int) std::round (h * s));
    };

    display.setBounds    (R (62, 162, 1138, 475));
    swellKnob.setBounds  (R (325, 710, 190, 190));
    spaceKnob.setBounds  (R (757, 710, 190, 190));
    captureBtn.setBounds (R (535, 765, 184, 82));

    recBtn.setBounds     (R (62,   1000, 170, 94));
    manualBtn.setBounds  (R (252,  1000, 162, 94));
    onPlayBtn.setBounds  (R (434,  1000, 156, 94));
    playBtn.setBounds    (R (608,  1000, 180, 94));
    dragBtn.setBounds    (R (808,  1000, 177, 94));
    optionsBtn.setBounds (R (1004, 1000, 189, 94));
}
