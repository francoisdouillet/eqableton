#pragma once

#include <juce_events/juce_events.h>
#include <algorithm>
#include <atomic>
#include <vector>

class PrismEQProcessor;

// All the PrismEQ instances living in the same process (the other tracks of the project), shared
// through juce::SharedResourcePointer. A host that runs each plugin in its own process only
// shows one instance per process; VST3 and AU instances do not see each other.
//
// Threads: instances may be created on any thread (the list is locked). Everything else, including
// every use of another instance, happens on the message thread; remove() makes sure that nobody
// is using the instance that is going away.
class InstanceHub
{
public:
    struct Listener
    {
        virtual ~Listener() = default;
        // Message thread (or message manager locked), before the instance is destroyed: drop every reference now.
        virtual void instanceRemoved (PrismEQProcessor&) = 0;
        // Somebody else is about to show the full interface of this instance (its spectrum queues have
        // a single reader): stop showing it.
        virtual void instanceClaimed (PrismEQProcessor&, void* newOwner) = 0;
    };

    // Returns the number of the instance: the smallest one not in use ("PrismEQ 3")
    int add (PrismEQProcessor* p)
    {
        const juce::ScopedLock sl (lock);
        int number = 1;
        while (std::any_of (entries.begin(), entries.end(), [number] (const Entry& e) { return e.number == number; })) ++number;
        entries.push_back ({ p, number, nextId++ });
        return number;
    }

    void remove (PrismEQProcessor* p)
    {
        {
            const juce::ScopedLock sl (lock);
            entries.erase (std::remove_if (entries.begin(), entries.end(), [p] (const Entry& e) { return e.p == p; }), entries.end());
        }
        if (listeners.isEmpty()) return;             // no window is looking at the instances
        auto notify = [this, p] { listeners.call ([p] (Listener& l) { l.instanceRemoved (*p); }); };
        if (juce::MessageManager::existsAndIsCurrentThread()) notify();
        else if (juce::MessageManager::getInstanceWithoutCreating() != nullptr)
        {
            const juce::MessageManagerLock mml;
            notify();
        }
    }

    // ids are never reused: safe to keep, unlike pointers
    struct Entry { PrismEQProcessor* p; int number; int id; };
    std::vector<Entry> all() const { const juce::ScopedLock sl (lock); return entries; }
    PrismEQProcessor* find (int id) const
    {
        for (const auto& e : all()) if (e.id == id) return e.p;
        return nullptr;
    }
    int idOf (const PrismEQProcessor* p) const
    {
        for (const auto& e : all()) if (e.p == p) return e.id;
        return 0;
    }

    void claim (PrismEQProcessor& p, void* newOwner) { listeners.call ([&] (Listener& l) { l.instanceClaimed (p, newOwner); }); }

    // > 0 while at least one window compares the tracks: every instance then shares its spectrum
    std::atomic<int> watchers { 0 };
    juce::ListenerList<Listener> listeners;

private:
    juce::CriticalSection lock;
    std::vector<Entry> entries;
    int nextId = 1;
};
