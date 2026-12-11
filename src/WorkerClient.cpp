#include "WorkerClient.h"

#include <algorithm>
#include <cstring>
#include <string>
#include <vector>

#if JUCE_WINDOWS
 #define WIN32_LEAN_AND_MEAN
 #include <windows.h>
#endif

namespace stemforge
{
namespace
{
juce::String quoteArgument (juce::String value)
{
    value = value.replace ("\"", "\\\"");
    return "\"" + value + "\"";
}

juce::File installedWorkerFile()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
        .getChildFile ("StemForge")
        .getChildFile ("worker")
        .getChildFile ("stem_worker.exe");
}
}

WorkerClient::WorkerClient() : juce::Thread ("StemForge separation worker") {}

WorkerClient::~WorkerClient()
{
    cancelJob();
    signalThreadShouldExit();
    stopThread (5000);
    cancelPendingUpdate();
}

void WorkerClient::addListener (Listener* listener)    { listeners.add (listener); }
void WorkerClient::removeListener (Listener* listener) { listeners.remove (listener); }

juce::String WorkerClient::currentJobId() const
{
    const juce::ScopedLock lock (stateLock);
    return jobId;
}

bool WorkerClient::startJob (const juce::File& sourceFile,
                             const juce::File& outputDirectory,
                             const juce::String& device,
                             const bool forceReprocess)
{
    if (running.load() || ! sourceFile.existsAsFile())
        return false;

    if (! outputDirectory.createDirectory())
        return false;

    {
        const juce::ScopedLock lock (stateLock);
        source = sourceFile;
        outputRoot = outputDirectory;
        jobId = juce::Uuid().toString();
        requestedDevice = device;
        force = forceReprocess;
        eventQueue.clear();
    }

    cancelled.store (false);
    running.store (true);
    startThread();
    return true;
}

void WorkerClient::cancelJob()
{
    if (! running.load())
        return;

    cancelled.store (true);

#if JUCE_WINDOWS
    const juce::ScopedLock lock (stateLock);
    if (processHandle != nullptr)
        TerminateProcess (static_cast<HANDLE> (processHandle), 2);
#endif
}

juce::String WorkerClient::createRequestLine() const
{
    const juce::ScopedLock lock (stateLock);
    auto* object = new juce::DynamicObject();
    object->setProperty ("jobId", jobId);
    object->setProperty ("inputPath", source.getFullPathName());
    object->setProperty ("outputDir", outputRoot.getFullPathName());
    object->setProperty ("model", "htdemucs_6s");
    object->setProperty ("device", requestedDevice);
    object->setProperty ("force", force);
    return juce::JSON::toString (juce::var (object), true) + "\n";
}

juce::String WorkerClient::resolveCommandLine() const
{
    const auto installed = installedWorkerFile();
    if (installed.existsAsFile())
        return quoteArgument (installed.getFullPathName());

    const auto configuredWorker = juce::SystemStats::getEnvironmentVariable ("STEMFORGE_WORKER", {});
    if (configuredWorker.isNotEmpty())
        return quoteArgument (configuredWorker);

    auto script = juce::SystemStats::getEnvironmentVariable ("STEMFORGE_WORKER_SCRIPT", {});
    if (script.isEmpty())
        script = STEMFORGE_WORKER_SCRIPT;

    auto python = juce::SystemStats::getEnvironmentVariable ("STEMFORGE_PYTHON", {});
    if (python.isEmpty())
    {
        const auto portablePython = juce::File (script).getParentDirectory().getParentDirectory().getParentDirectory()
            .getChildFile (".tools").getChildFile ("python311").getChildFile ("python.exe");
        python = portablePython.existsAsFile() ? portablePython.getFullPathName() : "python";
    }

    return quoteArgument (python) + " -u " + quoteArgument (script);
}

juce::File WorkerClient::partialJobDirectory() const
{
    const juce::ScopedLock lock (stateLock);
    return outputRoot.getChildFile (".partial").getChildFile (jobId);
}

