# Reprolog for Unreal: 작업 규칙

Reprolog(게임 QA 버그 리포트 데스크톱 앱, STUDIO3F)의 언리얼 엔진 플러그인.
호스트 프로젝트는 `ReprologHost/`(UE 5.5 C++), 플러그인은 `ReprologHost/Plugins/Reprolog/`.

**공개 레포다.** 비밀값, 개인 경로, 내부 문서 원문을 커밋하지 않는다.

## 범위

- 플러그인은 "받아쓰기 장치"다. 게임 안 정보(맵, 위치, 게임 시간, 프레임, 히치, 등록한 입력 동작, 개발자 이벤트)를 QPC 시각으로 파일에 적는다.
- 하지 않는 것: 네트워크 연결, 로그인, 영상·화면 녹화, 소리, OS 전역 입력.
- 단독 v1: 세션 정보, 맵·스트리밍, 플레이어·카메라 위치 10Hz 샘플, 게임 시간·프레임·FPS·히치, 등록한 입력 동작, Reprolog Event/Context 노드, 자동 기록, 버그 북마크, 재현 위치로 가기, 설정 패널.
- Unreal MCP 도구 묶음은 v1 다음.

## 모듈

| 모듈 | Type | 비고 |
|---|---|---|
| ReprologRuntime | Runtime | `.uplugin`에 `"TargetConfigurationDenyList": ["Shipping"]` |
| ReprologEditor | Editor | |
| ReprologMCP | Editor | UE 5.8 zip에만 |

Shipping 빌드에는 코드가 없어야 한다.

## 버전

- UE 5.5 기준으로 개발. 5.5, 5.6, 5.7, 5.8 지원, Win64.
- 5.5에 없는 API는 쓰지 않거나 `ENGINE_MINOR_VERSION`으로 분기한다.

## 배포

- Fab에는 엔진 버전마다 zip을 따로 올린다. 소스는 하나이고 `scripts/package.ps1`이 버전별 zip 넷을 만든다.
- 스크립트가 `.uplugin`의 `EngineVersion`을 채운다. ReprologMCP와 ToolsetRegistry 의존은 5.8 zip에만 넣는다.
- zip에 Binaries, Intermediate, LICENSE 등 별도 라이선스 파일을 넣지 않는다(Fab은 Fab EULA로 배포, MIT는 GitHub에만).

## 입력

- 프로젝트 설정에 등록한 Input Action만 기록한다.
- "모든 동작 기록"은 선택, 기본 끔. 스파이크 S2에서 매끄러울 때만 만든다.
- 키 이름 기록은 에디터 모듈에서만, PIE 뷰포트에 포커스가 있을 때만, 개인 에디터 설정(`EditorPerProjectUserSettings`)으로만, 기본 끔.
- 입력한 글자(텍스트)는 어떤 경우에도 기록하지 않는다.

## 파일 드롭 규격 v1

위치: `<Saved>/Reprolog/` (Saved = Logs 폴더의 부모).

- `listening.json` (`app_pid`, `updated_qpc`): Reprolog 앱이 5초마다 갱신한다. 플러그인은 이 파일이 15초 안에 갱신됐을 때만 session·seg 파일을 쓴다.
- `session-<pid>.json`: `format_v` 1, `plugin{name,version}`, `engine`, `project{name,id}`, `pid`, `qpc_freq`, `build`, `pie`, `features`, `cvars`. 임시 파일에 쓴 뒤 이름을 바꿔 교체한다.
- `seg-<pid>-<n>.jsonl`: 한 줄에 한 이벤트, 5초마다 새 파일, 180초보다 오래된 것은 지운다.
- 줄 공통 필드: `q`(QPC 틱), `seq`, `kind`(`input` | `engine` | `sample`).
- 쓰기는 백그라운드 스레드에서 250ms마다 묶어서 한다. 크래시 때는 `FCoreDelegates::OnHandleSystemError`에서 동기로 내려쓴다.

## 앱 없이도 동작하는 기능

- 버그 북마크: 게임 안 키(기본 F9, 바꿀 수 있음) → `Saved/Reprolog/Bookmarks`에 맵, 위치, 게임 시간, 스크린샷, 메모. 에디터 목록에서 그 자리로 이동.
- 자동 기록: `LogReprolog` 줄. 빙의, 사망, 데미지, 맵 이동, 위젯, 저장/불러오기, GC, 히치.
- BugItGo 줄을 붙여 넣으면 그 자리에서 PIE 시작.

## 성능

목표는 게임 스레드 평균 0.05ms/프레임 이하(가정, 실측으로 확정). 실측 없이 "가볍다"고 쓰지 않는다.

## 문구

영어 원본. "secure", "encrypted" 같은 형용사 금지, 사실만.

## 일하는 방식

- 태스크 하나씩. 스파이크 결과는 `docs/spikes/`에 적는다.
- 빌드로 확인한 것만 "됐다"고 말한다. 못 돌린 확인은 못 돌렸다고 적는다.
- 커밋은 Conventional Commits(`feat:`, `fix:`, `chore:`, `docs:`).
