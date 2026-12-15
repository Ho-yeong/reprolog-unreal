# S4 버전별 zip과 Unreal MCP

**결론: 소스 하나로 5.5–5.8 zip을 모두 빌드할 수 있고, 5.8에서 `GetLiveState`를 Claude Code의 Unreal MCP `call_tool`로 부를 수 있다.**

환경: UE 5.5.4, 5.6.1, 5.7.4, 5.8.4, Win64, 2026-12-15.

## 버전별 zip

`scripts/package.ps1` 초안이 소스 하나에서 버전별 zip을 만들고, `-Build`를 주면 **zip을 새로 푼 폴더**에서 `RunUAT BuildPlugin -TargetPlatforms=Win64`를 돌린다.

시험 플러그인(Runtime + Shipping 제외, UncookedOnly K2Node, Editor 세 모듈)과 현재 레포의 빈 템플릿으로 돌렸다.

| 엔진 | zip | 시험 플러그인 BuildPlugin | 빈 템플릿 BuildPlugin | 쓰인 MSVC |
|---|---|---|---|---|
| 5.5.4 | 됨 | 성공 | 성공 | 14.52, 14.38 둘 다 |
| 5.6.1 | 됨 | 성공 | 성공 | 14.52, 14.38 둘 다 |
| 5.7.4 | 됨 | 성공 | 성공 | 14.44 |
| 5.8.4 | 됨 | 성공(`ReprologMCP` 포함) | 돌리지 않음(세 모듈로 나눈 뒤의 플러그인은 `ReprologMCP` 없이 성공) | 14.44 |

- 빈 템플릿은 Shipping 산출물이 생기고, `TargetConfigurationDenyList`를 넣은 시험 플러그인은 생기지 않는다.
- `LICENSE`, `NOTICE`, `Binaries`, `Intermediate`를 일부러 넣어 둔 폴더로 시험했고 zip에 들어가지 않았다.
- `EngineVersion`은 버전별로 채워진다. `ReprologMCP`와 `ToolsetRegistry` 의존은 5.8 zip에만 들어간다.
- 레포의 `.uplugin`에는 `ReprologMCP`를 적지 않는다. 적으면 5.5 호스트 프로젝트가 그 모듈을 빌드하려고 한다. 스크립트가 5.8용에만 추가하고, 레포 쪽에 적혀 있으면 멈춘다.
- `Source/ReprologMCP`가 없으면 5.8 zip도 다른 버전과 같은 구성으로 만든다(v1). 생기면 자동으로 들어간다.

## 컴파일러

5.5와 5.6의 권장 버전은 MSVC 14.38이다. 14.38이 없을 때 UBT는 설치된 것 중 가장 새 버전(14.52)을 골랐고 엔진 헤더에서 C4864 경고가 났다. 14.38(`Microsoft.VisualStudio.Component.VC.14.38.17.8.x86.x64`)을 설치하자 설정 없이도 14.38을 골랐고, 시험 플러그인이 5.5·5.6에서 경고 없이 빌드됐다. 배포용 빌드를 하는 PC에는 14.38이 있어야 한다.

## MCP 도구 (5.8.4)

시험 플러그인의 `ReprologMCP` 모듈에 `UToolsetDefinition`을 상속한 클래스와 `UFUNCTION(meta=(AICallable))` 정적 함수 `GetLiveState`를 두고, 모듈 시작 때 `UToolsetRegistry::RegisterToolsetClass`로 등록했다. 에디터를 `-ModelContextProtocolStartServer`로 켜고 Claude Code에서 `http://127.0.0.1:<포트>/mcp`에 연결해 불렀다.

| 호출 시점 | `bPlaying` | `map` | 그 밖 |
|---|---|---|---|
| PIE 전 | false | `/Engine/Maps/Entry` | |
| PIE 중 (두 번) | true | `/Engine/Maps/UEDPIE_0_Entry` | 게임 시간 3.89 → 5.28초, 프레임 1095 → 1178, 플레이어 위치가 나옴 |
| PIE 뒤 | false | `/Engine/Maps/Entry` | |

- **`ReprologMCP`의 `LoadingPhase`는 `PostEngineInit`이어야 한다.** `Default`에서는 빌드도 되고 모듈도 로드되지만 등록이 실패해 도구가 보이지 않는다(로그: `AIToolsetRegistrySubsystem unavailable`). `package.ps1`에 반영했다.
- 도구 검색이 기본으로 켜져 있어 MCP에는 `list_toolsets`, `describe_toolset`, `call_tool` 셋만 보인다. 이름은 `ReprologMCP.ReprologToolset`이다.
- 함수 주석과 구조체 속성 주석이 그대로 도구 설명이 된다. 영어로 쓴다.
- MCP 서버(`ModelContextProtocol` 플러그인)는 사용자가 켜는 엔진 기능이고 기본은 꺼져 있다. `ReprologMCP`는 `ToolsetRegistry`에만 의존하며 서버를 켜지 않는다.
- `ToolsetRegistry`와 `ModelContextProtocol`은 5.8에서 실험 기능이다. 이름이나 구조가 바뀔 수 있다.

## 확인하지 않은 것

- Fab 심사가 실험 플러그인 `ToolsetRegistry` 의존을 받아 주는지.
- `ReprologMCP`가 든 5.8 플러그인을 켠 프로젝트를 Shipping으로 패키징하는 것.
