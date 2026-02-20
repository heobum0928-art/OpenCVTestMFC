#include "pch.h"
#include "framework.h"
#include "OpenCVTestMFC.h"
#include "OpenCVTestMFCDlg.h"

#include "afxdialogex.h"
#include "AiRoiExtractor.h"
#include "ImageIOModule.h"
#include "LineFitBridge.h"
#include "OnnxSegInference.h"
#include "Resource.h"
#include "ViewRenderModule.h"
#include <opencv2/opencv.hpp>

#include <algorithm>
#include <cmath>
#include <regex>
#include <string>

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

namespace
{
constexpr UINT_PTR kPlaybackTimerId = 1;
constexpr UINT kSequenceTickMessage = WM_APP + 101;
constexpr int kRoiMinSize = 2;
constexpr int kRoiEdgeHitTol = 6;

// 값/좌표를 유효 범위로 제한한다.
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

// 두 정수 중 작은 값을 반환한다(ROI 좌표 정규화에 사용).
int MinInt(int a, int b)
{
    return a < b ? a : b;
}

// 두 정수 중 큰 값을 반환한다(ROI 좌표 정규화에 사용).
int MaxInt(int a, int b)
{
    return a > b ? a : b;
}

// 내부 ImageBuffer(BGR byte 배열)를 OpenCV BGR Mat으로 변환한다.
cv::Mat BufferToMatBgr(const COpenCVTestMFCDlg::ImageBuffer& img)
{
    if (!img.IsValid())
    {
        return cv::Mat();
    }

    cv::Mat mat(img.height, img.width, CV_8UC3);
    const size_t bytes = static_cast<size_t>(img.width) * static_cast<size_t>(img.height) * 3;
    memcpy(mat.data, img.bgr.data(), bytes);
    return mat;
}

// OpenCV BGR Mat을 내부 ImageBuffer 형식으로 복사한다.
bool MatBgrToBuffer(const cv::Mat& mat, COpenCVTestMFCDlg::ImageBuffer& out)
{
    out = COpenCVTestMFCDlg::ImageBuffer{};
    if (mat.empty() || mat.type() != CV_8UC3)
    {
        return false;
    }

    out.width = mat.cols;
    out.height = mat.rows;
    const size_t bytes = static_cast<size_t>(out.width) * static_cast<size_t>(out.height) * 3;
    out.bgr.resize(bytes);
    if (mat.isContinuous())
    {
        memcpy(out.bgr.data(), mat.data, bytes);
    }
    else
    {
        const size_t rowBytes = static_cast<size_t>(out.width) * 3;
        for (int y = 0; y < out.height; ++y)
        {
            memcpy(out.bgr.data() + static_cast<size_t>(y) * rowBytes, mat.ptr(y), rowBytes);
        }
    }
    return true;
}

// UTF-8 std::string을 MFC CString(UTF-16)으로 변환한다.
CString ToCString(const std::string& s)
{
    if (s.empty())
    {
        return CString();
    }

    const int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    if (len <= 0)
    {
        return CString();
    }

    std::wstring ws(static_cast<size_t>(len), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, &ws[0], len);
    return CString(ws.c_str());
}
}

// 표준 MFC About 대화상자
class CAboutDlg : public CDialogEx
{
public:
    CAboutDlg() : CDialogEx(IDD_ABOUTBOX) {}

#ifdef AFX_DESIGN_TIME
    enum { IDD = IDD_ABOUTBOX };
#endif

protected:
    virtual void DoDataExchange(CDataExchange* pDX)
    {
        CDialogEx::DoDataExchange(pDX);
    }

    DECLARE_MESSAGE_MAP()
};

BEGIN_MESSAGE_MAP(CAboutDlg, CDialogEx)
END_MESSAGE_MAP()

// 다이얼로그 생성자: 아이콘 핸들만 초기화한다.
COpenCVTestMFCDlg::COpenCVTestMFCDlg(CWnd* pParent)
    : CDialogEx(IDD_OPENCVTESTMFC_DIALOG, pParent)
{
    m_hIcon = AfxGetApp()->LoadIcon(IDR_MAINFRAME);
}

// MFC 컨트롤 변수와 UI 리소스를 바인딩한다.
void COpenCVTestMFCDlg::DoDataExchange(CDataExchange* pDX)
{
    CDialogEx::DoDataExchange(pDX);
}

BEGIN_MESSAGE_MAP(COpenCVTestMFCDlg, CDialogEx)
    ON_WM_SYSCOMMAND()
    ON_WM_PAINT()
    ON_WM_QUERYDRAGICON()
    ON_WM_SIZE()
    ON_WM_CTLCOLOR()
    ON_WM_ERASEBKGND()
    ON_WM_MOUSEMOVE()
    ON_WM_LBUTTONDOWN()
    ON_WM_LBUTTONUP()
    ON_WM_MOUSEWHEEL()
    ON_WM_TIMER()
    ON_WM_DESTROY()
    ON_MESSAGE(kSequenceTickMessage, &COpenCVTestMFCDlg::OnSequenceTick)
    ON_BN_CLICKED(IDC_BTN_OPEN_FILE, &COpenCVTestMFCDlg::OnBnClickedOpenFile)
    ON_BN_CLICKED(IDC_BTN_OPEN_FOLDER, &COpenCVTestMFCDlg::OnBnClickedOpenFolder)
    ON_BN_CLICKED(IDC_BTN_PREV, &COpenCVTestMFCDlg::OnBnClickedPrev)
    ON_BN_CLICKED(IDC_BTN_NEXT, &COpenCVTestMFCDlg::OnBnClickedNext)
    ON_BN_CLICKED(IDC_BTN_PLAY, &COpenCVTestMFCDlg::OnBnClickedPlay)
    ON_BN_CLICKED(IDC_BTN_STOP, &COpenCVTestMFCDlg::OnBnClickedStop)
    ON_BN_CLICKED(IDC_BTN_LOOP, &COpenCVTestMFCDlg::OnBnClickedLoop)
    ON_BN_CLICKED(IDC_BTN_RUN, &COpenCVTestMFCDlg::OnBnClickedRun)
    ON_BN_CLICKED(IDC_BTN_RUN_PIPELINE, &COpenCVTestMFCDlg::OnBnClickedRunPipeline)
    ON_BN_CLICKED(IDC_BTN_VIEW_AI, &COpenCVTestMFCDlg::OnBnClickedViewAi)
    ON_BN_CLICKED(IDC_BTN_VIEW_RULE, &COpenCVTestMFCDlg::OnBnClickedViewRule)
    ON_BN_CLICKED(IDC_BTN_VIEW_BOTH, &COpenCVTestMFCDlg::OnBnClickedViewBoth)
    ON_BN_CLICKED(IDC_BTN_TEACH, &COpenCVTestMFCDlg::OnBnClickedTeach)
    ON_BN_CLICKED(IDC_BTN_IO, &COpenCVTestMFCDlg::OnBnClickedIo)
    ON_BN_CLICKED(IDC_BTN_OPTIONS, &COpenCVTestMFCDlg::OnBnClickedOptions)
    ON_BN_CLICKED(IDC_BTN_LOG, &COpenCVTestMFCDlg::OnBnClickedLog)
    ON_BN_CLICKED(IDC_BTN_SNAPSHOT, &COpenCVTestMFCDlg::OnBnClickedSnapshot)
    ON_BN_CLICKED(IDC_BTN_SAVE_JOB, &COpenCVTestMFCDlg::OnBnClickedSaveJob)
    ON_BN_CLICKED(IDC_BTN_LOAD_JOB, &COpenCVTestMFCDlg::OnBnClickedLoadJob)
    ON_BN_CLICKED(IDC_BTN_ZOOM_IN, &COpenCVTestMFCDlg::OnBnClickedZoomIn)
    ON_BN_CLICKED(IDC_BTN_ZOOM_OUT, &COpenCVTestMFCDlg::OnBnClickedZoomOut)
    ON_BN_CLICKED(IDC_BTN_ZOOM_RESET, &COpenCVTestMFCDlg::OnBnClickedZoomReset)
    ON_BN_CLICKED(IDC_BTN_ROI_CLEAR, &COpenCVTestMFCDlg::OnBnClickedRoiClear)
    ON_CBN_SELCHANGE(IDC_COMBO_INTERVAL, &COpenCVTestMFCDlg::OnCbnSelchangeInterval)
    ON_CBN_SELCHANGE(IDC_COMBO_TRIGGER, &COpenCVTestMFCDlg::OnCbnSelchangeTrigger)
    ON_CBN_SELCHANGE(IDC_COMBO_ALGO, &COpenCVTestMFCDlg::OnCbnSelchangeAlgo)
    ON_CBN_SELCHANGE(IDC_COMBO_EDGE_POLARITY, &COpenCVTestMFCDlg::OnCbnSelchangeEdgePolarity)
    ON_CBN_SELCHANGE(IDC_COMBO_EDGE_SELECT, &COpenCVTestMFCDlg::OnCbnSelchangeEdgeSelect)
    ON_EN_CHANGE(IDC_EDIT_EDGE_SAMPLE, &COpenCVTestMFCDlg::OnEnChangeEdgeParams)
    ON_EN_CHANGE(IDC_EDIT_EDGE_STEP, &COpenCVTestMFCDlg::OnEnChangeEdgeParams)
    ON_EN_CHANGE(IDC_EDIT_EDGE_ANGLE, &COpenCVTestMFCDlg::OnEnChangeEdgeParams)
    ON_EN_CHANGE(IDC_EDIT_EDGE_THRESHOLD, &COpenCVTestMFCDlg::OnEnChangeEdgeParams)
END_MESSAGE_MAP()

// 대화상자 초기화: 컨트롤 생성, 기본값 설정, 뷰 상태를 준비한다.
BOOL COpenCVTestMFCDlg::OnInitDialog()
{
    CDialogEx::OnInitDialog();

    // 시스템 메뉴에 About 항목을 추가한다.
    CMenu* pSysMenu = GetSystemMenu(FALSE);
    if (pSysMenu != nullptr)
    {
        CString strAboutMenu;
        strAboutMenu.LoadString(IDS_ABOUTBOX);
        if (!strAboutMenu.IsEmpty())
        {
            pSysMenu->AppendMenu(MF_SEPARATOR);
            pSysMenu->AppendMenu(MF_STRING, IDM_ABOUTBOX, strAboutMenu);
        }
    }

    SetIcon(m_hIcon, TRUE);
    SetIcon(m_hIcon, FALSE);

    m_backgroundBrush.DeleteObject();
    m_backgroundBrush.CreateSolidBrush(m_backgroundColor);

    // 가독성을 위해 폰트를 두 종류로 나눠 쓴다.
    m_uiFont.CreatePointFont(90, _T("Malgun Gothic"));
    m_statusFont.CreatePointFont(95, _T("Consolas"));

    // 모든 컨트롤은 코드에서 동적으로 생성한다.
    // 따라서 버튼 순서는 "Create 순서 + x 좌표 누적"으로 결정된다.
    CreateUiControls();
    ResizeUiControls();

    // 기본 콤보 초기값
    m_comboInterval.SetCurSel(2);
    m_comboTrigger.SetCurSel(0);
    m_comboAlgo.SetCurSel(0);
    m_comboEdgePolarity.SetCurSel(0);
    m_comboEdgeSelect.SetCurSel(0);

    m_editEdgeSample.SetWindowText(_T("100"));
    m_editEdgeStep.SetWindowText(_T("5"));
    m_editEdgeAngle.SetWindowText(_T("0"));
    m_editEdgeThreshold.SetWindowText(_T("20"));
    RefreshEdgeParamsFromUi();

    // 입력 취득부를 별도 클래스로 분리해서 관리한다.
    // Offline 소스는 현재 파일목록/인덱스/Loop 상태를 참조하고,
    // 실제 이미지 로드는 아래 람다에서 다이얼로그의 LoadImageFile을 재사용한다.
    m_offlineSource = std::make_unique<OfflineFrameSource>(
        m_files,
        m_currentIndex,
        m_isLoop,
        [this](const CString& path, FrameSourceFrame& out) -> bool
        {
            ImageBuffer loaded;
            if (!LoadImageFile(path, loaded))
            {
                return false;
            }
            out.width = loaded.width;
            out.height = loaded.height;
            out.bgr = std::move(loaded.bgr);
            return true;
        });

    // Online 소스는 현재 스텁이며, 나중에 PLC/카메라 취득 코드로 교체하면 된다.
    m_onlineSource = std::make_unique<OnlineFrameSource>();
    // 기본 PLC 콜백(스텁): 항상 트리거 ON으로 반환.
    // 실제 연동 시 PLC API 호출 코드로 교체.
    m_onlineSource->SetPlcReadTriggerFn([](bool& outTriggered) -> bool
    {
        outTriggered = true;
        return true;
    });
    // 기본 카메라 콜백(스텁): 아직 프레임 취득 미연동 상태.
    // 실제 연동 시 out.width/height/bgr를 채우고 true 반환.
    m_onlineSource->SetCameraGrabFn([](FrameSourceFrame& outFrame) -> bool
    {
        (void)outFrame;
        return false;
    });
    // 초기 Trigger 콤보가 None이므로 PLC 트리거 사용은 꺼둔다.
    m_onlineSource->SetUsePlcTrigger(false);

    AppendLog(_T("애플리케이션 시작"));
    AppendLog(_T("Open File / Open Folder로 이미지를 불러오세요."));
    UpdateStateLabels();
    return TRUE;
}

