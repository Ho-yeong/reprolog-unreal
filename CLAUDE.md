# Reprolog for Unreal: 작업 규칙

Reprolog(게임 QA 버그 리포트 데스크톱 앱, STUDIO3F)의 언리얼 엔진 플러그인.
호스트 프로젝트는 `ReprologHost/`(UE 5.7 C++), 플러그인은 `ReprologHost/Plugins/Reprolog/`.

**공개 레포다.** 비밀값, 개인 경로, 내부 문서 원문을 커밋하지 않는다. 아래 "공개 전 검사"는 어기면 안 되는 규칙이다.

## 범위

- 플러그인은 "받아쓰기 장치"다. 게임 안 정보(맵, 위치, 게임 시간, 프레임, 히치, 등록한 입력 동작, 개발자 이벤트)를 QPC 시각으로 파일에 적는다.
- 하지 않는 것: 네트워크 연결, 로그인, 영상·화면 녹화, 소리, OS 전역 입력.
- 단독 v1: 세션 정보, 맵·스트리밍, 플레이어·카메라 위치 10Hz 샘플, 게임 시간·프레임·FPS·히치, 등록한 입력 동작, Reprolog Event/Context 노드, 자동 기록, 버그 북마크, 재현 위치로 가기, 설정 패널.

## 모듈

| 모듈 | Type | 비고 |
|---|---|---|
| ReprologRuntime | Runtime | `.uplugin`에 `"TargetConfigurationDenyList": ["Shipping"]` |
| ReprologNodes | UncookedOnly | Event/Context 노드(K2Node) |
| ReprologEditor | Editor | |

Shipping 빌드에는 코드가 없어야 한다.

모듈마다 모듈 폴더 바로 아래에 `Public/`과 `Private/`가 있고 둘 다 파일이 있어야 한다(Fab 기술 심사 항목, 2026-12 첫 제출에서 ReprologEditor가 걸렸다). git은 빈 폴더를 올리지 않으므로 `Public/`에는 실제 공개 헤더를 둔다. `publish-gate`와 `prepush-check.ps1`(f)가 확인한다.

`.uplugin`의 `"EnabledByDefault": false`를 지우지 않는다. 지우면 C++ 코드가 없는 프로젝트의 `Plugins` 폴더에 넣었을 때 엔진이 패키지에 플러그인을 빌드하지 않아, Development 게임이 시작하자마자 꺼진다. Epic의 `BuildPlugin`은 결과물에서 이 줄을 지우므로, 그 결과물을 프로젝트 폴더에 넣어 시험할 때는 다시 적는다. 사용자에게는 에디터를 켤 때 알림과 Fix 버튼으로 알린다(`ReprologPackageCheck`). 엔진에 설치한 플러그인은 이 줄이 없어도 기본이 꺼짐이다(5.8 엔진에 설치해 확인).

Event/Context를 일반 `BlueprintCallable` 함수로 만들지 않는다. `DevelopmentOnly`를 붙여도 Shipping에서 크래시한다(모듈이 없어 함수 참조가 null이고, 쿡과 빌드는 성공하므로 실행 전에는 드러나지 않는다). 커스텀 K2Node로 만들고, 쿡할 때 기본은 제거, 프로젝트 설정을 켜면 엔진 콘솔 명령 호출로 펼친다. 노드에 출력 데이터 핀을 두지 않는다.

## 버전

- UE 5.7 기준으로 개발. 5.7, 5.8, 5.9 지원, Win64.
- 5.5와 5.6은 1.0.0(태그 `v1.0.0`)까지 지원했다. 그 뒤로는 고치지 않는다.
- 올린 태그는 옮기지 않는다.
- 5.7에 없는 API는 쓰지 않거나 `ENGINE_MINOR_VERSION`으로 분기한다.

## 배포

