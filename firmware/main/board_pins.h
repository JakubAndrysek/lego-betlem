#pragma once
// DevKitC-1 / WROOM-1 WITHOUT PSRAM or octal memory; GPIO35-37 required.
// Do not use this map on N8R8/N16R8 modules. Physical outputs OFF by default.
struct MotorPins { int pwm, in1, in2; };
constexpr MotorPins MOTOR_PINS[8] = {
    {37,36,35}, {47,21,12}, {17,18,8}, {9,10,11},
    {4,5,6}, {7,15,16}, {1,2,42}, {41,40,39}
};