// 상단 버튼/콤보/에디트 등 동적 UI 컨트롤을 생성하고 배치한다.
void COpenCVTestMFCDlg::CreateUiControls()
{
    const DWORD btnStyle = WS_CHILD | WS_VISIBLE | WS_TABSTOP;
    const DWORD comboStyle = WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL;
    const DWORD editStyle = WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_BORDER | ES_LEFT | ES_AUTOHSCROLL;
    const DWORD staticStyle = WS_CHILD | WS_VISIBLE;

    // 버튼 생성 순서가 곧 좌측부터 배치 순서다.
    // 즉, 여기서 Open File을 먼저 만들고 Open Folder를 다음에 만들기 때문에
    // ResizeUiControls에서 같은 "왼쪽에서 오른쪽" 배치 로직을 타면 항상 그 순서로 나온다.
    m_btnOpenFile.Create(_T("Open File"), btnStyle, CRect(0, 0, 0, 0), this, IDC_BTN_OPEN_FILE);
    m_btnOpenFolder.Create(_T("Open Folder"), btnStyle, CRect(0, 0, 0, 0), this, IDC_BTN_OPEN_FOLDER);
    m_btnPrev.Create(_T("Prev"), btnStyle, CRect(0, 0, 0, 0), this, IDC_BTN_PREV);
    m_btnNext.Create(_T("Next"), btnStyle, CRect(0, 0, 0, 0), this, IDC_BTN_NEXT);
    m_btnPlay.Create(_T("Play"), btnStyle, CRect(0, 0, 0, 0), this, IDC_BTN_PLAY);
    m_btnStop.Create(_T("Stop"), btnStyle, CRect(0, 0, 0, 0), this, IDC_BTN_STOP);
    m_btnLoop.Create(_T("Loop"), btnStyle, CRect(0, 0, 0, 0), this, IDC_BTN_LOOP);
    m_comboInterval.Create(comboStyle, CRect(0, 0, 0, 0), this, IDC_COMBO_INTERVAL);
    m_comboTrigger.Create(comboStyle, CRect(0, 0, 0, 0), this, IDC_COMBO_TRIGGER);
    m_comboAlgo.Create(comboStyle, CRect(0, 0, 0, 0), this, IDC_COMBO_ALGO);
    m_btnRun.Create(_T("Run"), btnStyle, CRect(0, 0, 0, 0), this, IDC_BTN_RUN);
    m_btnRunPipeline.Create(_T("Run Pipeline"), btnStyle, CRect(0, 0, 0, 0), this, IDC_BTN_RUN_PIPELINE);
    m_btnViewAi.Create(_T("View AI"), btnStyle, CRect(0, 0, 0, 0), this, IDC_BTN_VIEW_AI);
    m_btnViewRule.Create(_T("View Rule"), btnStyle, CRect(0, 0, 0, 0), this, IDC_BTN_VIEW_RULE);
    m_btnViewBoth.Create(_T("View Both"), btnStyle, CRect(0, 0, 0, 0), this, IDC_BTN_VIEW_BOTH);
    m_btnTeach.Create(_T("Teach"), btnStyle, CRect(0, 0, 0, 0), this, IDC_BTN_TEACH);
    m_btnIo.Create(_T("I/O"), btnStyle, CRect(0, 0, 0, 0), this, IDC_BTN_IO);
    m_btnOptions.Create(_T("Options"), btnStyle, CRect(0, 0, 0, 0), this, IDC_BTN_OPTIONS);
    m_btnLog.Create(_T("Log"), btnStyle, CRect(0, 0, 0, 0), this, IDC_BTN_LOG);
    m_btnSnapshot.Create(_T("Snapshot"), btnStyle, CRect(0, 0, 0, 0), this, IDC_BTN_SNAPSHOT);
    m_btnSaveJob.Create(_T("Save Job"), btnStyle, CRect(0, 0, 0, 0), this, IDC_BTN_SAVE_JOB);
    m_btnLoadJob.Create(_T("Load Job"), btnStyle, CRect(0, 0, 0, 0), this, IDC_BTN_LOAD_JOB);
    m_btnZoomIn.Create(_T("Zoom +"), btnStyle, CRect(0, 0, 0, 0), this, IDC_BTN_ZOOM_IN);
    m_btnZoomOut.Create(_T("Zoom -"), btnStyle, CRect(0, 0, 0, 0), this, IDC_BTN_ZOOM_OUT);
    m_btnZoomReset.Create(_T("Zoom 1:1"), btnStyle, CRect(0, 0, 0, 0), this, IDC_BTN_ZOOM_RESET);

    m_comboEdgePolarity.Create(comboStyle, CRect(0, 0, 0, 0), this, IDC_COMBO_EDGE_POLARITY);
    m_comboEdgeSelect.Create(comboStyle, CRect(0, 0, 0, 0), this, IDC_COMBO_EDGE_SELECT);
    m_editEdgeSample.Create(editStyle, CRect(0, 0, 0, 0), this, IDC_EDIT_EDGE_SAMPLE);
    m_editEdgeStep.Create(editStyle, CRect(0, 0, 0, 0), this, IDC_EDIT_EDGE_STEP);
    m_editEdgeAngle.Create(editStyle, CRect(0, 0, 0, 0), this, IDC_EDIT_EDGE_ANGLE);
    m_editEdgeThreshold.Create(editStyle, CRect(0, 0, 0, 0), this, IDC_EDIT_EDGE_THRESHOLD);
    m_btnRoiClear.Create(_T("ROI Clear"), btnStyle, CRect(0, 0, 0, 0), this, IDC_BTN_ROI_CLEAR);

    m_viewArea.Create(_T(""), staticStyle | SS_BLACKFRAME, CRect(0, 0, 0, 0), this, IDC_STATIC_VIEW);
    m_playerStatus.Create(_T(""), staticStyle | SS_LEFT, CRect(0, 0, 0, 0), this, IDC_STATIC_PLAYER_STATUS);
    m_runtimeStatus.Create(_T(""), staticStyle | SS_LEFT, CRect(0, 0, 0, 0), this, IDC_STATIC_RUNTIME_STATUS);
    m_pixelInfo.Create(_T(""), staticStyle | SS_LEFT, CRect(0, 0, 0, 0), this, IDC_STATIC_PIXEL_INFO);
    m_logList.Create(WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_BORDER | LBS_NOINTEGRALHEIGHT | WS_VSCROLL | WS_HSCROLL, CRect(0, 0, 0, 0), this, IDC_LIST_LOG);

    // 콤보 항목은 알고리즘 모듈 문자열과 정확히 맞춘다.
    m_comboInterval.AddString(_T("33 ms"));
    m_comboInterval.AddString(_T("66 ms"));
    m_comboInterval.AddString(_T("100 ms"));
    m_comboInterval.AddString(_T("200 ms"));
    m_comboInterval.AddString(_T("500 ms"));

    m_comboTrigger.AddString(_T("None"));
    m_comboTrigger.AddString(_T("Software"));
    m_comboTrigger.AddString(_T("Hardware"));

    m_comboAlgo.AddString(_T("Canny"));
    m_comboAlgo.AddString(_T("Gray"));
    m_comboAlgo.AddString(_T("Threshold"));
    m_comboAlgo.AddString(_T("GaussianBlur"));
    m_comboAlgo.AddString(_T("MorphClose"));
    m_comboAlgo.AddString(_T("ContoursBoundingBox"));
    m_comboAlgo.AddString(_T("EdgeLineFit"));

    m_comboEdgePolarity.AddString(_T("All"));
    m_comboEdgePolarity.AddString(_T("LightToDark"));
    m_comboEdgePolarity.AddString(_T("DarkToLight"));

    m_comboEdgeSelect.AddString(_T("First"));
    m_comboEdgeSelect.AddString(_T("Last"));
    m_comboEdgeSelect.AddString(_T("MaxGradient"));

    CWnd* controls[] = {
        &m_btnOpenFile, &m_btnOpenFolder, &m_btnPrev, &m_btnNext, &m_btnPlay, &m_btnStop, &m_btnLoop,
        &m_comboInterval, &m_comboTrigger, &m_comboAlgo, &m_btnRun, &m_btnRunPipeline, &m_btnTeach, &m_btnIo,
        &m_btnOptions, &m_btnLog, &m_btnSnapshot, &m_btnSaveJob, &m_btnLoadJob, &m_btnZoomIn,
        &m_btnZoomOut, &m_btnZoomReset, &m_btnViewAi, &m_btnViewRule, &m_btnViewBoth,
        &m_comboEdgePolarity, &m_comboEdgeSelect, &m_editEdgeSample, &m_editEdgeStep, &m_editEdgeAngle, &m_editEdgeThreshold, &m_btnRoiClear, &m_viewArea,
        &m_playerStatus, &m_runtimeStatus, &m_pixelInfo, &m_logList
    };

    for (CWnd* w : controls)
    {
        if (w != nullptr && ::IsWindow(w->GetSafeHwnd()))
        {
            w->SetFont(&m_uiFont);
        }
    }
    m_playerStatus.SetFont(&m_statusFont);
    m_runtimeStatus.SetFont(&m_statusFont);
    m_pixelInfo.SetFont(&m_statusFont);

    CMFCButton* allButtons[] = {
        &m_btnOpenFile, &m_btnOpenFolder, &m_btnPrev, &m_btnNext, &m_btnPlay, &m_btnStop, &m_btnLoop,
        &m_btnRun, &m_btnRunPipeline, &m_btnViewAi, &m_btnViewRule, &m_btnViewBoth,
        &m_btnTeach, &m_btnIo, &m_btnOptions, &m_btnLog, &m_btnSnapshot, &m_btnSaveJob,
        &m_btnLoadJob, &m_btnZoomIn, &m_btnZoomOut, &m_btnZoomReset, &m_btnRoiClear
    };
    for (CMFCButton* b : allButtons)
    {
        if (b != nullptr)
        {
            const bool accent = (b == &m_btnRunPipeline || b == &m_btnViewAi || b == &m_btnViewRule || b == &m_btnViewBoth);
            ApplyButtonTheme(*b, accent);
        }
    }
}

