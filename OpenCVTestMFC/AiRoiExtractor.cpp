#include "pch.h"
#include "AiRoiExtractor.h"

#include <opencv2/imgproc.hpp>

#include <algorithm>
#include <sstream>

namespace
{
// 네트워크 출력 마스크 해상도(고정)
constexpr int kNetSize = 512;

// 디버그용 컴포넌트 색상을 라벨 인덱스에서 생성한다.
cv::Scalar ColorFromIndex(int i)
{
    const int r = (37 * i + 17) % 255;
    const int g = (83 * i + 53) % 255;
    const int b = (131 * i + 91) % 255;
    return cv::Scalar(b, g, r);
}
}

// 정수값을 지정 범위 안으로 제한한다.
int AiRoiExtractor::ClampInt(int value, int minValue, int maxValue)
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

// 사각형이 이미지 밖으로 나가지 않도록 경계 안으로 잘라낸다.
cv::Rect AiRoiExtractor::ClampRectToSize(const cv::Rect& rect, const cv::Size& size)
{
    if (size.width <= 0 || size.height <= 0)
    {
        return cv::Rect();
    }

    const int x1 = ClampInt(rect.x, 0, size.width - 1);
    const int y1 = ClampInt(rect.y, 0, size.height - 1);
    const int x2 = ClampInt(rect.x + rect.width, x1 + 1, size.width);
    const int y2 = ClampInt(rect.y + rect.height, y1 + 1, size.height);
    return cv::Rect(x1, y1, x2 - x1, y2 - y1);
}

