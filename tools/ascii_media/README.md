# 터미널 ASCII 아트

사진이나 동영상 파일을 터미널에서 색이 입혀진 ASCII 문자로 표시합니다. 저장소 루트에서 실행하세요.

```powershell
python -m pip install pillow rich opencv-python
python tools/ascii_media/ascii_media.py "photo.png" --fit
python tools/ascii_media/ascii_media.py "video.mp4" --fit
python tools/ascii_media/ascii_media.py "small-image.png"
```

- 기본 모드는 원본 픽셀 하나를 ASCII 문자 하나에 대응시킵니다. 큰 파일이 터미널에 들어가지 않으면 `--fit`으로 축소할 수 있습니다. 이 옵션은 터미널 문자 칸의 비율도 보정하며, 축소된 픽셀 하나마다 문자 하나를 출력합니다.
- 명암에 따라 ` .:-=+*#%@` 중에서 문자를 고르고, 픽셀의 RGB 값을 Rich의 글자색으로 사용합니다. 실제 색 표현 범위는 터미널에 따라 달라집니다. 투명한 사진은 검은 배경을 기준으로 합성합니다.
- 영상은 터미널에서 무음으로 재생하며 `Ctrl+C`로 멈출 수 있습니다. 열 수 있는 영상 형식은 OpenCV의 코덱 지원에 따릅니다.
