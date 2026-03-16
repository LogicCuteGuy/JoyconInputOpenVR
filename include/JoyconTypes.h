#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <unordered_map>

enum class JoyconHand
{
    Left,
    Right,
};

enum class VrBooleanAction
{
    Unused,
    System,
    Menu,
    A,
    B,
    X,
    Y,
    Grip,
    TriggerClick,
    ThumbstickClick,
};

struct JoyconRawState
{
    bool connected = false;

    bool minus = false;
    bool plus = false;
    bool capture = false;
    bool home = false;

    bool y = false;
    bool x = false;
    bool b = false;
    bool a = false;

    bool left = false;
    bool right = false;
    bool up = false;
    bool down = false;

    bool l = false;
    bool r = false;
    bool zl = false;
    bool zr = false;

    bool sl = false;
    bool sr = false;
    bool stick = false;

    uint16_t rawStickX = 0;
    uint16_t rawStickY = 0;

    float normStickX = 0.0f;
    float normStickY = 0.0f;
};

struct AnalogCalibration
{
    uint16_t xMin = 1200;
    uint16_t xCenter = 2048;
    uint16_t xMax = 2900;

    uint16_t yMin = 1200;
    uint16_t yCenter = 2048;
    uint16_t yMax = 2900;

    uint16_t deadZone = 120;
};

struct HandConfig
{
    std::unordered_map<std::string, VrBooleanAction> buttonBindings;
    bool invertX = false;
    bool invertY = false;
    float analogDeadzoneNormalized = 0.08f;
};

struct DriverConfig
{
    std::string joyConCalPath;
    HandConfig left;
    HandConfig right;
};