// 버튼 색상/테두리/텍스트 스타일을 공통 규칙으로 적용한다.
void COpenCVTestMFCDlg::ApplyButtonTheme(CMFCButton& button, bool accent)
{
    // 유효한 윈도우 핸들이 있을 때만 스타일을 적용한다.
    if (!::IsWindow(button.GetSafeHwnd()))
    {
        return;
    }

    button.EnableWindowsTheming(FALSE);
    button.SetTextColor(accent ? RGB(245, 248, 255) : RGB(230, 235, 242));
    button.SetFaceColor(accent ? RGB(38, 84, 128) : RGB(50, 56, 68), TRUE);
}
// 창 크기 변경 시 컨트롤 위치와 뷰 영역을 다시 계산한다.
void COpenCVTestMFCDlg::ResizeUiControls()
{
    // 아직 컨트롤이 생성되지 않은 초기 단계면 레이아웃 계산을 생략한다.
    if (!::IsWindow(m_btnOpenFile.GetSafeHwnd()))
    {
        return;
    }

    CRect rc;
    GetClientRect(&rc);

    const int margin = 10;
    const int gap = 6;
    const int h = 28;
    const int comboH = 300;
    const int smallW = 64;
    const int normalW = 96;
    const int longW = 118;

    int x = margin;
    int y = margin;

    auto placeBtn = [&](CWnd& w, int width)
    {
        w.MoveWindow(x, y, width, h);
        x += width + gap;
    };
    auto placeCombo = [&](CWnd& w, int width)
    {
        w.MoveWindow(x, y, width, comboH);
        x += width + gap;
    };

    // 위쪽 버튼열의 배치는 x를 증가시키는 동일 로직을 공유한다.
    // 그래서 Open File -> Open Folder -> Prev ... 순서가 고정된다.
    placeBtn(m_btnOpenFile, longW);
    placeBtn(m_btnOpenFolder, longW);
    placeBtn(m_btnPrev, smallW);
    placeBtn(m_btnNext, smallW);
    placeBtn(m_btnPlay, smallW);
    placeBtn(m_btnStop, smallW);
    placeBtn(m_btnLoop, smallW);
    placeCombo(m_comboInterval, 88);
    placeCombo(m_comboTrigger, 90);
    placeCombo(m_comboAlgo, 140);
    placeBtn(m_btnRun, smallW);
    placeBtn(m_btnRunPipeline, longW);
    placeBtn(m_btnTeach, smallW);
    placeBtn(m_btnIo, smallW);
    placeBtn(m_btnOptions, normalW);
    placeBtn(m_btnLog, smallW);
    placeBtn(m_btnSnapshot, normalW);
    placeBtn(m_btnSaveJob, normalW);
    placeBtn(m_btnLoadJob, normalW);
    placeBtn(m_btnZoomIn, smallW);
    placeBtn(m_btnZoomOut, smallW);
    placeBtn(m_btnZoomReset, normalW);
    placeBtn(m_btnViewAi, 80);
    placeBtn(m_btnViewRule, 90);
    placeBtn(m_btnViewBoth, 90);

    y += h + gap;
    x = margin;

    placeCombo(m_comboEdgePolarity, 120);
    placeCombo(m_comboEdgeSelect, 120);
    placeBtn(m_editEdgeSample, 70);
    placeBtn(m_editEdgeStep, 60);
    placeBtn(m_editEdgeAngle, 60);
    placeBtn(m_editEdgeThreshold, 70);
    placeBtn(m_btnRoiClear, 90);

    y += h + gap;
    const int statusH = 24;
    const int viewTop = y;
    const int bottomH = 170;
    const int contentW = MaxInt(360, rc.Width() - margin * 2 - gap);
    const int rightWMin = 260;
    const int rightWMax = MaxInt(rightWMin, contentW - 140);
    int rightW = contentW / 3;
    rightW = ClampInt(rightW, rightWMin, rightWMax);
    const int viewW = MaxInt(120, contentW - rightW);
    const int rightX = margin + viewW + gap;
    const int viewH = MaxInt(120, rc.Height() - viewTop - bottomH - margin - gap);

    m_viewArea.MoveWindow(margin, viewTop, viewW, viewH);
    m_logList.MoveWindow(rightX, viewTop, rightW, viewH + statusH + gap);

    const int statusY = viewTop + viewH + gap;
    const int rowW = (viewW - gap * 2) / 3;
    m_playerStatus.MoveWindow(margin, statusY, rowW, statusH);
    m_runtimeStatus.MoveWindow(margin + rowW + gap, statusY, rowW, statusH);
    m_pixelInfo.MoveWindow(margin + (rowW + gap) * 2, statusY, rowW, statusH);
}

// WM_SIZE 처리: 리사이즈 시 레이아웃을 즉시 갱신한다.
void COpenCVTestMFCDlg::OnSize(UINT nType, int cx, int cy)
{
    CDialogEx::OnSize(nType, cx, cy);
    ResizeUiControls();
    Invalidate(FALSE);
}

// 컨트롤 배경/텍스트 색상을 커스텀하기 위한 브러시를 반환한다.
HBRUSH COpenCVTestMFCDlg::OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor)
{
    HBRUSH hbr = CDialogEx::OnCtlColor(pDC, pWnd, nCtlColor);
    if (nCtlColor == CTLCOLOR_DLG || nCtlColor == CTLCOLOR_STATIC)
    {
        pDC->SetBkColor(m_backgroundColor);
        pDC->SetTextColor(RGB(235, 238, 245));
        return (HBRUSH)m_backgroundBrush.GetSafeHandle();
    }
    return hbr;
}

// 배경 지우기 최소화로 깜빡임을 줄이기 위해 기본 처리 방식을 조정한다.
BOOL COpenCVTestMFCDlg::OnEraseBkgnd(CDC* pDC)
{
    (void)pDC;
    return TRUE;
}

// 시스템 메뉴 명령(About 등)을 분기 처리한다.
void COpenCVTestMFCDlg::OnSysCommand(UINT nID, LPARAM lParam)
{
    if ((nID & 0xFFF0) == IDM_ABOUTBOX)
    {
        CAboutDlg dlgAbout;
        dlgAbout.DoModal();
        return;
    }
    CDialogEx::OnSysCommand(nID, lParam);
}

// 화면 갱신 시 메인 이미지와 오버레이를 그린다.
void COpenCVTestMFCDlg::OnPaint()
{
    if (IsIconic())
    {
        CPaintDC dc(this);
        SendMessage(WM_ICONERASEBKGND, reinterpret_cast<WPARAM>(dc.GetSafeHdc()), 0);

        int cxIcon = GetSystemMetrics(SM_CXICON);
        int cyIcon = GetSystemMetrics(SM_CYICON);
        CRect rect;
        GetClientRect(&rect);
        int x = (rect.Width() - cxIcon + 1) / 2;
        int y = (rect.Height() - cyIcon + 1) / 2;
        dc.DrawIcon(x, y, m_hIcon);
    }
    else
    {
        CPaintDC dc(this);
        DrawDisplayToView(&dc);
    }
}

// 최소화 상태에서 표시할 드래그 아이콘을 제공한다.
HCURSOR COpenCVTestMFCDlg::OnQueryDragIcon()
{
    return static_cast<HCURSOR>(m_hIcon);
}

// 로그 문자열을 누적하고 필요 시 UI 로그 창을 갱신한다.
void COpenCVTestMFCDlg::AppendLog(const CString& message)
{
    // 로그 리스트가 생성된 뒤에만 문자열을 추가한다.
    if (!::IsWindow(m_logList.GetSafeHwnd()))
    {
        return;
    }

    SYSTEMTIME st{};
    GetLocalTime(&st);
    CString line;
    line.Format(_T("[%02d:%02d:%02d] %s"), st.wHour, st.wMinute, st.wSecond, message.GetString());
    m_logList.AddString(line);
    if (CDC* pDc = m_logList.GetDC())
    {
        CFont* oldFont = pDc->SelectObject(&m_uiFont);
        const CSize text = pDc->GetTextExtent(line);
        pDc->SelectObject(oldFont);
        m_logList.ReleaseDC(pDc);
        const int padded = text.cx + 24;
        if (padded > m_logHorizontalExtent)
        {
            m_logHorizontalExtent = padded;
            m_logList.SetHorizontalExtent(m_logHorizontalExtent);
        }
    }
    const int count = m_logList.GetCount();
    if (count > 0)
    {
        m_logList.SetTopIndex(count - 1);
    }
}

// 현재 프레임/재생/ROI/파이프라인 상태 텍스트를 갱신한다.
void COpenCVTestMFCDlg::UpdateStateLabels()
{
    const bool isPaused = m_autoProcess.IsPaused();
    CString player;
    player.Format(_T("Player: %s %s  (%d/%d)"),
        m_isPlaying ? (isPaused ? _T("Paused") : _T("Playing")) : _T("Stop"),
        m_isLoop ? _T("[Loop]") : _T(""),
        m_currentIndex >= 0 ? (m_currentIndex + 1) : 0,
        static_cast<int>(m_files.size()));
    m_playerStatus.SetWindowText(player);

    CString runtime;
    runtime.Format(_T("Runtime: %s  Mode=%s  Case=%d  Algo=%s  Zoom=%.2fx"),
        m_isRunning ? _T("Run") : _T("Bypass"),
        m_autoProcess.GetMode() == AutoProcessSequence::Mode::Offline ? _T("Offline") : _T("Online"),
        m_autoProcess.GetCurrentCase(),
        GetSelectedText(m_comboAlgo, _T("Canny")).GetString(),
        m_zoomFactor);
    m_runtimeStatus.SetWindowText(runtime);

    if (!m_displayFrame.IsValid())
    {
        m_pixelInfo.SetWindowText(_T("Pixel: -"));
    }
}

// 자동 재생용 타이머를 시작한다.
void COpenCVTestMFCDlg::StartPlaybackTimer()
{
    StopPlaybackTimer();

    CString intervalText = GetSelectedText(m_comboInterval, _T("100 ms"));
    intervalText.Replace(_T("ms"), _T(""));
    intervalText.Trim();
    const int intervalMs = ClampInt(_ttoi(intervalText), 16, 2000);
    SetTimer(kPlaybackTimerId, static_cast<UINT>(intervalMs), nullptr);
}

// 자동 재생 타이머를 중지한다.
void COpenCVTestMFCDlg::StopPlaybackTimer()
{
    KillTimer(kPlaybackTimerId);
}

// Interval 콤보에서 시퀀스 주기를 읽어 ms 값으로 변환한다.
int COpenCVTestMFCDlg::GetSelectedIntervalMs() const
{
    // 콤보에서 "100 ms" 같은 문자열을 꺼낸다.
    CString intervalText = GetSelectedText(const_cast<CComboBox&>(m_comboInterval), _T("100 ms"));
    // 숫자로 바꾸기 쉽도록 "ms" 제거 + 공백 정리.
    intervalText.Replace(_T("ms"), _T(""));
    intervalText.Trim();
    // 너무 작거나 큰 값은 안전 범위(16~2000ms)로 보정.
    return ClampInt(_ttoi(intervalText), 16, 2000);
}

// case 0: 시퀀스 임시 버퍼를 초기화한다.
bool COpenCVTestMFCDlg::RunSequenceCase0Prepare()
{
    // 이전 Tick 데이터 제거: 이번 Tick은 새 입력으로만 처리한다.
    m_sequenceTargetIndex = -1;
    m_sequenceFrame = ImageBuffer{};
    m_sequenceFrameLabel.Empty();
    m_sequenceCycleStartMs = GetTickCount64();
    m_sequenceAcquireMs = 0;
    m_sequenceProcessMs = 0;
    m_sequenceTotalMs = 0;
    return true;
}

// case 1: 모드에 맞게 입력 프레임을 취득한다.
bool COpenCVTestMFCDlg::RunSequenceCase1AcquireFrame()
{
    // 모드별 입력 경로를 분리한다.
    // Offline: 폴더 파일 1장 읽기
    // Online : 추후 카메라 프레임 읽기
    FrameSourceFrame src;
    CString reason;
    bool ok = false;
    const ULONGLONG t0 = GetTickCount64();

    if (m_autoProcess.GetMode() == AutoProcessSequence::Mode::Offline && m_offlineSource)
    {
        ok = m_offlineSource->TryAcquire(src, reason);
    }
    else if (m_onlineSource)
    {
        ok = m_onlineSource->TryAcquire(src, reason);
    }

    if (!ok)
    {
        if (!reason.IsEmpty())
        {
            AppendLog(reason);
        }
        if (m_autoProcess.GetMode() == AutoProcessSequence::Mode::Online)
        {
            // Online 모드에서는 PLC 트리거 대기/일시 통신 실패가 반복될 수 있으므로
            // 시퀀스를 멈추지 않고 다음 Tick에서 다시 시도한다.
            m_sequenceFrame = ImageBuffer{};
            m_sequenceFrameLabel.Empty();
            m_sequenceTargetIndex = -1;
            return true;
        }
        return false;
    }

    m_sequenceTargetIndex = src.targetIndex;
    m_sequenceFrame.width = src.width;
    m_sequenceFrame.height = src.height;
    m_sequenceFrame.bgr = std::move(src.bgr);
    m_sequenceFrameLabel = src.label;
    m_sequenceAcquireMs = static_cast<DWORD>(GetTickCount64() - t0);
    return m_sequenceFrame.IsValid();
}

// case 2: 취득 프레임에 기존 처리 파이프라인을 적용한다.
bool COpenCVTestMFCDlg::RunSequenceCase2Process()
{
    const ULONGLONG t0 = GetTickCount64();
    if (!m_sequenceFrame.IsValid())
    {
        m_sequenceProcessMs = static_cast<DWORD>(GetTickCount64() - t0);
        return true;
    }

    // case1에서 취득한 프레임을 "현재 원본 프레임"으로 확정.
    m_originalFrame = m_sequenceFrame;
    m_viewPanOffset = CPoint(0, 0);

    // 자동 시퀀스에서는 AI + Rule 검사를 항상 시도한다.
    // 실패 시에도 화면이 멈춰 보이지 않도록 원본 경로로 폴백한다.
    m_enableAiPipelineNavigation = true;
    if (!RunAiPipelineOnBuffer(m_sequenceFrame, false, false))
    {
        m_hasPipelineResult = false;
        m_pipelineViewMode = PipelineViewMode::None;
        m_pipelineAiFrame = ImageBuffer{};
        m_pipelineRuleFrame = ImageBuffer{};
        m_pipelineBothFrame = ImageBuffer{};
        UpdateDisplayedFrame();
    }
    m_sequenceProcessMs = static_cast<DWORD>(GetTickCount64() - t0);
    InvalidateViewArea();
    return true;
}

