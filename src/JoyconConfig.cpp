#include "JoyconConfig.h"

#include <fstream>
#include <nlohmann/json.hpp>

using json = nlohmann::json;

namespace
{
VrBooleanAction ParseAction(const std::string& value)
{
    if (value == "unused" || value == "none" || value == "unuse") return VrBooleanAction::Unused;
    if (value == "system") return VrBooleanAction::System;
    if (value == "menu") return VrBooleanAction::Menu;
    if (value == "a") return VrBooleanAction::A;
    if (value == "b") return VrBooleanAction::B;
    if (value == "x") return VrBooleanAction::X;
    if (value == "y") return VrBooleanAction::Y;
    if (value == "grip") return VrBooleanAction::Grip;
    if (value == "trigger_click") return VrBooleanAction::TriggerClick;
    if (value == "thumbstick_click") return VrBooleanAction::ThumbstickClick;
    return VrBooleanAction::Unused;
}

void ApplyHandConfig(const json& handJson, HandConfig& hand)
{
    if (!handJson.is_object())
    {
        return;
    }

    hand.invertX = handJson.value("invert_x", false);
    hand.invertY = handJson.value("invert_y", false);
    hand.analogDeadzoneNormalized = handJson.value("analog_deadzone", 0.08f);

    const auto bindingIt = handJson.find("button_bindings");
    if (bindingIt == handJson.end() || !bindingIt->is_object())
    {
        return;
    }

    hand.buttonBindings.clear();
    for (auto it = bindingIt->begin(); it != bindingIt->end(); ++it)
    {
        if (!it.value().is_string())
        {
            continue;
        }
        hand.buttonBindings[it.key()] = ParseAction(it.value().get<std::string>());
    }
}

} // namespace

DriverConfig JoyconConfig::Default()
{
    DriverConfig config;
    config.joyConCalPath = "config/joyconcal.json";

    config.left.buttonBindings = {
        {"minus", VrBooleanAction::System},
        {"capture", VrBooleanAction::Menu},
        {"zl", VrBooleanAction::TriggerClick},
        {"l", VrBooleanAction::Grip},
        {"stick", VrBooleanAction::ThumbstickClick},
        {"up", VrBooleanAction::Y},
        {"down", VrBooleanAction::A},
        {"left", VrBooleanAction::X},
        {"right", VrBooleanAction::B},
        {"sl", VrBooleanAction::Unused},
        {"sr", VrBooleanAction::Unused},
    };

    config.right.buttonBindings = {
        {"plus", VrBooleanAction::System},
        {"home", VrBooleanAction::Menu},
        {"zr", VrBooleanAction::TriggerClick},
        {"r", VrBooleanAction::Grip},
        {"stick", VrBooleanAction::ThumbstickClick},
        {"x", VrBooleanAction::Y},
        {"b", VrBooleanAction::A},
        {"y", VrBooleanAction::X},
        {"a", VrBooleanAction::B},
        {"sl", VrBooleanAction::Unused},
        {"sr", VrBooleanAction::Unused},
    };

    return config;
}

DriverConfig JoyconConfig::LoadFromFile(const std::string& configPath)
{
    DriverConfig config = Default();

    std::ifstream in(configPath);
    if (!in.good())
    {
        return config;
    }

    json j;
    in >> j;

    config.joyConCalPath = j.value("joyconcal_path", config.joyConCalPath);

    const auto handsIt = j.find("hands");
    if (handsIt != j.end() && handsIt->is_object())
    {
        ApplyHandConfig((*handsIt).value("left", json::object()), config.left);
        ApplyHandConfig((*handsIt).value("right", json::object()), config.right);
    }

    return config;
}
