#pragma once

#include <afxstr.h>
#include <opencv2/core.hpp>
#include <onnxruntime_cxx_api.h>
#include <vector>

class OnnxSegInference
{
public:
    // ONNX Runtime 환경/세션 멤버를 기본값으로 구성한다.
    OnnxSegInference();

    // 모델 경로와 입출력 텐서 이름을 바탕으로 세션을 초기화한다.
    bool Init(const CString& modelPath,
              const char* inputName = "input",
              const char* outputName = "output");

    // BGR 입력 이미지를 받아 (1,1,512,512) 출력 마스크(CV_32F)를 생성한다.
    bool Run(const cv::Mat& srcBgr, cv::Mat& outMaskFloat01_512);

    bool IsInitialized() const { return m_initialized; }

private:
    Ort::Env m_env;
    Ort::SessionOptions m_sessionOptions;
    Ort::Session m_session;
    CString m_modelPath;
    std::string m_inputName;
    std::string m_outputName;
    bool m_initialized = false;

    // BGR -> Gray -> 512 리사이즈 -> /255 -> NCHW float 버퍼로 변환한다.
    bool Preprocess(const cv::Mat& srcBgr, std::vector<float>& nchwInput) const;
};
