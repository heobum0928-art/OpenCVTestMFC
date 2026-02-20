#pragma once

#include <opencv2/core.hpp>

#include <string>

struct LineResult
{
    bool success = false;
    cv::Point2f p1;
    cv::Point2f p2;
    cv::Vec4f lineParam; // (vx, vy, x0, y0)
    float score = 0.0f;
    int inlierCount = 0;
    std::string message;
};

// 기본 라인피팅 래퍼(마스크 없이 ROI 내부 포인트 사용)
bool RunLineFitting(const cv::Mat& srcGray, const cv::Rect& roi, LineResult& out);
// AI 리전 마스크를 적용해 ROI 내부에서도 마스크 영역 포인트만 사용
bool RunLineFitting(const cv::Mat& srcGray, const cv::Rect& roi, const cv::Mat& regionMaskOriginal, LineResult& out);