// case 3: 처리 결과를 현재 상태에 반영하고 로그를 남긴다.
bool COpenCVTestMFCDlg::RunSequenceCase3Publish()
{
    if (!m_sequenceFrame.IsValid())
    {
        return true;
    }

    // Offline 모드일 때만 파일 인덱스를 다음 프레임으로 확정한다.
    if (m_autoProcess.GetMode() == AutoProcessSequence::Mode::Offline && m_sequenceTargetIndex >= 0)
    {
        m_currentIndex = m_sequenceTargetIndex;
    }

    m_sequenceTotalMs = static_cast<DWORD>(GetTickCount64() - m_sequenceCycleStartMs);
    CString log;
    log.Format(_T("Sequence done: case=3(Publish), frame=%d/%d, source=%s"),
        m_currentIndex + 1,
        static_cast<int>(m_files.size()),
        m_sequenceFrameLabel.GetString());
    AppendLog(log);

    CString timeLog;
    timeLog.Format(_T("Sequence time: acquire=%lu ms, process=%lu ms, total=%lu ms"),
        static_cast<unsigned long>(m_sequenceAcquireMs),
        static_cast<unsigned long>(m_sequenceProcessMs),
        static_cast<unsigned long>(m_sequenceTotalMs));
    AppendLog(timeLog);
    UpdateStateLabels();
    return true;
}

// case enum을 실제 단계 함수로 연결한다.
bool COpenCVTestMFCDlg::RunSequenceStep(AutoProcessSequence::Step step)
{
    switch (step)
    {
    case AutoProcessSequence::Step::Case0_Prepare:
        return RunSequenceCase0Prepare();
    case AutoProcessSequence::Step::Case1_AcquireFrame:
        return RunSequenceCase1AcquireFrame();
    case AutoProcessSequence::Step::Case2_Process:
        return RunSequenceCase2Process();
    case AutoProcessSequence::Step::Case3_Publish:
        return RunSequenceCase3Publish();
    default:
        return false;
    }
}

// 시퀀스 스레드를 시작한다. 스레드는 주기마다 UI 스레드로 Tick 메시지를 보낸다.
void COpenCVTestMFCDlg::StartSequenceThread()
{
    m_autoProcess.SetTickIntervalMs(GetSelectedIntervalMs());
    m_sequenceTickPosted = false;
    m_autoProcess.Start([this]()
    {
        // UI 큐 과적 방지: Tick 메시지는 최대 1개만 대기시킨다.
        if (!m_sequenceTickPosted.exchange(true) && ::IsWindow(this->GetSafeHwnd()))
        {
            this->PostMessage(kSequenceTickMessage, 0, 0);
        }
    });
}

// 시퀀스 스레드를 정지한다.
void COpenCVTestMFCDlg::StopSequenceThread()
{
    m_autoProcess.Stop();
    m_sequenceTickPosted = false;
}

// 시퀀스 Tick 처리: case 0 -> 1 -> 2 -> 3 순서로 한 단계씩 진행한다.
LRESULT COpenCVTestMFCDlg::OnSequenceTick(WPARAM wParam, LPARAM lParam)
{
    (void)wParam;
    (void)lParam;
    m_sequenceTickPosted = false;

    // 재생 상태가 아니면 Tick 요청을 무시한다.
    if (!m_isPlaying)
    {
        return 0;
    }

    const bool keepRunning = m_autoProcess.HandleTick([this](AutoProcessSequence::Step step)
    {
        return RunSequenceStep(step);
    });

    if (!keepRunning)
    {
        // 입력 실패/종료 조건이면 시퀀스를 안전하게 멈춘다.
        m_isPlaying = false;
        StopSequenceThread();
        AppendLog(_T("Sequence stop: case 1에서 입력 취득 실패/종료"));
        UpdateStateLabels();
        return 0;
    }
    return 0;
}

// 타이머 틱 처리: 다음 프레임 이동 또는 재생 루프를 수행한다.
void COpenCVTestMFCDlg::OnTimer(UINT_PTR nIDEvent)
{
    if (nIDEvent == kPlaybackTimerId)
    {
        if (!m_isPlaying || m_files.empty())
        {
            return;
        }

        int next = m_currentIndex + 1;
        if (next >= static_cast<int>(m_files.size()))
        {
            if (m_isLoop)
            {
                next = 0;
            }
            else
            {
                m_isPlaying = false;
                StopPlaybackTimer();
                UpdateStateLabels();
                return;
            }
        }

        MoveToFrame(next);
        return;
    }

    CDialogEx::OnTimer(nIDEvent);
}

// 단일 이미지 파일을 열고 현재 프레임으로 로드한다.
void COpenCVTestMFCDlg::OnBnClickedOpenFile()
{
    StopSequenceThread();
    m_isPlaying = false;

    CFileDialog dlg(TRUE, nullptr, nullptr,
        OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST,
        _T("Image Files|*.bmp;*.png;*.jpg;*.jpeg;*.tif;*.tiff|All Files|*.*||"), this);

    if (dlg.DoModal() != IDOK)
    {
        return;
    }

    m_files.clear();
    m_files.push_back(dlg.GetPathName());
    m_loadedSource = dlg.GetPathName();
    m_currentIndex = 0;

    AppendLog(_T("파일 로드: ") + m_loadedSource);
    LoadCurrentFrame();
    UpdateStateLabels();
}

// 폴더 내 이미지 목록을 구성하고 첫 프레임을 로드한다.
void COpenCVTestMFCDlg::OnBnClickedOpenFolder()
{
    // 새 폴더를 열 때는 기존 시퀀스부터 멈춰 충돌을 막는다.
    StopSequenceThread();
    m_isPlaying = false;

    CFolderPickerDialog dlg(nullptr, OFN_PATHMUSTEXIST, this);
    if (dlg.DoModal() != IDOK)
    {
        return;
    }

    const CString folder = dlg.GetPathName();
    CString wildcard = folder;
    if (!wildcard.IsEmpty() && wildcard.Right(1) != _T("\\"))
    {
        wildcard += _T("\\");
    }
    wildcard += _T("*.*");

    std::vector<CString> files;
    CFileFind finder;
    BOOL found = finder.FindFile(wildcard);
    while (found)
    {
        found = finder.FindNextFile();
        if (finder.IsDots() || finder.IsDirectory())
        {
            continue;
        }

        CString path = finder.GetFilePath();
        CString lower = path;
        lower.MakeLower();
        if (lower.Right(4) == _T(".bmp") ||
            lower.Right(4) == _T(".png") ||
            lower.Right(4) == _T(".jpg") ||
            lower.Right(5) == _T(".jpeg") ||
            lower.Right(4) == _T(".tif") ||
            lower.Right(5) == _T(".tiff"))
        {
            files.push_back(path);
        }
    }
    finder.Close();

    // 파일 목록은 이름순으로 정렬해 Prev/Next 순서를 고정한다.
    std::sort(files.begin(), files.end(),
        [](const CString& a, const CString& b) { return a.CompareNoCase(b) < 0; });

    if (files.empty())
    {
        AfxMessageBox(_T("폴더에서 이미지 파일을 찾지 못했습니다."));
        return;
    }

    m_files = files;
    m_loadedSource = folder;
    m_currentIndex = 0;

    CString log;
    log.Format(_T("폴더 로드: %s (총 %d장)"), folder.GetString(), static_cast<int>(m_files.size()));
    AppendLog(log);
    LoadCurrentFrame();

    AppendLog(_T("Play 버튼을 누르면 검사 시작"));
    UpdateStateLabels();
}
// 이전 프레임으로 이동한다.
void COpenCVTestMFCDlg::OnBnClickedPrev()
{
    if (m_files.empty())
    {
        return;
    }
    MoveToFrame(MaxInt(0, m_currentIndex - 1));
}

// 다음 프레임으로 이동한다.
void COpenCVTestMFCDlg::OnBnClickedNext()
{
    if (m_files.empty())
    {
        return;
    }
    MoveToFrame(MinInt(static_cast<int>(m_files.size()) - 1, m_currentIndex + 1));
}

// 재생/일시정지 토글을 수행한다.
void COpenCVTestMFCDlg::OnBnClickedPlay()
{
    // Offline에서는 파일이 없으면 실행할 입력이 없어 시작하지 않는다.
    if (m_autoProcess.GetMode() == AutoProcessSequence::Mode::Offline && m_files.empty())
    {
        return;
    }

    if (!m_isPlaying)
    {
        m_isPlaying = true;
        StartSequenceThread();
        AppendLog(_T("시퀀스 시작"));
    }
    else
    {
        if (!m_autoProcess.IsPaused())
        {
            m_autoProcess.Pause();
            AppendLog(_T("시퀀스 일시중지"));
        }
        else
        {
            m_autoProcess.Resume();
            AppendLog(_T("시퀀스 재개"));
        }
    }
    UpdateStateLabels();
}

// Stop 버튼: 스레드를 완전히 종료하고 정지 상태로 만든다.
void COpenCVTestMFCDlg::OnBnClickedStop()
{
    m_isPlaying = false;
    StopSequenceThread();
    // 이미 큐에 쌓인 Tick 메시지를 비워서 즉시 정지 상태를 반영한다.
    MSG msg{};
    while (PeekMessage(&msg, GetSafeHwnd(), kSequenceTickMessage, kSequenceTickMessage, PM_REMOVE))
    {
    }
    AppendLog(_T("시퀀스 정지(Stop)"));
    UpdateStateLabels();
}

// 루프 재생 옵션을 토글한다.
void COpenCVTestMFCDlg::OnBnClickedLoop()
{
    m_isLoop = !m_isLoop;
    AppendLog(m_isLoop ? _T("Loop ON") : _T("Loop OFF"));
    UpdateStateLabels();
}

// 현재 설정으로 룰베이스 알고리즘을 실행해 결과를 갱신한다.
void COpenCVTestMFCDlg::OnBnClickedRun()
{
    m_isRunning = !m_isRunning;
    AppendLog(m_isRunning ? _T("알고리즘 실행 모드") : _T("원본 표시 모드"));
    UpdateDisplayedFrame();
}

