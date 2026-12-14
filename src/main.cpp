#include <M5Cardputer.h>
#include <SD.h>
#include <SPI.h>
#include <vector>
#include <algorithm>

#define SD_SPI_SCK_PIN  40
#define SD_SPI_MISO_PIN 39
#define SD_SPI_MOSI_PIN 14
#define SD_SPI_CS_PIN   12

SPIClass sdSPI(FSPI);
bool sdReady = false;

std::vector<String> videoFiles;
int selectedIdx = 0;
bool isPlaying = false;
bool isPaused = false;

File currentVideo;
const size_t MAX_FRAME_SIZE = 32768; // 32 KB Puffer pro Einzelbild (passt locker ohne PSRAM)
uint8_t* frameBuf = nullptr;

unsigned long lastFrameTime = 0;
const unsigned long FRAME_INTERVAL_MS = 83; // ~12 FPS

void scanVideos() {
    videoFiles.clear();
    if (!sdReady) return;
    if (!SD.exists("/videos")) SD.mkdir("/videos");

    File root = SD.open("/videos");
    if (!root) return;

    File f = root.openNextFile();
    while (f) {
        if (!f.isDirectory()) {
            String name = String(f.name());
            String lower = name;
            lower.toLowerCase();
            if (lower.endsWith(".mjpeg") || lower.endsWith(".mjpg")) {
                int slash = name.lastIndexOf('/');
                if (slash >= 0) name = name.substring(slash + 1);
                videoFiles.push_back(name);
            }
        }
        f = root.openNextFile();
    }
    root.close();
    std::sort(videoFiles.begin(), videoFiles.end());
}

void drawMenu(const String& msg = "") {
    M5Cardputer.Display.fillScreen(BLACK);
    M5Cardputer.Display.fillRect(0, 0, 240, 18, NAVY);
    M5Cardputer.Display.setTextColor(WHITE);
    M5Cardputer.Display.setTextSize(1);
    M5Cardputer.Display.setCursor(4, 5);
    M5Cardputer.Display.print("MJPEG VIDEO PLAYER (/videos)");

    int bat = M5Cardputer.Power.getBatteryLevel();
    char batBuf[10];
    snprintf(batBuf, sizeof(batBuf), "%d%%", bat);
    M5Cardputer.Display.setCursor(240 - (int)strlen(batBuf) * 6 - 4, 5);
    M5Cardputer.Display.print(batBuf);

    if (!sdReady) {
        M5Cardputer.Display.setCursor(8, 30);
        M5Cardputer.Display.setTextColor(RED);
        M5Cardputer.Display.print("Keine SD-Karte gefunden!");
    } else if (videoFiles.empty()) {
        M5Cardputer.Display.setCursor(8, 28);
        M5Cardputer.Display.setTextColor(LIGHTGREY);
        M5Cardputer.Display.print("Keine .mjpeg Dateien in /videos/");
        M5Cardputer.Display.setCursor(8, 42);
        M5Cardputer.Display.print("Lege 240x135 MJPEG auf SD.");
    } else {
        int maxVis = 7;
        int start = max(0, min(selectedIdx - 3, (int)videoFiles.size() - maxVis));
        for (int i = 0; i < maxVis && (start + i) < (int)videoFiles.size(); i++) {
            int idx = start + i;
            M5Cardputer.Display.setCursor(6, 24 + i * 13);
            M5Cardputer.Display.setTextColor(idx == selectedIdx ? YELLOW : LIGHTGREY);
            M5Cardputer.Display.printf("%s %s", idx == selectedIdx ? ">" : " ", videoFiles[idx].c_str());
        }
    }

    M5Cardputer.Display.fillRect(0, 120, 240, 15, 0x2104);
    M5Cardputer.Display.setCursor(4, 124);
    if (msg.length() > 0) {
        M5Cardputer.Display.setTextColor(YELLOW);
        M5Cardputer.Display.print(msg);
    } else {
        M5Cardputer.Display.setTextColor(WHITE);
        M5Cardputer.Display.print(";/.:Wahl | Enter:Play | Fn+`:Exit");
    }
}

