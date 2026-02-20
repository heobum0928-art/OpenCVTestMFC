#include "pch.h"
#include "ImageIOModule.h"

#include <limits>
#include <opencv2/opencv.hpp>

namespace
{
// 파일 전체를 바이너리 바이트 배열로 읽는다.
bool ReadAllBytes(const CString& path, std::vector<uchar>& bytes)
{
    CFile file;
    if (!file.Open(path, CFile::modeRead | CFile::typeBinary))
    {
        return false;
    }

    const ULONGLONG length = file.GetLength();
    // 파일 크기가 0이거나 size_t 범위를 넘으면 실패 처리한다.
    if (length == 0 || length > static_cast<ULONGLONG>(std::numeric_limits<size_t>::max()))
    {
        return false;
    }

    bytes.resize(static_cast<size_t>(length));
    const UINT read = file.Read(bytes.data(), static_cast<UINT>(bytes.size()));
    return read == bytes.size();
}

// 바이트 배열을 파일로 그대로 쓴다.
bool WriteAllBytes(const CString& path, const std::vector<uchar>& bytes)
{
    CFile file;
    if (!file.Open(path, CFile::modeCreate | CFile::modeWrite | CFile::typeBinary))
    {
        return false;
    }

    if (!bytes.empty())
    {
        file.Write(bytes.data(), static_cast<UINT>(bytes.size()));
    }

    return true;
}

// OpenCV Mat를 BGR 24bit 바이트 배열로 변환한다.
bool MatToBgr(const cv::Mat& mat, std::vector<uint8_t>& bgr, int& width, int& height)
{
    if (mat.empty())
    {
        return false;
    }

    // 입력 타입을 BGR 3채널로 통일한다.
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

// BGR 바이트 배열을 OpenCV Mat(CV_8UC3)로 복원한다.
cv::Mat BgrToMat(const std::vector<uint8_t>& bgr, int width, int height)
{
    if (width <= 0 || height <= 0)
    {
        return cv::Mat();
    }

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
}

namespace ImageIOModule
{
// 이미지 파일을 읽어 BGR 바이트 버퍼 + 크기로 디코딩한다.
bool DecodeImageFile(const CString& path, std::vector<uint8_t>& outBgr, int& outWidth, int& outHeight)
{
    try
    {
        std::vector<uchar> bytes;
        if (!ReadAllBytes(path, bytes))
        {
            return false;
        }

        // OpenCV가 인코딩(JPG/PNG/BMP 등)을 해석해 Mat로 복원한다.
        cv::Mat src = cv::imdecode(bytes, cv::IMREAD_COLOR);
        return MatToBgr(src, outBgr, outWidth, outHeight);
    }
    catch (const cv::Exception&)
    {
        return false;
    }
}

// BGR 바이트 버퍼를 파일 확장자에 맞춰 인코딩해 저장한다.
bool EncodeImageFile(const CString& path, const std::vector<uint8_t>& bgr, int width, int height)
{
    try
    {
        cv::Mat mat = BgrToMat(bgr, width, height);
        if (mat.empty())
        {
            return false;
        }

        // 파일 경로 확장자를 기준으로 인코딩 포맷을 선택한다.
        CString lower = path;
        lower.MakeLower();
        std::string ext = ".png";
        if (lower.Right(4) == _T(".bmp"))
        {
            ext = ".bmp";
        }
        else if (lower.Right(4) == _T(".jpg") || lower.Right(5) == _T(".jpeg"))
        {
            ext = ".jpg";
        }

        std::vector<uchar> encoded;
        if (!cv::imencode(ext, mat, encoded))
        {
            return false;
        }

        return WriteAllBytes(path, encoded);
    }
    catch (const cv::Exception&)
    {
        return false;
    }
}
}
