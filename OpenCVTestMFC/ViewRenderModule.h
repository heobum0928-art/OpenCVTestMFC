#pragma once

#include <vector>
#include <cstdint>
#include <afxwin.h>

namespace ViewRenderModule
{
    struct PixelInfo
    {
        int x = 0;
        int y = 0;
        int gray = 0;
        int b = 0;
        int g = 0;
        int r = 0;
    };

    struct DrawResult
    {
        CRect imageRect;
        double scale = 1.0;
    };

    // 줌/팬이 반영된 프레임을 뷰 영역에 그린다.
    DrawResult DrawFrame(
        HDC hdc,
        const CRect& viewRect,
        COLORREF backgroundColor,
        const std::vector<uint8_t>& bgr,
        int width,
        int height,
        double zoomFactor,
        const CPoint& panOffset = CPoint(0, 0));

    // 화면 좌표를 원본 픽셀 좌표로 역변환해 픽셀 정보를 읽는다.
    bool TryGetPixelInfo(
        const CPoint& point,
        const CRect& imageRect,
        double scale,
        const std::vector<uint8_t>& bgr,
        int width,
        int height,
        PixelInfo& out);
}
