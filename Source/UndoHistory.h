#pragma once

#include <vector>

// Undo / redo history of edits made in the plugin window.
// A snapshot (all parameter values) is pushed just BEFORE an edit starts. Edits
// starting within mergeMs of the previous one are merged into a single step, so
// one mouse action that touches several parameters (creating a band, dragging
// several selected bands) is undone in one go. Host automation never pushes
// snapshots (it does not use edit gestures).
class UndoHistory
{
public:
    using Snapshot = std::vector<float>;

    explicit UndoHistory (int maxDepth = 100, double mergeMs = 400.0) : depth (maxDepth), merge (mergeMs) {}

    void push (Snapshot before, double nowMs)
    {
        if (nowMs - lastPushMs < merge) { lastPushMs = nowMs; return; }   // same user action
        lastPushMs = nowMs;
        undoStack.push_back (std::move (before));
        if ((int) undoStack.size() > depth) undoStack.erase (undoStack.begin());
        redoStack.clear();
    }

    bool canUndo() const { return ! undoStack.empty(); }
    bool canRedo() const { return ! redoStack.empty(); }

    // Returns the snapshot to apply; `current` becomes the redo (or undo) target.
    Snapshot undo (Snapshot current)
    {
        if (undoStack.empty()) return current;
        auto s = std::move (undoStack.back());
        undoStack.pop_back();
        redoStack.push_back (std::move (current));
        lastPushMs = -1e12;   // next edit always starts a new step
        return s;
    }

    Snapshot redo (Snapshot current)
    {
        if (redoStack.empty()) return current;
        auto s = std::move (redoStack.back());
        redoStack.pop_back();
        undoStack.push_back (std::move (current));
        lastPushMs = -1e12;
        return s;
    }

    void clear() { undoStack.clear(); redoStack.clear(); lastPushMs = -1e12; }

private:
    int depth;
    double merge, lastPushMs = -1e12;
    std::vector<Snapshot> undoStack, redoStack;
};