- 소스는 하나이고 `scripts/package.ps1`이 엔진 버전별 zip을 만들며 `.uplugin`의 `EngineVersion`을 채운다.
- zip에 Binaries, Intermediate, LICENSE, NOTICE 등 별도 라이선스 파일을 넣지 않는다(저작권자 STUDIO3F가 Fab EULA로 따로 배포, Apache 2.0은 GitHub에만).

## 라이선스·상표

- 레포는 Apache License 2.0(`LICENSE`), 고지는 `NOTICE`. "Reprolog" 이름·로고는 상표이고 라이선스로 허락하지 않는다(§6).
- 새 소스 파일 머리: `// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.` 엔진 템플릿이 넣는 `Copyright Epic Games` 줄은 남기지 않는다(`DefaultGame.ini`의 `CopyrightNotice`로 새 파일에 자동).
- 바깥 사람의 코드 PR은 병합하지 않는다(기여 동의 절차 전). 병합하면 Fab zip에도 그 고지를 지켜야 해서 Fab 배포 전제가 깨진다.

## 입력

- 프로젝트 설정에 등록한 Input Action만 기록한다.
- "모든 동작 기록"은 선택, 기본 끔.
- 키 이름 기록은 에디터 모듈에서만, PIE 뷰포트에 포커스가 있을 때만, 개인 에디터 설정(`EditorPerProjectUserSettings`)으로만, 기본 끔.
  - 설정은 Editor Preferences > Plugins > Reprolog의 `Record Key Names`. 포커스가 게임 뷰포트 자체에 있을 때만 쓴다(입력칸은 위젯이라 자동으로 빠진다). 콘솔이 열려 있으면 쓰지 않는다. 입력칸 없이 키로 글자를 만드는 게임은 구분할 수 없어, 켜지 말라고 안내한다. 켜져 있으면 북마크 창 위쪽과, 에디터를 켠 뒤 첫 PIE 때 알림으로 보여 준다(프로젝트 기본 설정 파일로 팀원에게 켜질 수 있으므로).
- 입력한 글자(텍스트)는 어떤 경우에도 기록하지 않는다.

## 파일 드롭 규격 v1

위치: `<Saved>/Reprolog/` (Saved = Logs 폴더의 부모).

- `listening.json` (`app_pid`, `updated_qpc`): Reprolog 앱이 5초마다 갱신한다. 플러그인은 이 파일이 15초 안에 갱신됐을 때만 session·seg 파일을 쓴다.
- `session-<pid>.json`: `format_v` 1, `plugin{name,version}`, `engine`, `engine_family`(`unreal`), `space`(`{"unit":"cm","up":"z","handed":"left"}`), `project{name,id}`, `pid`, `qpc_freq`, `build`, `pie`, `editor`, `settings`, `features`, `cvars`. 임시 파일에 쓴 뒤 이름을 바꿔 교체한다.
- `seg-<pid>-<n>.jsonl`: 한 줄에 한 이벤트, 5초마다 새 파일, 180초보다 오래된 것은 지운다. 한 줄은 줄바꿈까지 4 KiB(UTF-8) 이하다(앱이 넘는 줄을 버린다). 게임이 정한 글자(Event 이름·값, Context 키·값)가 길면 잘라 쓰고 `truncated: true`를 붙인다. 그래도 넘는 줄은 쓰지 않고 `seq`도 쓰지 않는다.
- 줄 공통 필드: `q`(QPC 틱), `seq`, `kind`(`input` | `engine` | `sample`).
- `engine` 줄은 `type`으로 나눈다. 맵 이름은 PIE 접두사를 뺀 패키지 경로, PIE에서는 `pie_instance`가 붙는다.
  - `map_start`, `map_end`, `map_current`: `map`, `net_mode`, `streamed_levels`(개수). `map_current`는 앱이 나타났을 때 이미 열려 있던 맵이다.
  - `level_added`, `level_removed`, `level_current`: `map`, `level`. `level_removed` 없이 `map_end`가 올 수 있으므로, `map_end`면 그 맵의 레벨은 모두 닫힌 것으로 읽는다.
  - `hitch`: 프레임 시간이 설정값(기본 100ms) 이상일 때. `map`, `frame`, `game_time`, `foreground`, `ms`.
  - `event`: Reprolog Event 노드. `name`, `value`(문자열), `frame`. `context`: Reprolog Context 노드의 값이 바뀔 때. `key`, `value`, `frame`. `context_current`는 앱이 나타났을 때 이미 있던 값이다. 값은 PIE가 끝나면 지운다.
  - `value`: 설정에 적은 플레이어 값이 바뀔 때. `map`(PIE면 `pie_instance`), `name`, `value`, `old`(처음이면 없음), `owner`(폰 이름 또는 `폰.개체`), `frame`. 값은 모두 문자열이다. 1초에 10번 넘게 잘게 바뀌는 GAS 속성은 1초에 한 줄로 묶고 `changes`(바뀐 횟수)를 붙인다. 큰 변화는 묶지 않고, 묶은 결과가 처음 값과 같으면 쓰지 않는다. `value_current`는 앱이 나타났을 때의 값이다.
  - `bookmark`: 북마크를 저장했을 때. `id`, `map`, `frame`.
  - `gameplay_effect`: GAS 효과가 플레이어에게 적용될 때. `effect`(즉시형이면 `None`), `target`, `causer`, `instigator`, `frame`.
