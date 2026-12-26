// Hardware styling: aluminium faceplate, moulded knobs, lit push buttons and a recessed screen.
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace hw
{
    const juce::Colour metalHi (0xffd4d6d3), metalLo (0xffa9aca9), ink (0xff1d2022), soft (0xff4b5052),
                       cap (0xff26292c), screen (0xff07110f), grid (0xff1c3430), trace (0xff6fb8a8),
                       curve (0xffdcf77a), amber (0xffffa23a), red (0xffff5a3c);

    inline juce::Font font (float size, bool bold = false)
    {
        return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain));
    }

    inline void led (juce::Graphics& g, juce::Point<float> c, bool lit, juce::Colour colour)
    {
        if (lit) { g.setColour (colour.withAlpha (0.3f)); g.fillEllipse (juce::Rectangle<float> (13, 13).withCentre (c)); }
        g.setColour (lit ? colour : juce::Colour (0xff7a5638));
        g.fillEllipse (juce::Rectangle<float> (7, 7).withCentre (c));
        g.setColour (juce::Colours::white.withAlpha (lit ? 0.7f : 0.2f));
        g.fillEllipse (juce::Rectangle<float> (2.4f, 2.4f).withCentre (c.translated (-1.2f, -1.2f)));
    }

    inline void screw (juce::Graphics& g, float x, float y)
    {
        const juce::Rectangle<float> r (x - 7, y - 7, 14, 14);
        g.setGradientFill ({ juce::Colour (0xffe8e9e7), x - 4, y - 5, juce::Colour (0xff6d7173), x + 5, y + 6, true });
        g.fillEllipse (r);
        g.setColour (ink.withAlpha (0.7f));
        g.drawEllipse (r, 0.8f);
        g.drawLine (x - 4, y + 3, x + 4, y - 3, 1.8f);
    }

    struct Look : juce::LookAndFeel_V4
    {
        Look()
        {
            setColour (juce::Label::textColourId, ink);
            setColour (juce::Slider::textBoxTextColourId, curve);
            setColour (juce::Slider::textBoxBackgroundColourId, screen);
            setColour (juce::Slider::textBoxOutlineColourId, juce::Colour (0xff62676a));
            setColour (juce::ComboBox::textColourId, juce::Colour (0xffeceeea));
            setColour (juce::ComboBox::arrowColourId, amber);
            setColour (juce::PopupMenu::backgroundColourId, cap);
            setColour (juce::PopupMenu::highlightedBackgroundColourId, amber);
            setColour (juce::PopupMenu::highlightedTextColourId, ink);
        }

        void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float pos,
                               float start, float end, juce::Slider& s) override
        {
            const auto area = juce::Rectangle<int> (x, y, width, height).toFloat();
            const float radius = juce::jmin (area.getWidth(), area.getHeight()) * 0.5f - 7.0f;
            const auto c = area.getCentre();
            const float angle = start + pos * (end - start);
            const float alpha = s.isEnabled() ? 1.0f : 0.35f;

            // printed scale
            for (int i = 0; i <= 10; ++i)
            {
                const float a = start + (float) i / 10.0f * (end - start);
                g.setColour (ink.withAlpha (0.75f * alpha));
                g.drawLine ({ c.getPointOnCircumference (radius + 2.5f, a), c.getPointOnCircumference (radius + (i % 5 == 0 ? 7.0f : 5.0f), a) }, 1.1f);
            }
            const auto body = juce::Rectangle<float> (radius * 2, radius * 2).withCentre (c);
            g.setColour (juce::Colours::black.withAlpha (0.35f * alpha));
            g.fillEllipse (body.translated (2.0f, 4.0f));
            g.setGradientFill ({ juce::Colour (0xff4a4e52).withAlpha (alpha), c.x, body.getY(), juce::Colour (0xff101113).withAlpha (alpha), c.x, body.getBottom(), false });
            g.fillEllipse (body);

            // grip ridges
            const int ridges = juce::roundToInt (radius * 1.1f);
            g.setColour (juce::Colours::white.withAlpha (0.13f * alpha));
            for (int i = 0; i < ridges; ++i)
            {
                const float a = angle + juce::MathConstants<float>::twoPi * (float) i / (float) ridges;
                g.drawLine ({ c.getPointOnCircumference (radius * 0.82f, a), c.getPointOnCircumference (radius * 0.97f, a) }, 1.2f);
            }
            const auto top = body.reduced (radius * 0.22f);
            g.setGradientFill ({ juce::Colour (0xff3b3f43).withAlpha (alpha), top.getX(), top.getY(), juce::Colour (0xff1b1d20).withAlpha (alpha), top.getRight(), top.getBottom(), false });
            g.fillEllipse (top);
            g.setColour (juce::Colour (0xfff2f3ef).withAlpha (alpha));
            g.drawLine ({ c.getPointOnCircumference (radius * 0.3f, angle), c.getPointOnCircumference (radius * 0.92f, angle) }, juce::jmax (2.5f, radius * 0.08f));
        }

        void key (juce::Graphics& g, juce::Rectangle<float> r, bool down)
        {
            g.setColour (juce::Colours::black.withAlpha (0.3f));
            g.fillRoundedRectangle (r.translated (0, 2), 4);
            auto face = down ? r.translated (0, 1) : r;
            g.setGradientFill ({ juce::Colour (down ? 0xff202326 : 0xff44484c), 0, face.getY(), juce::Colour (down ? 0xff2b2f32 : 0xff24272a), 0, face.getBottom(), false });
            g.fillRoundedRectangle (face, 4);
        }

        void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override
        {
            const auto r = b.getLocalBounds().toFloat().reduced (1, 2);
            key (g, r, down || b.getToggleState());
            if (b.getToggleState())
            {
                g.setColour (b.findColour (juce::TextButton::buttonOnColourId));
                g.fillRoundedRectangle (r.withHeight (3).reduced (8, 0).translated (0, r.getHeight() - 4), 1.5f);
            }
            if (over) { g.setColour (juce::Colours::white.withAlpha (0.07f)); g.fillRoundedRectangle (r, 4); }
        }

        void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool) override
        {
            g.setColour (juce::Colour (0xffeceeea).withAlpha (b.isEnabled() ? 1.0f : 0.35f));
            g.setFont (font (13.0f));
            g.drawText (b.getButtonText(), b.getLocalBounds(), juce::Justification::centred);
        }

        void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool down) override
        {
            const auto r = b.getLocalBounds().toFloat().reduced (1, 2);
            key (g, r, down || b.getToggleState());
            if (over) { g.setColour (juce::Colours::white.withAlpha (0.07f)); g.fillRoundedRectangle (r, 4); }
            led (g, { r.getX() + 11, r.getCentreY() }, b.getToggleState(), b.getButtonText() == "Bypass" ? red : amber);
            g.setColour (juce::Colour (0xffeceeea));
            g.setFont (font (12.5f));
            g.drawText (b.getButtonText(), r.withTrimmedLeft (20).toNearestInt(), juce::Justification::centred);
        }

        void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox&) override
        {
            const auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (1, 2);
            key (g, r, false);
            juce::Path arrow;
            arrow.addTriangle (r.getRight() - 15, r.getCentreY() - 2, r.getRight() - 7, r.getCentreY() - 2, r.getRight() - 11, r.getCentreY() + 3);
            g.setColour (amber);
            g.fillPath (arrow);
        }

        juce::Font getComboBoxFont (juce::ComboBox&) override { return font (13.0f); }
    };
}
