#include "pch.h"
#include "VisionAlgorithmModule.h"

#include <opencv2/opencv.hpp>

namespace
{
// 에지 탐색에 필요한 최소 파라미터를 내부용으로 묶는다.
struct EdgeDetectionParams
{
    double threshold = 20.0;
    VisionAlgorithmModule::EdgePolarity polarity = VisionAlgorithmModule::EdgePolarity::All;
    VisionAlgorithmModule::EdgeSelection selection = VisionAlgorithmModule::EdgeSelection::First;
};

// 정수값을 지정된 범위 안으로 제한한다.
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

// BGR 바이트 배열(폭/높이 포함)을 OpenCV Mat(CV_8UC3)로 변환한다.
cv::Mat VectorToMat(const std::vector<uint8_t>& bgr, int width, int height)
{
    if (width <= 0 || height <= 0)
    {
        return cv::Mat();
    }

    // 1픽셀당 3바이트(BGR) 기준으로 입력 버퍼 크기를 검증한다.
    const size_t expected = static_cast<size_t>(width) * height * 3;
    if (bgr.size() < expected)
    {
        return cv::Mat();
    }

    cv::Mat mat(height, width, CV_8UC3);
    const size_t rowBytes = static_cast<size_t>(width) * 3;
    for (int y = 0; y < height; ++y)
    {
        memcpy(mat.ptr(y), bgr.data() + static_cast<size_t>(y) * rowBytes, rowBytes);
    }
    return mat;
}

// OpenCV Mat를 BGR 바이트 배열로 변환한다(입력 타입이 Gray/BGRA면 BGR로 통일).
bool MatToVector(const cv::Mat& mat, std::vector<uint8_t>& bgr, int& width, int& height)
{
    if (mat.empty())
    {
        return false;
    }

    cv::Mat out;
    if (mat.type() == CV_8UC3)
    {
        out = mat;
    }
    else if (mat.type() == CV_8UC1)
    {
        cv::cvtColor(mat, out, cv::COLOR_GRAY2BGR);
    }
    else if (mat.type() == CV_8UC4)
    {
        cv::cvtColor(mat, out, cv::COLOR_BGRA2BGR);
    }
    else
    {
        return false;
    }

    width = out.cols;
    height = out.rows;
    bgr.assign(static_cast<size_t>(width) * height * 3, 0);

    const size_t rowBytes = static_cast<size_t>(width) * 3;
    for (int y = 0; y < height; ++y)
    {
        memcpy(bgr.data() + static_cast<size_t>(y) * rowBytes, out.ptr(y), rowBytes);
    }
    return true;
}

// 1차원 프로파일에서 조건(강도/극성/선택 방식)에 맞는 에지 인덱스를 찾는다.
int FindEdgeIndex(const std::vector<double>& profile, const EdgeDetectionParams& params)
{
    std::vector<std::pair<int, double>> candidates;
    const int length = static_cast<int>(profile.size());
    for (int i = 1; i < length - 1; ++i)
    {
        // 중앙 차분으로 국소 변화량(gradient)을 계산한다.
        const double diff = profile[i + 1] - profile[i - 1];
        const double grad = std::abs(diff);
        if (grad < params.threshold)
        {
            continue;
        }

        // 극성 조건(light->dark / dark->light / all)을 적용한다.
        bool match = false;
        if (params.polarity == VisionAlgorithmModule::EdgePolarity::All)
        {
            match = true;
        }
        else if (params.polarity == VisionAlgorithmModule::EdgePolarity::LightToDark)
        {
            match = diff < 0.0;
        }
        else if (params.polarity == VisionAlgorithmModule::EdgePolarity::DarkToLight)
        {
            match = diff > 0.0;
        }

        if (match)
        {
            candidates.emplace_back(i, grad);
        }
    }

    if (candidates.empty())
    {
        return -1;
    }

    // 후보 선택 정책(처음/마지막/최대 그래디언트)에 따라 인덱스를 반환한다.
    if (params.selection == VisionAlgorithmModule::EdgeSelection::First)
    {
        return candidates.front().first;
    }
    if (params.selection == VisionAlgorithmModule::EdgeSelection::Last)
    {
        return candidates.back().first;
    }

    auto maxIt = std::max_element(
        candidates.begin(),
        candidates.end(),
        [](const std::pair<int, double>& a, const std::pair<int, double>& b) { return a.second < b.second; });
    return maxIt->first;
}

// p1->p2 선분을 sampleCount 등분해 밝기 프로파일을 뽑는다.
std::vector<double> SampleLineProfile(const cv::Mat& gray, cv::Point p1, cv::Point p2, int sampleCount)
{
    std::vector<double> profile(sampleCount, 0.0);
    for (int i = 0; i < sampleCount; ++i)
    {
        const double t = sampleCount > 1 ? static_cast<double>(i) / (sampleCount - 1) : 0.0;
        const int x = static_cast<int>(std::lround(p1.x + t * (p2.x - p1.x)));
        const int y = static_cast<int>(std::lround(p1.y + t * (p2.y - p1.y)));
        if (x >= 0 && x < gray.cols && y >= 0 && y < gray.rows)
        {
            profile[i] = gray.at<uchar>(y, x);
        }
    }
    return profile;
}

// 점 집합의 상/하위 일부를 잘라(Trim) 이상치 영향을 줄인다.
void SigmaFilter(std::vector<cv::Point2f>& points, double ratio)
{
    if (points.size() < 5)
    {
        return;
    }

    // y축 기준 정렬 후 양 끝을 잘라내는 단순한 robust 필터.
    std::sort(points.begin(), points.end(), [](const cv::Point2f& a, const cv::Point2f& b) { return a.y < b.y; });
    int clip = static_cast<int>(points.size() * ratio);
    const int maxClip = static_cast<int>((points.size() - 1) / 2);
    clip = ClampInt(clip, 0, maxClip);
    points = std::vector<cv::Point2f>(points.begin() + clip, points.end() - clip);
}

// ROI 내부를 스캔하며 각 스캔라인에서 에지 점 1개를 찾아 로컬 좌표로 수집한다.
int ScanEdges(
    const cv::Mat& gray,
    const cv::Rect& roi,
    int sampleCount,
    int step,
    int directionAngle,
    const EdgeDetectionParams& edgeParams,
    std::vector<cv::Point2f>& outLocalPoints)
{
    outLocalPoints.clear();
    if (gray.empty() || sampleCount < 3 || step <= 0 || roi.width <= 1 || roi.height <= 1)
    {
        return 0;
    }

    // ROI를 프레임 경계에 맞게 잘라 안전한 영역으로 만든다.
    const cv::Rect frameRect(0, 0, gray.cols, gray.rows);
    const cv::Rect clippedRoi = roi & frameRect;
    if (clippedRoi.width <= 1 || clippedRoi.height <= 1)
    {
        return 0;
    }

    // 각도 기반 스캔 방향 벡터를 만들고, 가로/세로 스캔 축을 결정한다.
    const double rad = directionAngle * CV_PI / 180.0;
    const double cosA = std::cos(rad);
    const double sinA = std::sin(rad);
    const bool horizontalScan = std::abs(cosA) >= std::abs(sinA);
    const int scanCount = horizontalScan ? clippedRoi.height : clippedRoi.width;

    for (int i = 0; i < scanCount; i += step)
    {
        cv::Point p1;
        if (horizontalScan)
        {
            p1.y = clippedRoi.y + i;
            p1.x = (cosA >= 0.0) ? clippedRoi.x : (clippedRoi.x + clippedRoi.width - 1);
        }
        else
        {
            p1.x = clippedRoi.x + i;
            p1.y = (sinA >= 0.0) ? clippedRoi.y : (clippedRoi.y + clippedRoi.height - 1);
        }

        const int scanLength = horizontalScan ? clippedRoi.width : clippedRoi.height;
        cv::Point p2(
            static_cast<int>(std::lround(p1.x + (scanLength - 1) * cosA)),
            static_cast<int>(std::lround(p1.y + (scanLength - 1) * sinA)));

        const std::vector<double> profile = SampleLineProfile(gray, p1, p2, sampleCount);
        const int edgeIndex = FindEdgeIndex(profile, edgeParams);
        if (edgeIndex < 0)
        {
            continue;
        }

        // edgeIndex를 선분 보간 좌표로 변환한다.
        const double t = sampleCount > 1 ? static_cast<double>(edgeIndex) / (sampleCount - 1) : 0.0;
        const float x = static_cast<float>(p1.x + t * (p2.x - p1.x));
        const float y = static_cast<float>(p1.y + t * (p2.y - p1.y));

        // ROI 내부 점만 로컬 좌표(roi 기준)로 저장한다.
        if (x >= clippedRoi.x && x < clippedRoi.x + clippedRoi.width &&
            y >= clippedRoi.y && y < clippedRoi.y + clippedRoi.height)
        {
            outLocalPoints.emplace_back(x - clippedRoi.x, y - clippedRoi.y);
        }
    }

    return static_cast<int>(outLocalPoints.size());
}

// ROI, 점군, 피팅 라인을 시각적으로 오버레이한다.
void DrawEdgeOverlay(
    cv::Mat& image,
    const cv::Rect& roi,
    const std::vector<cv::Point2f>& localPoints,
    bool hasLine,
    const cv::Vec4f& line)
{
    cv::rectangle(image, roi, cv::Scalar(50, 220, 80), 2);

    // 로컬 좌표를 전역 좌표로 되돌려 점을 표시한다.
    for (size_t i = 0; i < localPoints.size(); ++i)
    {
        const cv::Point pt(
            static_cast<int>(std::lround(localPoints[i].x + roi.x)),
            static_cast<int>(std::lround(localPoints[i].y + roi.y)));
        cv::circle(image, pt, 2, cv::Scalar(0, 220, 255), -1, cv::LINE_AA);
    }

    if (hasLine)
    {
        // fitLine 결과(vx,vy,x0,y0)를 긴 직선으로 확장 후 ROI 내부 구간만 그린다.
        const cv::Point2f dir(line[0], line[1]);
        const cv::Point2f pos(line[2] + roi.x, line[3] + roi.y);
        cv::Point p1(
            static_cast<int>(std::lround(pos.x - dir.x * 10000.0f)),
            static_cast<int>(std::lround(pos.y - dir.y * 10000.0f)));
        cv::Point p2(
            static_cast<int>(std::lround(pos.x + dir.x * 10000.0f)),
            static_cast<int>(std::lround(pos.y + dir.y * 10000.0f)));

        cv::Rect clipRoi = roi;
        if (cv::clipLine(clipRoi, p1, p2))
        {
            cv::line(image, p1, p2, cv::Scalar(40, 40, 255), 2, cv::LINE_AA);
        }
    }

    CStringA countText;
    countText.Format("Count: %d", static_cast<int>(localPoints.size()));
    cv::putText(image, countText.GetString(), cv::Point(roi.x + 6, roi.y + 24),
        cv::FONT_HERSHEY_SIMPLEX, 0.7, cv::Scalar(255, 220, 80), 2, cv::LINE_AA);
}

// EdgeLineFit 알고리즘의 내부 실행 함수다.
bool RunEdgeLineFit(
    const cv::Mat& input,
    const VisionAlgorithmModule::EdgeScanConfig& edgeConfig,
    cv::Mat& out)
{
    if (input.empty())
    {
        return false;
    }

    cv::Mat gray;
    cv::cvtColor(input, gray, cv::COLOR_BGR2GRAY);

    // 사용자 ROI를 영상 범위로 제한한다.
    cv::Rect roi(edgeConfig.roiX, edgeConfig.roiY, edgeConfig.roiWidth, edgeConfig.roiHeight);
    roi &= cv::Rect(0, 0, gray.cols, gray.rows);
    out = input.clone();
    if (roi.width <= 1 || roi.height <= 1)
    {
        // 유효 ROI가 없으면 원본만 출력한다.
        return true;
    }

    EdgeDetectionParams params;
    params.threshold = edgeConfig.threshold;
    params.polarity = edgeConfig.polarity;
    params.selection = edgeConfig.selection;

    // 스캔으로 에지 점들을 수집한다.
    std::vector<cv::Point2f> localPoints;
    ScanEdges(
        gray,
        roi,
        ClampInt(edgeConfig.sampleCount, 3, 5000),
        ClampInt(edgeConfig.step, 1, 500),
        edgeConfig.angleDeg,
        params,
        localPoints);

    // 이상치에 덜 민감하도록 간단한 trim 필터를 적용한다.
    std::vector<cv::Point2f> filtered = localPoints;
    SigmaFilter(filtered, edgeConfig.sigmaRatio);

    bool hasLine = false;
    cv::Vec4f line{};
    if (filtered.size() >= 2)
    {
        cv::fitLine(filtered, line, cv::DIST_L2, 0, 0.01, 0.01);
        hasLine = true;
    }

    DrawEdgeOverlay(out, roi, filtered, hasLine, line);
    return true;
}
}

