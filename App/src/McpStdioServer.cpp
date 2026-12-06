#include "McpStdioServer.h"

#include "McpPendingCalls.h"
#include "Logging.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <deque>
#include <iostream>
#include <mutex>

#if JUCE_WINDOWS
#include <io.h>
#include <windows.h>
#else
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <unistd.h>
#endif

namespace NextStudio::Mcp
{
struct StdioServer::InputState
{
    std::atomic<bool> active{true};
    std::atomic<bool> shutdownPosted{false};
    std::atomic<int> pendingDispatches{0};
    PendingCalls calls;
    // Also gates dispatch until a single stdin read batch has been admitted.
    std::mutex serverMutex;
    StdioServer *server{nullptr};

    std::mutex outputMutex;
    std::condition_variable outputReady;
    std::deque<std::string> output;
    size_t outputBytes = 0; // includes the writer's in-flight message
    size_t outputMessages = 0;
    bool draining = false;
    std::chrono::steady_clock::time_point drainDeadline;

    std::mutex finishedMutex;
    std::condition_variable finished;
    bool inputFinished = false;
    bool outputFinished = false;
};

namespace
{
int protocolOutput = -1;
constexpr auto ioPollInterval = std::chrono::milliseconds(20);
constexpr auto shutdownDrainTime = std::chrono::milliseconds(500);
constexpr size_t maximumOutputMessages = 128;
constexpr size_t maximumOutputQueueBytes = Server::maximumOutputBytes + 1; // framing newline

void dispatchClosed(const std::shared_ptr<StdioServer::InputState> &state, bool abortPending, const juce::String &reason)
{
    if (abortPending)
        state->active.store(false, std::memory_order_release);
    if (state->shutdownPosted.exchange(true, std::memory_order_acq_rel))
        return;
    juce::MessageManager::callAsync(
        [state, reason]
        {
            StdioServer *server = nullptr;
            {
                std::scoped_lock lock(state->serverMutex);
                server = state->server;
            }
            if (server != nullptr)
            {
                NS_LOG_INFO(app, reason);
                server->handleInputClosed();
            }
        });
}

void queueOutput(const std::shared_ptr<StdioServer::InputState> &state, const juce::String &message)
{
    if (message.isEmpty() || !state->active.load(std::memory_order_acquire))
        return;
    const auto bytes = static_cast<size_t>(message.getNumBytesAsUTF8()) + 1;
    {
        std::scoped_lock lock(state->outputMutex);
        if (state->draining)
            return;
        if (state->outputMessages < maximumOutputMessages && bytes <= maximumOutputQueueBytes - state->outputBytes)
        {
            state->output.emplace_back(message.toRawUTF8(), bytes - 1);
            state->output.back().push_back('\n');
            state->outputBytes += bytes;
            ++state->outputMessages;
            state->outputReady.notify_one();
            return;
        }
    }
    // We cannot reliably send another error on an exhausted output path.
    dispatchClosed(state, true, "MCP output queue limit exceeded; closing disposable session");
}

void dispatchLine(const std::shared_ptr<StdioServer::InputState> &state, std::string rawLine)
{
    if (!state->active.load(std::memory_order_acquire))
        return;
    if (!rawLine.empty() && rawLine.back() == '\r')
        rawLine.pop_back();
    const auto length = static_cast<int>(rawLine.size());
    if (rawLine.find('\0') != rawLine.npos || !juce::CharPointer_UTF8::isValidString(rawLine.data(), length))
    {
        queueOutput(state, Server::parseErrorResponse());
        return;
    }
    const auto line = juce::String::fromUTF8(rawLine.data(), length);

    juce::var parsed;
    juce::String error;
    if (!Server::parseRequest(line, parsed, error))
    {
        queueOutput(state, error);
        return;
    }
    const auto *message = parsed.getDynamicObject();
    if (message->getProperty("method").toString() == "notifications/cancelled")
    {
        if (auto *params = message->getProperty("params").getDynamicObject())
            state->calls.cancel(params->getProperty("requestId"));
        return;
    }

    constexpr int maximumPendingDispatches = 32;
    if (state->pendingDispatches.fetch_add(1, std::memory_order_acq_rel) >= maximumPendingDispatches)
    {
        state->pendingDispatches.fetch_sub(1, std::memory_order_acq_rel);
        queueOutput(state, Server::queueOverflowResponse(line));
        return;
    }

    const auto ticket = message->getProperty("method").toString() == "tools/call"
                            ? state->calls.enqueue(message->getProperty("id")) : PendingCalls::Ticket{};
    if (!juce::MessageManager::callAsync(
        [state, line, ticket]
        {
            StdioServer *server = nullptr;
            {
                std::scoped_lock lock(state->serverMutex);
                const auto admitted = state->calls.begin(ticket);
                if (state->active.load(std::memory_order_acquire) && admitted)
                    server = state->server;
            }
            if (server != nullptr)
                server->handleLine(line);
            state->pendingDispatches.fetch_sub(1, std::memory_order_acq_rel);
        }))
    {
        state->calls.begin(ticket);
        state->pendingDispatches.fetch_sub(1, std::memory_order_acq_rel);
    }
}

void consumeBytes(const std::shared_ptr<StdioServer::InputState> &state, std::string &pending, bool &discardingOversizedLine, const char *data, size_t size)
{
    // No application work or I/O under this lock. It makes admission and queued
    // cancellation within one read batch atomic relative to message dispatch.
    std::scoped_lock lock(state->serverMutex);
    for (size_t i = 0; i < size && state->active.load(std::memory_order_acquire); ++i)
    {
        const auto character = data[i];
        if (discardingOversizedLine)
        {
            if (character == '\n')
            {
                discardingOversizedLine = false;
                queueOutput(state, Server::oversizedInputResponse());
            }
            continue;
        }
        if (character == '\n')
        {
            dispatchLine(state, std::move(pending));
            pending.clear();
            continue;
        }
        pending.push_back(character);
        if (pending.size() > Server::maximumInputBytes)
        {
            pending.clear();
            discardingOversizedLine = true;
        }
    }
}

void markFinished(const std::shared_ptr<StdioServer::InputState> &state, bool &flag)
{
    std::scoped_lock lock(state->finishedMutex);
    flag = true;
    state->finished.notify_all();
}

void readInput(const std::shared_ptr<StdioServer::InputState> &state)
{
    std::string pending;
    bool discardingOversizedLine = false;
    char buffer[4096];

#if JUCE_WINDOWS
    const auto input = ::GetStdHandle(STD_INPUT_HANDLE);
    while (input != nullptr && input != INVALID_HANDLE_VALUE && state->active.load(std::memory_order_acquire))
    {
        DWORD bytesRead = 0;
        if (!::ReadFile(input, buffer, static_cast<DWORD>(sizeof(buffer)), &bytesRead, nullptr) || bytesRead == 0)
            break;
        consumeBytes(state, pending, discardingOversizedLine, buffer, static_cast<size_t>(bytesRead));
    }
#else
    while (state->active.load(std::memory_order_acquire))
    {
        pollfd descriptor{};
        descriptor.fd = STDIN_FILENO;
        descriptor.events = POLLIN;
        const auto ready = ::poll(&descriptor, 1, static_cast<int>(ioPollInterval.count()));
        if (ready < 0 && errno == EINTR)
            continue;
        if (ready < 0 || (descriptor.revents & (POLLERR | POLLNVAL)) != 0)
            break;
        if (ready == 0)
            continue;
        const auto bytesRead = ::read(STDIN_FILENO, buffer, sizeof(buffer));
        if (bytesRead < 0 && (errno == EINTR || errno == EAGAIN))
            continue;
        if (bytesRead <= 0)
            break;
        consumeBytes(state, pending, discardingOversizedLine, buffer, static_cast<size_t>(bytesRead));
    }
#endif

    if (state->active.load(std::memory_order_acquire))
    {
        std::scoped_lock lock(state->serverMutex);
        if (discardingOversizedLine)
            queueOutput(state, Server::oversizedInputResponse());
        else if (!pending.empty())
            dispatchLine(state, std::move(pending));
        dispatchClosed(state, false, "MCP stdin closed; closing disposable session");
    }
    markFinished(state, state->inputFinished);
}

bool writeOutput(const std::shared_ptr<StdioServer::InputState> &state, const std::string &message)
{
    size_t offset = 0;
    while (offset < message.size())
    {
        {
            std::scoped_lock lock(state->outputMutex);
            if ((!state->active.load(std::memory_order_acquire) && !state->draining)
                || (state->draining && std::chrono::steady_clock::now() >= state->drainDeadline))
                return false;
        }
#if JUCE_WINDOWS
        DWORD written = 0;
        const auto handle = reinterpret_cast<HANDLE>(::_get_osfhandle(protocolOutput));
        const auto size = static_cast<DWORD>(std::min<size_t>(4096, message.size() - offset));
        if (!::WriteFile(handle, message.data() + offset, size, &written, nullptr) || written == 0)
            return false;
#else
        pollfd descriptor{};
        descriptor.fd = protocolOutput;
        descriptor.events = POLLOUT;
        const auto ready = ::poll(&descriptor, 1, static_cast<int>(ioPollInterval.count()));
        if (ready < 0 && errno == EINTR)
            continue;
        if (ready < 0 || (descriptor.revents & (POLLERR | POLLHUP | POLLNVAL)) != 0)
            return false;
        if (ready == 0)
            continue;
        const auto written = ::write(protocolOutput, message.data() + offset, std::min<size_t>(4096, message.size() - offset));
        if (written < 0 && (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK))
            continue;
        if (written <= 0)
            return false;
#endif
        offset += static_cast<size_t>(written);
    }
    return true;
}

void runOutput(const std::shared_ptr<StdioServer::InputState> &state)
{
#if !JUCE_WINDOWS
    // Only the writer masks SIGPIPE. A disconnected peer becomes an ordinary
    // write failure; the audio thread and normal application signals are untouched.
    sigset_t signals;
    // These POSIX APIs may be expression macros on macOS, so do not qualify them.
    sigemptyset(&signals);
    sigaddset(&signals, SIGPIPE);
    if (::pthread_sigmask(SIG_BLOCK, &signals, nullptr) != 0)
    {
        dispatchClosed(state, true, "MCP failed to mask writer SIGPIPE");
        markFinished(state, state->outputFinished);
        return;
    }
#endif
    for (;;)
    {
        std::string message;
        {
            std::unique_lock lock(state->outputMutex);
            state->outputReady.wait(lock, [&] { return state->draining || !state->output.empty(); });
            if ((state->draining && (state->output.empty() || std::chrono::steady_clock::now() >= state->drainDeadline))
                || (!state->active.load(std::memory_order_acquire) && !state->draining))
                break;
            message = std::move(state->output.front());
            state->output.pop_front();
        }
        if (!writeOutput(state, message))
        {
            if (state->active.load(std::memory_order_acquire))
                dispatchClosed(state, true, "MCP output unavailable; closing disposable session");
            break;
        }
        {
            std::scoped_lock lock(state->outputMutex);
            state->outputBytes -= message.size();
            --state->outputMessages;
        }
    }
    markFinished(state, state->outputFinished);
}

int reserveStdoutForProtocol()
{
    std::cout.flush();
    std::cerr.flush();
    std::fflush(stdout);
    std::fflush(stderr);
#if JUCE_WINDOWS
    const auto descriptor = ::_dup(::_fileno(stdout));
    if (descriptor < 0)
        return -1;
    const auto handle = reinterpret_cast<HANDLE>(::_get_osfhandle(descriptor));
    if (!::SetHandleInformation(handle, HANDLE_FLAG_INHERIT, 0) || ::_dup2(::_fileno(stderr), ::_fileno(stdout)) != 0)
    {
        ::_close(descriptor);
        return -1;
    }
    ::SetStdHandle(STD_OUTPUT_HANDLE, ::GetStdHandle(STD_ERROR_HANDLE));
#else
    const auto descriptor = ::dup(STDOUT_FILENO);
    if (descriptor < 0)
        return -1;
    const auto flags = ::fcntl(descriptor, F_GETFL);
    if (flags < 0 || ::fcntl(descriptor, F_SETFL, flags | O_NONBLOCK) < 0
        || ::fcntl(descriptor, F_SETFD, FD_CLOEXEC) < 0 || ::dup2(STDERR_FILENO, STDOUT_FILENO) < 0)
    {
        ::close(descriptor);
        return -1;
    }
#endif
    std::ios::sync_with_stdio(true);
    return descriptor;
}

void joinWorker(std::thread &thread, const std::shared_ptr<StdioServer::InputState> &state, bool &finished,
                std::chrono::steady_clock::time_point cancelAfter)
{
    if (!thread.joinable())
        return;
    std::unique_lock lock(state->finishedMutex);
    while (!finished)
    {
#if JUCE_WINDOWS
        // Repeat cancellation: a one-shot CancelSynchronousIo can race with the
        // worker between its active check and entering ReadFile/WriteFile.
        if (std::chrono::steady_clock::now() >= cancelAfter)
            ::CancelSynchronousIo(static_cast<HANDLE>(thread.native_handle()));
#else
        juce::ignoreUnused(cancelAfter);
#endif
        state->finished.wait_for(lock, ioPollInterval);
    }
    lock.unlock();
    thread.join();
}
} // namespace

bool reserveProtocolStdout()
{
    if (protocolOutput >= 0)
        return true;
    protocolOutput = reserveStdoutForProtocol();
    return protocolOutput >= 0;
}

StdioServer::StdioServer(NextStudio::Debug::DebugHost &debugHost)
    : m_server(debugHost)
{
}

StdioServer::~StdioServer() { stop(); }

void StdioServer::start()
{
    if (m_inputState != nullptr)
        return;
    if (!reserveProtocolStdout())
    {
        NS_LOG_ERROR(app, "failed to reserve stdout for MCP protocol output");
        if (auto *app = juce::JUCEApplication::getInstance())
        {
            app->setApplicationReturnValue(1);
            app->quit();
        }
        return;
    }
    m_inputState = std::make_shared<InputState>();
    m_inputState->server = this;
    m_outputThread = std::thread(runOutput, m_inputState);
    m_inputThread = std::thread(readInput, m_inputState);
}

void StdioServer::stop()
{
    const auto state = m_inputState;
    if (state == nullptr)
        return;
    const auto now = std::chrono::steady_clock::now();
    {
        std::scoped_lock lock(state->outputMutex);
        state->draining = true;
        state->drainDeadline = now + shutdownDrainTime;
        state->active.store(false, std::memory_order_release);
    }
    state->outputReady.notify_all();
    joinWorker(m_inputThread, state, state->inputFinished, now);
    joinWorker(m_outputThread, state, state->outputFinished, now + shutdownDrainTime);
    {
        std::scoped_lock lock(state->serverMutex);
        state->server = nullptr;
    }
    m_inputState.reset();
}

void StdioServer::handleLine(const juce::String &line)
{
    jassert(juce::MessageManager::getInstance()->isThisTheMessageThread());
    queueOutput(m_inputState, m_server.handleMessage(line));
}

void StdioServer::handleInputClosed()
{
    jassert(juce::MessageManager::getInstance()->isThisTheMessageThread());
    if (auto *app = juce::JUCEApplication::getInstance())
        app->quit();
    stop();
}
} // namespace NextStudio::Mcp
