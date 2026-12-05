#include "RiserDisplay.h"

namespace col = kene::col;
using kene::uiFont;
using namespace juce;

namespace
{
    constexpr float inX0 = 60.0f, inW = 1020.0f, inCy = 195.0f, inHalf = 72.0f;
    constexpr float boxTop = 113.0f, boxBot = 275.0f;
    constexpr float rCy = 335.0f, rHalf = 36.0f;
    constexpr float pps = inW / (float) kene::historySeconds;       // design pixels per second

    const Rectangle<float> inputArea (inX0 - 10.0f, 98.0f, inW + 20.0f, 190.0f);
    const Rectangle<float> riserArea (inX0, 292.0f, inW, 104.0f);
}

RiserDisplay::RiserDisplay (KeneVocalRiserAudioProcessor& p)
    : proc (p),
      selLenRaw (p.apvts.getRawParameterValue (kene::ids::sellen)),
      selEndRaw (p.apvts.getRawParameterValue (kene::ids::selend))
{
    proc.getDisplaySnapshot (snap);
    lastVersion = proc.getDisplayVersion();
}

String RiserDisplay::computeStatus (Colour& dot) const
{
    dot = col::purple;
    if (! proc.isRecordEnabled())   { dot = col::textDim; return "REC OFF"; }
    if (proc.isPlaying())           { dot = col::purpleLight; return "PLAYING"; }
    if (proc.isRendering())         { dot = col::purpleLight; return "RENDERING"; }
    if (snap.hasInput && Time::getMillisecondCounter() - proc.getLastCaptureMs() < 800)
                                    { dot = col::purpleLight; return "CAPTURED"; }
    if (proc.hasRiser())            return "READY";
    dot = col::purple.withAlpha (0.55f);
    return "ARMED";
}

void RiserDisplay::refresh()
{
    bool changed = false;
    const auto v = proc.getDisplayVersion();
    if (v != lastVersion) { proc.getDisplaySnapshot (snap); lastVersion = v; changed = true; }

    Colour dot;
    const String key = computeStatus (dot) + "|" + String (selLen(), 2) + "|" + String (selEnd(), 2) + "|"
                     + String (proc.getBpm(), 1) + "|" + String ((int) (proc.getPlaybackFraction() * 400.0f)) + "|"
                     + String ((int) hoverRiser) + "|" + String ((int) lastVersion);

    if (changed || key != lastKey) { lastKey = key; repaint(); }
}

