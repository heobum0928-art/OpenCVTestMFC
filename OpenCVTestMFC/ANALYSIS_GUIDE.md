# OpenCVTestMFC 분석 가이드

## 1) 상위 아키텍처
- `OpenCVTestMFC.cpp`
- 앱 부트스트랩 진입점. `COpenCVTestMFCDlg`를 모달 메인 윈도우로 생성/실행.

- `OpenCVTestMFCDlg.h/.cpp`
- 메인 오케스트레이션 레이어.
- UI 컨트롤, 재생 상태, ROI 편집, 프레임 이동, 렌더 호출, 설정 저장/복원까지 관리.

- `ImageIOModule.h/.cpp`
- 파일 입출력 경계.
- 디스크 이미지 <-> BGR888 버퍼(`std::vector<uint8_t>`) 변환 담당.

- `VisionAlgorithmModule.h/.cpp`
- 영상 처리 경계.
- 선택된 알고리즘(`Gray`, `Threshold`, `Canny`, `EdgeLineFit` 등) 적용.

- `ViewRenderModule.h/.cpp`
- 렌더링/픽셀 조회 경계.
- BGR 버퍼를 MFC 뷰에 그리기, 마우스 좌표를 픽셀 정보로 역변환.

## 1-1) `Open File` / `Open Folder` 버튼 순서가 고정되는 이유
- 파일: `OpenCVTestMFC/OpenCVTestMFCDlg.cpp`
- 함수: `CreateUiControls()`, `ResizeUiControls()`
- 핵심 원리:
- `CreateUiControls()`에서 `m_btnOpenFile`을 먼저 `Create`, 바로 다음에 `m_btnOpenFolder`를 `Create`한다.
- `ResizeUiControls()`에서 `placeBtn()`을 같은 순서로 호출하고, `x += width + gap`로 오른쪽으로만 이동한다.
- 결론:
- 좌표 계산이 항상 "왼쪽 -> 오른쪽" 누적 방식이라서 `Open File` 다음에 `Open Folder`가 나온다.
- 순서를 바꾸고 싶으면:
- `ResizeUiControls()`의 `placeBtn(m_btnOpenFile...)`, `placeBtn(m_btnOpenFolder...)` 호출 순서를 바꾸면 된다.

## 2) 핵심 런타임 상태(다이얼로그)
- 소스/플레이리스트: `m_loadedSource`, `m_files`, `m_currentIndex`
- 재생: `m_isPlaying`, `m_isLoop`, 타이머 `kPlaybackTimerId`
- 처리: `m_isRunning`, `m_threshold`, edge 파라미터들
- 뷰: `m_zoomFactor`, `m_lastImageRect`, `m_lastScale`
- ROI: `m_hasRoi`, `m_roiRectImg`, 드래그 모드/마스크
- 프레임: `m_originalFrame`, `m_displayFrame`

## 3) 메인 시퀀스 흐름
1. 앱 시작
- `COpenCVTestMFCApp::InitInstance()` -> `dlg.DoModal()`

2. 다이얼로그 초기화
- `OnInitDialog()`
- 컨트롤 생성(`CreateUiControls`), 레이아웃 계산(`ResizeUiControls`), 기본값 설정, 초기 로그 출력.

3. 소스 로드
- 파일: `OnBnClickedOpenFile()`
- 폴더: `OnBnClickedOpenFolder()`
- 두 경로 모두 `m_files` 구성 후 `m_currentIndex` 설정, `LoadCurrentFrame()` 호출.

4. 프레임 로드 및 표시
- `LoadCurrentFrame()` -> `LoadImageFile()` -> `m_originalFrame` 설정
- `UpdateDisplayedFrame()`
- `m_isRunning == true`: `ApplyAlgorithm()` -> `VisionAlgorithmModule::Apply`
- 아니면 원본 그대로 표시
- `DrawDisplayToView()` -> `ViewRenderModule::DrawFrame`

5. 재생
- `OnBnClickedPlay()`가 `m_isPlaying` 토글
- 타이머 시작/중지(`StartPlaybackTimer` / `StopPlaybackTimer`)
- `OnTimer()`에서 `MoveToFrame(next)`로 프레임 진행

