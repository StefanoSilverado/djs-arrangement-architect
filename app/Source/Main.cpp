#include "MainComponent.h"

class ArrangementApplication : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return "djs-arrangement-architect"; }
    const juce::String getApplicationVersion() override { return ARCH_VERSION; }
    bool moreThanOneInstanceAllowed() override { return false; }
    void initialise (const juce::String& command) override { window = std::make_unique<Window>(); anotherInstanceStarted (command); }
    void anotherInstanceStarted (const juce::String& command) override
    {
        const juce::File f (command.trim().unquoted());
        if (juce::File::isAbsolutePath (command.trim().unquoted()) && f.existsAsFile()) window->content().askToSave ([this, f] { window->content().receive ({ f }); });
    }
    void shutdown() override { window = nullptr; }
    void systemRequestedQuit() override { if (window == nullptr) quit(); else window->content().askToSave ([] { quit(); }); }

private:
    struct Window : juce::DocumentWindow
    {
        using Main = arch::app::MainComponent;
        Window() : DocumentWindow ("djs-arrangement-architect", djs::ui::DjsTokens::dark().backgroundPrimary, allButtons)
        {
            setUsingNativeTitleBar (true);
            auto* main = new Main();
            setContentOwned (main, true);
            addKeyListener (main);
            setResizable (true, true);
            djs::ui::DjsScalableContainer::applyFreeConstraints (*getConstrainer(), Main::referenceWidth, Main::referenceHeight, 0.7f, 2.4f);
            const auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay();
            const bool small = display != nullptr && display->userBounds.getWidth() < Main::referenceWidth + 40;
            centreWithSize (small ? (int) (Main::referenceWidth * 0.85f) : getWidth(), small ? (int) (Main::referenceHeight * 0.85f) : getHeight());
            setVisible (true);
        }
        Main& content() { return *dynamic_cast<Main*> (getContentComponent()); }
        void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }
    };
    std::unique_ptr<Window> window;
};

START_JUCE_APPLICATION (ArrangementApplication)
