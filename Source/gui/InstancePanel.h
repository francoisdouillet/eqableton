#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <array>

// List of the PrismEQ instances of the project, shown over the graph: name, curve, how much each
// one collides with this track. Pure UI: the EQDisplay owns the analysis and the other instances;
// rows only know ids, never pointers.
class InstancePanel : public juce::Component
{
public:
    static constexpr int kCurvePoints = 40;
    struct Row
    {
        int id = 0;
        juce::String name;
        bool self = false, bypassed = false, windowOpen = false, focused = false, silent = true;
        float collision = 0.0f;                          // 0..1 with this track
        double collisionFreq = 0.0;
        std::array<float, kCurvePoints> curveDb {};      // 20 Hz - 20 kHz
        bool operator== (const Row& o) const
        {
            return id == o.id && name == o.name && self == o.self && bypassed == o.bypassed && windowOpen == o.windowOpen && focused == o.focused
                && silent == o.silent && collision == o.collision && collisionFreq == o.collisionFreq && curveDb == o.curveDb;
        }
    };

    InstancePanel();
    ~InstancePanel() override;
    void setRows (const std::vector<Row>&);
    const std::vector<Row>& getRows() const { return data; }

    std::function<void (int id)> onFocus;                     // compare with this track only / with all
    std::function<void (int id)> onOpen;                      // adjust it from here
    std::function<void (int id, bool)> onBypass;
    std::function<void (int id, juce::String)> onRename;
    std::function<void()> onClose;

    int idealHeight() const;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct RowComponent;
    std::vector<Row> data;
    std::vector<std::unique_ptr<RowComponent>> rows;
    juce::Component list;
    juce::Viewport view;
    juce::TextButton closeBtn;

    static constexpr int kRow = 50, kHeader = 34, kFooter = 38;
};
