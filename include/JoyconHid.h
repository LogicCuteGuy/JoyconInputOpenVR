#pragma once

#include "JoyconTypes.h"

#include <mutex>

struct hid_device_;
using hid_device = struct hid_device_;

class JoyconHid
{
public:
    explicit JoyconHid(JoyconHand hand);
    ~JoyconHid();

    bool Connect();
    void Disconnect();
    bool Poll(JoyconRawState& outState);

private:
    bool SetupDevice();
    bool SendSubcommand(uint8_t command, const uint8_t* data, size_t len, bool waitReply);
    void ParseInputReport(const uint8_t* report, size_t len, JoyconRawState& outState) const;
    static bool IsLeftProduct(uint16_t pid);
    static bool IsRightProduct(uint16_t pid);

private:
    JoyconHand hand_;
    hid_device* device_ = nullptr;
    bool connected_ = false;
    uint8_t packetCounter_ = 0;
    mutable std::mutex mutex_;
};