// 입력 프레임에서 AI 추론, ROI 추출, 라인피팅, 오버레이 생성까지 한 번에 수행한다.
bool COpenCVTestMFCDlg::RunAiPipelineOnBuffer(const ImageBuffer& loaded, bool showErrorPopup, bool buildVisualOutputs)
{
    cv::Mat srcBgr = BufferToMatBgr(loaded);
    if (srcBgr.empty())
    {
        if (showErrorPopup)
        {
            AfxMessageBox(_T("입력 영상 변환 실패"));
        }
        return false;
    }

    static OnnxSegInference s_seg;
    static bool s_segReady = false;
    const CString kModelPath = _T("C:\\EdgeAI\\train\\edge_unet.onnx");

    if (!s_segReady)
    {
        s_segReady = s_seg.Init(kModelPath, "input", "output");
        if (!s_segReady)
        {
            if (showErrorPopup)
            {
                AfxMessageBox(_T("ONNX Runtime 초기화 실패. 모델/환경 설정을 확인하세요."));
            }
            return false;
        }
    }

    cv::Mat outMaskFloat01_512;
    if (!s_seg.Run(srcBgr, outMaskFloat01_512))
    {
        if (showErrorPopup)
        {
            AfxMessageBox(_T("ONNX 추론 실패"));
        }
        return false;
    }

    cv::Rect manualRoiOriginal(
        m_roiRectImg.left,
        m_roiRectImg.top,
        std::max(1, m_roiRectImg.Width()),
        std::max(1, m_roiRectImg.Height()));
    manualRoiOriginal &= cv::Rect(0, 0, srcBgr.cols, srcBgr.rows);
    const bool useManualRoiForAi = m_hasRoi && manualRoiOriginal.width > 1 && manualRoiOriginal.height > 1;
    if (useManualRoiForAi)
    {
        const double sx = static_cast<double>(outMaskFloat01_512.cols) / std::max(1, srcBgr.cols);
        const double sy = static_cast<double>(outMaskFloat01_512.rows) / std::max(1, srcBgr.rows);

        cv::Rect roiNet(
            static_cast<int>(std::lround(manualRoiOriginal.x * sx)),
            static_cast<int>(std::lround(manualRoiOriginal.y * sy)),
            std::max(1, static_cast<int>(std::lround(manualRoiOriginal.width * sx))),
            std::max(1, static_cast<int>(std::lround(manualRoiOriginal.height * sy))));
        roiNet &= cv::Rect(0, 0, outMaskFloat01_512.cols, outMaskFloat01_512.rows);

        cv::Mat gateMask = cv::Mat::zeros(outMaskFloat01_512.size(), CV_32F);
        gateMask(roiNet).setTo(1.0f);
        cv::multiply(outMaskFloat01_512, gateMask, outMaskFloat01_512);
    }

    AiRoiExtractor extractor;
    AiRoiExtractor::Result roiOut;
    AiRoiExtractor::Options roiOpt;
    roiOpt.binThreshold = 0.5f;
    roiOpt.morphOpenKernel = 3;
    roiOpt.morphCloseKernel = 5;
    roiOpt.marginPixels = 20;
    roiOpt.minAreaPixels = 40;
    roiOpt.preferElongated = true;
    roiOpt.elongatedAspectMin = 2.0f;

    if (!extractor.ExtractRoiAndRegionMask(outMaskFloat01_512, srcBgr.size(), roiOut, roiOpt))
    {
        CString msg = _T("AI가 ROI를 찾지 못함");
        if (!roiOut.debugMessage.empty())
        {
            msg += _T(" : ");
            msg += ToCString(roiOut.debugMessage);
        }
        AppendLog(msg);
        if (showErrorPopup)
        {
            AfxMessageBox(msg);
        }
        return false;
    }

    cv::Mat gray;
    cv::cvtColor(srcBgr, gray, cv::COLOR_BGR2GRAY);

    LineResult lineResult;
    if (!RunLineFitting(gray, roiOut.roiRectOriginal, roiOut.regionMaskOriginal, lineResult))
    {
        CString msg = _T("라인피팅 실패");
        if (!lineResult.message.empty())
        {
            msg += _T(" : ");
            msg += ToCString(lineResult.message);
        }
        AppendLog(msg);
        if (showErrorPopup)
        {
            AfxMessageBox(msg);
        }
        return false;
    }

    const cv::Scalar kColorAiRegion(0, 255, 255); // yellow
    const cv::Scalar kColorRoi(255, 255, 0);      // cyan
    const cv::Scalar kColorLine(0, 0, 255);       // red
    const cv::Scalar kColorRuleRoi(0, 255, 0);    // green

    cv::Rect brightnessRect = useManualRoiForAi ? manualRoiOriginal : roiOut.roiRectOriginal;
    brightnessRect &= cv::Rect(0, 0, gray.cols, gray.rows);
    if (brightnessRect.width <= 0 || brightnessRect.height <= 0)
    {
        brightnessRect = cv::Rect(0, 0, gray.cols, gray.rows);
    }
    cv::Scalar meanGray = cv::mean(gray(brightnessRect));
    const double meanLuma = meanGray[0];

    if (buildVisualOutputs)
    {
        const cv::Point p1(static_cast<int>(std::lround(lineResult.p1.x)), static_cast<int>(std::lround(lineResult.p1.y)));
        const cv::Point p2(static_cast<int>(std::lround(lineResult.p2.x)), static_cast<int>(std::lround(lineResult.p2.y)));
        cv::Mat aiView = srcBgr.clone();
        cv::Mat aiOverlay = aiView.clone();
        aiOverlay.setTo(kColorAiRegion, roiOut.regionMaskOriginal > 0);
        cv::addWeighted(aiOverlay, 0.35, aiView, 0.65, 0.0, aiView);
        cv::rectangle(aiView, roiOut.roiRectOriginal, kColorRoi, 3, cv::LINE_AA);
        // 범례 텍스트: AI View
        cv::putText(aiView, "AI Region (Yellow)", cv::Point(12, 26),
            cv::FONT_HERSHEY_SIMPLEX, 0.6, kColorAiRegion, 2, cv::LINE_AA);
        cv::putText(aiView, "ROI (Cyan)", cv::Point(12, 52),
            cv::FONT_HERSHEY_SIMPLEX, 0.6, kColorRoi, 2, cv::LINE_AA);
        cv::putText(aiView, "LineFit (Red)", cv::Point(12, 78),
            cv::FONT_HERSHEY_SIMPLEX, 0.6, kColorLine, 2, cv::LINE_AA);
        if (useManualRoiForAi)
        {
            cv::rectangle(aiView, manualRoiOriginal, kColorRuleRoi, 2, cv::LINE_AA);
            cv::putText(aiView, "Rule ROI Gate (Green)", cv::Point(12, 104),
                cv::FONT_HERSHEY_SIMPLEX, 0.6, kColorRuleRoi, 2, cv::LINE_AA);
        }

        cv::Mat ruleView = srcBgr.clone();
        cv::rectangle(ruleView, roiOut.roiRectOriginal, kColorRoi, 3, cv::LINE_AA);
        cv::line(ruleView, p1, p2, kColorLine, 2, cv::LINE_AA);
        cv::circle(ruleView, p1, 5, kColorLine, -1, cv::LINE_AA);
        cv::circle(ruleView, p2, 5, kColorLine, -1, cv::LINE_AA);
        // 범례 텍스트: Rule View
        cv::putText(ruleView, "ROI (Cyan)", cv::Point(12, 26),
            cv::FONT_HERSHEY_SIMPLEX, 0.6, kColorRoi, 2, cv::LINE_AA);
        cv::putText(ruleView, "LineFit (Red)", cv::Point(12, 52),
            cv::FONT_HERSHEY_SIMPLEX, 0.6, kColorLine, 2, cv::LINE_AA);
        if (useManualRoiForAi)
        {
            cv::rectangle(ruleView, manualRoiOriginal, kColorRuleRoi, 2, cv::LINE_AA);
            cv::putText(ruleView, "Rule ROI Gate (Green)", cv::Point(12, 78),
                cv::FONT_HERSHEY_SIMPLEX, 0.6, kColorRuleRoi, 2, cv::LINE_AA);
        }

        cv::Mat bothView = aiView.clone();
        cv::line(bothView, p1, p2, kColorLine, 2, cv::LINE_AA);
        cv::circle(bothView, p1, 5, kColorLine, -1, cv::LINE_AA);
        cv::circle(bothView, p2, 5, kColorLine, -1, cv::LINE_AA);
        // 범례 텍스트: Both View
        cv::putText(bothView, "AI Region (Yellow)", cv::Point(12, 26),
            cv::FONT_HERSHEY_SIMPLEX, 0.6, kColorAiRegion, 2, cv::LINE_AA);
        cv::putText(bothView, "ROI (Cyan)", cv::Point(12, 52),
            cv::FONT_HERSHEY_SIMPLEX, 0.6, kColorRoi, 2, cv::LINE_AA);
        cv::putText(bothView, "LineFit (Red)", cv::Point(12, 78),
            cv::FONT_HERSHEY_SIMPLEX, 0.6, kColorLine, 2, cv::LINE_AA);
        if (useManualRoiForAi)
        {
            cv::rectangle(bothView, manualRoiOriginal, kColorRuleRoi, 2, cv::LINE_AA);
            cv::putText(bothView, "Rule ROI Gate (Green)", cv::Point(12, 104),
                cv::FONT_HERSHEY_SIMPLEX, 0.6, kColorRuleRoi, 2, cv::LINE_AA);
        }

        auto drawParams = [&](cv::Mat& img, int yStart)
        {
            CStringA p1Text;
            p1Text.Format("Params: EdgeThr=%d Sample=%d Step=%d Angle=%d", m_edgeThreshold, m_edgeSampleCount, m_edgeStep, m_edgeAngle);
            CStringA p2Text;
            p2Text.Format("Threshold=%d  Luma=%.1f  GateROI=%s", m_threshold, meanLuma, useManualRoiForAi ? "ON" : "OFF");
            // 상단 상태 텍스트 1줄: edge 파라미터
            cv::putText(img, p1Text.GetString(), cv::Point(12, yStart),
                cv::FONT_HERSHEY_SIMPLEX, 0.58, cv::Scalar(255, 255, 255), 2, cv::LINE_AA);
            // 상단 상태 텍스트 2줄: threshold/밝기/ROI 게이팅 상태
            cv::putText(img, p2Text.GetString(), cv::Point(12, yStart + 24),
                cv::FONT_HERSHEY_SIMPLEX, 0.58, cv::Scalar(220, 220, 220), 2, cv::LINE_AA);
        };
        drawParams(aiView, useManualRoiForAi ? 130 : 104);
        drawParams(ruleView, useManualRoiForAi ? 104 : 78);
        drawParams(bothView, useManualRoiForAi ? 130 : 104);

        MatBgrToBuffer(aiView, m_pipelineAiFrame);
        MatBgrToBuffer(ruleView, m_pipelineRuleFrame);
        MatBgrToBuffer(bothView, m_pipelineBothFrame);
        m_hasPipelineResult = m_pipelineAiFrame.IsValid() && m_pipelineRuleFrame.IsValid() && m_pipelineBothFrame.IsValid();
        if (m_pipelineViewMode == PipelineViewMode::None)
        {
            m_pipelineViewMode = PipelineViewMode::Both;
        }
        m_viewPanOffset = CPoint(0, 0);
        ShowPipelineView(m_pipelineViewMode);
    }
    else
    {
        m_hasPipelineResult = false;
        m_pipelineViewMode = PipelineViewMode::None;
        m_pipelineAiFrame = ImageBuffer{};
        m_pipelineRuleFrame = ImageBuffer{};
        m_pipelineBothFrame = ImageBuffer{};
        m_displayFrame = m_originalFrame;
        BuildDisplayImageFromBuffer(m_displayFrame);
        UpdateStateLabels();
        InvalidateViewArea();
    }

    CString log;
    log.Format(_T("AI ROI 추출 성공: comp=%d area=%.0f roi=(%d,%d,%d,%d) inliers=%d score=%.3f"),
        roiOut.componentCount,
        roiOut.selectedArea,
        roiOut.roiRectOriginal.x,
        roiOut.roiRectOriginal.y,
        roiOut.roiRectOriginal.width,
        roiOut.roiRectOriginal.height,
        lineResult.inlierCount,
        lineResult.score);
    AppendLog(log);

    CString paramLog;
    paramLog.Format(_T("EdgeParams: thr=%d sample=%d step=%d angle=%d luma=%.1f gateRoi=%s"),
        m_edgeThreshold,
        m_edgeSampleCount,
        m_edgeStep,
        m_edgeAngle,
        meanLuma,
        useManualRoiForAi ? _T("ON") : _T("OFF"));
    AppendLog(paramLog);

    CString dbg;
    dbg.Format(_T("AI Debug: components=%d selectedLabel=%d msg=%s"),
        roiOut.componentCount,
        roiOut.selectedLabel,
        ToCString(roiOut.debugMessage).GetString());
    AppendLog(dbg);
    return true;
}

// AI 파이프라인 실행 버튼 핸들러: 현재 프레임 또는 파일 선택 후 실행한다.
void COpenCVTestMFCDlg::OnBnClickedRunPipeline()
{
    // 현재 프레임이 있으면 즉시 실행, 없으면 파일 선택 후 실행한다.
    if (m_originalFrame.IsValid())
    {
        if (RunAiPipelineOnBuffer(m_originalFrame, true))
        {
            m_enableAiPipelineNavigation = true;
        }
        return;
    }

    CFileDialog dlg(TRUE, nullptr, nullptr,
        OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST,
        _T("Image Files|*.bmp;*.png;*.jpg;*.jpeg;*.tif;*.tiff|All Files|*.*||"), this);
    if (dlg.DoModal() != IDOK)
    {
        return;
    }

    const CString imagePath = dlg.GetPathName();
    ImageBuffer loaded;
    if (!LoadImageFile(imagePath, loaded))
    {
        AfxMessageBox(_T("이미지 로드 실패"));
        return;
    }

    m_files.clear();
    m_files.push_back(imagePath);
    m_loadedSource = imagePath;
    m_currentIndex = 0;
    m_originalFrame = loaded;

    if (RunAiPipelineOnBuffer(loaded, true))
    {
        m_enableAiPipelineNavigation = true;
    }
}

// 메인 뷰를 AI Region + ROI 표시 모드로 전환한다.
void COpenCVTestMFCDlg::OnBnClickedViewAi()
{
    // 메인뷰에 AI 리전 강조 화면을 표시한다.
    ShowPipelineView(PipelineViewMode::AI);
}

// 메인 뷰를 룰베이스 라인 결과 모드로 전환한다.
void COpenCVTestMFCDlg::OnBnClickedViewRule()
{
    // 메인뷰에 룰베이스 라인피팅 결과 화면을 표시한다.
    ShowPipelineView(PipelineViewMode::Rule);
}

// 메인 뷰를 AI + Rule 합성 결과 모드로 전환한다.
void COpenCVTestMFCDlg::OnBnClickedViewBoth()
{
    // 메인뷰에 AI+룰 결합 화면을 표시한다.
    ShowPipelineView(PipelineViewMode::Both);
}

// Teach 버튼 핸들러(필요 시 수동 ROI/학습 보조 기능 진입점).
void COpenCVTestMFCDlg::OnBnClickedTeach()
{
    AppendLog(_T("Teach 버튼 클릭 (스켈레톤 동작)"));
}

