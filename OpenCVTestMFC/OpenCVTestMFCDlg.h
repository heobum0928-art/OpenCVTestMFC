#pragma once

#include <vector>
#include <cstdint>
#include <memory>
#include <atomic>
#include <afxbutton.h>
#include "AutoProcessSequence.h"
#include "FrameSourceModule.h"
#include "VisionAlgorithmModule.h"

// 메인 화면(대화상자) 클래스
class COpenCVTestMFCDlg : public CDialogEx
{
public:
    COpenCVTestMFCDlg(CWnd* pParent = nullptr);

#ifdef AFX_DESIGN_TIME
    enum { IDD = IDD_OPENCVTESTMFC_DIALOG };
#endif

protected:
    virtual void DoDataExchange(CDataExchange* pDX);

protected:
    HICON m_hIcon;

    // 상단 제어 버튼
    CMFCButton m_btnOpenFile;
    CMFCButton m_btnOpenFolder;
    CMFCButton m_btnPrev;
    CMFCButton m_btnNext;
    CMFCButton m_btnPlay;
    CMFCButton m_btnStop;
    CMFCButton m_btnLoop;

    // 콤보 설정
    CComboBox m_comboInterval;
    CComboBox m_comboTrigger;
    CComboBox m_comboAlgo;

    // 보조 버튼
    CMFCButton m_btnRun;
    CMFCButton m_btnRunPipeline;
    CMFCButton m_btnViewAi;
    CMFCButton m_btnViewRule;
    CMFCButton m_btnViewBoth;
    CMFCButton m_btnTeach;
    CMFCButton m_btnIo;
    CMFCButton m_btnOptions;
    CMFCButton m_btnLog;
    CMFCButton m_btnSnapshot;
    CMFCButton m_btnSaveJob;
    CMFCButton m_btnLoadJob;
    CMFCButton m_btnZoomIn;
    CMFCButton m_btnZoomOut;
    CMFCButton m_btnZoomReset;

    // EdgeLineFit 전용 UI
    CComboBox m_comboEdgePolarity;
    CComboBox m_comboEdgeSelect;
    CEdit m_editEdgeSample;
    CEdit m_editEdgeStep;
    CEdit m_editEdgeAngle;
    CEdit m_editEdgeThreshold;
    CMFCButton m_btnRoiClear;

    // 화면/로그/상태
    CStatic m_viewArea;
    CListBox m_logList;
    CStatic m_playerStatus;
    CStatic m_runtimeStatus;
    CStatic m_pixelInfo;
    int m_logHorizontalExtent = 0;

    // 상태값
    bool m_isPlaying = false;
    bool m_isLoop = false;
    bool m_isRunning = false;
    int m_currentIndex = -1;
    int m_threshold = 128;
    int m_edgeThreshold = 20;
    int m_edgeSampleCount = 100;
    int m_edgeStep = 5;
    int m_edgeAngle = 0;
    int m_edgePolarity = 0;
    int m_edgeSelection = 0;
    double m_zoomFactor = 1.0;

    CString m_loadedSource;
    std::vector<CString> m_files;

    CFont m_uiFont;
    CFont m_statusFont;
    CBrush m_backgroundBrush;
    COLORREF m_backgroundColor = RGB(24, 28, 36);

    // 최근 렌더 결과(좌표 변환용)
    CRect m_lastImageRect;
    CRect m_lastViewRect;
    double m_lastScale = 1.0;
    CPoint m_viewPanOffset{ 0, 0 };
    CPoint m_viewPanStartOffset{ 0, 0 };
    CPoint m_viewPanStartClient{ 0, 0 };
    bool m_isViewPanning = false;

    // ROI 상태
    bool m_isRoiDragging = false;
    bool m_hasRoi = false;
    CPoint m_roiStartImg;
    CRect m_roiRectImg;

    enum class RoiDragMode
    {
        None = 0,
        Create = 1,
        Move = 2,
        Resize = 3
    };

    RoiDragMode m_roiDragMode = RoiDragMode::None;
    int m_roiResizeMask = 0;
    CPoint m_roiDragStartImg;
    CRect m_roiDragStartRect;

public:
    struct ImageBuffer
    {
        int width = 0;
        int height = 0;
        std::vector<uint8_t> bgr;

        bool IsValid() const
        {
            if (width <= 0 || height <= 0)
            {
                return false;
            }
            const size_t rowBytes = static_cast<size_t>(width) * 3;
            const size_t expected = rowBytes * static_cast<size_t>(height);
            return expected > 0 && bgr.size() >= expected;
        }
    };

protected:
    ImageBuffer m_originalFrame;
    ImageBuffer m_displayFrame;
    ImageBuffer m_pipelineAiFrame;
    ImageBuffer m_pipelineRuleFrame;
    ImageBuffer m_pipelineBothFrame;
    bool m_hasPipelineResult = false;
    bool m_enableAiPipelineNavigation = false;
    CImage m_displayImage;
    // 자동 처리 시퀀스 엔진(스레드 + case 상태머신)
    AutoProcessSequence m_autoProcess;
    // 입력 취득 전용 소스 클래스(Offline/Online 분리)
    std::unique_ptr<OfflineFrameSource> m_offlineSource;
    std::unique_ptr<OnlineFrameSource> m_onlineSource;
    // Offline 모드에서 "다음에 확정될 파일 인덱스"를 임시 보관한다.
    int m_sequenceTargetIndex = -1;
    // case 1(입력 취득)에서 읽은 프레임을 case 2(처리)까지 들고 가는 버퍼.
    ImageBuffer m_sequenceFrame;
    // 로그 출력을 위해 현재 프레임의 파일명을 보관한다.
    CString m_sequenceFrameLabel;
    ULONGLONG m_sequenceCycleStartMs = 0;
    DWORD m_sequenceAcquireMs = 0;
    DWORD m_sequenceProcessMs = 0;
    DWORD m_sequenceTotalMs = 0;
    std::atomic<bool> m_sequenceTickPosted{ false };

