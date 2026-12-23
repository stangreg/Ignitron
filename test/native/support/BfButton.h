#ifndef IGNITRON_NATIVE_BF_BUTTON_H
#define IGNITRON_NATIVE_BF_BUTTON_H

class BfButton;
extern BfButton *nativeButtons[64];

class BfButton {
public:
    enum mode_t { STANDALONE_DIGITAL };
    enum press_pattern_t { SINGLE_PRESS, LONG_PRESS };
    using Handler = void (*)(BfButton *, press_pattern_t);

    BfButton(mode_t, int pin, bool, int) : pin_(pin) { nativeButtons[pin] = this; }
    void onPress(Handler handler) { shortHandler_ = handler; }
    void onPressFor(Handler handler, int) { longHandler_ = handler; }
    void read() {}
    int getID() const { return pin_; }
    void emit(press_pattern_t pattern) {
        Handler handler = pattern == LONG_PRESS ? longHandler_ : shortHandler_;
        if (handler) handler(this, pattern);
    }

private:
    int pin_;
    Handler shortHandler_ = nullptr;
    Handler longHandler_ = nullptr;
};

#endif
