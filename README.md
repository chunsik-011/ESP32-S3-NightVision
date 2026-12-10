# ESP32-S3 NightVision

Freenove ESP32-S3, OV2640 카메라, GC9A01 원형 LCD용 펌웨어와 BLE 설정용 안드로이드 앱입니다.

- **펌웨어 0.3.0** — 240×240 영상, 청백색 및 네온 윤곽선 모드, 화면 회전, FPS/ms 표시
- **Device Manager 0.3.3** — BLE 연결과 설정 저장, 휴대폰 자북 방위 HUD, 화면 캡처 및 갤러리 저장

## 사용

bin 폴더의 ZIP에는 설치용 APK, ESP32 앱 파티션용 바이너리, 펌웨어 소스가 들어 있습니다. 갤럭시에서 APK를 설치하고 주변 기기 권한을 허용한 뒤 검색한 기기에 연결하세요. 보호된 설정 변경 시 기기 화면의 페어링 번호를 입력합니다.

## 빌드

Arduino IDE에서 DeviceFirmware/DeviceFirmware.ino를 여세요. 기존 빌드 환경은 Arduino-ESP32 3.3.11, ESP32S3 Dev Module, OPI PSRAM, CPU 240 MHz이며 Adafruit GFX, GC9A01A, ST7735/ST7789 라이브러리를 사용합니다. GPIO는 NV_Config.h에서 확인할 수 있습니다.

안드로이드 소스와 Windows 빌드 스크립트는 android 폴더에 있습니다. build.ps1은 Android Studio의 Kotlin 컴파일러, SDK 플랫폼 android-37.0, Build Tools 36.0.0, JDK를 사용합니다. 빌드한 APK는 bin 폴더에 생성되며 해당 PC의 개발 키로 서명됩니다.