//==============================================================================
void RiserDisplay::paint (Graphics& g)
{
    const float k = scale();
    g.addTransform (AffineTransform::scale (k));

    const Rectangle<float> area (0.0f, 0.0f, designW, designH);
    g.setGradientFill (ColourGradient (Colour (0xff0e0e12), 0.0f, 0.0f, Colour (0xff070709), 0.0f, designH, false));
    g.fillRoundedRectangle (area, 30.0f);
    g.setColour (Colour (0xff2c2b35));
    g.drawRoundedRectangle (area.reduced (1.0f), 30.0f, 2.0f);

    // ---- header ----
    Colour dot;
    const String status = computeStatus (dot);

    g.setColour (col::text);
    g.setFont (uiFont (30.0f, false, 0.14f));
    g.drawText ("REVERSE RISER", Rectangle<int> (58, 28, 520, 50), Justification::centredLeft, false);
    g.drawText (status, Rectangle<int> (640, 28, 400, 50), Justification::centredRight, false);
    g.setColour (dot.withAlpha (0.28f));
    g.fillEllipse (1077.0f - 17.0f, 53.0f - 17.0f, 34.0f, 34.0f);
    g.setColour (dot);
    g.fillEllipse (1067.0f, 43.0f, 20.0f, 20.0f);

    g.setColour (col::line);
    g.fillRect (60.0f, 89.0f, 1020.0f, 1.0f);

    g.setColour (col::textDim);
    g.setFont (uiFont (17.0f, false, 0.1f));
    g.drawText ("IN   " + String (kene::historySeconds, 2) + " s", Rectangle<int> (61, 108, 300, 26), Justification::centredLeft, false);

    // ---- input waveform + selection ----
    const float len = selLen(), end = selEnd();
    const float selR = inX0 + inW - end * pps;
    const float selL = selR - len * pps;

    g.setColour (Colour (0xff2f2e38));
    g.fillRect (inX0, inCy - 0.5f, inW, 1.0f);
    for (int s = 1; s < (int) kene::historySeconds; ++s)
        g.fillRect (inX0 + inW - (float) s * pps, boxBot - 10.0f, 1.0f, 8.0f);

    if (snap.hasInput && ! snap.inPeaks.empty())
    {
        g.setGradientFill (ColourGradient (col::purple.withAlpha (0.24f), (selL + selR) * 0.5f, inCy,
                                           col::purple.withAlpha (0.0f), selL, inCy, true));
        g.fillRect (Rectangle<float> (selL, boxTop, selR - selL, boxBot - boxTop));

        const int n = (int) snap.inPeaks.size();
        const float colW = inW / (float) n;
        for (int i = 0; i < n; ++i)
        {
            const float x = inX0 + ((float) i + 0.5f) * colW;
            const float a = jmax (0.7f, std::pow (jlimit (0.0f, 1.0f, snap.inPeaks[(size_t) i]), 0.6f) * inHalf);
            g.setColour (x >= selL && x <= selR ? col::purpleLight.withAlpha (0.95f) : Colour (0xff6c6a78));
            g.fillRect (x - colW * 0.5f, inCy - a, colW * 0.8f, a * 2.0f);
        }
    }
    else
    {
        g.setColour (col::textDim);
        g.setFont (uiFont (20.0f, false, 0.2f));
        g.drawText ("PRESS SPACE OR CAPTURE TO GRAB THE LAST " + String (len, 2) + " s",
                    Rectangle<int> (60, 160, 1020, 70), Justification::centred, false);
    }

    // selection frame + corner markers (always visible so the 0.60 s default is shown)
    g.setColour (col::purple.withAlpha (snap.hasInput ? 1.0f : 0.5f));
    g.drawRect (Rectangle<float> (selL, boxTop, selR - selL, boxBot - boxTop), 1.6f);
    for (float x : { selL, selR })
    {
        Path t1, t2;
        t1.addTriangle (x - 7.0f, 103.0f, x + 7.0f, 103.0f, x, 116.0f);
        t2.addTriangle (x - 7.0f, 285.0f, x + 7.0f, 285.0f, x, 272.0f);
        g.fillPath (t1);
        g.fillPath (t2);
    }

    g.setColour (col::line);
    g.fillRect (60.0f, 289.0f, 1020.0f, 1.0f);

    // ---- riser strip ----
    g.setColour (Colour (0xff2f2e38));
    g.fillRect (inX0, rCy - 0.5f, inW, 1.0f);

    if (! snap.riserPeaks.empty())
    {
        const int n = (int) snap.riserPeaks.size();
        const float colW = inW / (float) n;
        for (int i = 0; i < n; ++i)
        {
            const float p = jlimit (0.0f, 1.0f, snap.riserPeaks[(size_t) i]);
            const float a = jmax (0.7f, std::pow (p, 0.6f) * rHalf);
            const float x = inX0 + ((float) i + 0.5f) * colW;
            g.setColour (col::purple.withAlpha (0.16f));
            g.fillRect (x - colW * 0.5f, rCy - a - 3.0f, colW * 0.9f, a * 2.0f + 6.0f);
            g.setColour (col::purple.interpolatedWith (col::purpleLight, p));
            g.fillRect (x - colW * 0.5f, rCy - a, colW * 0.85f, a * 2.0f);
        }
        if (proc.isPlaying())
        {
            g.setColour (Colours::white.withAlpha (0.85f));
            g.fillRect (inX0 + proc.getPlaybackFraction() * inW - 1.0f, rCy - 42.0f, 2.0f, 84.0f);
        }
    }
    else
    {
        g.setColour (col::textDim);
        g.setFont (uiFont (18.0f, false, 0.2f));
        g.drawText ("THE GENERATED RISER APPEARS HERE", Rectangle<int> (60, 305, 1020, 60), Justification::centred, false);
    }

    g.setColour (hoverRiser ? col::text : col::textDim);
    g.setFont (uiFont (16.0f, false, 0.12f));
    const String bullet = String::charToString ((juce_wchar) 0x2022);
    g.drawText ("HOLD TO HEAR  " + bullet + "  DRAG OUT   " + String (snap.riserSeconds, 2) + " s",
                Rectangle<int> (500, 374, 580, 20), Justification::centredRight, false);

    g.setColour (col::line);
    g.fillRect (60.0f, 396.0f, 1020.0f, 1.0f);

    // ---- footer ----
    g.setFont (uiFont (26.0f, false, 0.14f));
    g.setColour (col::textDim);
    g.drawText ("SELECTION:", Rectangle<int> (65, 410, 190, 40), Justification::centredLeft, false);
    g.setColour (col::text);
    g.drawText (String (len, 2) + " s", Rectangle<int> (249, 410, 240, 40), Justification::centredLeft, false);

    const double bpm = proc.getBpm();
    const String bpmText = (std::abs (bpm - std::round (bpm)) > 0.05) ? String (bpm, 1) : String ((int) std::lround (bpm));
    g.drawText (bpmText + " BPM", Rectangle<int> (780, 410, 299, 40), Justification::centredRight, false);
}