    enum class PipelineViewMode
    {
        None = 0,
        AI = 1,
        Rule = 2,
        Both = 3
    };

    PipelineViewMode m_pipelineViewMode = PipelineViewMode::None;

    // 메시지 핸들러
    virtual BOOL OnInitDialog();
    afx_msg void OnSize(UINT nType, int cx, int cy);
    afx_msg HBRUSH OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor);
    afx_msg BOOL OnEraseBkgnd(CDC* pDC);
    afx_msg void OnMouseMove(UINT nFlags, CPoint point);
    afx_msg void OnLButtonDown(UINT nFlags, CPoint point);
    afx_msg void OnLButtonUp(UINT nFlags, CPoint point);
    afx_msg BOOL OnMouseWheel(UINT nFlags, short zDelta, CPoint pt);
    afx_msg void OnTimer(UINT_PTR nIDEvent);

    afx_msg void OnBnClickedOpenFile();
    afx_msg void OnBnClickedOpenFolder();
    afx_msg void OnBnClickedPrev();
    afx_msg void OnBnClickedNext();
    afx_msg void OnBnClickedPlay();
    afx_msg void OnBnClickedStop();
    afx_msg void OnBnClickedLoop();
    afx_msg void OnBnClickedRun();
    afx_msg void OnBnClickedRunPipeline();
    afx_msg void OnBnClickedViewAi();
    afx_msg void OnBnClickedViewRule();
    afx_msg void OnBnClickedViewBoth();
    afx_msg void OnBnClickedTeach();
    afx_msg void OnBnClickedIo();
    afx_msg void OnBnClickedOptions();
    afx_msg void OnBnClickedLog();
    afx_msg void OnBnClickedSnapshot();
    afx_msg void OnBnClickedSaveJob();
    afx_msg void OnBnClickedLoadJob();
    afx_msg void OnBnClickedZoomIn();
    afx_msg void OnBnClickedZoomOut();
    afx_msg void OnBnClickedZoomReset();

    afx_msg void OnCbnSelchangeEdgePolarity();
    afx_msg void OnCbnSelchangeEdgeSelect();
    afx_msg void OnEnChangeEdgeParams();
    afx_msg void OnBnClickedRoiClear();
    afx_msg void OnCbnSelchangeInterval();
    afx_msg void OnCbnSelchangeTrigger();
    afx_msg void OnCbnSelchangeAlgo();

    afx_msg void OnSysCommand(UINT nID, LPARAM lParam);
    afx_msg void OnPaint();
    afx_msg void OnDestroy();
    afx_msg HCURSOR OnQueryDragIcon();
    afx_msg LRESULT OnSequenceTick(WPARAM wParam, LPARAM lParam);

    void CreateUiControls();
    void ApplyButtonTheme(CMFCButton& button, bool accent = false);
    void ResizeUiControls();
    void AppendLog(const CString& message);
    void UpdateStateLabels();
    void StartPlaybackTimer();
    void StopPlaybackTimer();
    void LoadCurrentFrame();
    void MoveToFrame(int index);
    void InvalidateViewArea();
    void ShowPipelineView(PipelineViewMode mode);
    bool RunAiPipelineOnBuffer(const ImageBuffer& loaded, bool showErrorPopup, bool buildVisualOutputs = true);
    void UpdateDisplayedFrame();
    void DrawDisplayToView(CDC* pTargetDc = nullptr);
    void UpdatePixelInfoAtPoint(const CPoint& point);
    bool ClientToViewPoint(const CPoint& point, CPoint& outViewPoint) const;
    bool ClientToImage(const CPoint& point, CPoint& outImagePoint) const;
    void DrawRoiOverlay(CDC& dc, const CRect& viewRect) const;
    void RefreshEdgeParamsFromUi();
    VisionAlgorithmModule::EdgeScanConfig BuildEdgeScanConfig() const;
    int HitTestRoiEdges(const CPoint& imgPoint) const;
    CRect ClampRoiToImage(const CRect& roi) const;
    bool LoadImageFile(const CString& path, ImageBuffer& out) const;
    bool SaveImageFile(const CString& path, const ImageBuffer& image) const;
    // case 0 실행 함수.
    bool RunSequenceCase0Prepare();
    // case 1 실행 함수.
    bool RunSequenceCase1AcquireFrame();
    // case 2 실행 함수.
    bool RunSequenceCase2Process();
    // case 3 실행 함수.
    bool RunSequenceCase3Publish();
    bool RunSequenceStep(AutoProcessSequence::Step step);
    // 시퀀스 스레드 시작/정지.
    void StartSequenceThread();
    void StopSequenceThread();
    // Interval 콤보 문자열(예: "100 ms")을 정수 ms로 변환한다.
    int GetSelectedIntervalMs() const;
    bool BuildDisplayImageFromBuffer(const ImageBuffer& src);
    void ApplyAlgorithm(const ImageBuffer& src, ImageBuffer& dst) const;
    CString GetSelectedText(CComboBox& combo, const CString& fallback) const;
    bool SaveJobJson(const CString& path) const;
    bool LoadJobJson(const CString& path);

    DECLARE_MESSAGE_MAP()
};
