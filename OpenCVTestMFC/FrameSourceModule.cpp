#include "pch.h"
#include "FrameSourceModule.h"

#include <utility>

bool FrameSourceFrame::IsValid() const
{
    if (width <= 0 || height <= 0)
    {
        return false;
    }
    const size_t expected = static_cast<size_t>(width) * static_cast<size_t>(height) * 3;
    return expected > 0 && bgr.size() >= expected;
}

OfflineFrameSource::OfflineFrameSource(
    const std::vector<CString>& files,
    const int& currentIndexRef,
    const bool& loopRef,
    LoaderFn loader)
    : m_files(files)
    , m_currentIndexRef(currentIndexRef)
    , m_loopRef(loopRef)
    , m_loader(std::move(loader))
{
}

bool OfflineFrameSource::TryAcquire(FrameSourceFrame& outFrame, CString& outReason) const
{
    outReason.Empty();
    outFrame = FrameSourceFrame{};

    if (m_files.empty())
    {
        outReason = _T("파일 목록이 비어 있음");
        return false;
    }

    int nextIndex = m_currentIndexRef + 1;
    if (m_currentIndexRef < 0)
    {
        nextIndex = 0;
    }

    if (nextIndex >= static_cast<int>(m_files.size()))
    {
        if (m_loopRef)
        {
            nextIndex = 0;
        }
        else
        {
            outReason = _T("마지막 프레임 도달(Loop OFF)");
            return false;
        }
    }

    const CString path = m_files[nextIndex];
    if (!m_loader || !m_loader(path, outFrame))
    {
        outReason = _T("오프라인 프레임 로드 실패: ") + path;
        return false;
    }

    outFrame.targetIndex = nextIndex;
    outFrame.label = path;
    return true;
}

bool OnlineFrameSource::TryAcquire(FrameSourceFrame& outFrame, CString& outReason) const
{
    outFrame = FrameSourceFrame{};
    outReason.Empty();

    // 1) PLC 트리거 확인 단계
    // Hardware 트리거 모드일 때는 PLC 신호가 ON이어야 촬영을 진행한다.
    if (m_usePlcTrigger)
    {
        if (!m_plcReadTriggerFn)
        {
            outReason = _T("[ONLINE] PLC ReadTrigger 콜백 미설정");
            return false;
        }

        bool triggered = false;
        if (!m_plcReadTriggerFn(triggered))
        {
            outReason = _T("[ONLINE] PLC 트리거 읽기 실패");
            return false;
        }

        if (!triggered)
        {
            outReason = _T("[ONLINE] PLC 트리거 대기 중");
            return false;
        }
    }

    // 2) 카메라 프레임 취득 단계
    if (!m_cameraGrabFn)
    {
        outReason = _T("[ONLINE] Camera Grab 콜백 미설정");
        return false;
    }
    if (!m_cameraGrabFn(outFrame))
    {
        outReason = _T("[ONLINE] 카메라 프레임 취득 실패");
        return false;
    }

    // 3) 취득 프레임 유효성 확인 단계
    if (!outFrame.IsValid())
    {
        outReason = _T("[ONLINE] 카메라 프레임 데이터가 비정상");
        return false;
    }

    if (outFrame.label.IsEmpty())
    {
        outFrame.label = _T("ONLINE_CAMERA_FRAME");
    }
    return true;
}

void OnlineFrameSource::SetUsePlcTrigger(bool usePlcTrigger)
{
    m_usePlcTrigger = usePlcTrigger;
}

bool OnlineFrameSource::GetUsePlcTrigger() const
{
    return m_usePlcTrigger;
}

void OnlineFrameSource::SetPlcReadTriggerFn(PlcReadTriggerFn fn)
{
    m_plcReadTriggerFn = std::move(fn);
}

void OnlineFrameSource::SetCameraGrabFn(CameraGrabFn fn)
{
    m_cameraGrabFn = std::move(fn);
}
