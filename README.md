# Feedback Killer

## 빌드 (CMake 3.22+, Windows: Visual Studio 2022 / macOS: Xcode)
    cmake -B build
    cmake --build build --config Release
결과물: build/FeedbackKiller_artefacts/Release/ (VST3)

## 링아웃(공연 전)
1. PA를 낮춘 상태에서 마이크 채널에 인서트하고 CLEAR를 누릅니다.
2. 아무도 말하지 않는 상태에서 게인을 아주 천천히 올립니다.
3. 하울링이 잡히면 잠시 기다렸다가 조금 더 올립니다. 4~6곳 정도 잡히면 멈춥니다.
4. HOLD를 켜고 게인을 3~6 dB 내려 여유를 둡니다.

## 주의
- 리미터를 함께 쓰고, 처음에는 작은 음량에서 시험하세요.
- 길게 끄는 단음(플루트, 휘파람, 신스)은 하울링으로 오인할 수 있습니다. Sensitivity를 낮추거나 Hold를 켜세요.
- CLEAR 버튼은 누를 때 한 번 동작합니다.

## 레이턴시
플러그인이 추가하는 지연은 0샘플입니다. 전체 지연은 호스트/오디오 인터페이스 버퍼에 따라 정해지므로
ASIO 등에서 64~128샘플을 권장합니다.
