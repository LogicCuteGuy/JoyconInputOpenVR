#pragma once

#include "JoyconTypes.h"

#include <string>

class JoyconConfig
{
public:
    static DriverConfig LoadFromFile(const std::string& configPath);
    static DriverConfig Default();
};