// IO 버튼 핸들러(입출력 관련 동작 진입점).
void COpenCVTestMFCDlg::OnBnClickedIo()
{
    AppendLog(_T("I/O 버튼 클릭 (스켈레톤 동작)"));
}

// Options 버튼 핸들러(설정 대화상자/옵션 처리 진입점).
void COpenCVTestMFCDlg::OnBnClickedOptions()
{
    AppendLog(_T("Options 버튼 클릭 (스켈레톤 동작)"));
}

// Log 버튼 핸들러(로그 패널 표시/숨김 등).
void COpenCVTestMFCDlg::OnBnClickedLog()
{
    // 로그 컨트롤 가시성을 토글한다.
    if (!::IsWindow(m_logList.GetSafeHwnd()))
    {
        return;
    }
    m_logList.ResetContent();
    m_logHorizontalExtent = 0;
    m_logList.SetHorizontalExtent(0);
    AppendLog(_T("로그를 초기화했습니다."));
}

// 현재 표시 프레임을 이미지 파일로 저장한다.
void COpenCVTestMFCDlg::OnBnClickedSnapshot()
{
    if (!m_displayFrame.IsValid())
    {
        AfxMessageBox(_T("저장할 화면이 없습니다."));
        return;
    }

    CFileDialog dlg(FALSE, _T("png"), _T("snapshot.png"),
        OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST,
        _T("PNG Files|*.png|BMP Files|*.bmp|JPEG Files|*.jpg;*.jpeg|All Files|*.*||"), this);

    if (dlg.DoModal() != IDOK)
    {
        return;
    }

    const CString path = dlg.GetPathName();
    if (SaveImageFile(path, m_displayFrame))
    {
        AppendLog(_T("스냅샷 저장: ") + path);
    }
    else
    {
        AfxMessageBox(_T("스냅샷 저장에 실패했습니다."));
    }
}

// 현재 UI/알고리즘 설정을 Job JSON으로 저장한다.
void COpenCVTestMFCDlg::OnBnClickedSaveJob()
{
    CFileDialog dlg(FALSE, _T("json"), _T("job.json"),
        OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST,
        _T("JSON Files|*.json|All Files|*.*||"), this);
    if (dlg.DoModal() != IDOK)
    {
        return;
    }

    const CString path = dlg.GetPathName();
    if (!SaveJobJson(path))
    {
        AfxMessageBox(_T("Job 저장에 실패했습니다."));
        return;
    }

    AppendLog(_T("Job 저장: ") + path);
}

// Job JSON을 읽어 UI/알고리즘 설정을 복원한다.
void COpenCVTestMFCDlg::OnBnClickedLoadJob()
{
    CFileDialog dlg(TRUE, _T("json"), nullptr,
        OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST,
        _T("JSON Files|*.json|All Files|*.*||"), this);
    if (dlg.DoModal() != IDOK)
    {
        return;
    }

    const CString path = dlg.GetPathName();
    if (!LoadJobJson(path))
    {
        AfxMessageBox(_T("Job 로드에 실패했습니다."));
        return;
    }

    AppendLog(_T("Job 로드: ") + path);
}

// 메인 뷰 확대 배율을 한 단계 올린다.
void COpenCVTestMFCDlg::OnBnClickedZoomIn()
{
    m_zoomFactor = MinInt(static_cast<int>((m_zoomFactor + 0.1) * 100), 800) / 100.0;
    UpdateStateLabels();
    InvalidateViewArea();
}

// 메인 뷰 축소 배율을 한 단계 내린다.
void COpenCVTestMFCDlg::OnBnClickedZoomOut()
{
    m_zoomFactor = MaxInt(static_cast<int>((m_zoomFactor - 0.1) * 100), 10) / 100.0;
    UpdateStateLabels();
    InvalidateViewArea();
}

// 메인 뷰 확대/팬 상태를 초기값으로 되돌린다.
void COpenCVTestMFCDlg::OnBnClickedZoomReset()
{
    m_zoomFactor = 1.0;
    m_viewPanOffset = CPoint(0, 0);
    UpdateStateLabels();
    InvalidateViewArea();
}

// Interval 콤보 변경 값을 내부 상태에 반영한다.
void COpenCVTestMFCDlg::OnCbnSelchangeInterval()
{
    m_autoProcess.SetTickIntervalMs(GetSelectedIntervalMs());
    AppendLog(_T("Interval 변경: ") + GetSelectedText(m_comboInterval, _T("100 ms")));
}

// Trigger 콤보 변경 값을 내부 상태에 반영한다.
void COpenCVTestMFCDlg::OnCbnSelchangeTrigger()
{
    // Trigger 정책:
    // - None     : Offline 모드
    // - Software : Online 모드(PLC 트리거 없이 소프트웨어로 촬영 요청)
    // - Hardware : Online 모드(PLC 트리거 ON일 때만 촬영)
    const CString trigger = GetSelectedText(m_comboTrigger, _T("None"));
    if (trigger.CompareNoCase(_T("None")) == 0)
    {
        m_autoProcess.SetMode(AutoProcessSequence::Mode::Offline);
        if (m_onlineSource)
        {
            m_onlineSource->SetUsePlcTrigger(false);
        }
    }
    else
    {
        m_autoProcess.SetMode(AutoProcessSequence::Mode::Online);
        if (m_onlineSource)
        {
            const bool usePlc = (trigger.CompareNoCase(_T("Hardware")) == 0);
            m_onlineSource->SetUsePlcTrigger(usePlc);
        }
    }

    AppendLog(_T("Trigger 변경: ") + trigger + _T(", Mode=") +
        (m_autoProcess.GetMode() == AutoProcessSequence::Mode::Offline ? _T("Offline") : _T("Online")));

    if (m_isPlaying)
    {
        StartSequenceThread();
    }
}

// 알고리즘 타입 콤보 변경 값을 내부 상태에 반영한다.
void COpenCVTestMFCDlg::OnCbnSelchangeAlgo()
{
    const CString algo = GetSelectedText(m_comboAlgo, _T("Canny"));
    AppendLog(_T("알고리즘 변경: ") + algo);
    UpdateDisplayedFrame();
}

// 에지 극성 콤보 변경 값을 내부 상태에 반영한다.
void COpenCVTestMFCDlg::OnCbnSelchangeEdgePolarity()
{
    m_edgePolarity = m_comboEdgePolarity.GetCurSel();
    UpdateDisplayedFrame();
}

// 에지 선택 콤보 변경 값을 내부 상태에 반영한다.
void COpenCVTestMFCDlg::OnCbnSelchangeEdgeSelect()
{
    m_edgeSelection = m_comboEdgeSelect.GetCurSel();
    UpdateDisplayedFrame();
}

// 에지 파라미터 입력값 변경 시 수치 검증 후 상태를 갱신한다.
void COpenCVTestMFCDlg::OnEnChangeEdgeParams()
{
    RefreshEdgeParamsFromUi();
    UpdateDisplayedFrame();
}

// 사용자가 지정한 수동 ROI를 해제한다.
void COpenCVTestMFCDlg::OnBnClickedRoiClear()
{
    m_hasRoi = false;
    m_roiRectImg = CRect(0, 0, 0, 0);
    AppendLog(_T("ROI 초기화"));
    UpdateDisplayedFrame();
}

// 현재 인덱스 기준으로 파일을 읽고 표시 버퍼/상태를 동기화한다.
void COpenCVTestMFCDlg::LoadCurrentFrame()
{
    // 현재 인덱스 프레임을 로드하고, AI 내비게이션이 켜져 있으면 자동 파이프라인을 재실행한다.
    if (m_currentIndex < 0 || m_currentIndex >= static_cast<int>(m_files.size()))
    {
        return;
    }

    ImageBuffer loaded;
    if (!LoadImageFile(m_files[m_currentIndex], loaded))
    {
        AppendLog(_T("이미지 로드 실패: ") + m_files[m_currentIndex]);
        return;
    }

    m_originalFrame = loaded;
    m_viewPanOffset = CPoint(0, 0);
    if (m_hasRoi)
    {
        m_roiRectImg = ClampRoiToImage(m_roiRectImg);
    }

    if (m_enableAiPipelineNavigation)
    {
        const bool buildVisualOutputs = !m_isPlaying;
        if (RunAiPipelineOnBuffer(loaded, false, buildVisualOutputs))
        {
            return;
        }

        AppendLog(_T("AI 파이프라인 실패 - 원본/룰 화면으로 복귀"));
    }

    m_hasPipelineResult = false;
    m_pipelineViewMode = PipelineViewMode::None;
    m_pipelineAiFrame = ImageBuffer{};
    m_pipelineRuleFrame = ImageBuffer{};
    m_pipelineBothFrame = ImageBuffer{};
    UpdateDisplayedFrame();
}

// 요청 인덱스를 유효 범위로 보정한 뒤 프레임을 전환한다.
void COpenCVTestMFCDlg::MoveToFrame(int index)
{
    if (m_files.empty())
    {
        return;
    }
    m_currentIndex = ClampInt(index, 0, static_cast<int>(m_files.size()) - 1);
    LoadCurrentFrame();
}

// 전체 창 대신 이미지 뷰 영역만 무효화해 깜빡임을 줄인다.
void COpenCVTestMFCDlg::InvalidateViewArea()
{
    // 전체 창 대신 뷰 영역만 다시 그려 깜빡임을 줄인다.
    if (!m_lastViewRect.IsRectEmpty())
    {
        InvalidateRect(&m_lastViewRect, FALSE);
    }
    else
    {
        Invalidate(FALSE);
    }
}

// 저장된 파이프라인 결과(AI/Rule/Both) 중 선택 모드를 메인뷰에 반영한다.
void COpenCVTestMFCDlg::ShowPipelineView(PipelineViewMode mode)
{
    // 저장된 파이프라인 결과 버퍼 중 선택한 모드를 메인뷰로 전환한다.
    if (!m_hasPipelineResult)
    {
        AfxMessageBox(_T("먼저 Run Pipeline을 실행하세요."));
        return;
    }

    if (mode == PipelineViewMode::AI)
    {
        m_displayFrame = m_pipelineAiFrame;
        AppendLog(_T("View: AI"));
    }
    else if (mode == PipelineViewMode::Rule)
    {
        m_displayFrame = m_pipelineRuleFrame;
        AppendLog(_T("View: Rule"));
    }
    else
    {
        m_displayFrame = m_pipelineBothFrame;
        AppendLog(_T("View: AI + Rule"));
        mode = PipelineViewMode::Both;
    }

    m_pipelineViewMode = mode;
    BuildDisplayImageFromBuffer(m_displayFrame);
    UpdateStateLabels();
    InvalidateViewArea();
}

// 현재 모드/결과 버퍼 기준으로 실제 표시 프레임을 결정한다.
void COpenCVTestMFCDlg::UpdateDisplayedFrame()
{
    if (!m_originalFrame.IsValid())
    {
        m_displayFrame = ImageBuffer{};
        UpdateStateLabels();
        Invalidate(FALSE);
        return;
    }

    if (m_isRunning)
    {
        ApplyAlgorithm(m_originalFrame, m_displayFrame);
    }
    else
    {
        m_displayFrame = m_originalFrame;
    }

    BuildDisplayImageFromBuffer(m_displayFrame);
    UpdateStateLabels();
    InvalidateViewArea();
}

// 확대/팬/보간 옵션을 적용해 display Mat를 뷰 영역에 렌더링한다.
void COpenCVTestMFCDlg::DrawDisplayToView(CDC* pTargetDc)
{
    // 메인 이미지/ROI 오버레이를 뷰 영역에 렌더링한다(팬/줌 반영).
    if (!::IsWindow(m_viewArea.GetSafeHwnd()))
    {
        return;
    }
    CRect viewRect;
    m_viewArea.GetWindowRect(&viewRect);
    ScreenToClient(&viewRect);

    if (pTargetDc != nullptr)
    {
        // WM_PAINT 경로: 전달받은 DC에 직접 렌더링
        const ViewRenderModule::DrawResult dr = ViewRenderModule::DrawFrame(
            pTargetDc->GetSafeHdc(),
            viewRect,
            m_backgroundColor,
            m_displayFrame.bgr,
            m_displayFrame.width,
            m_displayFrame.height,
            m_zoomFactor,
            m_viewPanOffset);
        m_lastImageRect = dr.imageRect;
        m_lastViewRect = viewRect;
        m_lastScale = dr.scale;
        DrawRoiOverlay(*pTargetDc, viewRect);
        return;
    }

    CClientDC dc(this);
    // 일반 갱신 경로: 클라이언트 DC를 열어 렌더링
    const ViewRenderModule::DrawResult dr = ViewRenderModule::DrawFrame(
        dc.GetSafeHdc(),
        viewRect,
        m_backgroundColor,
        m_displayFrame.bgr,
        m_displayFrame.width,
        m_displayFrame.height,
        m_zoomFactor,
        m_viewPanOffset);
    m_lastImageRect = dr.imageRect;
    m_lastViewRect = viewRect;
    m_lastScale = dr.scale;
    DrawRoiOverlay(dc, viewRect);
}

