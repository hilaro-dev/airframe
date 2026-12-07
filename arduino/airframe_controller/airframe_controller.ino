// Airframe Hardware Flight Controller Firmware for Arduino UNO R3
// Streams normalized control packets at 50 Hz over USB Serial (115200 baud).

// -----------------------------------------------------------------------------
// Pin Configuration
// -----------------------------------------------------------------------------

// Momentary pushbuttons wired to GND using INPUT_PULLUP (LOW = pressed)
const int PIN_BTN_A = 7;    // Green  - Roll Left (-1.0)
const int PIN_BTN_W = 6;    // Red    - Pitch Nose Down (-1.0)
const int PIN_BTN_D = 5;    // Yellow - Roll Right (+1.0)
const int PIN_BTN_S = 4;    // Blue   - Pitch Nose Up (+1.0)
const int PIN_BTN_CAM = 3;  // Black  - Camera Toggle (edge-triggered)

// Throttle potentiometer (outer legs to 5V / GND, wiper to A0)
const int PIN_POT = A0;

// Throttle LED bar graph ordered from 0% (D13) down to 100% (D8)
const int LED_PINS[] = {13, 12, 11, 10, 9, 8};
const int LED_COUNT = (int)(sizeof(LED_PINS) / sizeof(LED_PINS[0]));

// -----------------------------------------------------------------------------
// Timing & Filtering Constants
// -----------------------------------------------------------------------------

const unsigned long SERIAL_BAUD = 115200UL;
const unsigned long PACKET_INTERVAL_MS = 20UL;   // 50 Hz transmit cadence
const unsigned long CAM_DEBOUNCE_MS = 50UL;      // 50 ms button debounce

const float THROTTLE_EMA_ALPHA = 0.30f;          // Light smoothing at 50 Hz
const float POT_ADC_MIN = 4.0f;                  // End-stop margin for 0.00
const float POT_ADC_MAX = 1019.0f;               // End-stop margin for 1.00

// -----------------------------------------------------------------------------
// Controller State
// -----------------------------------------------------------------------------

int camLastReading = HIGH;
int camStableState = HIGH;
unsigned long camLastDebounceMs = 0UL;
bool camTogglePending = false;

float filteredAdc = 0.0f;
unsigned long lastPacketMs = 0UL;

// -----------------------------------------------------------------------------
// Helpers
// -----------------------------------------------------------------------------

// Polled every loop() iteration so brief taps between 20 ms ticks are captured.
void updateCameraButton(unsigned long nowMs) {
    const int reading = digitalRead(PIN_BTN_CAM);
    if (reading != camLastReading) {
        camLastDebounceMs = nowMs;
        camLastReading = reading;
    }

    if ((nowMs - camLastDebounceMs) >= CAM_DEBOUNCE_MS) {
        if (reading != camStableState) {
            camStableState = reading;
            if (camStableState == LOW) {
                camTogglePending = true;
            }
        }
    }
}

float normalizeAdc(float adc) {
    float norm = (adc - POT_ADC_MIN) / (POT_ADC_MAX - POT_ADC_MIN);
    if (norm < 0.0f) {
        norm = 0.0f;
    } else if (norm > 1.0f) {
        norm = 1.0f;
    }
    return norm;
}

float readSmoothedThrottle() {
    const float rawAdc = (float)analogRead(PIN_POT);
    filteredAdc += THROTTLE_EMA_ALPHA * (rawAdc - filteredAdc);
    return normalizeAdc(filteredAdc);
}

void updateThrottleLedBar(float throttle) {
    int litCount = (int)(throttle * (float)LED_COUNT + 0.5f);
    if (litCount < 0) {
        litCount = 0;
    } else if (litCount > LED_COUNT) {
        litCount = LED_COUNT;
    }

    for (int i = 0; i < LED_COUNT; ++i) {
        digitalWrite(LED_PINS[i], (i < litCount) ? HIGH : LOW);
    }
}

void sendControlPacket(float pitch, float roll, float yaw, float throttle, int camToggle) {
    Serial.print(pitch, 2);
    Serial.print(',');
    Serial.print(roll, 2);
    Serial.print(',');
    Serial.print(yaw, 2);
    Serial.print(',');
    Serial.print(throttle, 2);
    Serial.print(',');
    Serial.print(camToggle);
    Serial.print('\n');
}

// -----------------------------------------------------------------------------
// Arduino Entry Points
// -----------------------------------------------------------------------------

void setup() {
    pinMode(PIN_BTN_A, INPUT_PULLUP);
    pinMode(PIN_BTN_W, INPUT_PULLUP);
    pinMode(PIN_BTN_D, INPUT_PULLUP);
    pinMode(PIN_BTN_S, INPUT_PULLUP);
    pinMode(PIN_BTN_CAM, INPUT_PULLUP);

    for (int i = 0; i < LED_COUNT; ++i) {
        pinMode(LED_PINS[i], OUTPUT);
        digitalWrite(LED_PINS[i], LOW);
    }

    // Seed camera button state to prevent spurious trigger if held during reset.
    camLastReading = digitalRead(PIN_BTN_CAM);
    camStableState = camLastReading;
    camLastDebounceMs = millis();

    // Discard first ADC conversion after mux settle, then seed EMA filter.
    (void)analogRead(PIN_POT);
    filteredAdc = (float)analogRead(PIN_POT);
    updateThrottleLedBar(normalizeAdc(filteredAdc));

    Serial.begin(SERIAL_BAUD);
    lastPacketMs = millis();
}

void loop() {
    const unsigned long nowMs = millis();
    updateCameraButton(nowMs);

    if ((nowMs - lastPacketMs) >= PACKET_INTERVAL_MS) {
        if ((nowMs - lastPacketMs) >= (2UL * PACKET_INTERVAL_MS)) {
            lastPacketMs = nowMs;
        } else {
            lastPacketMs += PACKET_INTERVAL_MS;
        }

        const bool btnW = (digitalRead(PIN_BTN_W) == LOW);
        const bool btnS = (digitalRead(PIN_BTN_S) == LOW);
        const bool btnA = (digitalRead(PIN_BTN_A) == LOW);
        const bool btnD = (digitalRead(PIN_BTN_D) == LOW);

        const float pitch = (btnS ? 1.0f : 0.0f) - (btnW ? 1.0f : 0.0f);
        const float roll = (btnD ? 1.0f : 0.0f) - (btnA ? 1.0f : 0.0f);
        const float yaw = 0.0f;

        const float throttle = readSmoothedThrottle();
        updateThrottleLedBar(throttle);

        const int camToggle = camTogglePending ? 1 : 0;
        camTogglePending = false;

        sendControlPacket(pitch, roll, yaw, throttle, camToggle);
    }
}