- `sample` 줄은 게임 월드마다 초당 10번. `map`, `frame`, `game_time`(초), `foreground`, `paused`, `dilation`(게임 속도 배율, 1이 아닐 때만), `fps`(직전 샘플 이후 평균), `worst_ms`(그 사이 가장 긴 프레임), 이 컴퓨터의 첫 플레이어가 있으면 `pawn_pos`, `pawn_rot`, `cam_pos`, `cam_rot`([pitch, yaw, roll]), `cam_fov`. 위치 단위는 cm.
- `input` 줄은 설정에 등록한 Input Action만. `action`(패키지 경로), `event`(`started`, `ongoing`, `triggered`, `canceled`, `completed`), `value`(동작 종류에 따라 bool, 숫자, 배열), `map`, `frame`, `player`(로컬 플레이어 번호). 상태가 바뀌면 바로 쓰고, 값만 바뀌면 33ms에 한 번까지만 쓴다. 게임이 다른 입력 컴포넌트로 막은 동작도 기록될 수 있다.
  - 키 이름 기록을 켠 에디터에서는 `action` 대신 `key`(`W`, `LeftMouseButton` 등)가 있는 `input` 줄도 온다. `event`는 `pressed`, `released`, `canceled`(누른 채 포커스가 게임 밖으로 나감. 실제로 뗀 시각은 모른다). `value`, `player`는 없다.
- `foreground`가 false면 에디터가 프레임을 스스로 낮췄을 수 있다.
- `build`는 빌드 구성(`Development` 등), `pie`는 PIE 월드가 있는 동안만 true, `editor`는 에디터 프로세스면 true(PIE가 끝나도 그대로라 에디터 기록과 패키지 게임을 이것으로 나눈다). `settings`는 기록 설정: `input_actions`(등록한 Input Action 수), `watched_values`(플레이어 값 이름 수), `gameplay_effects`, `hitch_ms`, `key_names`(이 에디터에서 키 이름 기록이 켜졌는지). 입력 줄이 없을 때 이유를 앱이 보일 수 있게 한다. `settings`와 `cvars`는 맵이 바뀌거나 앱이 나타날 때 다시 읽는다.
- 쓰기는 백그라운드 스레드에서 250ms마다 묶어서 한다. 크래시 때는 `FCoreDelegates::OnHandleSystemError`에서 동기로 내려쓴다.

## 앱 없이도 동작하는 기능

