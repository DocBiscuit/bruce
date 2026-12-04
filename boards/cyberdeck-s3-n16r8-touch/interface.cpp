#include <Arduino.h>
#include <interface.h>
#include "core/powerSave.h"
#include "hal/device.h"
#include "hal/inputs/buttons.h"
#include "hal/inputs/touch.h"

// Bruce's shared XPT2046 HAL is compiled when TOUCH_CTRL_XPT2046 is set.
// Touch and display share SPI MOSI=11, MISO=13, SCK=12.
// The touch controller has a separate CS on GPIO21.
// A plain 9-pin ILI9341 TFT has NO touch controller: use BOOT fallback.
static bool touchReady = false;

// Used by Bruce startup to avoid entering touch calibration when no XPT2046 is detected.
bool cyberdeckTouchReady() { return touchReady; }

static DeviceButtons bootButton() {
    DeviceButtons cfg;
    cfg.btn1 = 0;          // ESP32-S3 BOOT button (active-low)
    cfg.pullup = true;
    cfg.activeHigh = false;
    return cfg;
}

static DeviceTouch touchConfig() {
    DeviceTouch cfg;
    // Starting values from Bruce's ESP32-S3 ILI9341 touch board.
    // Recalibrate through Bruce once XPT2046 hardware is installed.
    const bool swapXY[4] = {true, false, true, false};
    const bool mirrorX[4] = {true, false, false, true};
    const bool mirrorY[4] = {false, false, true, true};
    for (int i = 0; i < 4; ++i) {
        cfg.SwapXY[i] = swapXY[i];
        cfg.MirrorX[i] = mirrorX[i];
        cfg.MirrorY[i] = mirrorY[i];
    }
    return cfg;
}

void _setup_gpio() {
    bruceConfigPins.rotation = 1; // ILI9341 landscape

    // PN532: wired in I2C mode, not SPI mode
    bruceConfigPins.i2c_bus = {(gpio_num_t)4, (gpio_num_t)5};
    bruceConfigPins.rfidModule = PN532_I2C_MODULE;
    bruceConfigPins.PN532_bus = {};

    // Infrared TX and RX
    bruceConfigPins.irTx = 6;
    bruceConfigPins.irRx = 7;

    // CC1101 is on a separate SPI bus from the display.
    // Order: SCK, MISO, MOSI, CS, GDO0, GDO2
    bruceConfigPins.CC1101_bus = {
        (gpio_num_t)14, (gpio_num_t)16, (gpio_num_t)15,
        (gpio_num_t)17, (gpio_num_t)18, GPIO_NUM_NC
    };
    bruceConfigPins.rfModule = CC1101_SPI_MODULE;

    // Generic external SPI defaults to CC1101 physical pins
    bruceConfigPins.outer_bus = {
        (gpio_num_t)14, (gpio_num_t)16,
        (gpio_num_t)15, (gpio_num_t)17
    };

    // These modules are not physically attached.
    bruceConfigPins.NRF24_bus = {};
    bruceConfigPins.SDCARD_bus = {}; // SCK/MISO/MOSI/CS all NC; LittleFS remains available

    // No independent one-wire / single-pin 433 MHz radio
    bruceConfigPins.rfTx = -1;
    bruceConfigPins.rfRx = -1;

    // Deselected before the display or external bus is accessed
    pinMode(10, OUTPUT); // TFT CS
    digitalWrite(10, HIGH);
    pinMode(17, OUTPUT); // CC1101 CS
    digitalWrite(17, HIGH);
    pinMode(21, OUTPUT); // XPT2046 CS
    digitalWrite(21, HIGH);

    // GPIO0 provides fallback menu navigation without any touch hardware.
    hal_buttons_init(bootButton(), 1);
}

void _post_setup_gpio() {
    // Touch can only be initialized after display SPI is ready.
    touchReady = hal_touch_init(touchConfig(), 0, true);
    Serial.printf("[CyberDeck] XPT2046: %s\n", touchReady ? "ready" : "not connected");
}

void InputHandler(void) {
    hal_buttons_poll_1(bootButton());
    if (!touchReady) return;

    static unsigned long lastTouch = 0;
    if (millis() - lastTouch < 40 && !LongPress) return;

    BruceTouchPoint point;
    if (hal_touch_read(touchConfig(), point)) {
        lastTouch = millis();
        // Raw-to-screen mapping diagnostic; calibration is stored in NVS, not an SD card.
        static unsigned long lastLog = 0;
        if (millis() - lastLog >= 200) {
            Serial.printf("[CyberDeck touch] x=%d y=%d rotation=%d\n", point.x, point.y, bruceConfigPins.rotation);
            lastLog = millis();
        }
        hal_touch_apply(point);
    }
}

// Backlight LED is wired to regulated 3.3V; no PWM GPIO.
void _setBrightness(uint8_t value) { (void)value; }
