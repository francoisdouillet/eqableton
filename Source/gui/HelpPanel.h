#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <memory>
#include <vector>

// The user guide, inside the plugin. Its text is docs/mode-emploi.md, embedded at build time: one
// single source for the plugin and for GitHub. Only this subset of Markdown is understood:
//   ## chapter    ### heading    - bullet    | key | explanation |    **bold**    plain paragraphs
class HelpPanel : public juce::Component
{
public:
    HelpPanel();
    ~HelpPanel() override;

    std::function<void()> onClose;
    void open();                                            // remembers the last chapter read
    void showChapter (int index);
    void search (const juce::String& words);

    struct Block { enum Type { heading, paragraph, bullet, row } type; juce::String text, detail; };
    struct Chapter { juce::String title; std::vector<Block> blocks; };
    static std::vector<Chapter> parse (const juce::String& markdown);
    static juce::String fold (const juce::String&);          // lower case, no accents, same length
    const std::vector<Chapter>& getChapters() const { return chapters; }
    int numResults() const { return results; }

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    struct Page;
    struct NavButton;
    void refresh();

    std::vector<Chapter> chapters;
    std::vector<std::unique_ptr<NavButton>> nav;
    int current = 0, results = 0;
    juce::String query;
    juce::TextEditor searchBox;
    juce::TextButton closeBtn;
    juce::Viewport view;
    std::unique_ptr<Page> page;
    static constexpr int kHeader = 54, kNav = 250;
};