// AI 출력 마스크(512x512)에서 유효 리전을 뽑아 ROI/마스크를 원본 좌표계로 변환한다.
bool AiRoiExtractor::ExtractRoiAndRegionMask(const cv::Mat& outMaskFloat01_512,
                                             const cv::Size& originalSize,
                                             Result& out,
                                             const Options& options) const
{
    out = Result{};

    // 입력 형식 검증: float32, 512x512, 원본 크기 유효
    if (outMaskFloat01_512.empty() ||
        outMaskFloat01_512.type() != CV_32F ||
        outMaskFloat01_512.cols != kNetSize ||
        outMaskFloat01_512.rows != kNetSize ||
        originalSize.width <= 0 ||
        originalSize.height <= 0)
    {
        out.debugMessage = "Invalid input mask or image size.";
        return false;
    }

    // 1) float(0~1) -> uchar(0~255), 2) threshold로 binary 생성
    outMaskFloat01_512.convertTo(out.aiMaskU8_512, CV_8U, 255.0);
    cv::threshold(out.aiMaskU8_512, out.binaryMask_512,
                  std::max(0.0f, std::min(1.0f, options.binThreshold)) * 255.0,
                  255,
                  cv::THRESH_BINARY);

    // 3) morphology(open/close)로 작은 노이즈를 줄이고 리전을 정리한다.
    out.morphMask_512 = out.binaryMask_512.clone();
    const int openK = std::max(1, options.morphOpenKernel | 1);
    const int closeK = std::max(1, options.morphCloseKernel | 1);
    cv::Mat kernelOpen = cv::getStructuringElement(cv::MORPH_ELLIPSE, cv::Size(openK, openK));
    cv::Mat kernelClose = cv::getStructuringElement(cv::MORPH_ELLIPSE, cv::Size(closeK, closeK));
    cv::morphologyEx(out.morphMask_512, out.morphMask_512, cv::MORPH_OPEN, kernelOpen);
    cv::morphologyEx(out.morphMask_512, out.morphMask_512, cv::MORPH_CLOSE, kernelClose);

    // 4) 연결요소 분석(배경=0, 컴포넌트 라벨은 1부터)
    cv::Mat labels;
    cv::Mat stats;
    cv::Mat centroids;
    const int labelCount = cv::connectedComponentsWithStats(out.morphMask_512, labels, stats, centroids, 8, CV_32S);

    out.componentCount = std::max(0, labelCount - 1);
    if (labelCount <= 1)
    {
        out.debugMessage = "No connected components found.";
        cv::cvtColor(out.morphMask_512, out.ccDebugBgr_512, cv::COLOR_GRAY2BGR);
        return false;
    }

    // 5) 후보 점수 계산: 기본은 면적, 옵션에 따라 길쭉한 형태에 가중치 부여
    double bestScore = -1.0;
    int bestLabel = -1;
    out.ccDebugBgr_512 = cv::Mat::zeros(kNetSize, kNetSize, CV_8UC3);

    for (int label = 1; label < labelCount; ++label)
    {
        const int area = stats.at<int>(label, cv::CC_STAT_AREA);
        const int w = stats.at<int>(label, cv::CC_STAT_WIDTH);
        const int h = stats.at<int>(label, cv::CC_STAT_HEIGHT);
        if (area < options.minAreaPixels || w <= 0 || h <= 0)
        {
            continue;
        }

        const float ar1 = static_cast<float>(w) / static_cast<float>(h);
        const float ar2 = static_cast<float>(h) / static_cast<float>(w);
        const float elongatedAspect = std::max(ar1, ar2);

        double score = static_cast<double>(area);
        if (options.preferElongated)
        {
            score *= (elongatedAspect >= options.elongatedAspectMin) ? 1.3 : 0.8;
        }

        if (score > bestScore)
        {
            bestScore = score;
            bestLabel = label;
        }
    }

    if (bestLabel < 0)
    {
        out.debugMessage = "All components filtered out by min area/aspect rule.";
        cv::cvtColor(out.morphMask_512, out.ccDebugBgr_512, cv::COLOR_GRAY2BGR);
        return false;
    }

    // 6) 디버그 이미지: 각 컴포넌트 색칠 + bbox 표시(선택된 컴포넌트는 강조)
    for (int label = 1; label < labelCount; ++label)
    {
        cv::Mat componentMask = (labels == label);
        const cv::Scalar c = (label == bestLabel) ? cv::Scalar(0, 255, 255) : ColorFromIndex(label);
        out.ccDebugBgr_512.setTo(c, componentMask);

        const int x = stats.at<int>(label, cv::CC_STAT_LEFT);
        const int y = stats.at<int>(label, cv::CC_STAT_TOP);
        const int w = stats.at<int>(label, cv::CC_STAT_WIDTH);
        const int h = stats.at<int>(label, cv::CC_STAT_HEIGHT);
        cv::rectangle(out.ccDebugBgr_512, cv::Rect(x, y, w, h), c, (label == bestLabel) ? 2 : 1);
    }

    // 7) 선택된 컴포넌트 bbox/면적 정보
    const int bx = stats.at<int>(bestLabel, cv::CC_STAT_LEFT);
    const int by = stats.at<int>(bestLabel, cv::CC_STAT_TOP);
    const int bw = stats.at<int>(bestLabel, cv::CC_STAT_WIDTH);
    const int bh = stats.at<int>(bestLabel, cv::CC_STAT_HEIGHT);
    out.selectedArea = static_cast<double>(stats.at<int>(bestLabel, cv::CC_STAT_AREA));
    out.selectedLabel = bestLabel;

    // 8) 선택 리전을 원본 크기 마스크로 변환(최근접 이웃 유지)
    cv::Mat selectedMask = (labels == bestLabel);
    selectedMask.convertTo(selectedMask, CV_8U, 255);
    cv::resize(selectedMask, out.regionMaskOriginal, originalSize, 0.0, 0.0, cv::INTER_NEAREST);

    // 9) 512 좌표의 bbox를 원본 좌표로 스케일 변환 후 margin 적용
    const double sx = static_cast<double>(originalSize.width) / kNetSize;
    const double sy = static_cast<double>(originalSize.height) / kNetSize;
    const int ox = static_cast<int>(std::lround(bx * sx));
    const int oy = static_cast<int>(std::lround(by * sy));
    const int ow = std::max(1, static_cast<int>(std::lround(bw * sx)));
    const int oh = std::max(1, static_cast<int>(std::lround(bh * sy)));

    cv::Rect roiOriginal(ox, oy, ow, oh);
    roiOriginal.x -= std::max(0, options.marginPixels);
    roiOriginal.y -= std::max(0, options.marginPixels);
    roiOriginal.width += std::max(0, options.marginPixels) * 2;
    roiOriginal.height += std::max(0, options.marginPixels) * 2;
    out.roiRectOriginal = ClampRectToSize(roiOriginal, originalSize);

    // 10) 디버깅용 텍스트 메시지 생성
    std::ostringstream oss;
    oss << "components=" << out.componentCount
        << ", selectedLabel=" << out.selectedLabel
        << ", area=" << out.selectedArea
        << ", roi=[" << out.roiRectOriginal.x << "," << out.roiRectOriginal.y
        << "," << out.roiRectOriginal.width << "," << out.roiRectOriginal.height << "]";
    out.debugMessage = oss.str();

    out.success = true;
    return true;
}
