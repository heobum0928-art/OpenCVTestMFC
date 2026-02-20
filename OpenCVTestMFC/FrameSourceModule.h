#pragma once

#include <cstdint>
#include <functional>
#include <vector>
#include <afxstr.h>

// 프레임 소스가 반환하는 공통 데이터 구조.
// 다이얼로그 내부 ImageBuffer와 1:1 대응되도록 단순 구성한다.
struct FrameSourceFrame
{
    int width = 0;
    int height = 0;
    std::vector<uint8_t> bgr;
    CString label;
    int targetIndex = -1;

    bool IsValid() const;
};

// Offline 소스:
// 폴더 파일 목록에서 다음 인덱스 이미지를 읽어오는 역할 전용 클래스.
class OfflineFrameSource
{
public:
    using LoaderFn = std::function<bool(const CString& path, FrameSourceFrame& out)>;

    OfflineFrameSource(
        const std::vector<CString>& files,
        const int& currentIndexRef,
        const bool& loopRef,
        LoaderFn loader);

    bool TryAcquire(FrameSourceFrame& outFrame, CString& outReason) const;

private:
    const std::vector<CString>& m_files;
    const int& m_currentIndexRef;
    const bool& m_loopRef;
    LoaderFn m_loader;
};

// Online 소스:
// 추후 PLC/카메라 취득 로직을 넣을 자리.
class OnlineFrameSource
{
public:
    // PLC에서 "촬영 트리거 ON/OFF"를 읽어오는 콜백.
    // 반환값: 통신 성공/실패
    // outTriggered: true면 촬영 진행, false면 대기
    using PlcReadTriggerFn = std::function<bool(bool& outTriggered)>;

    // 카메라에서 1프레임을 받아오는 콜백.
    // 성공 시 outFrame(width/height/bgr) 채움.
    using CameraGrabFn = std::function<bool(FrameSourceFrame& outFrame)>;

public:
    void SetUsePlcTrigger(bool usePlcTrigger);
    bool GetUsePlcTrigger() const;

    void SetPlcReadTriggerFn(PlcReadTriggerFn fn);
    void SetCameraGrabFn(CameraGrabFn fn);

    bool TryAcquire(FrameSourceFrame& outFrame, CString& outReason) const;

private:
    bool m_usePlcTrigger = true;
    PlcReadTriggerFn m_plcReadTriggerFn;
    CameraGrabFn m_cameraGrabFn;
};
