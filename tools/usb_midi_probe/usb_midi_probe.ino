// Diagnostic sketch for ESP32-S3 and the EspUsbHost Arduino library.
// The COM port carries UART0 at 115200; the native USB port hosts the piano.
#include <Arduino.h>
#include <EspUsbHost.h>

EspUsbHost usbHost;
bool pianoReady = false;
bool testNoteHeld = false;
uint32_t releaseAt = 0;

constexpr uint8_t testNoteOn[] = {0x09, 0x90, 60, 64};
constexpr uint8_t testNoteOff[] = {0x08, 0x80, 60, 0};

void setup() {
    Serial0.begin(115200);
    usbHost.onMidiMessage([](const EspUsbHostMidiMessage &message) {
        const uint8_t type = message.status & 0xf0;
        if (type == 0x80 || type == 0x90) {
            Serial0.printf("USB_MIDI_IN cable=%u status=%02X note=%u velocity=%u\n",
                           message.cable, message.status, message.data1, message.data2);
        }
    });
    if (usbHost.begin()) {
        Serial0.println("USB_HOST_STARTED: waiting for the piano");
    } else {
        Serial0.printf("USB_HOST_ERROR: %s\n", usbHost.lastErrorName());
    }
}

void loop() {
    const bool ready = usbHost.midiReady();
    if (ready != pianoReady) {
        pianoReady = ready;
        testNoteHeld = false;
        if (ready) {
            Serial0.println("USB_MIDI_READY: press a piano key, or send t for a test note");
        } else {
            Serial0.println("USB_MIDI_DISCONNECTED");
        }
    }

    const uint32_t now = millis();
    if (testNoteHeld && static_cast<int32_t>(now - releaseAt) >= 0) {
        if (usbHost.midiSend(testNoteOff, sizeof(testNoteOff))) {
            testNoteHeld = false;
            Serial0.println("USB_MIDI_TEST_OFF");
        } else {
            releaseAt = now + 20;
        }
    }

    if (Serial0.available() && Serial0.read() == 't' && !testNoteHeld) {
        if (ready && usbHost.midiSend(testNoteOn, sizeof(testNoteOn))) {
            testNoteHeld = true;
            releaseAt = now + 250;
            Serial0.println("USB_MIDI_TEST_ON");
        } else {
            Serial0.println("USB_MIDI_TEST_SEND_FAILED");
        }
    }
    delay(1);
}