//==============================================================================
void RiserDisplay::mouseDown (const MouseEvent& e)
{
    const auto d = toDesign (e);
    dragMode = Drag::none;
    dragOutStarted = false;

    if (inputArea.contains (d))
    {
        proc.beginSelectionGesture();
        gestureOpen = true;

        float len = selLen(), end = selEnd();
        const float right = inX0 + inW - end * pps, left = right - len * pps;
        const float tol = jmin (14.0f, (right - left) * 0.3f);

        if      (std::abs (d.x - left)  <= tol) dragMode = Drag::resizeLeft;
        else if (std::abs (d.x - right) <= tol) dragMode = Drag::resizeRight;
        else if (d.x > left && d.x < right)     dragMode = Drag::move;
        else
        {
            const float centre = (inX0 + inW - d.x) / pps;                 // seconds before the newest sample
            end = jlimit (0.0f, (float) kene::historySeconds - len, centre - len * 0.5f);
            proc.setSelection (len, end, false);
            dragMode = Drag::move;
        }
        startLen = len; startEnd = end; startX = d.x;
    }
    else if (riserArea.contains (d))
    {
        dragMode = Drag::riser;
        proc.startPlayback();                                               // hold to hear
    }
}

void RiserDisplay::mouseDrag (const MouseEvent& e)
{
    const auto d = toDesign (e);

    if (dragMode == Drag::riser)
    {
        if (! dragOutStarted && e.getDistanceFromDragStart() > 8)
        {
            dragOutStarted = true;
            proc.stopPlayback();
            const auto f = proc.createDragFile();
            if (f.existsAsFile())
                DragAndDropContainer::performExternalDragDropOfFiles (StringArray { f.getFullPathName() }, false, this, nullptr);
        }
        return;
    }

    if (dragMode == Drag::none) return;

    const float dt     = (d.x - startX) / pps;                              // + = later in time
    const float oldest = startEnd + startLen;                               // offset of the left edge
    const float minSel = kene::minSelection;

    switch (dragMode)
    {
        case Drag::move:
            proc.setSelection (startLen, jlimit (0.0f, (float) kene::historySeconds - startLen, startEnd - dt), false);
            break;
        case Drag::resizeLeft:
        {
            const float newOldest = jlimit (startEnd + minSel, (float) kene::historySeconds, oldest - dt);
            proc.setSelection (newOldest - startEnd, startEnd, false);
            break;
        }
        case Drag::resizeRight:
        {
            const float newEnd = jlimit (0.0f, oldest - minSel, startEnd - dt);
            proc.setSelection (oldest - newEnd, newEnd, false);
            break;
        }
        case Drag::none:
        case Drag::riser:
            break;
    }
}

void RiserDisplay::mouseUp (const MouseEvent&)
{
    if (dragMode == Drag::riser) proc.stopPlayback();
    if (gestureOpen) { proc.endSelectionGesture(); gestureOpen = false; }
    dragMode = Drag::none;
}

void RiserDisplay::mouseMove (const MouseEvent& e)
{
    const auto d = toDesign (e);
    const bool hr = riserArea.contains (d);
    if (hr != hoverRiser) { hoverRiser = hr; repaint(); }

    if (inputArea.contains (d))
    {
        const float len = selLen(), end = selEnd();
        const float right = inX0 + inW - end * pps, left = right - len * pps;
        const float tol = jmin (14.0f, (right - left) * 0.3f);
        setMouseCursor ((std::abs (d.x - left) <= tol || std::abs (d.x - right) <= tol)
                            ? MouseCursor::LeftRightResizeCursor : MouseCursor::DraggingHandCursor);
    }
    else
        setMouseCursor (hr ? MouseCursor::PointingHandCursor : MouseCursor::NormalCursor);
}

void RiserDisplay::mouseExit (const MouseEvent&)
{
    if (hoverRiser) { hoverRiser = false; repaint(); }
}
