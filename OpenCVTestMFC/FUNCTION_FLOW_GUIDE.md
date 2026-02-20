# Function Flow Guide (초보용)

이 파일은 `OpenCVTestMFCDlg.cpp`의 함수가 많을 때,
"어디서 시작해서 어디서 끝나는지"를 빠르게 찾기 위한 인덱스입니다.

최신 구조(리팩토링):
- 시퀀스 엔진: `AutoProcessSequence.h`, `AutoProcessSequence.cpp`
- 입력 소스 분리: `FrameSourceModule.h`, `FrameSourceModule.cpp`
  - `OfflineFrameSource`: 폴더 이미지 취득
  - `OnlineFrameSource`: PLC/카메라 스텁

## 1) 실행 시작/종료 지점

- 시작(초기 진입): `OnInitDialog` (`OpenCVTestMFCDlg.cpp:199`)
- 사용자 입력 진입: `OnBnClicked*`, `OnCbnSelchange*`, `OnMouse*`
- 시퀀스 루프 진입: `OnSequenceTick` (`OpenCVTestMFCDlg.cpp:788`)
- 종료(정리): `OnDestroy` (`OpenCVTestMFCDlg.cpp:2363`)

## 2) 오프라인 시퀀스 한 바퀴

1. 시작 버튼/자동시작
- `OnBnClickedPlay` (`OpenCVTestMFCDlg.cpp:1001`)
- `OnBnClickedOpenFolder`에서 Offline 자동 시작 (`OpenCVTestMFCDlg.cpp:906`)

2. 스레드 시작
- `StartSequenceThread` (`OpenCVTestMFCDlg.cpp:745`)

3. 주기 Tick
- `OnSequenceTick` (`OpenCVTestMFCDlg.cpp:788`)

4. case 순서
- case 0: `RunSequenceCase0Prepare` (`OpenCVTestMFCDlg.cpp:677`)
- case 1: `RunSequenceCase1AcquireFrame` (`OpenCVTestMFCDlg.cpp:686`)
- case 2: `RunSequenceCase2Process` (`OpenCVTestMFCDlg.cpp:699`)
- case 3: `RunSequenceCase3Publish` (`OpenCVTestMFCDlg.cpp:726`)

5. 종료
- `StopSequenceThread` (`OpenCVTestMFCDlg.cpp:775`)
- 다이얼로그 종료 시 `OnDestroy`에서 최종 정리

## 3) 함수 인덱스 (알파벳/가나다 확인용)