- 버그 북마크: 게임 안 키(기본 F6, 바꿀 수 있음. F9는 엔진 스크린샷 키라 쓰지 않는다) → `Saved/Reprolog/Bookmarks`에 `<id>.json`과 `<id>.png`. 콘솔 명령 `Reprolog.Bookmark`도 같다. 에디터 목록에서 그 자리로 이동.
  - JSON: `format_v` 1, `id`, `created`(UTC), `q`, `note`, `map`, `game_time`, `frame`, `pawn_class`, `pawn_pos`, `pawn_rot`, `cam_pos`, `cam_rot`, `cam_fov`, `bugitgo`(폰 위치와 시점 방향, 엔진 BugIt과 같은 형식), `values`, `contexts`, `engine`, `build`, `project_version`, `screenshot`(없으면 빈 값). 폰이 없으면 `pawn_*`도 없다.
  - 키는 Slate 입력 전처리기로 이 앱 안의 키만 받아 북마크 키와 비교하고, 게임 뷰포트에 포커스가 있을 때만 저장한다. 다른 키는 남기지 않는다.
  - 메모는 게임 중이 아니라 에디터 목록에서 적는다.
  - 목록 창은 에디터 메뉴 Tools > Reprolog Bookmarks. 이동은 맵을 열고(저장 안 한 것은 물어봄) 레벨 뷰포트를 북마크의 카메라 위치로 옮긴다. World Partition 맵은 그 주변을 불러온다. 다른 사람이 준 북마크 파일도 읽으므로 스크린샷 경로는 파일 이름만 쓴다.
- 자동 기록: `LogReprolog` 줄. 빙의, 사망, 데미지, 맵 이동, 위젯, 저장, GC, 히치. 앱이 없어도 쓴다. 멀티플레이면 줄 끝에 `[server]`, `[client N]`이 붙는다.
  - 빙의·데미지·사망은 플레이어가 빙의한 폰만. 데미지는 엔진 `ApplyDamage` 계열만 보인다(서버에서만). 다른 방식의 데미지·사망은 아래 "플레이어 값"이나 Reprolog Event 노드로 남긴다.
  - 저장은 `Saved/SaveGames`의 `.sav`가 바뀐 것을 1초마다 작업 스레드에서 확인한다. 불러오기는 엔진에 알림이 없어 Reprolog Event 노드로 남기게 안내한다.
  - 위젯은 뷰포트에 직접 붙인 것만.
- 플레이어 값: 설정에 이름(`Health` 등)을 적으면 폰, 컨트롤러, PlayerState, 그 컴포넌트, GAS 속성에서 찾아 바뀔 때 남긴다. 숫자, bool, enum만. 글자 변수는 읽지 않는다. 일반 변수는 초당 10번 읽고, GAS 속성은 변경 알림에 직접 연결한다.
- GAS는 모듈 의존 없이 블루프린트용 비동기 동작을 이름으로 찾아 연결한다(GameplayAbilities는 기본이 꺼진 플러그인이라 의존하면 모든 프로젝트에서 켜진다). Gameplay Effect 기록은 선택, 기본 끔.
- 사용자 안내는 `docs/logging-game-events.md`. 자동으로 못 잡는 경우는 "안 된다"로 끝내지 않고 게임 구조별 방법을 적는다. 기능을 바꾸면 함께 고친다.
- 그 자리에서 PIE 시작: 북마크 창의 Play from Here(북마크의 맵을 열고 시작). BugItGo 줄 붙여넣기는 쓸모가 작아 뺐고, Copy BugItGo만 둔다. 엔진의 시작 위치 지정으로 시작한 뒤, 폰이 생기면 위치와 시점을 한 번 맞춘다(60초까지 기다림). "Restore values"(개인 에디터 설정, 기본 끔)를 켜면 권한 있는 월드(혼자 하기·서버)의 첫 플레이어 폰에 북마크 `values`를 다시 넣는다. 일반 변수는 이름으로 직접, GAS 속성은 이름으로 만든 Instant Override Gameplay Effect로(의존 없음), `Max`로 시작하는 값 먼저. 클라이언트 월드에는 넣지 않는다. 그 뒤 게임의 `ReprologRestore` 함수(폰, 컨트롤러, PlayerState, GameMode, GameState, GameInstance)를 이름과 형식이 맞는 입력 `Values`·`Contexts`(Map String→String 또는 String)·`BookmarkId`만 채워 부른다. 게임 블루프린트에 Reprolog 형식이 들어가지 않게 이 방식으로 한다. 2초 뒤 다시 읽어 게임이 바꾼 값을 알린다. 퀘스트·적 같은 나머지는 게임이 이 신호로 복원한다.

