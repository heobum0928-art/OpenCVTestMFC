#pragma once

#include <opencv2/core.hpp>

#include <string>

class AiRoiExtractor
{
public:
    struct Options
    {
        float binThreshold = 0.5f;
        int morphOpenKernel = 3;
        int morphCloseKernel = 5;
        int marginPixels = 20;
        int minAreaPixels = 40;
        bool preferElongated = true;
        float elongatedAspectMin = 2.0f;
    };

    struct Result
    {
        bool success = false;
        cv::Rect roiRectOriginal;
        cv::Mat regionMaskOriginal; // CV_8UC1, 0 or 255
        cv::Mat aiMaskU8_512;
        cv::Mat binaryMask_512;
        cv::Mat morphMask_512;
        cv::Mat ccDebugBgr_512;
        int selectedLabel = -1;
        int componentCount = 0;
        double selectedArea = 0.0;
        std::string debugMessage;
    };

    // AI 마스크(512)에서 유효 컴포넌트를 골라 원본 좌표 ROI/리전 마스크를 만든다.
    bool ExtractRoiAndRegionMask(const cv::Mat& outMaskFloat01_512,
                                 const cv::Size& originalSize,
                                 Result& out,
                                 const Options& options = Options()) const;

private:
    // 정수값을 안전 범위로 제한한다.
    static int ClampInt(int value, int minValue, int maxValue);
    // 사각형을 이미지 경계 안으로 클램프한다.
    static cv::Rect ClampRectToSize(const cv::Rect& rect, const cv::Size& size);
};
