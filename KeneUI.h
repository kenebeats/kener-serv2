#pragma once
#include "Common.h"
#include <functional>

namespace kene
{
namespace col
{
    inline const juce::Colour purple      { 0xff8b5cf6 };
    inline const juce::Colour purpleLight { 0xffb79cff };
    inline const juce::Colour text        { 0xffbdb7da };
    inline const juce::Colour textDim     { 0xff77728f };
    inline const juce::Colour line        { 0xff25242d };
}

// The first of these that actually exists on the machine is used; otherwise the system default sans-serif.
// (Never ask JUCE for a typeface that is not installed - an unresolved typeface is a null-pointer risk.)
inline const juce::String& uiTypefaceName()
{
    static const juce::String name = []
    {
        const auto installed = juce::Font::findAllTypefaceNames();
        for (auto* wanted : { "Bahnschrift", "Segoe UI", "Arial", "DejaVu Sans", "Inter" })
            if (installed.contains (wanted))
                return juce::String (wanted);
        return juce::Font::getDefaultSansSerifFontName();
    }();
    return name;
}

inline juce::Font uiFont (float h, bool bold = false, float kerning = 0.0f, bool italic = false)
{
    juce::FontOptions o (uiTypefaceName(), h, juce::Font::plain);
    if (bold && italic) o = o.withStyle ("Bold Italic");
    else if (bold)      o = o.withStyle ("Bold");
    else if (italic)    o = o.withStyle ("Italic");
    juce::Font f (o);
    f.setExtraKerningFactor (kerning);
    return f;
}

//==============================================================================
class KnobLookAndFeel : public juce::LookAndFeel_V4
{
public:
    KnobLookAndFeel()
    {
        setColour (juce::PopupMenu::backgroundColourId,            juce::Colour (0xff17161c));
        setColour (juce::PopupMenu::textColourId,                  col::text);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, juce::Colour (0xff3b2d6b));
        setColour (juce::PopupMenu::highlightedTextColourId,       juce::Colours::white);
        setColour (juce::TooltipWindow::backgroundColourId,        juce::Colour (0xff17161c));
        setColour (juce::TooltipWindow::textColourId,              col::text);
        setColour (juce::TooltipWindow::outlineColourId,           col::purple);
        setColour (juce::AlertWindow::backgroundColourId,          juce::Colour (0xff17161c));
        setColour (juce::AlertWindow::textColourId,                col::text);
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override
    {
        using namespace juce;
        auto b = Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (4.0f);
        const float d = jmin (b.getWidth(), b.getHeight());
        const auto  c = b.getCentre();
        const float outerR = d * 0.5f;

        g.setColour (Colour (0xff0b0b0e));
        g.fillEllipse (c.x - outerR, c.y - outerR, outerR * 2.0f, outerR * 2.0f);

        const float arcR = outerR * 0.86f, thick = outerR * 0.11f;
        const float angle = startAngle + pos * (endAngle - startAngle);

        Path track;
        track.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, startAngle, endAngle, true);
        g.setColour (Colour (0xff25222f));
        g.strokePath (track, PathStrokeType (thick, PathStrokeType::curved, PathStrokeType::rounded));

        Path val;
        val.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, startAngle, jmax (startAngle + 0.001f, angle), true);
        for (int i = 3; i >= 1; --i)
        {
            g.setColour (col::purple.withAlpha (0.07f * (float) (4 - i)));
            g.strokePath (val, PathStrokeType (thick + (float) i * 3.5f, PathStrokeType::curved, PathStrokeType::rounded));
        }
        g.setColour (col::purple);
        g.strokePath (val, PathStrokeType (thick, PathStrokeType::curved, PathStrokeType::rounded));

        const float capR = outerR * 0.66f;
        g.setGradientFill (ColourGradient (Colour (0xff2c2b33), c.x - capR * 0.5f, c.y - capR * 0.7f,
                                           Colour (0xff0e0e11), c.x + capR * 0.5f, c.y + capR * 0.8f, false));
        g.fillEllipse (c.x - capR, c.y - capR, capR * 2.0f, capR * 2.0f);
        g.setColour (Colour (0xff3a3844));
        g.drawEllipse (c.x - capR, c.y - capR, capR * 2.0f, capR * 2.0f, 1.5f);

        Path ptr;
        const float pw = capR * 0.07f;
        ptr.addRoundedRectangle (-pw * 0.5f, -capR * 0.88f, pw, capR * 0.42f, pw * 0.5f);
        ptr.applyTransform (AffineTransform::rotation (angle).translated (c.x, c.y));
        g.setColour (Colours::white);
        g.fillPath (ptr);
    }
};

//==============================================================================
class KeneButton : public juce::Button
{
public:
    enum class Icon { none, led, play, folder, gear };

    KeneButton (const juce::String& name, const juce::String& buttonText, Icon i)
        : juce::Button (name), label (buttonText), icon (i)
    {
        setWantsKeyboardFocus (false);     // otherwise SPACE would "click" the focused button
    }

    void setAccent (bool a) { accent = a; repaint(); }

    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        using namespace juce;
        const float h = (float) getHeight();
        auto b = getLocalBounds().toFloat().reduced (jmax (4.0f, h * 0.07f));
        const float r = b.getHeight() * 0.2f;
        const bool on = getToggleState();

        g.setColour (Colours::black.withAlpha (0.55f));
        g.fillRoundedRectangle (b.translated (0.0f, 2.0f), r);