## 성능

목표는 게임 스레드 평균 0.05ms/프레임 이하. 실측(2026-12-16, 5.5 `-game`, 60fps, 앱 켜짐, 입력 동작 2개와 플레이어 값 2개): 평균 0.024ms. 조건과 나머지 값은 `docs/performance.md`. 실측 없이 "가볍다"고 쓰지 않는다.

- 게임 스레드에서 매 프레임이나 주기적으로 도는 코드에는 `CSV_SCOPED_TIMING_STAT(Reprolog, ...)`를 붙인다(`ReprologProfile.h`). 기능을 더하면 다시 잰다.
- 엔진 종료 때는 UObject가 모듈보다 먼저 사라진다. UObject를 붙잡는 것은 `FCoreDelegates::OnEnginePreExit`에서 놓는다.

## 문구

영어 원본. "secure", "encrypted" 같은 형용사 금지, 사실만.

## 일하는 방식

- 태스크 하나씩.
- 앞으로의 계획, 배포 전략, 시험 기록은 이 레포에 적지 않는다. `CLAUDE.local.md`(git에서 제외)나 비공개 레포에 적는다.
- 빌드로 확인한 것만 "됐다"고 말한다. 못 돌린 확인은 못 돌렸다고 적는다.
- 커밋은 Conventional Commits(`feat:`, `fix:`, `chore:`, `docs:`).

## 공개 전 검사 (어기면 안 되는 규칙)

첫 push 전, 모든 push 전, Fab zip을 만들 때마다 돌린다. 하나라도 걸리면 멈추고 사람에게 보여 준다. 사람 실수를 거르는 것이 목적이다.

- (a) 비밀값: `gitleaks detect --source . --log-opts="--all"`(작업 트리와 git 기록 전체)와 `gitleaks dir <zip을 푼 폴더>`.
- (b) 내부 정보 grep: Reprolog 서버 호스트(`reprolog.app`의 하위 도메인, `workers.dev`), 토큰 모양 문자열, `.env`·`.dev.vars`, 서비스 이름(Cloudflare, Paddle, Resend, wrangler), 기획·핸드오프 경로(`project-docs`, `handoff`, `/mnt/`), 개인 경로(`C:\Users\`), 이메일 주소. 한글은 이 CLAUDE.md 밖(소스·설정·README·Fab 문서)에서 나오면 걸린다.
- (c) 엔진 소스: Epic 엔진 소스를 통째로 옮긴 파일, `Engine/Source` 경로, `Copyright Epic Games` 머리말이 없어야 한다.
- (d) 커밋 작성자 이메일이 GitHub noreply 주소인지(`git log --format=%ae`). 개인 메일이면 멈춘다. 규칙이 생기기 전에 공개된 커밋 3개(`7e64f8c`, `629ff3c`, `cb1abe3`)만 예외다.
- (e) 결과(명령, 걸린 것 없음 또는 걸린 것과 처리)를 push 보고·PR 설명에 적는다. 돌리지 못한 검사는 못 돌렸다고 적는다.
- 로컬은 pre-push 훅(`scripts/prepush-check.ps1`, 클론마다 `-Install` 한 번)으로 두고 `--no-verify`는 쓰지 않는다. GitHub Actions `publish-gate`가 push·PR마다 (a)·(c)와 모듈 폴더 검사를 한 번 더 돌린다.
- (f) 모듈 폴더: 모든 코드 모듈에 `Public/`·`Private/`가 있고 파일이 들어 있어야 한다(Fab 기술 심사).
