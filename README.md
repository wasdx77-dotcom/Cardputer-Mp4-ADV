# M5Stack Cardputer ADV – MJPEG Video Player

Ein speicherschonender MJPEG-Videoplayer für den **M5Stack Cardputer ADV** (Stamp-S3A, 8 MB Flash, kein PSRAM), optimiert für die Wiedergabe von der microSD-Karte und den Start über den **M5Launcher**.

# Feritge Firmware für M5launcher
**/.pio/build/cardputer-adv/firmware.bin**

## Warum MJPEG statt MP4?

* **Kein PSRAM:** Der Stamp-S3A besitzt 8 MB Flash, aber keinen PSRAM. Das Dekodieren von H.264/MP4-Videos übersteigt hier schnell den verfügbaren RAM.
* **Einzelbild-Streaming:** `.mjpeg`-Dateien werden Frame für Frame (`0xFF 0xD8` bis `0xFF 0xD9`) von der SD-Karte gelesen und direkt auf dem `240×135`-Display dargestellt.

## Video-Konvertierung (FFmpeg)

Vor dem Kopieren auf die microSD-Karte sollte ein Video auf `240×135` Pixel und eine moderate Framerate (z. B. 12 FPS) umgewandelt werden:

```powershell
ffmpeg -i input.mp4 -vf "scale=240:135:flags=lanczos" -r 12 -q:v 8 video.mjpeg