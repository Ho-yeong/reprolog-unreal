# S1 시계

**결론: `FPlatformTime::Cycles64()`를 그대로 `q`로 쓰고, `QueryPerformanceFrequency` 값을 `qpc_freq`로 쓴다.** 변환이 필요 없다.

환경: UE 5.5.4, Win64, 2026-12-15. 일회용 프로젝트에서 실행했다.

## 방법

프레임마다 `QueryPerformanceCounter` → `Cycles64()` → `QueryPerformanceCounter` 순서로 1,000번씩, 300프레임 동안 찍었다. `Cycles64()`가 앞뒤 QPC 값 사이에 들어오는지 봤다.

## 결과

| | 에디터 실행 파일 `-game` | 패키지 Development |
|---|---|---|
| 샘플 | 300,000 | 300,000 |
| 앞뒤 QPC 범위를 벗어난 것 | 0 | 0 |
| `QueryPerformanceFrequency` | 10,000,000 | 10,000,000 |
| `1 / GetSecondsPerCycle64()` | 10,000,000 | 10,000,000 |
| `FPlatformTime::Seconds()` − QPC 초 | 16,777,216 | 16,777,216 |

다른 프로세스와의 비교: 게임 실행 앞뒤로 별도 프로세스(.NET `Stopwatch.GetTimestamp()`)에서 찍은 값 사이에 게임의 값이 들어왔다(182165140251 < 182186872169 < 182803312956). 앱과 플러그인이 같은 시간축을 쓸 수 있다.

## 주의

- `FPlatformTime::Seconds()`는 Windows에서 16,777,216초를 더한 값이다. 이 값으로 `q`를 만들면 안 된다.
- `FPlatformTime::Cycles()`(32비트)는 쓰지 않는다.

## 확인하지 않은 것

- 5.6, 5.7, 5.8에서의 실행.
- 절전 모드를 지난 뒤의 값. 재부팅하면 QPC가 다시 시작하므로 지난 부팅의 `listening.json`은 `updated_qpc`가 현재보다 클 수 있다. "현재보다 미래면 무효"로 처리해야 한다.