// 마우스 위치의 이미지 좌표/픽셀값 정보를 상태 라벨에 반영한다.
void COpenCVTestMFCDlg::UpdatePixelInfoAtPoint(const CPoint& point)
{
    ViewRenderModule::PixelInfo pi;
    // 화면 좌표를 이미지 좌표/픽셀로 역변환해 상태바 정보를 갱신한다.
    if (!ViewRenderModule::TryGetPixelInfo(
            point, m_lastImageRect, m_lastScale, m_displayFrame.bgr, m_displayFrame.width, m_displayFrame.height, pi))
    {
        m_pixelInfo.SetWindowText(_T("Pixel: -"));
        return;
    }

    CString text;
    text.Format(_T("Pixel: (%d,%d)  Gray=%d  BGR=(%d,%d,%d)"), pi.x, pi.y, pi.gray, pi.b, pi.g, pi.r);
    m_pixelInfo.SetWindowText(text);
}

// 클라이언트 좌표를 뷰 내부 좌표로 변환한다.
bool COpenCVTestMFCDlg::ClientToViewPoint(const CPoint& point, CPoint& outViewPoint) const
{
    if (m_lastViewRect.IsRectEmpty() || !m_lastViewRect.PtInRect(point))
    {
        return false;
    }
    outViewPoint = point;
    return true;
}

// 클라이언트 좌표를 현재 확대/팬 기준의 이미지 좌표로 변환한다.
bool COpenCVTestMFCDlg::ClientToImage(const CPoint& point, CPoint& outImagePoint) const
{
    if (m_lastImageRect.IsRectEmpty() || m_lastScale <= 0.0 || !m_lastImageRect.PtInRect(point))
    {
        return false;
    }

    const int ix = static_cast<int>((point.x - m_lastImageRect.left) / m_lastScale);
    const int iy = static_cast<int>((point.y - m_lastImageRect.top) / m_lastScale);
    outImagePoint.x = ClampInt(ix, 0, MaxInt(0, m_originalFrame.width - 1));
    outImagePoint.y = ClampInt(iy, 0, MaxInt(0, m_originalFrame.height - 1));
    return true;
}

// ROI 박스/핸들/가이드를 뷰 위에 오버레이로 그린다.
void COpenCVTestMFCDlg::DrawRoiOverlay(CDC& dc, const CRect&) const
{
    if (!m_hasRoi || !m_originalFrame.IsValid() || m_lastScale <= 0.0 || m_lastImageRect.IsRectEmpty())
    {
        return;
    }

    const int left = m_lastImageRect.left + static_cast<int>(std::lround(m_roiRectImg.left * m_lastScale));
    const int top = m_lastImageRect.top + static_cast<int>(std::lround(m_roiRectImg.top * m_lastScale));
    const int right = m_lastImageRect.left + static_cast<int>(std::lround(m_roiRectImg.right * m_lastScale));
    const int bottom = m_lastImageRect.top + static_cast<int>(std::lround(m_roiRectImg.bottom * m_lastScale));
    CRect r(left, top, right, bottom);

    CPen pen(PS_SOLID, 2, RGB(255, 240, 0));
    CBrush* oldBrush = (CBrush*)dc.SelectStockObject(NULL_BRUSH);
    CPen* oldPen = dc.SelectObject(&pen);
    dc.Rectangle(r);
    dc.SelectObject(oldPen);
    dc.SelectObject(oldBrush);
}

// 드래그, 팬, ROI 리사이즈 중 마우스 이동을 처리한다.
void COpenCVTestMFCDlg::OnMouseMove(UINT nFlags, CPoint point)
{
    if (m_isViewPanning)
    {
        const int dx = point.x - m_viewPanStartClient.x;
        const int dy = point.y - m_viewPanStartClient.y;
        m_viewPanOffset = CPoint(m_viewPanStartOffset.x + dx, m_viewPanStartOffset.y + dy);
        InvalidateViewArea();
    }
    else if (m_isRoiDragging)
    {
        CPoint img;
        if (!ClientToImage(point, img))
        {
            CDialogEx::OnMouseMove(nFlags, point);
            return;
        }

        if (m_roiDragMode == RoiDragMode::Create)
        {
            // 드래그 시작점과 현재점으로 새 ROI를 생성한다.
            CRect r(
                MinInt(m_roiStartImg.x, img.x),
                MinInt(m_roiStartImg.y, img.y),
                MaxInt(m_roiStartImg.x, img.x) + 1,
                MaxInt(m_roiStartImg.y, img.y) + 1);
            m_roiRectImg = ClampRoiToImage(r);
            m_hasRoi = (m_roiRectImg.Width() >= kRoiMinSize && m_roiRectImg.Height() >= kRoiMinSize);
        }
        else if (m_roiDragMode == RoiDragMode::Move)
        {
            const int dx = img.x - m_roiDragStartImg.x;
            const int dy = img.y - m_roiDragStartImg.y;
            CRect moved = m_roiDragStartRect;
            moved.OffsetRect(dx, dy);
            m_roiRectImg = ClampRoiToImage(moved);
        }
        else if (m_roiDragMode == RoiDragMode::Resize)
        {
            CRect r = m_roiDragStartRect;
            if (m_roiResizeMask & 0x1) r.left = img.x;
            if (m_roiResizeMask & 0x2) r.right = img.x + 1;
            if (m_roiResizeMask & 0x4) r.top = img.y;
            if (m_roiResizeMask & 0x8) r.bottom = img.y + 1;
            r.NormalizeRect();
            if (r.Width() >= kRoiMinSize && r.Height() >= kRoiMinSize)
            {
                m_roiRectImg = ClampRoiToImage(r);
            }
        }

        InvalidateViewArea();
    }
    else
    {
        UpdatePixelInfoAtPoint(point);
    }

    CDialogEx::OnMouseMove(nFlags, point);
}
// 좌클릭 시작: ROI 생성/선택/리사이즈 또는 팬 시작 상태를 설정한다.
void COpenCVTestMFCDlg::OnLButtonDown(UINT nFlags, CPoint point)
{
    CRect viewRect;
    m_viewArea.GetWindowRect(&viewRect);
    ScreenToClient(&viewRect);

    if (viewRect.PtInRect(point) && m_displayFrame.IsValid())
    {
        CPoint img;
        const CString algo = GetSelectedText(m_comboAlgo, _T("Canny"));
        const bool roiMode = (algo == _T("EdgeLineFit"));
        const bool ctrlDown = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
        const bool canStartRoi = (roiMode && !ctrlDown && ClientToImage(point, img));
        if (!canStartRoi)
        {
            m_isViewPanning = true;
            m_viewPanStartClient = point;
            m_viewPanStartOffset = m_viewPanOffset;
            SetCapture();
            CDialogEx::OnLButtonDown(nFlags, point);
            return;
        }
    }

    CPoint img;
    const CString algo = GetSelectedText(m_comboAlgo, _T("Canny"));
    if (algo != _T("EdgeLineFit") || !ClientToImage(point, img))
    {
        CDialogEx::OnLButtonDown(nFlags, point);
        return;
    }

    m_isRoiDragging = true;
    m_roiDragStartImg = img;
    m_roiDragStartRect = m_roiRectImg;
    m_roiResizeMask = 0;
    m_roiDragMode = RoiDragMode::Create;

    if (m_hasRoi)
    {
        const int hit = HitTestRoiEdges(img);
        if (hit != 0)
        {
            m_roiDragMode = RoiDragMode::Resize;
            m_roiResizeMask = hit;
        }
        else if (m_roiRectImg.PtInRect(img))
        {
            m_roiDragMode = RoiDragMode::Move;
        }
    }

    if (m_roiDragMode == RoiDragMode::Create)
    {
        m_roiStartImg = img;
        m_roiRectImg = CRect(img.x, img.y, img.x + 1, img.y + 1);
        m_hasRoi = true;
    }

    SetCapture();
    CDialogEx::OnLButtonDown(nFlags, point);
}

// 좌클릭 종료: ROI 조작/팬 상태를 마무리하고 결과를 갱신한다.
void COpenCVTestMFCDlg::OnLButtonUp(UINT nFlags, CPoint point)
{
    if (m_isViewPanning)
    {
        m_isViewPanning = false;
        if (GetCapture() == this)
        {
            ReleaseCapture();
        }
        InvalidateViewArea();
    }

    if (m_isRoiDragging)
    {
        m_isRoiDragging = false;
        m_roiDragMode = RoiDragMode::None;
        m_roiResizeMask = 0;
        if (GetCapture() == this)
        {
            ReleaseCapture();
        }

        if (m_roiRectImg.Width() < kRoiMinSize || m_roiRectImg.Height() < kRoiMinSize)
        {
            m_hasRoi = false;
            m_roiRectImg = CRect(0, 0, 0, 0);
        }
        UpdateDisplayedFrame();
    }

    CDialogEx::OnLButtonUp(nFlags, point);
}

// 마우스 휠로 뷰 확대/축소를 수행한다.
BOOL COpenCVTestMFCDlg::OnMouseWheel(UINT nFlags, short zDelta, CPoint pt)
{
    CPoint client = pt;
    ScreenToClient(&client);
    if (m_lastViewRect.PtInRect(client))
    {
        if (zDelta > 0)
        {
            OnBnClickedZoomIn();
        }
        else
        {
            OnBnClickedZoomOut();
        }
        return TRUE;
    }
    return CDialogEx::OnMouseWheel(nFlags, zDelta, pt);
}

// UI 에디트 박스 값을 읽어 에지 파라미터 멤버 변수에 반영한다.
void COpenCVTestMFCDlg::RefreshEdgeParamsFromUi()
{
    CString text;
    m_editEdgeSample.GetWindowText(text);
    m_edgeSampleCount = ClampInt(_ttoi(text), 3, 5000);

    m_editEdgeStep.GetWindowText(text);
    m_edgeStep = ClampInt(_ttoi(text), 1, 500);

    m_editEdgeAngle.GetWindowText(text);
    m_edgeAngle = ClampInt(_ttoi(text), -180, 180);

    m_editEdgeThreshold.GetWindowText(text);
    m_edgeThreshold = ClampInt(_ttoi(text), 1, 255);
}

// 현재 UI/멤버 값을 바탕으로 EdgeScanConfig 구조체를 구성한다.
VisionAlgorithmModule::EdgeScanConfig COpenCVTestMFCDlg::BuildEdgeScanConfig() const
{
    VisionAlgorithmModule::EdgeScanConfig cfg;
    cfg.enabled = m_hasRoi;
    cfg.roiX = m_roiRectImg.left;
    cfg.roiY = m_roiRectImg.top;
    cfg.roiWidth = m_roiRectImg.Width();
    cfg.roiHeight = m_roiRectImg.Height();
    cfg.sampleCount = m_edgeSampleCount;
    cfg.step = m_edgeStep;
    cfg.angleDeg = m_edgeAngle;
    cfg.threshold = m_edgeThreshold;
    cfg.polarity = static_cast<VisionAlgorithmModule::EdgePolarity>(ClampInt(m_edgePolarity, 0, 2));
    cfg.selection = static_cast<VisionAlgorithmModule::EdgeSelection>(ClampInt(m_edgeSelection, 0, 2));
    return cfg;
}

// ROI 테두리/코너 히트 테스트로 어떤 핸들을 잡았는지 판정한다.
int COpenCVTestMFCDlg::HitTestRoiEdges(const CPoint& imgPoint) const
{
    if (!m_hasRoi)
    {
        return 0;
    }

    int mask = 0;
    if (std::abs(imgPoint.x - m_roiRectImg.left) <= kRoiEdgeHitTol) mask |= 0x1;
    if (std::abs(imgPoint.x - (m_roiRectImg.right - 1)) <= kRoiEdgeHitTol) mask |= 0x2;
    if (std::abs(imgPoint.y - m_roiRectImg.top) <= kRoiEdgeHitTol) mask |= 0x4;
    if (std::abs(imgPoint.y - (m_roiRectImg.bottom - 1)) <= kRoiEdgeHitTol) mask |= 0x8;
    return mask;
}

