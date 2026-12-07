#include "PluginEditor.h"
#include <BinaryData.h>
#include <cmath>

namespace {
constexpr float pi = juce::MathConstants<float>::pi;
constexpr int contentShift = 56;
constexpr int collapsedHeight = 552 + contentShift;
constexpr int expandedHeight = 760 + contentShift;
constexpr int minimumWidth = 700, maximumWidth = 2000;
// Editor refreshes per second; a trigger flash lasts 200 ms and the detector peak holds for 1 s.
constexpr int refreshHz = 30, flashLength = refreshHz / 5, holdLength = refreshHz;

void drawText(juce::Graphics& g, const juce::String& value, juce::Rectangle<float> bounds, float size, juce::Colour colour,
    juce::Justification alignment = juce::Justification::centred, bool bold = true) {
    g.setColour(colour);
    g.setFont(juce::FontOptions(size, bold ? juce::Font::bold : juce::Font::plain));
    g.drawText(value, bounds, alignment, false);
}

void glow(juce::Graphics& g, juce::Rectangle<float> bounds, juce::Colour colour) {
    const juce::Graphics::ScopedSaveState saved(g);
    const auto centre = bounds.getCentre();
    const float radius = bounds.getWidth() * 0.5f;
    g.addTransform(juce::AffineTransform::scale(1, bounds.getHeight() / bounds.getWidth(), centre.x, centre.y));
    g.setGradientFill(juce::ColourGradient(colour, centre, colour.withAlpha(0.0f), centre.translated(radius, 0), true));
    g.fillEllipse(centre.x - radius, centre.y - radius, radius * 2, radius * 2);
}

// Draws a disabled control at the inactive alpha.
class DisabledDimmer {
public:
    DisabledDimmer(juce::Graphics& graphics, const juce::Component& control) : g(graphics), dimmed(!control.isEnabled()) {
        if(dimmed) g.beginTransparencyLayer(look::inactiveAlpha);
    }
    ~DisabledDimmer() { if(dimmed) g.endTransparencyLayer(); }
private:
    juce::Graphics& g;
    const bool dimmed;
};

juce::Path curvePath(int curve, juce::Rectangle<float> area, int points) {
    juce::Path path;
    for(int i = 0; i <= points; ++i) {
        const double x = static_cast<double>(i) / points;
        const float px = area.getX() + static_cast<float>(x) * area.getWidth();
        const float py = area.getBottom() - static_cast<float>(duck::curveValue(curve, x)) * area.getHeight();
        if(i == 0) path.startNewSubPath(px, py); else path.lineTo(px, py);
    }
    path.lineTo(area.getRight(), area.getBottom() - static_cast<float>(duck::curveValue(curve, 0)) * area.getHeight());
    return path;
}

int triggerModeIndex(const DuckerProcessor& owner) {
    return juce::roundToInt(owner.midiCc.valueFor("trigger"));
}

void drawPadlockBadge(juce::Graphics& g, juce::Rectangle<float> badge, float alpha) {
    g.setColour(look::ink.withAlpha(0.82f * alpha));
    g.fillRoundedRectangle(badge, 3.0f);
    g.setColour(look::yellow.withAlpha(alpha));
    const float cx = badge.getCentreX(), cy = badge.getY() + 5.0f;
    juce::Path shackle;
    shackle.addCentredArc(cx, cy, 2.2f, 2.4f, 0.0f, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, true);
    g.strokePath(shackle, juce::PathStrokeType(1.3f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    const juce::Rectangle<float> body {cx - 3.2f, cy, 6.4f, 5.0f};
    g.fillRoundedRectangle(body, 1.2f);
    g.setColour(look::ink.withAlpha(alpha));
    g.fillEllipse(cx - 0.8f, body.getCentreY() - 0.8f, 1.6f, 1.6f);
}

void showParamLockMenu(DuckerProcessor& owner, juce::Component& target, const juce::String& paramId, std::function<void()> onDone) {
    auto* param = owner.parameters.getParameter(paramId);
    if(param == nullptr) return;
    const bool locked = owner.isParamLocked(paramId);
    juce::PopupMenu menu;
    menu.addItem(1, juce::String(locked ? "Unlock " : "Lock ") + param->getName(64));
    if(owner.hasLockedParams()) menu.addItem(2, "Unlock all parameters");
    juce::PopupMenu cc;
    owner.midiCc.addMenuItems(cc, paramId);
    menu.addSubMenu("MIDI CC", cc);
    juce::PopupMenu valueMenu;
    std::vector<float> valueItems;
    owner.midiCc.addValueMenuItems(valueMenu, paramId, valueItems);
    menu.addSubMenu("Value", valueMenu);
    juce::Component::SafePointer<juce::Component> safeTarget(&target);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(target),
        [&owner, safeTarget, paramId, locked, values = std::move(valueItems), callback = std::move(onDone)](int result) {
        if(safeTarget == nullptr || result == 0) return;
        if(result == 1) owner.setParamLocked(paramId, !locked);
        if(result == 2) owner.unlockAllParams();
        if(result != 1 && result != 2 && !owner.midiCc.applyMenuItem(paramId, result))
            owner.midiCc.applyValueMenuItem(paramId, result, values);
        if(callback) callback();
    });
}
}

DuckLookAndFeel::DuckLookAndFeel(DuckerProcessor& p) : owner(p) {
    setColour(juce::ComboBox::backgroundColourId, look::panel);
    setColour(juce::ComboBox::textColourId, look::paper);
    setColour(juce::ComboBox::outlineColourId, juce::Colours::transparentBlack);
    setColour(juce::ComboBox::arrowColourId, look::mint);
    setColour(juce::PopupMenu::backgroundColourId, look::panel);
    setColour(juce::PopupMenu::textColourId, look::paper);
    setColour(juce::PopupMenu::highlightedBackgroundColourId, look::mint);
    setColour(juce::PopupMenu::highlightedTextColourId, look::ink);
    setColour(juce::TooltipWindow::backgroundColourId, look::panel);
    setColour(juce::TooltipWindow::textColourId, look::paper);
    setColour(juce::AlertWindow::backgroundColourId, look::panel);
    setColour(juce::AlertWindow::textColourId, look::paper);
    setColour(juce::TextButton::buttonColourId, look::panel);
}

void DuckLookAndFeel::drawComboBox(juce::Graphics& g, int width, int height, bool, int, int, int, int, juce::ComboBox& box) {
    const DisabledDimmer dimmer(g, box);
    const juce::Rectangle<float> bounds {0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height)};
    const float corner = bounds.getHeight() * 0.25f;
    g.setColour(look::panel);
    g.fillRoundedRectangle(bounds, corner);
    g.setColour(look::muted.withAlpha(0.28f));
    g.drawRoundedRectangle(bounds.reduced(0.5f), corner, 1.0f);