void stopPlayback() {
    if (currentVideo) currentVideo.close();
    isPlaying = false;
    isPaused = false;
    drawMenu();
}

void startPlayback() {
    if (!sdReady || videoFiles.empty() || !frameBuf) return;
    String path = "/videos/" + videoFiles[selectedIdx];
    currentVideo = SD.open(path, FILE_READ);
    if (!currentVideo) {
        drawMenu("Datei konnte nicht geoeffnet werden");
        return;
    }
    M5Cardputer.Display.fillScreen(BLACK);
    isPlaying = true;
    isPaused = false;
    lastFrameTime = 0;
}

bool playNextFrame() {
    if (!currentVideo || !currentVideo.available()) return false;

    // Suche JPEG Start-Marker (0xFF 0xD8)
    int prev = -1;
    bool foundStart = false;
    while (currentVideo.available()) {
        int b = currentVideo.read();
        if (prev == 0xFF && b == 0xD8) {
            frameBuf[0] = 0xFF;
            frameBuf[1] = 0xD8;
            foundStart = true;
            break;
        }
        prev = b;
    }
    if (!foundStart) return false;

    // Lese bis JPEG End-Marker (0xFF 0xD9)
    size_t pos = 2;
    prev = -1;
    while (currentVideo.available() && pos < MAX_FRAME_SIZE) {
        int b = currentVideo.read();
        frameBuf[pos++] = (uint8_t)b;
        if (prev == 0xFF && b == 0xD9) {
            M5Cardputer.Display.drawJpg(frameBuf, pos, 0, 0);
            return true;
        }
        prev = b;
    }
    return false;
}

void setup() {
    auto cfg = M5.config();
    M5Cardputer.begin(cfg, true);
    M5Cardputer.Display.setRotation(1);
    M5Cardputer.Display.setTextWrap(false);

    frameBuf = (uint8_t*)malloc(MAX_FRAME_SIZE);

    sdSPI.begin(SD_SPI_SCK_PIN, SD_SPI_MISO_PIN, SD_SPI_MOSI_PIN, SD_SPI_CS_PIN);
    sdReady = SD.begin(SD_SPI_CS_PIN, sdSPI, 25000000);

    scanVideos();
    drawMenu();
}

void loop() {
    M5Cardputer.update();

    if (M5Cardputer.Keyboard.isChange() && M5Cardputer.Keyboard.isPressed()) {
        Keyboard_Class::KeysState st = M5Cardputer.Keyboard.keysState();

        // Fn + ` -> Zurück zum M5Launcher
        if (st.fn) {
            for (auto c : st.word) {
                if (c == '`') {
                    if (currentVideo) currentVideo.close();
                    M5Cardputer.Display.fillScreen(BLACK);
                    M5Cardputer.Display.setCursor(10, 60);
                    M5Cardputer.Display.print("Neustart zu M5Launcher...");
                    delay(400);
                    ESP.restart();
                }
            }
        }

        if (isPlaying) {
            if (st.del) {
                stopPlayback();
                return;
            }
            for (auto c : st.word) {
                if (c == ' ') {
                    isPaused = !isPaused;
                } else if (c == 'q' || c == 'Q') {
                    stopPlayback();
                    return;
                }
            }
        } else {
            if (st.enter && !videoFiles.empty()) {
                startPlayback();
                return;
            }
            for (auto c : st.word) {
                if (c == ';' && selectedIdx > 0) {
                    selectedIdx--;
                    drawMenu();
                } else if (c == '.' && selectedIdx + 1 < (int)videoFiles.size()) {
                    selectedIdx++;
                    drawMenu();
                } else if (c == 'r' || c == 'R') {
                    scanVideos();
                    drawMenu("Liste aktualisiert");
                }
            }
        }
    }

    if (isPlaying && !isPaused) {
        unsigned long now = millis();
        if (now - lastFrameTime >= FRAME_INTERVAL_MS) {
            lastFrameTime = now;
            if (!playNextFrame()) {
                stopPlayback(); // Video zu Ende -> zurück ins Menü
            }
        }
    }
}