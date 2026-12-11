#pragma once
#include "Core.h"

namespace arch::app
{
    /** The arrangement: sections, energy, tracks and clips. Wheel zooms, dragging edits, the rest is in the menus. */
    class ArrangementView : public juce::Component, private WorkspaceListener, private juce::ScrollBar::Listener
    {
    public:
        explicit ArrangementView (Workspace&);
        ~ArrangementView() override { ws.remove (this); }
        void resized() override;
        void paint (juce::Graphics&) override;
        void fit() { canvas.resetView(); }
        void setZoom (juce::Range<double> x) { canvas.setView ({ x, { 0, 1 } }); }
        juce::Range<double> zoom() const { return canvas.getView().x; }
        std::function<void()> onEditClip;         // a clip was double-clicked
        /** For the tests: the place of a clip, in this component. */
        juce::Rectangle<float> clipBounds (const juce::String& id) const;
        juce::Component& surface() { return canvas; }
        static constexpr int headerWidth = 168, sectionsHeight = 30, energyHeight = 46, barsHeight = 20, timeHeight = 16, rulerHeight = barsHeight + timeHeight, top = sectionsHeight + energyHeight + rulerHeight;

    private:
        struct Canvas : djs::ui::DjsZoomableGraph, juce::TooltipClient
        {
            explicit Canvas (ArrangementView& v) : owner (v) {}
            juce::Rectangle<float> getPlotArea() const override { return getLocalBounds().toFloat().withTrimmedTop ((float) top); }
            void paintGraph (juce::Graphics& g, const juce::Rectangle<float>&, const GraphView&) override { owner.paintCanvas (g); }
            void mouseDown (const juce::MouseEvent& e) override { owner.down (e); }
            void mouseDrag (const juce::MouseEvent& e) override { owner.drag (e); }
            void mouseUp (const juce::MouseEvent& e) override { owner.up (e); }
            void mouseMove (const juce::MouseEvent& e) override { owner.move (e); }
            void mouseDoubleClick (const juce::MouseEvent& e) override { owner.doubleClick (e); }
            void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override { if (e.mods.isShiftDown() || e.mods.isAltDown()) owner.scrollBy (-(std::abs (w.deltaY) > std::abs (w.deltaX) ? w.deltaY : w.deltaX) * 240.0f); else DjsZoomableGraph::mouseWheelMove (e, w); }
            juce::String getTooltip() override { return owner.tip; }
            ArrangementView& owner;
        };
        struct Headers : juce::Component, juce::SettableTooltipClient
        {
            explicit Headers (ArrangementView& v) : owner (v) {}
            void paint (juce::Graphics& g) override { owner.paintHeaders (g); }
            void mouseDown (const juce::MouseEvent& e) override { owner.headerDown (e); }
            void mouseDrag (const juce::MouseEvent& e) override { owner.headerDrag (e); }
            void mouseDoubleClick (const juce::MouseEvent& e) override { owner.headerReset (e); }
            void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override { owner.scrollBy (-w.deltaY * 240.0f); }
            ArrangementView& owner;
        };
        struct Playhead : juce::Component { explicit Playhead (ArrangementView& v) : owner (v) { setInterceptsMouseClicks (false, false); } void paint (juce::Graphics& g) override { owner.paintPlayhead (g); } ArrangementView& owner; };
        enum class Grab { none, pan, seek, loop, move, left, right, fadeIn, fadeOut, section };

        void projectChanged() override { refresh(); }
        void arrangementChanged() override { refresh(); }
        void mixChanged() override;
        void selectionChanged() override { canvas.repaint(); headers.repaint(); playhead.repaint(); }
        void playheadMoved() override;
        void scrollBarMoved (juce::ScrollBar*, double start) override { scroll = (int) start; canvas.repaint(); headers.repaint(); }
        void refresh();
        void scrollBy (float);
        void paintCanvas (juce::Graphics&); void paintHeaders (juce::Graphics&); void paintPlayhead (juce::Graphics&);
        void paintClip (juce::Graphics&, const Clip&, juce::Rectangle<float>, const Palette&, float lanePeak);
        void down (const juce::MouseEvent&); void drag (const juce::MouseEvent&); void up (const juce::MouseEvent&); void move (const juce::MouseEvent&); void doubleClick (const juce::MouseEvent&);
        void headerDown (const juce::MouseEvent&); void headerDrag (const juce::MouseEvent&); void headerReset (const juce::MouseEvent&);
        void clipMenu (const juce::String&, double beat); void laneMenu (const juce::String&, double beat); void sectionMenu (const juce::String&);
        double total() const { return juce::jmax (16.0, ws.totalBeats()); }
        float xOf (double beat) const; double beatAt (float x) const;
        int rowHeight() const; int laneAt (float y) const;
        juce::Rectangle<float> rowBounds (int lane) const;
        juce::Rectangle<float> boundsOf (const Clip&) const;
        const Clip* clipAt (juce::Point<float>, Grab* edge = nullptr) const;
        void stripAt (float x);

        Workspace& ws; Canvas canvas { *this }; Headers headers { *this }; Playhead playhead { *this }; juce::ScrollBar bar { true };
        std::vector<juce::String> lanes; std::vector<float> peaks, levels; int scroll = 0; juce::String tip;
        Grab grab = Grab::none; juce::String grabbed; double grabBeat = 0, shift = 0, edge = 0; bool dragged = false, copying = false; float lastX = -1; int headLane = -1;
    };
}