6. 사용자 인터랙션
- 줌: 휠/줌 버튼으로 `m_zoomFactor` 변경 후 redraw
- 픽셀 조회: `OnMouseMove()` -> `UpdatePixelInfoAtPoint()`
- ROI 편집(EdgeLineFit 모드):
- Down: 생성/이동/리사이즈 모드 결정
- Move: ROI 실시간 변경
- Up: ROI 확정 후 redraw 또는 재처리

7. 설정 저장/복원
- `SaveJobJson()`이 주요 런타임 필드 + source 경로 저장
- `LoadJobJson()`이 컨트롤/상태 복원 후 소스 재구성 시도

## 4) 알고리즘 파이프라인 상세
- 진입점: `VisionAlgorithmModule::Apply(...)`
- 공통 전처리: BGR 벡터 -> `cv::Mat`, 그레이 변환.
- 알고리즘 문자열 분기:
- `Gray`, `GaussianBlur`, `Threshold`, `MorphClose`, `ContoursBoundingBox`, 기본 `Canny`
- `EdgeLineFit`: `EdgeScanConfig` 사용
- ROI 스캔 -> 에지 후보 -> sigma trim -> `cv::fitLine` -> 오버레이

## 5) 렌더링 및 좌표 변환
- Draw 경로: `DrawDisplayToView()` -> `ViewRenderModule::DrawFrame()`
- 저장되는 값:
- `m_lastImageRect`: 뷰 안에서 실제 이미지가 그려진 사각형
- `m_lastScale`: 실제 렌더 스케일
- 역변환 경로:
- `ClientToViewPoint()`, `ClientToImage()`
- `TryGetPixelInfo()`로 BGR/Gray 조회

## 6) 메시지 맵 읽는 법
- 버튼: `ON_BN_CLICKED(...)`
- 콤보: `ON_CBN_SELCHANGE(...)`
- 마우스: move/down/up/wheel
- 타이머: playback tick
- paint/size/color: 화면 생명주기

## 7) 분석할 때 추천 읽기 순서
1. `OpenCVTestMFCDlg.h` (상태/함수 목록 파악)
2. `OnInitDialog`, `CreateUiControls`, `ResizeUiControls`
3. 소스/프레임 경로: `OnBnClickedOpen*` -> `LoadCurrentFrame` -> `UpdateDisplayedFrame`
4. 재생 경로: `OnBnClickedPlay` -> `OnTimer` -> `MoveToFrame`
5. ROI + edge 경로: 마우스 핸들러 + `BuildEdgeScanConfig` + `VisionAlgorithmModule`
6. 렌더 경로: `DrawDisplayToView` + `ViewRenderModule`
7. 저장/복원 경로: `SaveJobJson` / `LoadJobJson`

## 8) 현재 설계 특성
- 장점: I/O, 처리, 렌더링 경계가 명확함.
- 장점: UI 이벤트가 메시지맵으로 모여 있어 추적이 쉬움.
- 트레이드오프: 다이얼로그가 책임을 많이 가져 상태 결합도가 높음.
- 트레이드오프: Job 로드는 정규식 기반 파서라 단순 JSON엔 충분하지만 복잡한 JSON엔 취약.

## 9) 초보자용 빠른 이해 포인트
1. 앱 시작하면 `OnInitDialog()`가 모든 UI를 코드로 만든다.
2. `Open File/Folder`를 누르면 `m_files` 목록이 채워진다.
3. 현재 파일 인덱스(`m_currentIndex`)를 기준으로 `LoadCurrentFrame()`가 이미지를 읽는다.
4. `Run`이 꺼져 있으면 원본 표시, 켜져 있으면 `VisionAlgorithmModule::Apply()`를 거친 결과 표시.
5. 실제 그리기는 `ViewRenderModule::DrawFrame()`가 담당한다.
6. 마우스 좌표는 `ClientToImage()`로 이미지 좌표로 바꾼 뒤 픽셀값/ROI 편집에 사용한다.
7. `Play`는 타이머 기반 자동 `Next`이고, `Loop`가 켜져 있으면 마지막 다음에 처음으로 돌아간다.
