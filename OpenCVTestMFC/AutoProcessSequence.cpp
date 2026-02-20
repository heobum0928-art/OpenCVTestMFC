#include "pch.h"
#include "AutoProcessSequence.h"

#include <algorithm>
#include <chrono>

namespace
{
int ClampTickMs(int value)
{
    return std::clamp(value, 16, 2000);
}
}

AutoProcessSequence::~AutoProcessSequence()
{
    Stop();
}

void AutoProcessSequence::SetMode(Mode mode)
{
    m_mode = mode;
}

AutoProcessSequence::Mode AutoProcessSequence::GetMode() const
{
    return m_mode;
}

void AutoProcessSequence::SetTickIntervalMs(int intervalMs)
{
    m_tickIntervalMs = ClampTickMs(intervalMs);
}

int AutoProcessSequence::GetTickIntervalMs() const
{
    return m_tickIntervalMs;
}

void AutoProcessSequence::Start(const TickRequestFn& onTickRequest)
{
    Stop();
    Reset();

    m_stopRequested = false;
    m_paused = false;
    m_running = true;

    // 역할이 단순한 스레드:
    // 1) UI에 "한 단계 처리해달라" 요청
    // 2) interval 만큼 sleep
    m_thread = std::thread([this, onTickRequest]()
    {
        while (!m_stopRequested)
        {
            if (m_paused)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
                continue;
            }
            if (onTickRequest)
            {
                onTickRequest();
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(m_tickIntervalMs));
        }
        m_running = false;
    });
}

void AutoProcessSequence::Stop()
{
    m_stopRequested = true;
    if (m_thread.joinable())
    {
        m_thread.join();
    }
    m_running = false;
    m_busy = false;
    m_paused = false;
}

void AutoProcessSequence::Pause()
{
    if (m_running)
    {
        m_paused = true;
    }
}

void AutoProcessSequence::Resume()
{
    if (m_running)
    {
        m_paused = false;
    }
}

bool AutoProcessSequence::IsRunning() const
{
    return m_running;
}

bool AutoProcessSequence::IsPaused() const
{
    return m_paused;
}

int AutoProcessSequence::GetCurrentCase() const
{
    return m_currentCase;
}

AutoProcessSequence::Step AutoProcessSequence::GetCurrentStep() const
{
    return static_cast<Step>(m_currentCase);
}

void AutoProcessSequence::Reset()
{
    m_busy = false;
    m_currentCase = static_cast<int>(Step::Case0_Prepare);
}

bool AutoProcessSequence::HandleTick(const StepRunnerFn& stepRunner)
{
    if (!m_running || m_paused || m_busy || !stepRunner)
    {
        return true;
    }

    m_busy = true;
    const Step step = GetCurrentStep();

    const bool keepRunning = stepRunner(step);
    if (!keepRunning)
    {
        m_busy = false;
        m_running = false;
        return false;
    }

    m_currentCase += 1;
    if (m_currentCase > static_cast<int>(Step::Case3_Publish))
    {
        m_currentCase = static_cast<int>(Step::Case0_Prepare);
    }

    m_busy = false;
    return true;
}