namespace VisionAlgorithmModule
{
// 문자열로 선택된 알고리즘을 실행하고, 결과를 BGR 바이트 배열로 반환한다.
bool Apply(
    const CString& algorithm,
    int threshold,
    const EdgeScanConfig* edgeConfig,
    const std::vector<uint8_t>& srcBgr,
    int width,
    int height,
    std::vector<uint8_t>& dstBgr,
    int& outWidth,
    int& outHeight)
{
    try
    {
        cv::Mat input = VectorToMat(srcBgr, width, height);
        if (input.empty())
        {
            return false;
        }

        cv::Mat work;
        cv::Mat gray;
        cv::cvtColor(input, gray, cv::COLOR_BGR2GRAY);

        // 알고리즘 문자열에 따라 분기 실행한다.
        if (algorithm == _T("EdgeLineFit"))
        {
            if (edgeConfig != nullptr && edgeConfig->enabled)
            {
                if (!RunEdgeLineFit(input, *edgeConfig, work))
                {
                    return false;
                }
            }
            else
            {
                work = input.clone();
            }
        }
        else if (algorithm == _T("Gray"))
        {
            cv::cvtColor(gray, work, cv::COLOR_GRAY2BGR);
        }
        else if (algorithm == _T("Threshold"))
        {
            cv::threshold(gray, work, threshold, 255, cv::THRESH_BINARY);
            cv::cvtColor(work, work, cv::COLOR_GRAY2BGR);
        }
        else if (algorithm == _T("GaussianBlur"))
        {
            cv::GaussianBlur(gray, work, cv::Size(5, 5), 1.2);
            cv::cvtColor(work, work, cv::COLOR_GRAY2BGR);
        }
        else if (algorithm == _T("MorphClose"))
        {
            cv::threshold(gray, work, threshold, 255, cv::THRESH_BINARY);
            cv::Mat kernel = cv::getStructuringElement(cv::MORPH_RECT, cv::Size(3, 3));
            cv::morphologyEx(work, work, cv::MORPH_CLOSE, kernel);
            cv::cvtColor(work, work, cv::COLOR_GRAY2BGR);
        }
        else if (algorithm == _T("ContoursBoundingBox"))
        {
            cv::Mat bin;
            cv::threshold(gray, bin, threshold, 255, cv::THRESH_BINARY);
            std::vector<std::vector<cv::Point>> contours;
            cv::findContours(bin, contours, cv::RETR_EXTERNAL, cv::CHAIN_APPROX_SIMPLE);
            work = input.clone();
            if (!contours.empty())
            {
                // 가장 면적이 큰 컨투어의 bounding box만 표시한다.
                double bestArea = 0.0;
                cv::Rect bestRect;
                for (const auto& contour : contours)
                {
                    const cv::Rect r = cv::boundingRect(contour);
                    const double area = static_cast<double>(r.area());
                    if (area > bestArea)
                    {
                        bestArea = area;
                        bestRect = r;
                    }
                }
                if (bestArea > 0.0)
                {
                    cv::rectangle(work, bestRect, cv::Scalar(0, 0, 255), 2);
                }
            }
        }
        else
        {
            // 기본값은 Canny 에지로 처리한다.
            cv::Canny(gray, work, threshold, threshold * 2);
            cv::cvtColor(work, work, cv::COLOR_GRAY2BGR);
        }

        return MatToVector(work, dstBgr, outWidth, outHeight);
    }
    catch (const cv::Exception&)
    {
        return false;
    }
}
}
