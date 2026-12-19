// Reine Rechenlogik (ohne Spielzugriff), damit sie separat getestet werden kann.
#pragma once
#include <cmath>

struct SteerConfig {
    float deadzone = 0.12f;     // Totzone des Sticks
    float linear = 0.25f;       // linearer Anteil der Kennlinie (Rest ist Exponent)
    float exponent = 2.2f;
    float maxRate = 0.50f;      // Anteil des vollen Einschlags pro Sekunde im Stand
    float halfSpeed = 36.0f;    // km/h, bei denen die Lenkgeschwindigkeit halbiert ist
    float minFactor = 0.20f;    // so viel bleibt bei hohem Tempo mindestens uebrig
    float returnBoost = 1.7f;   // Zuruecklenken Richtung Mitte ist schneller
    float selfAlign = 0.06f;    // Ruecklauf durch Fahrphysik pro Sekunde (0 = aus)
};

struct SteerState {
    float rate = 0;
};

inline float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

// Totzone entfernen und den Rest wieder auf 0..1 strecken
inline float applyDeadzone(float v, float dz) {
    float a = std::fabs(v);
    if (a <= dz) return 0;
    a = clampf((a - dz) / (0.98f - dz), 0, 1);
    return v < 0 ? -a : a;
}

inline float pedalCurve(float v, float dz, float exponent) {
    float a = applyDeadzone(v, dz);
    return a <= 0 ? 0 : std::pow(a, exponent);
}

inline float steerSpeedFactor(const SteerConfig& c, float speedKmh) {
    float r = std::fabs(speedKmh) / c.halfSpeed;
    float f = 1.0f / (1.0f + r * r);
    return f < c.minFactor ? c.minFactor : f;
}

// pos: aktueller Einschlag -1..1. Der Stick gibt eine Geschwindigkeit vor, keine Position.
inline float steerStep(const SteerConfig& c, SteerState& s, float stick, float pos, float speedKmh, float dt) {
    float x = applyDeadzone(stick, c.deadzone);
    float a = std::fabs(x);
    float curve = c.linear * a + (1 - c.linear) * std::pow(a, c.exponent);
    float target = (x < 0 ? -curve : curve) * c.maxRate * steerSpeedFactor(c, speedKmh);
    if (target * pos < 0) target *= c.returnBoost;

    float tau = std::fabs(target) > std::fabs(s.rate) ? 0.08f : 0.04f;
    s.rate += (target - s.rate) * (1 - std::exp(-dt / tau));
    if (x == 0 && std::fabs(s.rate) < 0.002f) s.rate = 0;

    float next = pos + s.rate * dt;

    if (x == 0) {
        float f = clampf((std::fabs(speedKmh) - 10.0f) / 40.0f, 0, 1);
        next *= std::exp(-c.selfAlign * f * dt);
    }
    return clampf(next, -1, 1);
}
