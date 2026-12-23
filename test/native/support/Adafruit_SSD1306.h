#ifndef IGNITRON_NATIVE_ADAFRUIT_SSD1306_H
#define IGNITRON_NATIVE_ADAFRUIT_SSD1306_H

#include <Arduino.h>
#include <cstring>

#define WHITE 1
#define BLACK 0
#define SSD1306_SWITCHCAPVCC 2

extern std::string *nativeDisplayOutput;

class Adafruit_SSD1306 {
public:
    Adafruit_SSD1306(int width, int height, void *, int) : width_(width), height_(height) {}
    bool begin(int, int) { return true; }
    int width() const { return width_; }
    int height() const { return height_; }
    template <typename... Args> void clearDisplay(Args...) {}
    template <typename... Args> void display(Args...) {}
    template <typename... Args> void setTextColor(Args...) {}
    template <typename... Args> void setTextWrap(Args...) {}
    template <typename... Args> void setTextSize(Args...) {}
    template <typename... Args> void setCursor(Args...) {}
    void print(const char *text) { if (nativeDisplayOutput) *nativeDisplayOutput += text; }
    template <typename... Args> void print(Args...) {}
    template <typename... Args> void drawBitmap(Args...) {}
    template <typename... Args> void fillRect(Args...) {}
    template <typename... Args> void drawRect(Args...) {}
    template <typename... Args> void drawFastVLine(Args...) {}
    template <typename... Args> void drawCircle(Args...) {}
    template <typename... Args> void invertDisplay(Args...) {}
    template <typename... Args> void fillTriangle(Args...) {}
    template <typename... Args> void drawPixel(Args...) {}
    void getTextBounds(const char *text, int, int, int16_t *x, int16_t *y,
                       uint16_t *width, uint16_t *height) {
        *x = *y = 0;
        *width = std::strlen(text) * 6;
        *height = 8;
    }

private:
    int width_;
    int height_;
};

#endif
