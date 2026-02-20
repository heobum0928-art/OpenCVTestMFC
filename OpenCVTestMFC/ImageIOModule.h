#pragma once

#include <vector>
#include <cstdint>
#include <afxstr.h>

namespace ImageIOModule
{
    bool DecodeImageFile(const CString& path, std::vector<uint8_t>& outBgr, int& outWidth, int& outHeight);
    bool EncodeImageFile(const CString& path, const std::vector<uint8_t>& bgr, int width, int height);
}
