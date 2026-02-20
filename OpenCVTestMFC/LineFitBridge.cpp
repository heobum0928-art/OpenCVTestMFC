#include "pch.h"
#include "LineFitBridge.h"

#include <opencv2/imgproc.hpp>

#include <algorithm>
#include <vector>

namespace
{
// ROI를 이미지 경계 안으로 잘라 안전한 처리 영역을 만든다.
cv::Rect ClipRoi(const cv::Rect& roi, const cv::Size& size)
{
    return roi & cv::Rect(0, 0, size.width, size.height);
}
}

// 편의 오버로드: 마스크 없이 내부 구현을 호출한다.
bool RunLineFitting(const cv::Mat& srcGray, const cv::Rect& roi, LineResult& out)
{
    cv::Mat emptyMask;
    return RunLineFitting(srcGray, roi, emptyMask, out);
}

// ROI에서 에지 포인트를 모아 직선을 피팅한다(마스크가 있으면 해당 영역만 사용).
bool RunLineFitting(const cv::Mat& srcGray, const cv::Rect& roi, const cv::Mat& regionMaskOriginal, LineResult& out)
{
    // 출력 구조체는 호출 시작 시 항상 기본값으로 초기화한다.
    out = LineResult{};

    // 입력은 Gray(1채널 8bit) 이미지여야 한다.
    if (srcGray.empty() || srcGray.type() != CV_8UC1)
    {
        out.message = "Invalid gray image.";
        return false;
    }

    // ROI가 이미지 밖을 벗어났을 수 있으므로 먼저 클리핑한다.
    const cv::Rect clipped = ClipRoi(roi, srcGray.size());
    if (clipped.width <= 1 || clipped.height <= 1)
    {
        out.message = "Invalid ROI.";
        return false;
    }

    // TODO: 여기에 프로젝트의 기존 라인피팅 함수를 직접 연결하세요.
    // 예시:
    // bool ok = ExistingLineFit(srcGray, clipped, outLineParam, outScore, ...);
    // if (ok) { ... LineResult 채우기 ...; return true; }

    // ROI 내부만 잘라 에지 추출을 수행한다.
    cv::Mat roiGray = srcGray(clipped);
    cv::Mat edges;
    cv::Canny(roiGray, edges, 40, 120);

    // Canny 결과에서 에지 픽셀 좌표를 모두 수집한다.
    std::vector<cv::Point> pts;
    cv::findNonZero(edges, pts);
    if (pts.empty())
    {
        out.message = "Not enough edge points.";
        return false;
    }

    std::vector<cv::Point2f> ptsf;
    ptsf.reserve(pts.size());

    // AI 리전 마스크가 전달됐고 크기/타입이 맞으면 마스크 필터링을 활성화한다.
    const bool hasMask =
        !regionMaskOriginal.empty() &&
        regionMaskOriginal.type() == CV_8UC1 &&
        regionMaskOriginal.size() == srcGray.size();

    // ROI 로컬 좌표를 전역 좌표로 환산해, 마스크 내부 점만 fitLine 입력으로 남긴다.
    for (const cv::Point& pLocal : pts)
    {
        const int gx = clipped.x + pLocal.x;
        const int gy = clipped.y + pLocal.y;
        if (hasMask)
        {
            if (gx < 0 || gx >= regionMaskOriginal.cols || gy < 0 || gy >= regionMaskOriginal.rows)
            {
                continue;
            }
            if (regionMaskOriginal.at<uchar>(gy, gx) == 0)
            {
                continue;
            }
        }
        ptsf.emplace_back(static_cast<float>(pLocal.x), static_cast<float>(pLocal.y));
    }

    if (ptsf.size() < 10)
    {
        out.message = hasMask ? "Not enough edge points inside AI region." : "Not enough edge points.";
        return false;
    }

    // 남은 점들로 2D 직선을 피팅한다. 결과는 (vx, vy, x0, y0).
    cv::fitLine(ptsf, out.lineParam, cv::DIST_L2, 0, 0.01, 0.01);

    const cv::Point2f dir(out.lineParam[0], out.lineParam[1]);
    const cv::Point2f pos(out.lineParam[2], out.lineParam[3]);
    const float len = static_cast<float>(std::max(clipped.width, clipped.height));

    // 피팅 중심점 기준으로 양쪽으로 확장한 두 점을 만들어 화면 표시용 endpoint로 사용한다.
    cv::Point2f p1Local = pos - dir * len;
    cv::Point2f p2Local = pos + dir * len;

    // 로컬 좌표를 원본(전역) 좌표로 환산해 결과에 저장한다.
    out.p1 = cv::Point2f(p1Local.x + clipped.x, p1Local.y + clipped.y);
    out.p2 = cv::Point2f(p2Local.x + clipped.x, p2Local.y + clipped.y);
    out.inlierCount = static_cast<int>(ptsf.size());
    out.score = std::min(1.0f, static_cast<float>(ptsf.size()) / 1000.0f);
    out.message = "Fallback fitLine result.";
    out.success = true;
    return true;
}
