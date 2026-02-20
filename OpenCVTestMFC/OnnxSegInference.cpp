#include "pch.h"
#include "OnnxSegInference.h"

#include <opencv2/imgproc.hpp>

#include <array>
#include <thread>

namespace
{
constexpr int kNetInputW = 512;
constexpr int kNetInputH = 512;
}

// ONNX Runtime 환경 객체를 생성하고 세션은 비어있는 상태로 시작한다.
OnnxSegInference::OnnxSegInference()
    : m_env(ORT_LOGGING_LEVEL_WARNING, "OpenCVTestMFC"),
      m_session(nullptr)
{
}

// 모델 파일을 열어 CPU 세션을 준비한다.
bool OnnxSegInference::Init(const CString& modelPath, const char* inputName, const char* outputName)
{
    // 재초기화 상황을 대비해 시작 시에는 항상 실패 상태로 두고 진행한다.
    m_initialized = false;
    m_modelPath = modelPath;

    // 모델 경로/텐서 이름은 필수 입력이므로 없으면 즉시 실패 처리한다.
    if (m_modelPath.IsEmpty() || inputName == nullptr || outputName == nullptr)
    {
        return false;
    }

    try
    {
        // Run()에서 반복 사용하므로 문자열을 멤버에 저장한다.
        m_inputName = inputName;
        m_outputName = outputName;

        // CPU 세션 옵션을 구성한다.
        m_sessionOptions = Ort::SessionOptions();
        // CPU 코어를 활용할 수 있도록 intra-op 스레드 수를 코어 수 기준으로 설정한다.
        unsigned int threads = std::thread::hardware_concurrency();
        if (threads == 0)
        {
            threads = 4;
        }
        if (threads > 8)
        {
            threads = 8;
        }
        m_sessionOptions.SetIntraOpNumThreads(static_cast<int>(threads));
        // 기본보다 높은 수준의 그래프 최적화를 적용한다.
        m_sessionOptions.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_EXTENDED);

        // 실제 ONNX 모델 파일을 열어 세션을 생성한다.
        m_session = Ort::Session(m_env, m_modelPath.GetString(), m_sessionOptions);
        m_initialized = true;
        return true;
    }
    catch (const Ort::Exception&)
    {
        m_initialized = false;
        return false;
    }
}

// 입력 이미지를 모델 입력 규격(NCHW, float32, 0~1)으로 맞춘다.
bool OnnxSegInference::Preprocess(const cv::Mat& srcBgr, std::vector<float>& nchwInput) const
{
    nchwInput.clear();

    // 현재 모델은 8bit 3채널 BGR 이미지만 입력으로 받도록 가정한다.
    if (srcBgr.empty() || srcBgr.type() != CV_8UC3)
    {
        return false;
    }

    // 1) BGR -> Gray
    cv::Mat gray;
    cv::cvtColor(srcBgr, gray, cv::COLOR_BGR2GRAY);

    // 2) 네트워크 입력 크기(512x512)로 리사이즈
    cv::Mat resized;
    cv::resize(gray, resized, cv::Size(kNetInputW, kNetInputH), 0.0, 0.0, cv::INTER_LINEAR);

    // 3) float32 변환 + 정규화(0~1)
    cv::Mat f32;
    resized.convertTo(f32, CV_32F, 1.0 / 255.0);

    // 4) NCHW 버퍼(1x1x512x512)에 들어갈 1채널 평면 데이터를 준비
    const size_t elemCount = static_cast<size_t>(kNetInputW) * kNetInputH;
    nchwInput.resize(elemCount);
    if (f32.isContinuous())
    {
        memcpy(nchwInput.data(), f32.ptr<float>(0), elemCount * sizeof(float));
    }
    else
    {
        for (int y = 0; y < kNetInputH; ++y)
        {
            const float* rowPtr = f32.ptr<float>(y);
            float* dstPtr = nchwInput.data() + static_cast<size_t>(y) * kNetInputW;
            memcpy(dstPtr, rowPtr, static_cast<size_t>(kNetInputW) * sizeof(float));
        }
    }

    return true;
}

// 전처리+추론을 수행해 512x512 float 마스크를 반환한다.
bool OnnxSegInference::Run(const cv::Mat& srcBgr, cv::Mat& outMaskFloat01_512)
{
    // 호출자가 이전 결과를 실수로 재사용하지 않도록 먼저 비운다.
    outMaskFloat01_512.release();

    // Init()가 성공하지 않으면 추론을 수행할 수 없다.
    if (!m_initialized)
    {
        return false;
    }

    // 입력 영상을 모델 입력 텐서용 float 버퍼로 변환한다.
    std::vector<float> inputData;
    if (!Preprocess(srcBgr, inputData))
    {
        return false;
    }

    try
    {
        // 입력 텐서 shape: (N,C,H,W) = (1,1,512,512)
        const std::array<int64_t, 4> inputShape = {1, 1, kNetInputH, kNetInputW};
        const size_t inputTensorSize = static_cast<size_t>(kNetInputW) * kNetInputH;

        // CPU 메모리 기반 텐서를 생성한다.
        Ort::MemoryInfo memInfo = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
        Ort::Value inputTensor = Ort::Value::CreateTensor<float>(
            memInfo,
            inputData.data(),
            inputTensorSize,
            inputShape.data(),
            inputShape.size());

        const std::array<const char*, 1> inputNames = {m_inputName.c_str()};
        const std::array<const char*, 1> outputNames = {m_outputName.c_str()};

        // 실제 추론 실행
        std::vector<Ort::Value> outputs = m_session.Run(
            Ort::RunOptions{nullptr},
            inputNames.data(),
            &inputTensor,
            1,
            outputNames.data(),
            1);

        // 출력이 텐서가 아니면 모델/이름 매칭이 잘못된 상황으로 본다.
        if (outputs.empty() || !outputs[0].IsTensor())
        {
            return false;
        }

        // 출력 dtype/shape를 검증해 예상과 다르면 안전하게 실패 처리한다.
        Ort::TensorTypeAndShapeInfo shapeInfo = outputs[0].GetTensorTypeAndShapeInfo();
        const ONNXTensorElementDataType elemType = shapeInfo.GetElementType();
        if (elemType != ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT)
        {
            return false;
        }

        std::vector<int64_t> outShape = shapeInfo.GetShape();
        if (outShape.size() != 4 || outShape[2] != kNetInputH || outShape[3] != kNetInputW)
        {
            return false;
        }

        const float* outPtr = outputs[0].GetTensorData<float>();
        if (outPtr == nullptr)
        {
            return false;
        }

        // ORT 출력 버퍼를 OpenCV Mat(CV_32F, 512x512)로 복사한다.
        cv::Mat out(kNetInputH, kNetInputW, CV_32F);
        memcpy(out.data, outPtr, static_cast<size_t>(kNetInputW) * kNetInputH * sizeof(float));
        outMaskFloat01_512 = out;
        return true;
    }
    catch (const Ort::Exception&)
    {
        return false;
    }
}
