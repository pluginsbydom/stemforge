#pragma once

#include <atomic>
#include <deque>
#include <JuceHeader.h>
#include "StemTypes.h"

namespace stemforge
{
class WorkerClient final : private juce::Thread,
                           private juce::AsyncUpdater
{
public:
    class Listener
    {
    public:
        virtual ~Listener() = default;
        virtual void workerProgress (double fraction, const juce::String& stage) = 0;
        virtual void workerCompleted (const SeparationResult& result) = 0;
        virtual void workerFailed (const juce::String& message) = 0;
    };

    WorkerClient();
    ~WorkerClient() override;

    void addListener (Listener* listener);
    void removeListener (Listener* listener);

    bool startJob (const juce::File& sourceFile,
                   const juce::File& outputDirectory,
                   const juce::String& device = "auto",
                   bool forceReprocess = false);
    void cancelJob();

    [[nodiscard]] bool isRunningJob() const noexcept { return running.load() || isThreadRunning(); }
    [[nodiscard]] juce::String currentJobId() const;

private:
    struct QueuedEvent
    {
        enum class Type { progress, complete, error } type = Type::progress;
        double fraction = 0.0;
        juce::String message;
        SeparationResult result;
    };

    void run() override;
    void handleAsyncUpdate() override;
    void enqueue (QueuedEvent event);
    void parseEventLine (const juce::String& line);
    juce::String createRequestLine() const;
    juce::StringArray resolveCommand() const;
    juce::File partialJobDirectory() const;

    mutable juce::CriticalSection stateLock;
    juce::ListenerList<Listener> listeners;
    std::deque<QueuedEvent> eventQueue;
    juce::File source;
    juce::File outputRoot;
    juce::String jobId;
    juce::String requestedDevice { "auto" };
    bool force = false;
    std::atomic<bool> running { false };
    std::atomic<bool> cancelled { false };

#if JUCE_WINDOWS
    void* workerJob = nullptr;
#elif JUCE_MAC
    int workerPid = 0; // also the id of the process group that holds everything the worker starts
#endif

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WorkerClient)
};
}