void WorkerClient::enqueue (QueuedEvent event)
{
    {
        const juce::ScopedLock lock (stateLock);
        eventQueue.push_back (std::move (event));
    }
    triggerAsyncUpdate();
}

void WorkerClient::handleAsyncUpdate()
{
    std::deque<QueuedEvent> events;
    {
        const juce::ScopedLock lock (stateLock);
        events.swap (eventQueue);
    }

    for (const auto& event : events)
    {
        if (event.type == QueuedEvent::Type::progress)
            listeners.call ([&] (Listener& listener) { listener.workerProgress (event.fraction, event.message); });
        else if (event.type == QueuedEvent::Type::complete)
            listeners.call ([&] (Listener& listener) { listener.workerCompleted (event.result); });
        else
            listeners.call ([&] (Listener& listener) { listener.workerFailed (event.message); });
    }
}

void WorkerClient::parseEventLine (const juce::String& line)
{
    const auto parsed = juce::JSON::parse (line);
    auto* object = parsed.getDynamicObject();
    if (object == nullptr)
        return;

    const auto type = object->getProperty ("type").toString();
    if (type == "progress")
    {
        QueuedEvent event;
        event.type = QueuedEvent::Type::progress;
        event.fraction = juce::jlimit (0.0, 1.0, static_cast<double> (object->getProperty ("fraction")));
        event.message = object->getProperty ("stage").toString();
        enqueue (std::move (event));
        return;
    }

    if (type == "error")
    {
        QueuedEvent event;
        event.type = QueuedEvent::Type::error;
        event.message = object->getProperty ("message").toString();
        if (event.message.isEmpty())
            event.message = "The separation worker reported an unknown error.";
        enqueue (std::move (event));
        return;
    }

    if (type != "complete")
        return;

    SeparationResult result;
    {
        const juce::ScopedLock lock (stateLock);
        result.sourceFile = source;
    }
    result.jobId = object->getProperty ("jobId").toString();
    result.manifestFile = juce::File (object->getProperty ("manifestPath").toString());
    result.sampleRate = static_cast<double> (object->getProperty ("sampleRate"));
    result.durationSeconds = static_cast<double> (object->getProperty ("duration"));
    result.cacheHit = static_cast<bool> (object->getProperty ("cached"));

    std::array<bool, stemCount> found {};
    if (auto* array = object->getProperty ("stems").getArray())
    {
        for (const auto& item : *array)
        {
            if (auto* stemObject = item.getDynamicObject())
            {
                const auto name = stemObject->getProperty ("name").toString();
                for (std::size_t index = 0; index < stemCount; ++index)
                {
                    if (name == stemNames[index])
                    {
                        result.stems[index] = { name, juce::File (stemObject->getProperty ("path").toString()) };
                        found[index] = true;
                    }
                }
            }
        }
    }

    if (std::find (found.begin(), found.end(), false) != found.end())
    {
        enqueue ({ QueuedEvent::Type::error, 0.0, "The worker returned an incomplete set of stems.", {} });
        return;
    }

    QueuedEvent event;
    event.type = QueuedEvent::Type::complete;
    event.result = std::move (result);
    enqueue (std::move (event));
}