// ROI 사각형을 이미지 경계 안으로 보정한다.
CRect COpenCVTestMFCDlg::ClampRoiToImage(const CRect& roi) const
{
    if (!m_originalFrame.IsValid())
    {
        return CRect(0, 0, 0, 0);
    }

    CRect r = roi;
    r.NormalizeRect();
    r.left = ClampInt(r.left, 0, m_originalFrame.width - 1);
    r.top = ClampInt(r.top, 0, m_originalFrame.height - 1);
    r.right = ClampInt(r.right, r.left + 1, m_originalFrame.width);
    r.bottom = ClampInt(r.bottom, r.top + 1, m_originalFrame.height);
    return r;
}

// 파일 경로에서 이미지를 읽고 내부 ImageBuffer 형식으로 변환한다.
bool COpenCVTestMFCDlg::LoadImageFile(const CString& path, ImageBuffer& out) const
{
    out = ImageBuffer{};
    return ImageIOModule::DecodeImageFile(path, out.bgr, out.width, out.height);
}

// ImageBuffer를 파일로 저장한다.
bool COpenCVTestMFCDlg::SaveImageFile(const CString& path, const ImageBuffer& image) const
{
    if (!image.IsValid())
    {
        return false;
    }
    return ImageIOModule::EncodeImageFile(path, image.bgr, image.width, image.height);
}

// 알고리즘 결과 버퍼를 화면 표시용 BGR Mat로 구성한다.
bool COpenCVTestMFCDlg::BuildDisplayImageFromBuffer(const ImageBuffer& src)
{
    m_displayImage.Destroy();
    if (!src.IsValid())
    {
        return false;
    }

    if (FAILED(m_displayImage.Create(src.width, src.height, 24)))
    {
        return false;
    }

    const int pitch = m_displayImage.GetPitch();
    BYTE* bits = reinterpret_cast<BYTE*>(m_displayImage.GetBits());
    const size_t rowBytes = static_cast<size_t>(src.width) * 3;

    for (int y = 0; y < src.height; ++y)
    {
        BYTE* row = bits + y * pitch;
        memcpy(row, src.bgr.data() + static_cast<size_t>(y) * rowBytes, rowBytes);
    }
    return true;
}

// 선택된 룰베이스 알고리즘을 실행하고 출력 버퍼에 기록한다.
void COpenCVTestMFCDlg::ApplyAlgorithm(const ImageBuffer& src, ImageBuffer& dst) const
{
    dst = ImageBuffer{};
    if (!src.IsValid())
    {
        return;
    }

    const CString algo = GetSelectedText(const_cast<CComboBox&>(m_comboAlgo), _T("Canny"));
    VisionAlgorithmModule::EdgeScanConfig cfg = BuildEdgeScanConfig();
    const VisionAlgorithmModule::EdgeScanConfig* cfgPtr = (algo == _T("EdgeLineFit")) ? &cfg : nullptr;

    int outW = 0;
    int outH = 0;
    // 룰베이스 모듈 실행 성공 시 결과 이미지와 크기를 동기화한다.
    if (VisionAlgorithmModule::Apply(algo, m_threshold, cfgPtr, src.bgr, src.width, src.height, dst.bgr, outW, outH))
    {
        dst.width = outW;
        dst.height = outH;
    }
    else
    {
        dst = src;
    }
}

// 콤보박스 현재 선택 문자열을 안전하게 반환한다.
CString COpenCVTestMFCDlg::GetSelectedText(CComboBox& combo, const CString& fallback) const
{
    const int sel = combo.GetCurSel();
    if (sel < 0)
    {
        return fallback;
    }

    CString text;
    combo.GetLBText(sel, text);
    return text.IsEmpty() ? fallback : text;
}

// 현재 실행 파라미터와 상태를 JSON 파일로 직렬화한다.
bool COpenCVTestMFCDlg::SaveJobJson(const CString& path) const
{
    CStdioFile file;
    if (!file.Open(path, CFile::modeCreate | CFile::modeWrite | CFile::typeText))
    {
        return false;
    }

    CString json;
    CString line;
    json += _T("{\n");
    line.Format(_T("  \"source\": \"%s\",\n"), m_loadedSource.GetString());
    json += line;
    line.Format(_T("  \"index\": %d,\n"), m_currentIndex);
    json += line;
    line.Format(_T("  \"running\": %s,\n"), m_isRunning ? _T("true") : _T("false"));
    json += line;
    line.Format(_T("  \"loop\": %s,\n"), m_isLoop ? _T("true") : _T("false"));
    json += line;
    line.Format(_T("  \"zoom\": %.6f,\n"), m_zoomFactor);
    json += line;
    line.Format(_T("  \"algo\": \"%s\",\n"), GetSelectedText(const_cast<CComboBox&>(m_comboAlgo), _T("Canny")).GetString());
    json += line;
    json += _T("  \"edge\": {\n");
    line.Format(_T("    \"sample\": %d,\n"), m_edgeSampleCount);
    json += line;
    line.Format(_T("    \"step\": %d,\n"), m_edgeStep);
    json += line;
    line.Format(_T("    \"angle\": %d,\n"), m_edgeAngle);
    json += line;
    line.Format(_T("    \"threshold\": %d,\n"), m_edgeThreshold);
    json += line;
    line.Format(_T("    \"polarity\": %d,\n"), m_edgePolarity);
    json += line;
    line.Format(_T("    \"selection\": %d\n"), m_edgeSelection);
    json += line;
    json += _T("  },\n");
    json += _T("  \"roi\": {\n");
    line.Format(_T("    \"enabled\": %s,\n"), m_hasRoi ? _T("true") : _T("false"));
    json += line;
    line.Format(_T("    \"x\": %d,\n"), m_roiRectImg.left);
    json += line;
    line.Format(_T("    \"y\": %d,\n"), m_roiRectImg.top);
    json += line;
    line.Format(_T("    \"w\": %d,\n"), m_roiRectImg.Width());
    json += line;
    line.Format(_T("    \"h\": %d\n"), m_roiRectImg.Height());
    json += line;
    json += _T("  }\n");
    json += _T("}\n");

    file.WriteString(json);
    file.Close();
    return true;
}

// JSON 파일에서 파라미터를 역직렬화해 UI/상태를 복원한다.
bool COpenCVTestMFCDlg::LoadJobJson(const CString& path)
{
    CStdioFile file;
    if (!file.Open(path, CFile::modeRead | CFile::typeText))
    {
        return false;
    }

    CString line;
    CString all;
    while (file.ReadString(line))
    {
        all += line;
        all += _T("\n");
    }
    file.Close();

    const std::wstring text(all.GetString());
    auto parseInt = [&](const std::wstring& key, int& out) -> bool
    {
        const std::wregex re(L"\"" + key + L"\"\\s*:\\s*(-?\\d+)");
        std::wsmatch m;
        // 키가 없거나 정수 파싱 실패면 false 반환.
        if (!std::regex_search(text, m, re) || m.size() < 2)
        {
            return false;
        }
        out = _wtoi(m[1].str().c_str());
        return true;
    };
    auto parseDouble = [&](const std::wstring& key, double& out) -> bool
    {
        const std::wregex re(L"\"" + key + L"\"\\s*:\\s*(-?\\d+(?:\\.\\d+)?)");
        std::wsmatch m;
        // 실수형 필드 파싱 실패 시 false 반환.
        if (!std::regex_search(text, m, re) || m.size() < 2)
        {
            return false;
        }
        out = _wtof(m[1].str().c_str());
        return true;
    };
    auto parseBool = [&](const std::wstring& key, bool& out) -> bool
    {
        const std::wregex re(L"\"" + key + L"\"\\s*:\\s*(true|false)");
        std::wsmatch m;
        // bool 필드(true/false) 파싱 실패 시 false 반환.
        if (!std::regex_search(text, m, re) || m.size() < 2)
        {
            return false;
        }
        out = (m[1].str() == L"true");
        return true;
    };
    auto parseString = [&](const std::wstring& key, CString& out) -> bool
    {
        const std::wregex re(L"\"" + key + L"\"\\s*:\\s*\"([^\"]*)\"");
        std::wsmatch m;
        // 문자열 필드 파싱 실패 시 false 반환.
        if (!std::regex_search(text, m, re) || m.size() < 2)
        {
            return false;
        }
        out = m[1].str().c_str();
        return true;
    };

    parseBool(L"running", m_isRunning);
    parseBool(L"loop", m_isLoop);
    parseDouble(L"zoom", m_zoomFactor);
    parseInt(L"sample", m_edgeSampleCount);
    parseInt(L"step", m_edgeStep);
    parseInt(L"angle", m_edgeAngle);
    parseInt(L"threshold", m_edgeThreshold);
    parseInt(L"polarity", m_edgePolarity);
    parseInt(L"selection", m_edgeSelection);

    bool roiEnabled = false;
    int rx = 0, ry = 0, rw = 0, rh = 0;
    parseBool(L"enabled", roiEnabled);
    parseInt(L"x", rx);
    parseInt(L"y", ry);
    parseInt(L"w", rw);
    parseInt(L"h", rh);
    m_hasRoi = roiEnabled && rw >= kRoiMinSize && rh >= kRoiMinSize;
    m_roiRectImg = CRect(rx, ry, rx + MaxInt(rw, 1), ry + MaxInt(rh, 1));

    CString algo;
    if (parseString(L"algo", algo))
    {
        for (int i = 0; i < m_comboAlgo.GetCount(); ++i)
        {
            CString item;
            m_comboAlgo.GetLBText(i, item);
            if (item.CompareNoCase(algo) == 0)
            {
                m_comboAlgo.SetCurSel(i);
                break;
            }
        }
    }

    CString source;
    if (parseString(L"source", source))
    {
        m_loadedSource = source;
    }

    int idx = 0;
    parseInt(L"index", idx);
    m_currentIndex = idx;

    CString s;
    s.Format(_T("%d"), m_edgeSampleCount);
    m_editEdgeSample.SetWindowText(s);
    s.Format(_T("%d"), m_edgeStep);
    m_editEdgeStep.SetWindowText(s);
    s.Format(_T("%d"), m_edgeAngle);
    m_editEdgeAngle.SetWindowText(s);
    s.Format(_T("%d"), m_edgeThreshold);
    m_editEdgeThreshold.SetWindowText(s);
    m_comboEdgePolarity.SetCurSel(ClampInt(m_edgePolarity, 0, 2));
    m_comboEdgeSelect.SetCurSel(ClampInt(m_edgeSelection, 0, 2));
    RefreshEdgeParamsFromUi();

    // source가 폴더면 폴더 스캔, 파일이면 단일 목록으로 복구한다.
    m_files.clear();
    if (!m_loadedSource.IsEmpty())
    {
        CFileStatus st{};
        // source 경로가 유효한지 확인 후 파일/폴더 분기 복구를 진행한다.
        if (CFile::GetStatus(m_loadedSource, st))
        {
            if ((st.m_attribute & CFile::directory) != 0)
            {
                CString wildcard = m_loadedSource;
                if (wildcard.Right(1) != _T("\\"))
                {
                    wildcard += _T("\\");
                }
                wildcard += _T("*.*");

                CFileFind finder;
                BOOL found = finder.FindFile(wildcard);
                while (found)
                {
                    found = finder.FindNextFile();
                    if (finder.IsDots() || finder.IsDirectory())
                    {
                        continue;
                    }

                    CString p = finder.GetFilePath();
                    CString lower = p;
                    lower.MakeLower();
                    if (lower.Right(4) == _T(".bmp") || lower.Right(4) == _T(".png") ||
                        lower.Right(4) == _T(".jpg") || lower.Right(5) == _T(".jpeg") ||
                        lower.Right(4) == _T(".tif") || lower.Right(5) == _T(".tiff"))
                    {
                        m_files.push_back(p);
                    }
                }
                finder.Close();
                // 폴더 로딩 순서 재현을 위해 파일명 기준으로 정렬한다.
                std::sort(m_files.begin(), m_files.end(),
                    [](const CString& a, const CString& b) { return a.CompareNoCase(b) < 0; });
            }
            else
            {
                m_files.push_back(m_loadedSource);
            }
        }
    }

    if (!m_files.empty())
    {
        m_currentIndex = ClampInt(m_currentIndex, 0, static_cast<int>(m_files.size()) - 1);
        LoadCurrentFrame();
    }
    else
    {
        UpdateStateLabels();
        Invalidate(FALSE);
    }

    if (m_isPlaying && !m_files.empty())
    {
        StartSequenceThread();
    }
    else
    {
        StopSequenceThread();
        StopPlaybackTimer();
    }

    return true;
}

// 종료 직전 자원 해제와 설정 저장 등 정리 작업을 수행한다.
void COpenCVTestMFCDlg::OnDestroy()
{
    StopSequenceThread();
    StopPlaybackTimer();
    m_displayImage.Destroy();
    m_uiFont.DeleteObject();
    m_statusFont.DeleteObject();
    m_backgroundBrush.DeleteObject();
    CDialogEx::OnDestroy();
}
