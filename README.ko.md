<!-- 소개, 바로 시작하기, 포터블 저장은 README.md와 함께 갱신합니다. -->

# VizRack

[English](README.md) · 한국어

VizRack은 Windows에서 재생 중인 소리를 파형, 스펙트럼, 음악에 반응하는 장면으로
표시하는 포터블 시각화 프로그램입니다.

## 바로 시작하기

Windows 10 버전 1703 이상 또는 Windows 11이 설치된 x64 PC에서 실행합니다.

1. [Releases](https://github.com/yimsemin/VizRack/releases)에서 `VizRack-win-x64.zip`을 받아 쓰기 가능한 폴더에 압축을 풉니다.
2. `VizRack.exe`를 실행하고 소리를 재생합니다. **플러그인** 메뉴에서 시각화를 고릅니다.

시각화 화면을 우클릭하면 현재 도구의 옵션이 열립니다. 테두리를 숨긴 상태에서는
`F10` 또는 `Alt`로 창 메뉴를 엽니다.

화면이 소리에 반응하지 않으면 **보기 ▸ 출력 장치**를 확인합니다.

## 포터블 저장

설정, 플러그인 위치, 로그는 `VizRack.exe` 옆의 `data/`에 저장됩니다.
재생 오디오 샘플은 메모리에서만 처리합니다. 기본값으로 시작하려면 VizRack을
종료한 뒤 `data/` 폴더 이름을 바꿉니다. 로그는 `data/logs/vizrack.log`에 있습니다.

[외부 시각화 플러그인](README.md#optional-external-visualizers) ·
[빌드 및 패키징](README.md#building-and-packaging)