        Colour top, bot;
        if (accent)   { top = Colour (0xffa078ff); bot = Colour (0xff6a3fd6); }
        else if (on)  { top = Colour (0xff2b2247); bot = Colour (0xff191330); }
        else          { top = Colour (0xff201f26); bot = Colour (0xff131317); }
        if (down) { top = top.darker (0.25f); bot = bot.darker (0.25f); }

        g.setGradientFill (ColourGradient (top, 0.0f, b.getY(), bot, 0.0f, b.getBottom(), false));
        g.fillRoundedRectangle (b, r);

        if (on || accent)
            for (int i = 1; i <= 3; ++i)
            {
                g.setColour (col::purple.withAlpha (0.11f));
                g.drawRoundedRectangle (b.expanded ((float) i * 1.4f), r + (float) i * 1.4f, 2.0f);
            }

        g.setColour (accent ? col::purpleLight : on ? col::purple : over ? Colour (0xff403d4d) : Colour (0xff0a0a0d));
        g.drawRoundedRectangle (b, r, on || accent ? 2.0f : 1.5f);

        auto content = b;
        juce::Point<float> ic;
        if (icon != Icon::none)
        {
            auto iconArea = content.removeFromLeft (h * 0.72f);
            ic = iconArea.getCentre().translated (h * 0.05f, 0.0f);
        }

        const Colour tc = (on || accent || over) ? Colours::white : col::text;
        drawIcon (g, ic, h, on, tc);

        // Fit the label into the free width whatever typeface is installed (no clipped "ON PLAY" -> "ON")
        auto font = uiFont (h * 0.30f, on || accent, 0.08f);
        GlyphArrangement ga;
        ga.addLineOfText (font, label, 0.0f, 0.0f);
        const float textW = ga.getBoundingBox (0, -1, true).getWidth();
        const float avail = content.getWidth() - h * 0.10f;
        if (textW > avail && textW > 0.0f)
            font = uiFont (h * 0.30f * avail / textW, on || accent, 0.08f);

        g.setColour (tc);
        g.setFont (font);
        g.drawText (label, content.toNearestInt(), Justification::centred, false);
    }

private:
    void drawIcon (juce::Graphics& g, juce::Point<float> c, float h, bool on, juce::Colour tc) const
    {
        using namespace juce;
        switch (icon)
        {
            case Icon::none: break;

            case Icon::led:
            {
                const float rad = h * 0.10f;
                if (on)
                {
                    g.setColour (col::purple.withAlpha (0.28f));
                    g.fillEllipse (c.x - rad * 2.2f, c.y - rad * 2.2f, rad * 4.4f, rad * 4.4f);
                }
                g.setColour (on ? col::purpleLight : col::purple.withAlpha (0.55f));
                g.fillEllipse (c.x - rad, c.y - rad, rad * 2.0f, rad * 2.0f);
                break;
            }

            case Icon::play:
            {
                const float s = h * 0.27f;
                Path t;
                t.addTriangle (c.x - s * 0.5f, c.y - s * 0.62f, c.x - s * 0.5f, c.y + s * 0.62f, c.x + s * 0.72f, c.y);
                g.setColour (on ? col::purpleLight : tc);
                g.fillPath (t);
                break;
            }

            case Icon::folder:
            {
                const float w = h * 0.40f, hh = h * 0.30f, x = c.x - w * 0.5f, y = c.y - hh * 0.5f;
                Path p;
                p.startNewSubPath (x, y);
                p.lineTo (x + w * 0.40f, y);
                p.lineTo (x + w * 0.52f, y + hh * 0.22f);
                p.lineTo (x + w, y + hh * 0.22f);
                p.lineTo (x + w, y + hh);
                p.lineTo (x, y + hh);
                p.closeSubPath();
                g.setColour (tc);
                g.strokePath (p, PathStrokeType (jmax (1.5f, h * 0.045f)));
                break;
            }

            case Icon::gear:
            {
                const float r = h * 0.16f;
                g.setColour (tc);
                g.drawEllipse (c.x - r * 0.75f, c.y - r * 0.75f, r * 1.5f, r * 1.5f, r * 0.5f);
                for (int i = 0; i < 8; ++i)
                {
                    Path t;
                    t.addRoundedRectangle (-r * 0.2f, -r * 1.25f, r * 0.4f, r * 0.55f, 1.0f);
                    t.applyTransform (AffineTransform::rotation ((float) i * MathConstants<float>::twoPi / 8.0f).translated (c.x, c.y));
                    g.fillPath (t);
                }
                break;
            }
        }
    }

    juce::String label;
    Icon icon;
    bool accent = false;
};

// DRAG button: a plain click opens the export dialog, dragging starts a real OS file drag of the WAV.
class DragButton : public KeneButton
{
public:
    using KeneButton::KeneButton;
    std::function<void()> onDragOut;

    void mouseDrag (const juce::MouseEvent& e) override
    {
        KeneButton::mouseDrag (e);
        if (! started && isEnabled() && e.getDistanceFromDragStart() > 6 && onDragOut != nullptr)
        {
            started = true;
            onDragOut();
        }
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        const bool wasDrag = started;
        started = false;
        if (wasDrag) { setState (buttonNormal); return; }     // no click after a drag
        KeneButton::mouseUp (e);
    }
private:
    bool started = false;
};
}
