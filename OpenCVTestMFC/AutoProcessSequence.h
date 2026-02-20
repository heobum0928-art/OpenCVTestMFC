#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <thread>

// AutoProcessSequence:
// "case 0 -> 1 -> 2 -> 3" 순환을 담당하는 전용 상태머신 클래스.
// 실제 이미지 취득/처리/결과 반영 동작은 외부(다이얼로그) 콜백으로 위임한다.
class AutoProcessSequence
{
public:
    enum class Mode
    {
        // 폴더 이미지 기반 오프라인 처리
        Offline = 0,
        // PLC/카메라 연동 온라인 처리
        Online = 1
    };

    enum class Step
    {
        // case 0: 임시 버퍼 준비
        Case0_Prepare = 0,
        // case 1: 프레임 취득
        Case1_AcquireFrame = 1,
        // case 2: 알고리즘 처리
        Case2_Process = 2,
        // case 3: 결과 반영/로그
        Case3_Publish = 3
    };

    using TickRequestFn = std::function<void()>;
    using StepRunnerFn = std::function<bool(Step)>;

public:
    AutoProcessSequence() = default;
    ~AutoProcessSequence();

    void SetMode(Mode mode);
    Mode GetMode() const;

    void SetTickIntervalMs(int intervalMs);
    int GetTickIntervalMs() const;

    // 스레드 시작: 주기마다 onTickRequest를 호출한다.
    void Start(const TickRequestFn& onTickRequest);
    // 스레드 정지.
    void Stop();
    // 스레드 일시 중지/재개.
    void Pause();
    void Resume();

    bool IsRunning() const;
    bool IsPaused() const;
    int GetCurrentCase() const;
    Step GetCurrentStep() const;

    // 상태(case/임시 플래그) 초기화.
    void Reset();

    // UI 스레드 Tick 처리:
    // stepRunner가 true를 반환하면 다음 case로 진행,
    // false면 시퀀스 종료 상태로 전환한다.
    bool HandleTick(const StepRunnerFn& stepRunner);

private:
    std::thread m_thread;
    std::atomic<bool> m_running{ false };
    std::atomic<bool> m_stopRequested{ false };
    std::atomic<bool> m_paused{ false };

    bool m_busy = false;
    int m_currentCase = 0;
    int m_tickIntervalMs = 100;
    Mode m_mode = Mode::Offline;
};