- AcquireOfflineFrame (`OpenCVTestMFCDlg.cpp:625`)
- AcquireOnlineFrameStub (`OpenCVTestMFCDlg.cpp:667`)
- AppendLog (`OpenCVTestMFCDlg.cpp:537`)
- ApplyAlgorithm (`OpenCVTestMFCDlg.cpp:2066`)
- ApplyButtonTheme (`OpenCVTestMFCDlg.cpp:364`)
- BuildDisplayImageFromBuffer (`OpenCVTestMFCDlg.cpp:2040`)
- BuildEdgeScanConfig (`OpenCVTestMFCDlg.cpp:1972`)
- ClampRoiToImage (`OpenCVTestMFCDlg.cpp:2006`)
- ClientToImage (`OpenCVTestMFCDlg.cpp:1739`)
- ClientToViewPoint (`OpenCVTestMFCDlg.cpp:1728`)
- CreateUiControls (`OpenCVTestMFCDlg.cpp:251`)
- DoDataExchange (`OpenCVTestMFCDlg.cpp:146`)
- DrawDisplayToView (`OpenCVTestMFCDlg.cpp:1663`)
- DrawRoiOverlay (`OpenCVTestMFCDlg.cpp:1754`)
- GetSelectedIntervalMs (`OpenCVTestMFCDlg.cpp:602`)
- GetSelectedText (`OpenCVTestMFCDlg.cpp:2093`)
- HitTestRoiEdges (`OpenCVTestMFCDlg.cpp:1990`)
- InvalidateViewArea (`OpenCVTestMFCDlg.cpp:1591`)
- LoadCurrentFrame (`OpenCVTestMFCDlg.cpp:1539`)
- LoadImageFile (`OpenCVTestMFCDlg.cpp:2023`)
- LoadJobJson (`OpenCVTestMFCDlg.cpp:2164`)
- MoveToFrame (`OpenCVTestMFCDlg.cpp:1580`)
- OnBnClickedIo (`OpenCVTestMFCDlg.cpp:1348`)
- OnBnClickedLoadJob (`OpenCVTestMFCDlg.cpp:1422`)
- OnBnClickedLog (`OpenCVTestMFCDlg.cpp:1360`)
- OnBnClickedLoop (`OpenCVTestMFCDlg.cpp:1024`)
- OnBnClickedNext (`OpenCVTestMFCDlg.cpp:991`)
- OnBnClickedOpenFile (`OpenCVTestMFCDlg.cpp:881`)
- OnBnClickedOpenFolder (`OpenCVTestMFCDlg.cpp:906`)
- OnBnClickedOptions (`OpenCVTestMFCDlg.cpp:1354`)
- OnBnClickedPlay (`OpenCVTestMFCDlg.cpp:1001`)
- OnBnClickedPrev (`OpenCVTestMFCDlg.cpp:981`)
- OnBnClickedRoiClear (`OpenCVTestMFCDlg.cpp:1530`)
- OnBnClickedRun (`OpenCVTestMFCDlg.cpp:1032`)
- OnBnClickedRunPipeline (`OpenCVTestMFCDlg.cpp:1281`)
- OnBnClickedSaveJob (`OpenCVTestMFCDlg.cpp:1401`)
- OnBnClickedSnapshot (`OpenCVTestMFCDlg.cpp:1372`)
- OnBnClickedTeach (`OpenCVTestMFCDlg.cpp:1342`)
- OnBnClickedViewAi (`OpenCVTestMFCDlg.cpp:1321`)
- OnBnClickedViewBoth (`OpenCVTestMFCDlg.cpp:1335`)
- OnBnClickedViewRule (`OpenCVTestMFCDlg.cpp:1328`)
- OnBnClickedZoomIn (`OpenCVTestMFCDlg.cpp:1443`)
- OnBnClickedZoomOut (`OpenCVTestMFCDlg.cpp:1451`)
- OnBnClickedZoomReset (`OpenCVTestMFCDlg.cpp:1459`)
- OnCbnSelchangeAlgo (`OpenCVTestMFCDlg.cpp:1501`)
- OnCbnSelchangeEdgePolarity (`OpenCVTestMFCDlg.cpp:1509`)
- OnCbnSelchangeEdgeSelect (`OpenCVTestMFCDlg.cpp:1516`)
- OnCbnSelchangeInterval (`OpenCVTestMFCDlg.cpp:1468`)
- OnCbnSelchangeTrigger (`OpenCVTestMFCDlg.cpp:1477`)
- OnCtlColor (`OpenCVTestMFCDlg.cpp:476`)
- OnDestroy (`OpenCVTestMFCDlg.cpp:2363`)
- OnEnChangeEdgeParams (`OpenCVTestMFCDlg.cpp:1523`)
- OnEraseBkgnd (`OpenCVTestMFCDlg.cpp:489`)
- OnInitDialog (`OpenCVTestMFCDlg.cpp:199`)
- OnLButtonDown (`OpenCVTestMFCDlg.cpp:1837`)
- OnLButtonUp (`OpenCVTestMFCDlg.cpp:1901`)
- OnMouseMove (`OpenCVTestMFCDlg.cpp:1776`)
- OnMouseWheel (`OpenCVTestMFCDlg.cpp:1935`)
- OnPaint (`OpenCVTestMFCDlg.cpp:508`)
- OnQueryDragIcon (`OpenCVTestMFCDlg.cpp:531`)
- OnSequenceTick (`OpenCVTestMFCDlg.cpp:788`)
- OnSize (`OpenCVTestMFCDlg.cpp:468`)
- OnSysCommand (`OpenCVTestMFCDlg.cpp:496`)
- OnTimer (`OpenCVTestMFCDlg.cpp:848`)
- RefreshEdgeParamsFromUi (`OpenCVTestMFCDlg.cpp:1955`)
- ResetSequenceState (`OpenCVTestMFCDlg.cpp:614`)
- ResizeUiControls (`OpenCVTestMFCDlg.cpp:377`)
- RunAiPipelineOnBuffer (`OpenCVTestMFCDlg.cpp:1040`)
- RunSequenceCase0Prepare (`OpenCVTestMFCDlg.cpp:677`)
- RunSequenceCase1AcquireFrame (`OpenCVTestMFCDlg.cpp:686`)
- RunSequenceCase2Process (`OpenCVTestMFCDlg.cpp:699`)
- RunSequenceCase3Publish (`OpenCVTestMFCDlg.cpp:726`)
- SaveImageFile (`OpenCVTestMFCDlg.cpp:2030`)
- SaveJobJson (`OpenCVTestMFCDlg.cpp:2107`)
- ShowPipelineView (`OpenCVTestMFCDlg.cpp:1605`)
- StartPlaybackTimer (`OpenCVTestMFCDlg.cpp:584`)
- StartSequenceThread (`OpenCVTestMFCDlg.cpp:745`)
- StopPlaybackTimer (`OpenCVTestMFCDlg.cpp:596`)
- StopSequenceThread (`OpenCVTestMFCDlg.cpp:775`)
- UpdateDisplayedFrame (`OpenCVTestMFCDlg.cpp:1638`)
- UpdatePixelInfoAtPoint (`OpenCVTestMFCDlg.cpp:1711`)
- UpdateStateLabels (`OpenCVTestMFCDlg.cpp:558`)