    const float arrowX = bounds.getRight() - bounds.getHeight() * 0.55f;
    const float arrowY = bounds.getCentreY();
    const float arrowSize = bounds.getHeight() * 0.14f;
    juce::Path arrow;
    arrow.startNewSubPath(arrowX - arrowSize, arrowY - arrowSize * 0.5f);
    arrow.lineTo(arrowX, arrowY + arrowSize * 0.6f);
    arrow.lineTo(arrowX + arrowSize, arrowY - arrowSize * 0.5f);
    g.setColour(box.isEnabled() ? look::mint : look::muted.withAlpha(0.4f));
    g.strokePath(arrow, juce::PathStrokeType(1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void DuckLookAndFeel::drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height, float value, float start, float end, juce::Slider& slider) {
    const DisabledDimmer dimmer(g, slider);
    if(slider.getComponentID() != "mix") {
        const float s = static_cast<float>(height) / 104.0f;
        const juce::Point<float> centre {static_cast<float>(x) + static_cast<float>(width) * 0.5f, static_cast<float>(y) + 28.5f * s};
        const float radius = 23.0f * s;
        const float angle = start + value * (end - start);
        const float origin = slider.getMinimum() < 0 ? start + (end - start) * static_cast<float>(slider.valueToProportionOfLength(0)) : start;
        juce::Path track, arc;
        track.addCentredArc(centre.x, centre.y, radius, radius, 0, start, end, true);
        arc.addCentredArc(centre.x, centre.y, radius, radius, 0, origin, angle, true);
        g.setColour(look::panel.darker(0.35f));
        g.strokePath(track, juce::PathStrokeType(3.2f * s, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour(look::mint);
        g.strokePath(arc, juce::PathStrokeType(3.2f * s, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        const juce::Rectangle<float> body {centre.x - 18.0f * s, centre.y - 18.0f * s, 36.0f * s, 36.0f * s};
        g.setGradientFill(juce::ColourGradient(look::panel.brighter(0.25f), body.getTopLeft(), look::background.darker(0.3f), body.getBottomRight(), false));
        g.fillEllipse(body);
        g.setColour(look::muted.withAlpha(0.35f));
        g.drawEllipse(body, 1.0f);
        const auto direction = juce::Point<float>(std::sin(angle), -std::cos(angle));
        g.setColour(look::yellow);
        g.drawLine({centre + direction * (10.0f * s), centre + direction * (16.5f * s)}, 2.2f * s);
        drawText(g, slider.getTextFromValue(slider.getValue()), {static_cast<float>(x), static_cast<float>(y) + 56.0f * s, static_cast<float>(width), 20.0f * s}, 13.5f * s, look::paper, juce::Justification::centred, true);
        drawText(g, slider.getName(), {static_cast<float>(x), static_cast<float>(y) + 77.0f * s, static_cast<float>(width), 18.0f * s}, 12.5f * s, look::muted.brighter(0.35f), juce::Justification::centred, false);
        return;
    }

    const float labelHeight = static_cast<float>(height) * 0.18f;
    const auto knobArea = juce::Rectangle<float>(static_cast<float>(x), static_cast<float>(y), static_cast<float>(width), static_cast<float>(height) - labelHeight);
    const float diameter = std::min(knobArea.getWidth(), knobArea.getHeight());
    const auto bounds = juce::Rectangle<float>(diameter, diameter).withCentre(knobArea.getCentre()).reduced(diameter * 0.04f);
    const auto centre = bounds.getCentre();
    const float radius = bounds.getWidth() * 0.5f, thickness = diameter * 0.055f, arcRadius = radius - thickness * 0.5f;
    const float angle = start + value * (end - start);

    // Track background
    juce::Path track, fill;
    track.addCentredArc(centre.x, centre.y, arcRadius, arcRadius, 0, start, end, true);
    fill.addCentredArc(centre.x, centre.y, arcRadius, arcRadius, 0, start, angle, true);
    g.setColour(look::panel.darker(0.35f));
    g.strokePath(track, juce::PathStrokeType(thickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Filled arc with subtle glow
    glow(g, bounds.expanded(thickness * 0.8f), look::mint.withAlpha(0.18f * value));
    g.setColour(look::mint);
    g.strokePath(fill, juce::PathStrokeType(thickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Outer ring ticks
    for(int tick = 0; tick <= 24; ++tick) {
        const float tickAngle = start + static_cast<float>(tick) / 24.0f * (end - start);
        const auto dir = juce::Point<float>(std::sin(tickAngle), -std::cos(tickAngle));
        g.setColour(look::muted.withAlpha(tick % 4 == 0 ? 0.5f : 0.2f));
        g.drawLine({centre + dir * (radius + 2), centre + dir * (radius + (tick % 4 == 0 ? 6 : 4))}, 1.0f);
    }

    // Body of the knob
    const auto body = bounds.reduced(thickness * 1.4f);
    g.setGradientFill(juce::ColourGradient(look::panel.brighter(0.2f), body.getTopLeft(), look::background.darker(0.3f), body.getBottomRight(), false));
    g.fillEllipse(body);
    g.setColour(look::muted.withAlpha(0.35f));
    g.drawEllipse(body, 1.0f);
    g.setColour(look::panel.darker(0.5f));
    g.fillEllipse(body.reduced(body.getWidth() * 0.12f));

    // Radial indicator needle
    const auto needleTip = centre + juce::Point<float>(std::sin(angle), -std::cos(angle)) * (radius * 0.68f);
    const auto needleBase = centre + juce::Point<float>(std::sin(angle), -std::cos(angle)) * (radius * 0.38f);
    g.setColour(look::yellow);
    g.drawLine({needleBase, needleTip}, 3.0f);

    // Label below
    const juce::String valText = slider.getTextFromValue(slider.getValue());
    drawText(g, valText, {static_cast<float>(x), knobArea.getBottom() - 4, static_cast<float>(width), labelHeight * 0.58f}, labelHeight * 0.56f, look::paper, juce::Justification::centred, true);
    drawText(g, slider.getName().toUpperCase(), {static_cast<float>(x), knobArea.getBottom() + labelHeight * 0.44f, static_cast<float>(width), labelHeight * 0.54f}, labelHeight * 0.46f, look::muted.brighter(0.28f), juce::Justification::centred, false);
}

void DuckLookAndFeel::drawLinearSlider(juce::Graphics& g, int x, int y, int width, int height, float position, float, float,
    juce::Slider::SliderStyle, juce::Slider& slider) {
    const DisabledDimmer dimmer(g, slider);
    const auto bounds = juce::Rectangle<float>(static_cast<float>(x), static_cast<float>(y), static_cast<float>(width), static_cast<float>(height));
    g.setColour(look::panel);
    g.fillRoundedRectangle(bounds, 4);
    // A bipolar bar fills from zero, so 0% shows no fill.
    const bool bipolar = slider.getMinimum() < 0 && slider.getMaximum() > 0;
    const float left = bounds.getX(), zero = left + bounds.getWidth() * static_cast<float>(slider.valueToProportionOfLength(0));
    const float origin = bipolar ? zero : left;
    const bool suppressFill = slider.getComponentID() == "detectorLpf" && slider.getValue() < 1.0;
    if(!suppressFill) {
        const auto fillBounds = juce::Rectangle<float>::leftTopRightBottom(
            std::min(origin, position), bounds.getY(), std::max(origin, position), bounds.getBottom());
        const juce::Graphics::ScopedSaveState clipState(g);
        juce::Path clipPath;
        clipPath.addRoundedRectangle(bounds, 4);
        g.reduceClipRegion(clipPath);
        g.setColour(look::mint.withAlpha(0.14f));
        g.fillRect(fillBounds);
        g.setColour(look::mint.withAlpha(0.55f));
        g.fillRect(fillBounds.withTop(bounds.getBottom() - 2.5f));
    }
    g.setColour(look::muted.withAlpha(0.46f));
    g.drawRoundedRectangle(bounds, 4, 1);
    const auto text = bounds.reduced(look::barPadding, 0);
    const auto lockId = slider.getProperties()["paramLockId"].toString();
    const bool locked = lockId.isNotEmpty() && owner.isParamLocked(lockId);
    const auto valueBounds = text.withTrimmedRight(locked ? 14.0f : 0.0f);
    const float size = bounds.getHeight() * look::barTextScale;
    const auto valueText = slider.getTextFromValue(slider.getValue());
    drawText(g, slider.getName(), text.translated(0.0f, 1.0f), size, look::ink.withAlpha(0.85f), juce::Justification::centredLeft, true);
    drawText(g, valueText, valueBounds.translated(0.0f, 1.0f), size, look::ink.withAlpha(0.85f), juce::Justification::centredRight, true);
    drawText(g, slider.getName(), text, size, look::paper, juce::Justification::centredLeft, true);
    drawText(g, valueText, valueBounds, size, look::paper, juce::Justification::centredRight, true);
}

void DuckLookAndFeel::drawButtonBackground(juce::Graphics& g, juce::Button& button, const juce::Colour&, bool over, bool down) {
    const DisabledDimmer dimmer(g, button);
    const auto bounds = button.getLocalBounds().toFloat();
    if(button.getToggleState()) {
        g.setColour(look::yellow);
        g.fillRoundedRectangle(bounds, bounds.getHeight() * 0.45f);
    } else {
        g.setColour(over || down ? look::panelHover : look::panel);
        g.fillRoundedRectangle(bounds, bounds.getHeight() * 0.45f);
        g.setColour(look::muted.withAlpha(0.25f));
        g.drawRoundedRectangle(bounds, bounds.getHeight() * 0.45f, 1);
    }
}

void DuckLookAndFeel::drawButtonText(juce::Graphics& g, juce::TextButton& button, bool, bool) {
    const DisabledDimmer dimmer(g, button);
    drawText(g, button.getButtonText(), button.getLocalBounds().toFloat(), static_cast<float>(button.getHeight()) * 0.37f,
        button.getToggleState() ? look::ink : look::paper);
}

juce::Label* DuckLookAndFeel::createSliderTextBox(juce::Slider& slider) {
    auto* box = LookAndFeel_V4::createSliderTextBox(slider);
    if(slider.getSliderStyle() == juce::Slider::RotaryHorizontalVerticalDrag)
        box->setJustificationType(juce::Justification::centred);
    // The bar draws its own name and value, so the box shows text only while typing.
    box->setColour(juce::Label::textColourId, juce::Colours::transparentBlack);
    box->setColour(juce::Label::outlineColourId, juce::Colours::transparentBlack);
    box->setColour(juce::TextEditor::textColourId, look::paper);
    box->setColour(juce::TextEditor::backgroundColourId, look::panel);
    box->setColour(juce::TextEditor::highlightColourId, look::mint.withAlpha(0.35f));
    box->setColour(juce::TextEditor::focusedOutlineColourId, look::mint);
    return box;
}

juce::Slider::SliderLayout DuckLookAndFeel::getSliderLayout(juce::Slider& slider) {
    if(slider.getSliderStyle() != juce::Slider::RotaryHorizontalVerticalDrag
       || slider.getTextBoxPosition() != juce::Slider::TextBoxBelow)
        return LookAndFeel_V4::getSliderLayout(slider);
    juce::Slider::SliderLayout layout;
    const auto local = slider.getLocalBounds();
    layout.sliderBounds = local;
    const float w = static_cast<float>(local.getWidth()), h = static_cast<float>(local.getHeight());
    if(slider.getComponentID() == "mix") {
        const float labelHeight = h * 0.18f;
        layout.textBoxBounds = juce::Rectangle<float>(0.0f, h - labelHeight - 4.0f, w, labelHeight * 0.58f).toNearestInt();
    } else {
        const float s = h / 104.0f;
        layout.textBoxBounds = juce::Rectangle<float>(0.0f, 56.0f * s, w, 20.0f * s).toNearestInt();
    }
    return layout;
}

void GlyphButton::paintButton(juce::Graphics& g, bool over, bool down) {
    const DisabledDimmer dimmer(g, *this);
    const auto bounds = getLocalBounds().toFloat();
    const bool arrow = glyph == Glyph::Previous || glyph == Glyph::Next || glyph == Glyph::PreviousBank || glyph == Glyph::NextBank;
    const bool lit = getToggleState() && !arrow;
    const auto colour = lit ? look::ink : look::paper.withAlpha(over || down ? 1.0f : 0.85f);
    if(arrow) {
        g.setColour(over || down ? look::panelHover : look::panel);
        g.fillRoundedRectangle(bounds, 4);
        g.setColour(look::muted.withAlpha(0.32f));
        g.drawRoundedRectangle(bounds, 4, 1);
    } else if(lit) {
        g.setColour(look::yellow);
        g.fillRoundedRectangle(bounds, bounds.getHeight() * 0.45f);
    } else {
        g.setColour(over || down ? look::panelHover : look::panel);
        g.fillRoundedRectangle(bounds, bounds.getHeight() * 0.45f);
        g.setColour(look::muted.withAlpha(0.42f));
        g.drawRoundedRectangle(bounds, bounds.getHeight() * 0.45f, 1);
    }
    const auto centre = bounds.getCentre();
    const float size = std::min(bounds.getWidth(), bounds.getHeight()) * 0.46f;
    g.setColour(colour);
    juce::Path path;
    switch(glyph) {
        case Glyph::Menu:
            for(int line = -1; line <= 1; ++line) g.fillRect(centre.x - size * 0.58f, centre.y + static_cast<float>(line) * size * 0.35f - 1.2f, size * 1.16f, 2.5f);
            break;
        case Glyph::Previous: case Glyph::Next: {
            const float direction = glyph == Glyph::Next ? 1.0f : -1.0f;
            path.startNewSubPath(centre.x - direction * size * 0.25f, centre.y - size * 0.55f);
            path.lineTo(centre.x + direction * size * 0.25f, centre.y);
            path.lineTo(centre.x - direction * size * 0.25f, centre.y + size * 0.55f);
            g.strokePath(path, juce::PathStrokeType(2.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            break;
        }
        case Glyph::PreviousBank: case Glyph::NextBank: {
            const float direction = glyph == Glyph::NextBank ? 1.0f : -1.0f;
            path.addTriangle(centre.x - direction * size * 0.35f, centre.y - size * 0.55f, centre.x + direction * size * 0.45f, centre.y,
                centre.x - direction * size * 0.35f, centre.y + size * 0.55f);
            g.fillPath(path);
            break;
        }
        case Glyph::Loop: {
            const auto loop = juce::Rectangle<float>(size * 1.4f, size * 0.9f).withCentre(centre);
            g.drawRoundedRectangle(loop, size * 0.4f, 2.0f);
            g.setColour(lit ? look::yellow : look::panel);
            g.fillRect(juce::Rectangle<float>(size * 0.5f, 5).withCentre({loop.getRight() - size * 0.28f, loop.getY()}));
            g.fillRect(juce::Rectangle<float>(size * 0.5f, 5).withCentre({loop.getX() + size * 0.28f, loop.getBottom()}));
            g.setColour(colour);
            path.addTriangle(loop.getRight() - size * 0.5f, loop.getY() - size * 0.2f, loop.getRight() - size * 0.5f, loop.getY() + size * 0.2f,
                loop.getRight() - size * 0.12f, loop.getY());
            path.addTriangle(loop.getX() + size * 0.5f, loop.getBottom() - size * 0.2f, loop.getX() + size * 0.5f, loop.getBottom() + size * 0.2f,
                loop.getX() + size * 0.12f, loop.getBottom());
            g.fillPath(path);
            break;
        }
        case Glyph::Headphones: {
            const float radius = size * 0.75f;
            path.addCentredArc(centre.x, centre.y + size * 0.1f, radius, radius, 0, -pi * 0.5f, pi * 0.5f, true);
            g.strokePath(path, juce::PathStrokeType(2.2f));
            for(const float side : {-1.0f, 1.0f})
                g.fillRoundedRectangle(juce::Rectangle<float>(size * 0.38f, size * 0.72f).withCentre({centre.x + side * radius, centre.y + size * 0.5f}), 2);
            break;
        }
    }
}

void CurveButton::paintButton(juce::Graphics& g, bool over, bool down) {
    const DisabledDimmer dimmer(g, *this);
    const auto bounds = getLocalBounds().toFloat();
    const bool selected = getToggleState();
    g.setColour(selected ? look::yellow : (over || down ? look::panelHover : look::panel));
    g.fillRoundedRectangle(bounds, 5);
    g.setColour(selected ? look::yellow.brighter(0.2f) : look::muted.withAlpha(0.42f));
    g.drawRoundedRectangle(bounds, 5, 1);
    g.setColour(selected ? look::ink : look::paper.withAlpha(0.75f));
    g.strokePath(curvePath(curve, bounds.reduced(bounds.getWidth() * 0.18f, bounds.getHeight() * 0.22f), 36),
        juce::PathStrokeType(selected ? 2.6f : 1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

CurveDisplay::CurveDisplay(DuckerProcessor& p) : owner(p), seenTriggers(p.triggerCount.load()) {
    setComponentID("display");
    setName("Ducking curve");
    setTooltip("Incoming audio sits behind the duck curve, locked to the host cycle. Sidechain is used when connected, otherwise the main input. Drag the handle to adjust slope length; double-click to reset. "
        "In Audio mode, the meter at the right shows the detector level against Threshold. Click the meter to clear its clip light.");
}

void CurveDisplay::tick() {
    const int triggers = owner.triggerCount.load(std::memory_order_relaxed);
    if(flashFrames > 0) --flashFrames;
    if(triggers != seenTriggers) flashFrames = flashLength;
    seenTriggers = triggers;

    detectorLevel = owner.detectorPeak.exchange(0.0f, std::memory_order_relaxed);
    if(holdFrames > 0) --holdFrames;
    if(detectorLevel >= detectorHold || holdFrames == 0) {
        detectorHold = detectorLevel;
        holdFrames = holdLength;
    }
    clipped = clipped || detectorLevel > 1.0f;
}

float CurveDisplay::lengthFraction() const { return owner.midiCc.valueFor("length") * 0.01f; }
float CurveDisplay::shiftFraction() const { return owner.midiCc.valueFor("shift") * 0.01f; }

float CurveDisplay::handleX() const {
    const float shift = shiftFraction();
    float end = shift + lengthFraction();
    if(end > 1.0f) end -= std::floor(end);
    return end * static_cast<float>(getWidth());
}

juce::Rectangle<float> CurveDisplay::handleBounds() const {
    const float width = static_cast<float>(getWidth());
    const float handleWidth = dragging ? 52.0f : 32.0f;
    const float right = std::min(width - 2.0f, std::max(handleWidth + 2.0f, handleX() - 2.0f));
    return juce::Rectangle<float>(handleWidth, 28.0f).withRightX(right).withY(6.0f);
}

bool CurveDisplay::overHandle(juce::Point<float> point) const {
    if(triggerModeIndex(owner) == 2
       && juce::Rectangle<float>(static_cast<float>(getWidth()) - 22.0f, 36.0f, 16.0f, static_cast<float>(getHeight()) - 36.0f).contains(point))
        return false;
    return std::abs(point.x - handleX()) < 8.0f || handleBounds().expanded(4.0f, 2.0f).contains(point);
}

void CurveDisplay::setLength(float fraction) {
    auto* parameter = owner.parameters.getParameter("length");
    parameter->setValueNotifyingHost(parameter->convertTo0to1(juce::jlimit(5.0f, 100.0f, fraction * 100.0f)));
}

void CurveDisplay::mouseMove(const juce::MouseEvent& e) {
    setMouseCursor(overHandle(e.position) ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
}
void CurveDisplay::mouseDown(const juce::MouseEvent& e) {
    if(e.mods.isPopupMenu()) {
        if(overHandle(e.position)) {
            juce::Component::SafePointer<CurveDisplay> safeThis(this);
            showParamLockMenu(owner, *this, "length", [safeThis] {
                if(safeThis == nullptr) return;
                safeThis->repaint();
                if(auto* parent = safeThis->getParentComponent()) parent->repaint();
            });
        }
        return;
    }
    dragging = overHandle(e.position);
    if(dragging) {
        dragStartX = e.position.x;
        dragStartLength = lengthFraction();
        owner.parameters.getParameter("length")->beginChangeGesture();
    }
    // A click on the detector meter clears its clip light.
    if(!dragging && e.position.x > static_cast<float>(getWidth()) - 26.0f) {
        clipped = false;
        repaint();
    }
}
void CurveDisplay::setLengthFromDrag(float x) {
    const float delta = (x - dragStartX) / static_cast<float>(std::max(1, getWidth()));
    setLength(juce::jlimit(0.05f, 1.0f, dragStartLength + delta));
}
void CurveDisplay::mouseDrag(const juce::MouseEvent& e) {
    if(dragging) setLengthFromDrag(e.position.x);
}
void CurveDisplay::mouseUp(const juce::MouseEvent&) {
    if(!dragging) return;
    dragging = false;
    owner.parameters.getParameter("length")->endChangeGesture();
}
void CurveDisplay::mouseDoubleClick(const juce::MouseEvent& e) {
    if(e.mods.isPopupMenu() || !overHandle(e.position)) return;
    auto* parameter = owner.parameters.getParameter("length");
    parameter->beginChangeGesture(); parameter->setValueNotifyingHost(1.0f); parameter->endChangeGesture();
}

void CurveDisplay::paint(juce::Graphics& g) {
    const auto bounds = getLocalBounds().toFloat();
    const float width = bounds.getWidth(), height = bounds.getHeight();

    // Background screen
    g.setColour(look::display);
    g.fillRoundedRectangle(bounds, 6);
    g.setColour(look::muted.withAlpha(0.25f));
    g.drawRoundedRectangle(bounds, 6, 1);

    // Subtle beat division grid
    g.setColour(look::muted.withAlpha(0.12f));
    for(int beat = 1; beat < 4; ++beat) {
        const float x = width * static_cast<float>(beat) / 4.0f;
        g.drawVerticalLine(juce::roundToInt(x), bounds.getY() + 4, bounds.getBottom() - 4);
    }
    const float middle = height * 0.5f;
    g.drawHorizontalLine(juce::roundToInt(middle), 4, width - 4);

    // Beat-locked incoming audio behind the curve. Sidechain when connected, otherwise the main input.
    const int bins = DuckerProcessor::displayBins;
    const auto levelAt = [&](int bin) {
        return juce::jlimit(0.0f, 1.0f, owner.sourceBins[static_cast<size_t>(bin)].load(std::memory_order_relaxed));
    };
    juce::Path wave;
    wave.startNewSubPath(0.0f, middle);
    for(int bin = 0; bin < bins; ++bin) {
        const float x = (static_cast<float>(bin) + 0.5f) / static_cast<float>(bins) * width;
        wave.lineTo(x, middle - levelAt(bin) * height * 0.46f);
    }
    for(int bin = bins - 1; bin >= 0; --bin) {
        const float x = (static_cast<float>(bin) + 0.5f) / static_cast<float>(bins) * width;
        wave.lineTo(x, middle + levelAt(bin) * height * 0.46f);
    }
    wave.closeSubPath();
    g.setColour(look::mint.withAlpha(0.34f));
    g.fillPath(wave);

    const float binWidth = width / static_cast<float>(bins);
    for(int bin = 0; bin < bins; ++bin) {
        const float output = juce::jlimit(0.0f, 1.0f, owner.outputBins[static_cast<size_t>(bin)].load(std::memory_order_relaxed));
        g.setColour(look::yellow.withAlpha(0.28f));
        g.fillRect(static_cast<float>(bin) * binWidth, middle - output * height * 0.42f, std::max(1.0f, binWidth * 0.45f), std::max(1.0f, output * height * 0.84f));
    }

    // Inactive shaded region past the slope, in host-cycle space.
    const float shift = shiftFraction();
    const float length = lengthFraction();
    g.setColour(juce::Colour {0x88000000});
    for(int px = 0; px < juce::roundToInt(width); ++px) {
        float phase = (static_cast<float>(px) + 0.5f) / width - shift;
        phase -= std::floor(phase);
        if(phase >= length) g.fillRect(static_cast<float>(px), 0.0f, 1.0f, height);
    }

    // Ducking curve, shifted against the beat-locked waveform.
    const auto curveArea = juce::Rectangle<float>(0, height * 0.06f, width, height * 0.88f);
    const int curve = static_cast<int>(owner.midiCc.valueFor("curve"));
    const double tensionVal = owner.midiCc.valueFor("tension") * 0.01;
    const double floorVal = owner.midiCc.valueFor("floor") * 0.01;
    const auto phaseAt = [&](float x) {
        double phase = static_cast<double>(x / width) - static_cast<double>(shift);
        phase -= std::floor(phase);
        return phase;
    };
    juce::Path path;
    for(int px = 0; px <= juce::roundToInt(width); ++px) {
        const float x = static_cast<float>(px);
        const float y = curveArea.getBottom() - static_cast<float>(duck::cycleGain(curve, phaseAt(x), length, tensionVal, floorVal)) * curveArea.getHeight();
        if(px == 0) path.startNewSubPath(x, y); else path.lineTo(x, y);
    }

    // Glowing stroke
    glow(g, bounds, look::yellow.withAlpha(0.06f));
    g.setColour(look::yellow);
    g.strokePath(path, juce::PathStrokeType(3.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Source label with subtle scrim so it stays clear of the waveform baseline.
    const juce::String sourceLabel = owner.sourceIsSidechain.load(std::memory_order_relaxed) ? "Sidechain" : "Input";
    const juce::Font sourceFont(juce::FontOptions(12.5f, juce::Font::bold));
    const float labelW = static_cast<float>(juce::GlyphArrangement::getStringWidthInt(sourceFont, sourceLabel)) + 12.0f;
    const juce::Rectangle<float> labelBox {10.0f, height - 25.0f, labelW, 18.0f};
    g.setColour(look::display.withAlpha(0.78f));
    g.fillRoundedRectangle(labelBox, 4.0f);
    drawText(g, sourceLabel, labelBox, 12.5f, look::paper.withAlpha(0.92f), juce::Justification::centred, true);

    if(owner.visualRunning.load(std::memory_order_relaxed)) {
        const float playheadX = owner.visualBeat.load(std::memory_order_relaxed) * width;
        g.setColour(look::mint);
        g.fillRect(playheadX, 0.0f, 2.0f, height);
    }

    // A marker at the last trigger's place in the cycle fades out over 200 ms.
    if(isFlashing()) {
        g.setColour(look::mint.withAlpha(static_cast<float>(flashFrames) / flashLength));
        g.fillRect(owner.triggerBeat.load(std::memory_order_relaxed) * width - 1.5f, 0.0f, 3.0f, height);
    }

    // In Audio mode, a dBFS meter shows the detector level against Threshold, with a 1 s peak hold and a clip light.
    if(triggerModeIndex(owner) == 2) {
        const auto meter = juce::Rectangle<float>(width - 18, 52, 10, height - 60);
        const auto heightOf = [&](float level) {
            return meter.getHeight() * juce::jlimit(0.0f, 1.0f, juce::Decibels::gainToDecibels(level, -60.0f) / 60.0f + 1.0f);
        };
        const float threshold = juce::Decibels::decibelsToGain(owner.midiCc.valueFor("threshold"));
        g.setColour(look::display.darker(0.4f));
        g.fillRoundedRectangle(meter.expanded(2), 3);
        g.setColour(look::yellow.withAlpha(static_cast<float>(flashFrames) / flashLength));
        g.drawRoundedRectangle(meter.expanded(2), 3, 1.5f);
        g.setColour(look::mint);
        g.fillRect(meter.withTop(meter.getBottom() - heightOf(detectorLevel)));
        g.setColour(look::paper);
        g.fillRect(meter.withTop(meter.getBottom() - heightOf(detectorHold)).withHeight(1.5f));
        g.setColour(look::yellow);
        g.fillRect(meter.withTop(meter.getBottom() - heightOf(threshold) - 1).withHeight(2.0f).expanded(4, 0));
        g.setColour(clipped ? look::yellow : look::muted.withAlpha(0.3f));
        g.fillEllipse(juce::Rectangle<float>(8, 8).withCentre({meter.getCentreX(), meter.getY() - 10}));
    }

    // Draggable slope handle. It widens to show the slope value while dragging.
    const auto handle = handleBounds();
    const bool lengthLocked = owner.isParamLocked("length");
    g.setColour(look::panel.brighter(0.15f));
    g.fillRoundedRectangle(handle, 4);
    g.setColour(look::muted.withAlpha(0.4f));
    g.drawRoundedRectangle(handle, 4, 1);
    if(dragging) {
        drawText(g, owner.parameters.getParameter("length")->getCurrentValueAsText(), handle, 13.0f, look::paper);
    } else {
        g.setColour(look::paper);
        const float gripCenter = handle.getCentreX() - (lengthLocked ? 4.0f : 0.0f);
        for(int line = -1; line <= 1; ++line)
            g.fillRect(gripCenter + static_cast<float>(line) * 5.0f - 1, handle.getY() + 6, 2.0f, 16.0f);
    }
    if(lengthLocked)
        drawPadlockBadge(g, {handle.getRight() - 12.0f, handle.getY() + 2.0f, 10.0f, 12.0f}, 1.0f);
}

DuckerEditor::DuckerEditor(DuckerProcessor& p) : AudioProcessorEditor(p), owner(p), theme(p), display(p), effectsPanel(p),
    suiteBar(p, {look::panel, look::paper, look::muted, look::yellow, look::mint, look::background}), lockOverlay(p) {
    setLookAndFeel(&theme);
    boothSpeaker = juce::Drawable::createFromImageData(BinaryData::boothspeaker_svg, BinaryData::boothspeaker_svgSize);
    auto heroDuck = juce::ImageCache::getFromMemory(BinaryData::cyberduckhero_png, BinaryData::cyberduckhero_pngSize);
    mascot = !heroDuck.isNull() ? heroDuck : juce::ImageCache::getFromMemory(BinaryData::djduck_png, BinaryData::djduck_pngSize);
    faceplate = juce::ImageCache::getFromMemory(BinaryData::analogcyberfaceplate_png, BinaryData::analogcyberfaceplate_pngSize);

    setWantsKeyboardFocus(true);
    content.setComponentID("content");
    addAndMakeVisible(content);
    content.addAndMakeVisible(suiteBar);
    content.addAndMakeVisible(display);
    content.addAndMakeVisible(effectsPanel);
    content.addAndMakeVisible(effectsToggle);
    content.addAndMakeVisible(pushItButton);
    pushItButton.setComponentID("pushIt");
    pushItButton.setTitle("Test Impact");
    pushItButton.setTooltip("Play a short impact through the ducking curve and effects.");
    pushItButton.onClick = [this] { owner.triggerDemoImpact(); };
    pushItButton.setColour(juce::TextButton::buttonColourId, look::panel.brighter(0.12f));
    pushItButton.setColour(juce::TextButton::textColourOffId, look::brightMint);
    effectsToggle.setComponentID("effectsToggle");
    effectsToggle.setButtonText("Hide FX");
    effectsToggle.setTitle("Hide FX");
    effectsToggle.setTooltip("Show or hide the effects controls. Audio processing stays active.");
    effectsToggle.onClick = [this] {
        effectsExpanded = !effectsExpanded;
        owner.effectsShown.store(effectsExpanded);
        effectsPanel.setVisible(effectsExpanded);
        const auto label = effectsExpanded ? "Hide FX" : "Show FX";
        effectsToggle.setButtonText(label);
        effectsToggle.setTitle(label);
        const int targetHeight = effectsExpanded ? expandedHeight : collapsedHeight;
        const double ratio = 1000.0 / static_cast<double>(targetHeight);
        const int width = juce::jlimit(minimumWidth, maximumWidth, owner.editorWidth.load());
        getConstrainer()->setFixedAspectRatio(ratio);
        setResizeLimits(minimumWidth, juce::roundToInt(minimumWidth / ratio), maximumWidth, juce::roundToInt(maximumWidth / ratio));
        setSize(width, juce::roundToInt(static_cast<double>(width) / ratio));
    };

    mix.setComponentID("mix"); mix.setName("Mix"); mix.setTitle("Mix");
    bindParamLock(mix, "mix");
    mix.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    mix.setRotaryParameters(pi * 1.25f, pi * 2.75f, true); mix.setDoubleClickReturnValue(true, 100);
    mix.setTooltip("Blend between the original signal and the ducked signal. Double-click to reset to 100%.");
    content.addAndMakeVisible(mix);
    mix.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 68, 18);
    mixAttachment = std::make_unique<SliderAttachment>(p.parameters, "mix", mix);

    configureBar(band, "bandFrequency", "Band", "Band split frequency. With Low band on, only frequencies below this point duck.");
    configureBar(shift, "shift", "Shift", "Offset the curve against the beat. In MIDI and Audio modes this delays the curve after each trigger.");
    configureBar(slope, "length", "Slope", "How much of the cycle the curve takes to recover. You can also drag the handle on the display.");
    configureBar(tension, "tension", "Tension", "Warp the active ducking curve between snappy concave (-100%) and tight hold (+100%).");
    tension.setDoubleClickReturnValue(true, 0);
    configureBar(floor, "floor", "Floor", "Minimum gain floor at the bottom of the ducking curve (0% = full mute, 100% = no ducking).");
    floor.setDoubleClickReturnValue(true, 0);
    configureBar(threshold, "threshold", "Threshold", "Audio trigger level. Uses the sidechain input when connected, otherwise the main input. Select Audio to use it.");
    threshold.setDoubleClickReturnValue(true, -24);
    for(auto* bar : {&shift, &slope, &tension, &floor, &threshold})
        bar->onValueChange = [this] { display.repaint(); };
    configureBar(smoothing, "smoothing", "Smoothing", "Softens the gain changes of every duck: Off, Low (1 ms), Medium (3 ms) or High (8 ms).");
    configureBar(lookahead, "lookahead", "Lookahead", "Delays the audio by up to 5 ms so each duck reaches its floor before the transient. "
        "The plugin reports this delay to the host as latency. Off adds no latency.");
    bandSlope.setComponentID("bandSlope");
    bindParamLock(bandSlope, "bandSlope");
    bandSlope.setName("Band slope");
    bandSlope.setTitle("Band slope");
    bandSlope.addItemList({"12 dB/oct", "24 dB/oct", "48 dB/oct"}, 1);
    bandSlope.setTooltip("Crossover filter steepness for Low band ducking. Turn on Low band to use it.");
    content.addAndMakeVisible(bandSlope);
    bandSlopeAttachment = std::make_unique<MidiCcComboBoxAttachment>(p.parameters, p.midiCc, "bandSlope", bandSlope);
    configureBar(detectorHpf, "detectorHpf", "Detector HPF", "High-pass filter on the audio-trigger detector. Off bypasses it. Select Audio or turn on Listen Detector to use it.");
    configureBar(detectorLpf, "detectorLpf", "Detector LPF", "Low-pass filter on the audio-trigger detector. Off, at the right end, bypasses it. Select Audio or turn on Listen Detector to use it.");
    // Off (0 Hz) sits at the right end, where a low-pass filter is fully open.
    // The last 1% of travel selects Off.
    const juce::NormalisableRange<double> cutoff {1.0, 20000.0, 1.0, 0.4};
    constexpr double openEnd = 0.98, offStart = 0.99;
    detectorLpf.setNormalisableRange({0.0, 20000.0,
        [cutoff](double, double, double position) {
            if(position >= offStart) return 0.0;
            return cutoff.convertFrom0to1(std::min(1.0, position / openEnd));
        },
        [cutoff](double, double, double hertz) {
            if(hertz < 1.0) return 1.0;
            return cutoff.convertTo0to1(hertz) * openEnd;
        },
        [cutoff](double, double, double hertz) {
            if(hertz < 1.0) return 0.0;
            return cutoff.snapToLegalValue(hertz);
        }});
    detectorHpf.setDoubleClickReturnValue(true, 0);
    detectorLpf.setDoubleClickReturnValue(true, 0);
    detectorMonitorButton.setComponentID("detectorMonitor");
    bindParamLock(detectorMonitorButton, "detectorMonitor");
    detectorMonitorButton.setTitle("Listen Detector");
    detectorMonitorButton.setClickingTogglesState(true);
    detectorMonitorButton.setTooltip("Listen to the filtered detector input in place of the processed output.");
    detectorMonitorButton.onStateChange = [this] { refreshActivity(); };
    content.addAndMakeVisible(detectorMonitorButton);
    detectorMonitorAttachment = std::make_unique<MidiCcButtonAttachment>(p.parameters, p.midiCc, "detectorMonitor", detectorMonitorButton);

    const juce::StringArray rateNames {"1/8", "1/4", "1/2", "1/1"};
    for(size_t i = 0; i < rateButtons.size(); ++i) {
        rateButtons[i].setButtonText(rateNames[static_cast<int>(i)]);
        rateButtons[i].setTitle(rateNames[static_cast<int>(i)]);
        rateButtons[i].setComponentID("rate" + juce::String(static_cast<int>(i)));
        bindParamLock(rateButtons[i], "rate");
        rateButtons[i].setTooltip("Length of one ducking cycle, synced to the host tempo.");
        rateButtons[i].onClick = [this, i] { setChoice("rate", static_cast<int>(i)); };
        content.addAndMakeVisible(rateButtons[i]);
    }
    const juce::StringArray triggerNames {"Sync", "MIDI", "Audio"};
    const juce::StringArray triggerTips {"Loop the curve with the host transport.", "Restart the curve on every incoming MIDI note.",
        "Restart the curve when the sidechain (or main input) crosses the threshold."};
    for(size_t i = 0; i < triggerButtons.size(); ++i) {
        triggerButtons[i].setButtonText(triggerNames[static_cast<int>(i)]);
        triggerButtons[i].setTitle(triggerNames[static_cast<int>(i)]);
        triggerButtons[i].setComponentID("trigger" + juce::String(static_cast<int>(i)));
        bindParamLock(triggerButtons[i], "trigger");
        triggerButtons[i].setTooltip(triggerTips[static_cast<int>(i)]);
        triggerButtons[i].onClick = [this, i] { setChoice("trigger", static_cast<int>(i)); };
        content.addAndMakeVisible(triggerButtons[i]);
    }
    bandButton.setButtonText("Low band"); bandButton.setTitle("Low band"); bandButton.setComponentID("band"); bandButton.setClickingTogglesState(true);
    bindParamLock(bandButton, "bandOn");
    bandButton.setTooltip("Duck only the low band below the band frequency.");
    bandButton.onStateChange = [this] { refreshActivity(); };
    content.addAndMakeVisible(bandButton);

    retrigger.setComponentID("retrigger"); retrigger.setClickingTogglesState(true);
    bindParamLock(retrigger, "retrigger");
    retrigger.setTooltip("Retrigger: when on, incoming triggers restart an active curve immediately. Select MIDI or Audio to use it.");
    solo.setComponentID("solo"); solo.setClickingTogglesState(true); solo.setTooltip("Listen to the isolated ducked low band. Turn on Low band to use it.");
    bindParamLock(solo, "bandSolo");
    menu.setComponentID("menu"); menu.setTooltip("Reset slope and shift or show the version and license. Right-click to assign MIDI CC.");
    menu.onClick = [this] { showMenu(); };
    previous.setComponentID("previous"); previous.setTooltip("Previous curve."); previous.onClick = [this] { stepCurve(-1); };
    next.setComponentID("next"); next.setTooltip("Next curve."); next.onClick = [this] { stepCurve(1); };
    previousBank.setComponentID("previousBank"); previousBank.setTooltip("Previous row of curves."); previousBank.onClick = [this] { stepCurve(-8); };
    nextBank.setComponentID("nextBank"); nextBank.setTooltip("Next row of curves."); nextBank.onClick = [this] { stepCurve(8); };
    retrigger.setTitle("Retrigger curve");
    solo.setTitle("Solo low band");
    menu.setTitle("Options");
    previous.setTitle("Previous curve");
    next.setTitle("Next curve");
    previousBank.setTitle("Previous row of curves");
    nextBank.setTitle("Next row of curves");
    for (auto* button : {&retrigger, &solo, &menu, &previous, &next, &previousBank, &nextBank})
        content.addAndMakeVisible(*button);

    retriggerAttachment = std::make_unique<MidiCcButtonAttachment>(p.parameters, p.midiCc, "retrigger", retrigger);
    soloAttachment = std::make_unique<MidiCcButtonAttachment>(p.parameters, p.midiCc, "bandSolo", solo);
    bandButtonAttachment = std::make_unique<MidiCcButtonAttachment>(p.parameters, p.midiCc, "bandOn", bandButton);

    for(int i = 0; i < duck::curveCount; ++i) {
        auto button = std::make_unique<CurveButton>(i);
        button->setComponentID("curve" + juce::String(i));
        bindParamLock(*button, "curve");
        button->setTitle(duck::curveNames[static_cast<size_t>(i)]);
        button->setTooltip(juce::String(duck::curveNames[static_cast<size_t>(i)]) + " curve.");
        button->onClick = [this, i] { setChoice("curve", i); };
        content.addAndMakeVisible(*button);
        curveButtons.push_back(std::move(button));
    }
    content.addAndMakeVisible(lockOverlay);
    content.addMouseListener(&lockOverlay, true);
    const auto selectInGroup = [](auto& buttons, float value) {
        for(size_t i = 0; i < buttons.size(); ++i) buttons[i].setToggleState(static_cast<int>(i) == juce::roundToInt(value), juce::dontSendNotification);
    };
    rateAttachment = std::make_unique<juce::ParameterAttachment>(*p.parameters.getParameter("rate"),
        [this, selectInGroup](float value) { selectInGroup(rateButtons, value); lockOverlay.repaint(); }, nullptr);
    triggerAttachment = std::make_unique<juce::ParameterAttachment>(*p.parameters.getParameter("trigger"),
        [this, selectInGroup](float value) { selectInGroup(triggerButtons, value); refreshActivity(); lockOverlay.repaint(); repaint(); }, nullptr);
    curveAttachment = std::make_unique<juce::ParameterAttachment>(*p.parameters.getParameter("curve"),
        [this](float value) {
            for(size_t i = 0; i < curveButtons.size(); ++i) curveButtons[i]->setToggleState(static_cast<int>(i) == juce::roundToInt(value), juce::dontSendNotification);
            display.repaint();
            lockOverlay.repaint();
        }, nullptr);
    rateAttachment->sendInitialUpdate(); triggerAttachment->sendInitialUpdate(); curveAttachment->sendInitialUpdate();
    setResizable(true, true);
    // The toggle applies the saved effects visibility and editor width.
    effectsExpanded = !owner.effectsShown.load();
    effectsToggle.onClick();
    startTimerHz(refreshHz);
}

DuckerEditor::~DuckerEditor() { content.removeMouseListener(&lockOverlay); stopTimer(); setLookAndFeel(nullptr); }

void DuckerEditor::configureBar(juce::Slider& slider, const char* id, const juce::String& name, const char* tip) {
    slider.setComponentID(id); slider.setName(name); slider.setTitle(name); slider.setTooltip(tip);
    bindParamLock(slider, id);
    slider.setSliderStyle(juce::Slider::LinearBar); slider.setSliderSnapsToMousePosition(false);
    content.addAndMakeVisible(slider);
    // A click without a drag opens this text box for typing.
    // The theme creates the box, so the bar must be in the editor first.
    slider.setTextBoxStyle(juce::Slider::TextBoxLeft, false, 0, 0);
    barAttachments.push_back(std::make_unique<SliderAttachment>(owner.parameters, id, slider));
}

void DuckerEditor::setChoice(const char* id, int index) {
    auto* parameter = owner.parameters.getParameter(id);
    parameter->beginChangeGesture();
    parameter->setValueNotifyingHost(parameter->convertTo0to1(static_cast<float>(index)));
    parameter->endChangeGesture();
}

void DuckerEditor::stepCurve(int delta) {
    const int current = static_cast<int>(owner.midiCc.valueFor("curve"));
    setChoice("curve", ((current + delta) % duck::curveCount + duck::curveCount) % duck::curveCount);
}

void DuckerEditor::showMenu() {
    juce::PopupMenu popup;
    popup.addItem(20, "Reset slope and shift");
    juce::PopupMenu bypassCc;
    owner.midiCc.addMenuItems(bypassCc, "bypass");
    popup.addSubMenu("Bypass MIDI CC", bypassCc);
    popup.addItem(21, "About openDucker 2");
    juce::Component::SafePointer<DuckerEditor> safeThis(this);
    popup.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(menu), [this, safeThis](int result) {
        if (safeThis == nullptr) return;
        owner.midiCc.applyMenuItem("bypass", result);
        if(result == 20) for(const auto* id : {"length", "shift"}) {
            auto* parameter = owner.parameters.getParameter(id);
            parameter->beginChangeGesture(); parameter->setValueNotifyingHost(parameter->getDefaultValue()); parameter->endChangeGesture();
        }
        if(result == 21) juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::InfoIcon, "openDucker 2",
            "openDucker 2\nFind your bounce with DJ Duck.\nMIT license, github.com/alanmarcero/openDucker");
    });
}

void DuckerEditor::refreshActivity() {
    const bool audioMode = triggerButtons[2].getToggleState();
    const bool detectorHeard = audioMode || detectorMonitorButton.getToggleState();
    threshold.setAlpha(audioMode ? 1.0f : look::inactiveAlpha);
    retrigger.setAlpha(!triggerButtons[0].getToggleState() ? 1.0f : look::inactiveAlpha);
    detectorHpf.setAlpha(detectorHeard ? 1.0f : look::inactiveAlpha);
    detectorLpf.setAlpha(detectorHeard ? 1.0f : look::inactiveAlpha);
    for(auto* control : std::initializer_list<juce::Component*> {&band, &solo, &bandSlope})
        control->setAlpha(bandButton.getToggleState() ? 1.0f : look::inactiveAlpha);
}

void DuckerEditor::timerCallback() {
    const auto refreshControls = [this](auto&& self, juce::Component& parent) -> void {
        for (auto* control : parent.getChildren()) {
            const auto id = control->getProperties()["paramLockId"].toString();
            if (id.isNotEmpty() && id != "rate" && id != "trigger" && id != "curve")
                refreshMidiCcControl(*control, id, owner.parameters, owner.midiCc);
            self(self, *control);
        }
    };
    refreshControls(refreshControls, content);
    const auto selectInGroup = [this](const char* id, auto& buttons) {
        const auto choice = static_cast<std::size_t>(juce::roundToInt(owner.midiCc.valueFor(id)));
        for (std::size_t i = 0; i < buttons.size(); ++i) {
            if constexpr (std::is_base_of_v<juce::Button, typename std::decay_t<decltype(buttons)>::value_type>)
                buttons[i].setToggleState(i == choice, juce::dontSendNotification);
            else
                buttons[i]->setToggleState(i == choice, juce::dontSendNotification);
        }
    };
    selectInGroup("rate", rateButtons);
    selectInGroup("trigger", triggerButtons);
    selectInGroup("curve", curveButtons);
    refreshActivity();
    display.tick();
    display.repaint();
    suiteBar.refresh();
    if(effectsPanel.isVisible()) {
        effectsPanel.refresh();
        effectsPanel.repaint(530, 4, 436, 74);
    }
    repaint(0, 0, getWidth() * 35 / 100, juce::roundToInt((280.0f + contentShift) * static_cast<float>(getWidth()) / 1000.0f));
}

void DuckerEditor::resized() {
    owner.editorWidth.store(getWidth());
    content.setBounds(0, 0, 1000, expandedHeight);
    content.setTransform(juce::AffineTransform::scale(static_cast<float>(getWidth()) / 1000.0f));
    const auto area = [](float x, float y, float w, float h) {
        return juce::Rectangle<float>(x, y + contentShift, w, h).toNearestInt();
    };
    suiteBar.setBounds(12, 4, 976, 44);

    // Left column: Mix, the low-band group, then Audition and Hide FX.
    mix.setBounds(area(70, 244, 204, 154));
    bandButton.setBounds(area(22, 404, 110, 40));
    solo.setBounds(area(136, 404, 40, 40));
    bandSlope.setBounds(area(180, 404, 152, 40));
    band.setBounds(area(22, 450, 310, 40));
    pushItButton.setBounds(area(22, 496, 153, 40));
    effectsToggle.setBounds(area(179, 496, 153, 40));

    // Right column
    for(size_t i = 0; i < rateButtons.size(); ++i) rateButtons[i].setBounds(area(354 + static_cast<float>(i) * 64, 8, 60, 40));
    for(size_t i = 0; i < triggerButtons.size(); ++i) triggerButtons[i].setBounds(area(636 + static_cast<float>(i) * 82, 8, 78, 40));
    retrigger.setBounds(area(892, 8, 40, 40));
    menu.setBounds(area(940, 8, 40, 40));

    display.setBounds(area(354, 54, 630, 252));

    previousBank.setBounds(area(354, 312, 40, 40));
    previous.setBounds(area(397, 312, 40, 40));
    shift.setBounds(area(443, 312, 100, 40));
    slope.setBounds(area(547, 312, 106, 40));
    tension.setBounds(area(657, 312, 132, 40));
    floor.setBounds(area(793, 312, 103, 40));
    next.setBounds(area(902, 312, 40, 40));
    nextBank.setBounds(area(944, 312, 40, 40));

    for(size_t i = 0; i < curveButtons.size(); ++i)
        curveButtons[i]->setBounds(area(354 + static_cast<float>(i % 8) * 79, i < 8 ? 358 : 404, 74, 40));

    smoothing.setBounds(area(354, 450, 200, 40));
    lookahead.setBounds(area(558, 450, 200, 40));
    threshold.setBounds(area(762, 450, 222, 40));
    detectorHpf.setBounds(area(354, 496, 236, 40));
    detectorLpf.setBounds(area(594, 496, 236, 40));
    detectorMonitorButton.setBounds(area(834, 496, 150, 40));

    effectsPanel.setBounds(area(22, 552, 962, 198));
    lockOverlay.setBounds(content.getLocalBounds());
}

void DuckerEditor::paintDuckBooth(juce::Graphics& g, juce::Rectangle<float> area, float s) {
    const bool running = owner.visualRunning.load(std::memory_order_relaxed);
    const float phase = owner.visualPhase.load(std::memory_order_relaxed);
    const float pump = running ? std::pow(1.0f - juce::jlimit(0.0f, 1.0f, phase), 2.8f) : 0.0f;

    // Speaker cabinet behind DJ Duck
    const auto cabinet = area.reduced(area.getWidth() * 0.08f, area.getHeight() * 0.03f);
    g.setGradientFill(juce::ColourGradient(juce::Colour {0xff222e34}, cabinet.getTopLeft(), juce::Colour {0xff0e1518}, cabinet.getBottomRight(), false));
    g.fillRoundedRectangle(cabinet, 10 * s);
    g.setColour(look::muted.withAlpha(0.25f));
    g.drawRoundedRectangle(cabinet, 10 * s, 1.0f);

    // Glowing speaker rim & cone
    const auto centre = cabinet.getCentre();
    const float rimRadius = cabinet.getHeight() * 0.42f;
    glow(g, juce::Rectangle<float>(rimRadius * 2, rimRadius * 2).withCentre(centre).expanded(12 * s), look::mint.withAlpha(0.12f + pump * 0.35f));
    g.setColour(juce::Colour {0xff151e22});
    g.fillEllipse(juce::Rectangle<float>(rimRadius * 2, rimRadius * 2).withCentre(centre));
    g.setColour(look::mint.withAlpha(0.25f + pump * 0.5f));
    g.drawEllipse(juce::Rectangle<float>(rimRadius * 2, rimRadius * 2).withCentre(centre).reduced(3 * s), 2.0f);

    // Animated cone that pulses
    const float coneRadius = (rimRadius * 0.72f) + pump * 7.0f * s;
    g.setGradientFill(juce::ColourGradient(juce::Colour {0xff090f12}, centre, juce::Colour {0xff2c3a42}, centre.translated(coneRadius, 0), true));
    g.fillEllipse(juce::Rectangle<float>(coneRadius * 2, coneRadius * 2).withCentre(centre));

    // Concentric grooves
    for(int ring = 1; ring <= 3; ++ring) {
        g.setColour(look::muted.withAlpha(0.15f));
        g.drawEllipse(juce::Rectangle<float>(coneRadius * 2, coneRadius * 2).withCentre(centre).reduced(static_cast<float>(ring) * 5.0f * s), 1.0f);
    }

    // The speakers track quarter notes independently of the selected trigger mode.
    if (boothSpeaker) {
        const float phaseLeft = 1.0f - owner.artworkPhase();
        const float pulse = phaseLeft * phaseLeft;
        for (const float side : {-1.0f, 1.0f}) {
            const auto stack = juce::Rectangle<float>((32.0f + 4.0f * pulse) * s, (70.4f + 8.8f * pulse) * s)
                                   .withCentre(centre.translated(side * cabinet.getWidth() * 0.38f, 0.0f));
            boothSpeaker->drawWithin(g, stack, juce::RectanglePlacement::centred, 0.66f + 0.34f * pulse);
        }
    }

    // DJ Duck follows the ducking envelope.
    {
        const juce::Graphics::ScopedSaveState duckState(g);
        g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
        const auto duckBounds = cabinet.reduced(6 * s).translated(0, -4.0f * pump * s);
        g.setOpacity(1.0f); g.drawImage(mascot, duckBounds, juce::RectanglePlacement::centred);
    }
}

void DuckerEditor::paint(juce::Graphics& g) {
    g.fillAll(look::background);

    // Subtle brushed analog-cyber faceplate texture overlay
    if(faceplate.isValid()) {
        g.setOpacity(0.12f);
        g.drawImage(faceplate, getLocalBounds().toFloat(), juce::RectanglePlacement::stretchToFit);
        g.setOpacity(1.0f);
    }

    const float s = static_cast<float>(getWidth()) / 1000.0f;
    const float dy = contentShift * s;

    // Header branding
    g.setFont(juce::FontOptions(24 * s, juce::Font::bold));
    const float openWidth = static_cast<float>(juce::GlyphArrangement::getStringWidthInt(g.getCurrentFont(), "open"));
    drawText(g, "open", {24 * s, 10 * s + dy, openWidth + 4 * s, 26 * s}, 24 * s, look::paper, juce::Justification::centredLeft, true);
    drawText(g, "Ducker", {24 * s + openWidth + 1 * s, 10 * s + dy, 100 * s, 26 * s}, 24 * s, look::yellow, juce::Justification::centredLeft, true);
    drawText(g, "v" JucePlugin_VersionString, {24 * s + openWidth + 88 * s, 13 * s + dy, 52 * s, 20 * s}, 12.5f * s, look::muted.brighter(0.28f), juce::Justification::centredLeft, true);
    drawText(g, "Find your bounce.", {25 * s, 34 * s + dy, 180 * s, 17 * s}, 13.0f * s, look::muted.brighter(0.25f), juce::Justification::centredLeft, false);

    // Host / Trigger Sync Status Pill
    const int state = owner.syncState.load(std::memory_order_relaxed);
    const int mode = triggerModeIndex(owner);
    const bool ledOn = (mode == 0 && state == 2) || (mode != 0 && display.isFlashing());
    const juce::String status = mode == 1 ? "MIDI Trigger" : (mode == 2 ? "Audio Trigger"
        : (state == 2 ? juce::String(owner.hostBpm.load(std::memory_order_relaxed), 1) + " BPM" : (state == 1 ? "Host Stopped" : "No Sync")));

    const auto statusPill = juce::Rectangle<float>(214 * s, 13 * s + dy, 120 * s, 26 * s);
    g.setColour(look::panel.darker(0.2f));
    g.fillRoundedRectangle(statusPill, statusPill.getHeight() * 0.5f);
    g.setColour(look::muted.withAlpha(0.28f));
    g.drawRoundedRectangle(statusPill, statusPill.getHeight() * 0.5f, 1.0f);

    // Status LED dot
    g.setColour(ledOn ? look::mint : look::muted.withAlpha(0.5f));
    g.fillEllipse(statusPill.getX() + 10 * s, statusPill.getCentreY() - 3.5f * s, 7 * s, 7 * s);
    if(ledOn) glow(g, juce::Rectangle<float>(12 * s, 12 * s).withCentre({statusPill.getX() + 13.5f * s, statusPill.getCentreY()}), look::mint.withAlpha(0.4f));

    drawText(g, status, {statusPill.getX() + 20 * s, statusPill.getY(), statusPill.getWidth() - 26 * s, statusPill.getHeight()}, 12.5f * s, look::paper, juce::Justification::centred, false);

    // DJ Duck Booth Stage
    paintDuckBooth(g, {22 * s, 54 * s + dy, 310 * s, 182 * s}, s);

    // Subtle divider between left column and right tools
    g.setColour(look::muted.withAlpha(0.18f));
    g.drawVerticalLine(juce::roundToInt(342 * s), 16 * s + dy, 536 * s + dy);
    if(effectsExpanded) g.drawHorizontalLine(juce::roundToInt(546 * s + dy), 22 * s, 984 * s);
}

bool DuckerEditor::keyPressed(const juce::KeyPress& key) {
    const bool command = key.getModifiers().isCommandDown();
    const auto code = juce::CharacterFunctions::toUpperCase(static_cast<juce::juce_wchar>(key.getKeyCode()));
    if(command && code == 'Z') {
        if(key.getModifiers().isShiftDown()) owner.redoEdit();
        else owner.undoEdit();
        suiteBar.refresh();
        return true;
    }
    if(command && (code == 'Y')) {
        owner.redoEdit();
        suiteBar.refresh();
        return true;
    }
    return false;
}

void ParamLockOverlay::paint(juce::Graphics& g) {
    if(auto* parent = getParentComponent()) paintLocksIn(g, *parent);
}

void ParamLockOverlay::paintLocksIn(juce::Graphics& g, juce::Component& parent) {
    for(int i = 0; i < parent.getNumChildComponents(); ++i) {
        auto* child = parent.getChildComponent(i);
        if(child == this || !child->isVisible()) continue;
        const auto& props = child->getProperties();
        if(props.contains("paramLockId")) {
            const auto paramId = props["paramLockId"].toString();
            if(owner.isParamLocked(paramId)) {
                const bool isRadioGroup = paramId == "rate" || paramId == "trigger" || paramId == "curve";
                auto* button = dynamic_cast<juce::Button*>(child);
                if(!isRadioGroup || (button != nullptr && button->getToggleState())) {
                    const auto bounds = getLocalArea(child, child->getLocalBounds().toFloat());
                    constexpr float badgeW = 12.0f, badgeH = 13.0f;
                    juce::Rectangle<float> badge {
                        bounds.getRight() - badgeW - 2.0f,
                        bounds.getY() + 2.0f,
                        badgeW, badgeH
                    };
                    if(auto* slider = dynamic_cast<juce::Slider*>(child);
                       slider != nullptr && slider->getSliderStyle() == juce::Slider::RotaryHorizontalVerticalDrag) {
                        juce::Point<float> centre;
                        float radius = 0.0f;
                        if(slider->getComponentID() == "mix") {
                            const auto knobArea = bounds.withTrimmedBottom(bounds.getHeight() * 0.16f);
                            centre = knobArea.getCentre();
                            radius = std::min(knobArea.getWidth(), knobArea.getHeight()) * 0.46f;
                        } else {
                            const float s = bounds.getHeight() / 104.0f;
                            centre = {bounds.getCentreX(), bounds.getY() + 28.5f * s};
                            radius = 23.0f * s;
                        }
                        badge = juce::Rectangle<float>(badgeW, badgeH)
                            .withCentre(centre + juce::Point<float>(radius * 0.85f, -radius * 0.85f));
                    }
                    drawPadlockBadge(g, badge, child->getAlpha());
                }
            }
        }
        if(child->getNumChildComponents() > 0) paintLocksIn(g, *child);
    }
}

void ParamLockOverlay::mouseDown(const juce::MouseEvent& e) {
    if(!e.mods.isPopupMenu()) return;
    auto* target = e.originalComponent;
    if (target != nullptr && target->getComponentID() == "menu") {
        owner.midiCc.showAllParametersMenu(*target);
        return;
    }
    juce::String paramId;
    while(target != nullptr) {
        if(target->getProperties().contains("paramLockId")) {
            paramId = target->getProperties()["paramLockId"].toString();
            break;
        }
        target = target->getParentComponent();
    }
    if(paramId.isEmpty() || target == nullptr) return;
    juce::Component::SafePointer<ParamLockOverlay> safeThis(this);
    juce::Component::SafePointer<juce::Component> safeTarget(target);
    showParamLockMenu(owner, *target, paramId, [safeThis, safeTarget] {
        if(safeTarget != nullptr) safeTarget->repaint();
        if(safeThis != nullptr) safeThis->repaint();
    });
}
