#pragma once
#include "Pages.h"

namespace arch::app
{
    class MainComponent : public juce::Component, public juce::FileDragAndDropTarget, public juce::KeyListener, private WorkspaceListener
    {
        djs::ui::DjsLookAndFeel lookAndFeel;
        Workspace ws;                                        // before everything that uses it
    public:
        static constexpr int referenceWidth = 1440, referenceHeight = 900;
        enum { material, arrange, reference, versions, guide, exporting, numPages };
        MainComponent();
        ~MainComponent() override;
        Workspace& workspace() { return ws; }
        void resized() override { container.setBounds (getLocalBounds()); }
        void paint (juce::Graphics& g) override { g.fillAll (paletteFor (*this).backgroundPrimary); }
        bool isInterestedInFileDrag (const juce::StringArray&) override { return ! ws.busy(); }
        void filesDropped (const juce::StringArray&, int, int) override;
        void fileDragEnter (const juce::StringArray&, int, int) override { content.dropping = true; content.repaint(); }
        void fileDragExit (const juce::StringArray&) override { content.dropping = false; content.repaint(); }
        using juce::Component::keyPressed;
        bool keyPressed (const juce::KeyPress&, juce::Component*) override;
        void showPage (int);
        void receive (const juce::Array<juce::File>&);      // audio or a project
        /** Saves, or asks whether to; then calls back if the work can go on. */
        void askToSave (std::function<void()> then);
        ArrangePage arrangePage; MaterialPage materialPage; GuidePage guidePage; ReferencePage referencePage; VersionsPage versionsPage; ExportPage exportPage; AudioSettings audioSettings;
        juce::Component& area() { return content; }

    private:
        struct Content : juce::Component
        {
            explicit Content (MainComponent& o) : owner (o) {}
            void resized() override { owner.layout(); }
            void paintOverChildren (juce::Graphics& g) override { if (dropping) { const auto& p = paletteFor (*this); g.setColour (p.accentPrimary); g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (3), 8, 3); } }
            MainComponent& owner; bool dropping = false;
        };
        void projectChanged() override; void arrangementChanged() override { updateHeader(); } void statusChanged() override { updateHeader(); }
        void updateHeader(); void layout();
        void choose (const juce::String& title, bool multiple, std::function<void (juce::Array<juce::File>)>, const juce::String& kinds = "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.m4a;*.ogg");
        void addAudio(); void addReference(); void open(); void saveAs (std::function<void()> then = {}); void saveNow (std::function<void()> then = {}); void fileMenu(); void exportTo (Workspace::ExportOptions); void savePdf();

        Content content { *this }; djs::ui::DjsScalableContainer container { content, referenceWidth, referenceHeight }; djs::ui::DjsHeaderBar header; djs::ui::DjsFooterBar footer;
        DjsButton file { "FILE..." }, undo { "UNDO" }, redo { "REDO" }, audio { "AUDIO" }, exportButton { "EXPORT" }; djs::ui::DjsStatusBadge status; djs::ui::DjsNavigationRail rail;
        std::array<Page*, numPages> pages { &materialPage, &arrangePage, &referencePage, &versionsPage, &guidePage, &exportPage };
        TransportBar transport; Welcome welcome; ProgressOverlay overlay; std::unique_ptr<juce::FileChooser> chooser; juce::TooltipWindow tooltips { &content, 700 };
        int current = 0; bool capturing = false;
    };
}
