#pragma once

#include <vector>
#include <cstdint>
#include <afxstr.h>

namespace VisionAlgorithmModule
{
    enum class EdgePolarity
    {
        All = 0,
        LightToDark = 1,
        DarkToLight = 2
    };

    enum class EdgeSelection
    {
        First = 0,
        Last = 1,
        MaxGradient = 2
    };

    struct EdgeScanConfig
    {
        bool enabled = false;
        int roiX = 0;
        int roiY = 0;
        int roiWidth = 0;
        int roiHeight = 0;
        int sampleCount = 100;
        int step = 5;
        int angleDeg = 0;
        int threshold = 20;
        EdgePolarity polarity = EdgePolarity::All;
        EdgeSelection selection = EdgeSelection::First;
        double sigmaRatio = 0.2;
    };

    bool Apply(
        const CString& algorithm,
        int threshold,
        const EdgeScanConfig* edgeConfig,
        const std::vector<uint8_t>& srcBgr,
        int width,
        int height,
        std::vector<uint8_t>& dstBgr,
        int& outWidth,
        int& outHeight);
}
