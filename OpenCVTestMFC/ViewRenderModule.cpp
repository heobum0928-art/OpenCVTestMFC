#include "pch.h"
#include "ViewRenderModule.h"

#include <cmath>

namespace
{
// 두 값 중 작은 값을 반환한다(뷰 fit 스케일 계산에 사용).
double MinDouble(double a, double b)
{
    return a < b ? a : b;
}

// 두 값 중 큰 값을 반환한다(최소 스케일 보장에 사용).
double MaxDouble(double a, double b)
{
    return a > b ? a : b;
}

// 정수 최대값을 반환한다.
int MaxInt(int a, int b)
{
    return a > b ? a : b;
}

// 값/좌표를 유효 범위로 제한한다.
int ClampInt(int value, int minValue, int maxValue)
{
    if (value < minValue)
    {
        return minValue;
    }
    if (value > maxValue)
    {
        return maxValue;
    }
    return value;
}
}

namespace ViewRenderModule
{
// 전달된 BGR 버퍼를 뷰 영역에 맞춰 렌더링하고, 실제 화면에 그려진 이미지 사각형/스케일을 반환한다.
DrawResult DrawFrame(
    HDC hdc,
    const CRect& viewRect,
    COLORREF backgroundColor,
    const std::vector<uint8_t>& bgr,
    int width,
    int height,
    double zoomFactor,
    const CPoint& panOffset)
{
    DrawResult result;
    // 그릴 영역 크기가 0이면 작업할 수 없다.
    const int viewW = viewRect.Width();
    const int viewH = viewRect.Height();
    if (viewW <= 0 || viewH <= 0)
    {
        return result;
    }

    // 깜빡임 방지를 위해 메모리 DC(백버퍼)에 먼저 그린 뒤 한 번에 화면에 복사한다.
    HDC memDc = CreateCompatibleDC(hdc);
    HBITMAP memBmp = CreateCompatibleBitmap(hdc, viewW, viewH);
    HGDIOBJ oldBmp = SelectObject(memDc, memBmp);

    // 백버퍼를 배경색으로 초기화한다.
    RECT localRect{ 0, 0, viewW, viewH };
    HBRUSH brush = CreateSolidBrush(backgroundColor);
    FillRect(memDc, &localRect, brush);
    DeleteObject(brush);

    // 입력 이미지가 없으면 배경만 화면에 출력하고 종료한다.
    if (width <= 0 || height <= 0)
    {
        BitBlt(hdc, viewRect.left, viewRect.top, viewW, viewH, memDc, 0, 0, SRCCOPY);
        SelectObject(memDc, oldBmp);
        DeleteObject(memBmp);
        DeleteDC(memDc);
        return result;
    }

    const size_t expected = static_cast<size_t>(width) * height * 3;
    // 버퍼 크기가 부족하면 잘못된 입력으로 판단하고 배경만 출력한다.
    if (bgr.size() < expected)
    {
        BitBlt(hdc, viewRect.left, viewRect.top, viewW, viewH, memDc, 0, 0, SRCCOPY);
        SelectObject(memDc, oldBmp);
        DeleteObject(memBmp);
        DeleteDC(memDc);
        return result;
    }

    // 이미지가 뷰 영역 밖으로 그려지지 않도록 clip을 설정한다.
    const int savedDc = SaveDC(memDc);
    IntersectClipRect(memDc, 0, 0, viewW, viewH);

    // 뷰에 꽉 차도록 맞추는 fit 스케일에 사용자 zoomFactor를 곱해 최종 배율을 계산한다.
    const double sx = static_cast<double>(viewW) / width;
    const double sy = static_cast<double>(viewH) / height;
    const double fit = MinDouble(sx, sy);
    const double scale = MaxDouble(0.01, fit * zoomFactor);
    const int drawW = MaxInt(1, static_cast<int>(std::lround(width * scale)));
    const int drawH = MaxInt(1, static_cast<int>(std::lround(height * scale)));
    const int centerX = (viewW - drawW) / 2;
    const int centerY = (viewH - drawH) / 2;

    // 기본 위치는 가운데 정렬이며, panOffset이 있으면 이동한다.
    int drawX = centerX + panOffset.x;
    int drawY = centerY + panOffset.y;

    // 이미지가 뷰보다 클 때는 팬이 과도하게 벗어나지 않게 X 범위를 제한한다.
    if (drawW > viewW)
    {
        const int minX = viewW - drawW;
        const int maxX = 0;
        drawX = ClampInt(drawX, minX, maxX);
    }
    else
    {
        drawX = centerX;
    }

    // 이미지가 뷰보다 클 때는 팬이 과도하게 벗어나지 않게 Y 범위를 제한한다.
    if (drawH > viewH)
    {
        const int minY = viewH - drawH;
        const int maxY = 0;
        drawY = ClampInt(drawY, minY, maxY);
    }
    else
    {
        drawY = centerY;
    }

    // StretchDIBits에 넘길 비트맵 포맷(24bit BGR, top-down)을 설정한다.
    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = width;
    bmi.bmiHeader.biHeight = -height;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 24;
    bmi.bmiHeader.biCompression = BI_RGB;

    // 고품질 스케일링으로 백버퍼에 이미지를 렌더링한다.
    SetStretchBltMode(memDc, HALFTONE);
    StretchDIBits(
        memDc,
        drawX, drawY, drawW, drawH,
        0, 0, width, height,
        bgr.data(),
        &bmi,
        DIB_RGB_COLORS,
        SRCCOPY);

    // 백버퍼 -> 실제 화면으로 한 번에 복사한다.
    RestoreDC(memDc, savedDc);
    BitBlt(hdc, viewRect.left, viewRect.top, viewW, viewH, memDc, 0, 0, SRCCOPY);

    // GDI 리소스를 정리한다.
    SelectObject(memDc, oldBmp);
    DeleteObject(memBmp);
    DeleteDC(memDc);

    // 호출 측에서 좌표 변환에 쓰도록 실제 그려진 이미지 사각형/배율을 저장한다.
    result.imageRect = CRect(
        viewRect.left + drawX,
        viewRect.top + drawY,
        viewRect.left + drawX + drawW,
        viewRect.top + drawY + drawH);
    result.scale = scale;
    return result;
}

// 화면 좌표(point)를 원본 이미지 좌표로 변환해 픽셀(BGR/Gray) 값을 읽어온다.
bool TryGetPixelInfo(
    const CPoint& point,
    const CRect& imageRect,
    double scale,
    const std::vector<uint8_t>& bgr,
    int width,
    int height,
    PixelInfo& out)
{
    // 유효 범위를 벗어난 좌표나 비정상 입력은 실패 처리한다.
    if (width <= 0 || height <= 0 || scale <= 0.0 || imageRect.IsRectEmpty() || !imageRect.PtInRect(point))
    {
        return false;
    }

    const size_t expected = static_cast<size_t>(width) * height * 3;
    if (bgr.size() < expected)
    {
        return false;
    }

    // 좌표를 imageRect 기준 로컬 좌표로 바꾼 뒤 scale을 나눠 원본 픽셀 좌표를 구한다.
    const double localX = static_cast<double>(point.x - imageRect.left);
    const double localY = static_cast<double>(point.y - imageRect.top);
    const int ix = ClampInt(static_cast<int>(localX / scale), 0, width - 1);
    const int iy = ClampInt(static_cast<int>(localY / scale), 0, height - 1);

    // BGR 순서로 읽고, 표시용 Gray(가중 평균)도 함께 계산한다.
    const size_t p = (static_cast<size_t>(iy) * width + ix) * 3;
    const int b = bgr[p + 0];
    const int g = bgr[p + 1];
    const int r = bgr[p + 2];
    const int gray = (b * 11 + g * 59 + r * 30) / 100;

    out.x = ix;
    out.y = iy;
    out.gray = gray;
    out.b = b;
    out.g = g;
    out.r = r;
    return true;
}
}