void WorkerClient::run()
{
#if JUCE_WINDOWS
    SECURITY_ATTRIBUTES security {};
    security.nLength = sizeof (SECURITY_ATTRIBUTES);
    security.bInheritHandle = TRUE;

    HANDLE stdoutRead = nullptr, stdoutWrite = nullptr;
    HANDLE stdinRead = nullptr, stdinWrite = nullptr;
    bool terminalEventSeen = false;
    juce::String diagnostic;

    auto fail = [this] (const juce::String& message)
    {
        enqueue ({ QueuedEvent::Type::error, 0.0, message, {} });
    };

    if (! CreatePipe (&stdoutRead, &stdoutWrite, &security, 0)
        || ! SetHandleInformation (stdoutRead, HANDLE_FLAG_INHERIT, 0)
        || ! CreatePipe (&stdinRead, &stdinWrite, &security, 0)
        || ! SetHandleInformation (stdinWrite, HANDLE_FLAG_INHERIT, 0))
    {
        if (stdoutRead != nullptr) CloseHandle (stdoutRead);
        if (stdoutWrite != nullptr) CloseHandle (stdoutWrite);
        if (stdinRead != nullptr) CloseHandle (stdinRead);
        if (stdinWrite != nullptr) CloseHandle (stdinWrite);
        running.store (false);
        fail ("Could not create pipes for the separation worker.");
        return;
    }

    STARTUPINFOW startup {};
    startup.cb = sizeof (STARTUPINFOW);
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdInput = stdinRead;
    startup.hStdOutput = stdoutWrite;
    startup.hStdError = stdoutWrite;

    PROCESS_INFORMATION process {};
    auto command = resolveCommandLine();
    const std::wstring wideCommand (command.toWideCharPointer());
    std::vector<wchar_t> mutableCommand (wideCommand.begin(), wideCommand.end());
    mutableCommand.push_back (L'\0');

    const auto created = CreateProcessW (nullptr, mutableCommand.data(), nullptr, nullptr, TRUE,
                                         CREATE_NO_WINDOW, nullptr, nullptr, &startup, &process);
    CloseHandle (stdoutWrite);
    CloseHandle (stdinRead);

    if (! created)
    {
        CloseHandle (stdoutRead);
        CloseHandle (stdinWrite);
        running.store (false);
        fail ("Could not start the worker. Run scripts/bootstrap-worker.ps1 or set STEMFORGE_PYTHON.");
        return;
    }

    CloseHandle (process.hThread);
    {
        const juce::ScopedLock lock (stateLock);
        processHandle = process.hProcess;
    }

    const auto requestString = createRequestLine();
    const auto* request = requestString.toRawUTF8();
    const auto requestBytes = static_cast<DWORD> (std::strlen (request));
    DWORD written = 0;
    if (! WriteFile (stdinWrite, request, requestBytes, &written, nullptr) || written != requestBytes)
        diagnostic = "Could not send the separation request to the worker.";
    CloseHandle (stdinWrite);

    std::string pending;
    std::array<char, 4096> buffer {};
    DWORD bytesRead = 0;
    while (ReadFile (stdoutRead, buffer.data(), static_cast<DWORD> (buffer.size()), &bytesRead, nullptr) && bytesRead > 0)
    {
        pending.append (buffer.data(), bytesRead);
        std::size_t newline = 0;
        while ((newline = pending.find ('\n')) != std::string::npos)
        {
            auto rawLine = pending.substr (0, newline);
            pending.erase (0, newline + 1);
            auto line = juce::String::fromUTF8 (rawLine.data(), static_cast<int> (rawLine.size())).trim();
            if (line.isEmpty())
                continue;

            const auto parsed = juce::JSON::parse (line);
            if (auto* object = parsed.getDynamicObject())
            {
                const auto type = object->getProperty ("type").toString();
                terminalEventSeen = terminalEventSeen || type == "complete" || type == "error";
                parseEventLine (line);
            }
            else
            {
                diagnostic = line.substring (0, 600);
            }
        }
    }

    CloseHandle (stdoutRead);
    WaitForSingleObject (process.hProcess, 5000);
    DWORD exitCode = 1;
    GetExitCodeProcess (process.hProcess, &exitCode);
    CloseHandle (process.hProcess);
    {
        const juce::ScopedLock lock (stateLock);
        processHandle = nullptr;
    }

    if (cancelled.load())
    {
        partialJobDirectory().deleteRecursively();
        fail ("Separation cancelled.");
    }
    else if (! terminalEventSeen)
    {
        auto message = "The separation worker exited without a result (code " + juce::String (exitCode) + ").";
        if (diagnostic.isNotEmpty())
            message += " " + diagnostic;
        fail (message);
    }
#else
    enqueue ({ QueuedEvent::Type::error, 0.0, "This prototype worker launcher currently supports Windows only.", {} });
#endif

    running.store (false);
}
}
