#include "JoyconHid.h"

#include <hidapi.h>

#include <array>
#include <cstring>

namespace
{
constexpr unsigned short kNintendoVendor = 0x057e;
constexpr std::array<unsigned short, 3> kLeftPids = {0x2006, 0x2009, 0x2017};
constexpr std::array<unsigned short, 3> kRightPids = {0x2007, 0x200e, 0x2018};
constexpr size_t kPacketSize = 49;
}

JoyconHid::JoyconHid(JoyconHand hand)
    : hand_(hand)
{
    hid_init();
}

JoyconHid::~JoyconHid()
{
    Disconnect();
}

bool JoyconHid::IsLeftProduct(uint16_t pid)
{
    for (auto candidate : kLeftPids)
    {
        if (pid == candidate)
        {
            return true;
        }
    }
    return false;
}

bool JoyconHid::IsRightProduct(uint16_t pid)
{
    for (auto candidate : kRightPids)
    {
        if (pid == candidate)
        {
            return true;
        }
    }
    return false;
}

bool JoyconHid::Connect()
{
    std::lock_guard<std::mutex> lock(mutex_);

    if (device_ != nullptr)
    {
        return true;
    }

    struct hid_device_info* list = hid_enumerate(kNintendoVendor, 0x0);
    struct hid_device_info* cursor = list;

    while (cursor != nullptr)
    {
        const bool isMatch = hand_ == JoyconHand::Left
                                 ? IsLeftProduct(cursor->product_id)
                                 : IsRightProduct(cursor->product_id);

        if (isMatch)
        {
            device_ = hid_open_path(cursor->path);
            if (device_ != nullptr)
            {
                break;
            }
        }

        cursor = cursor->next;
    }

    hid_free_enumeration(list);

    if (device_ == nullptr)
    {
        connected_ = false;
        return false;
    }

    hid_set_nonblocking(device_, 1);
    connected_ = SetupDevice();
    return connected_;
}

void JoyconHid::Disconnect()
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (device_ != nullptr)
    {
        hid_close(device_);
        device_ = nullptr;
    }
    connected_ = false;
}

bool JoyconHid::SendSubcommand(uint8_t command, const uint8_t* data, size_t len, bool waitReply)
{
    if (device_ == nullptr)
    {
        return false;
    }

    uint8_t out[kPacketSize] = {};
    out[0] = 0x01;
    out[1] = packetCounter_;
    packetCounter_ = static_cast<uint8_t>((packetCounter_ + 1) & 0x0F);

    out[2] = 0x00;
    out[3] = 0x01;
    out[4] = 0x40;
    out[5] = 0x40;
    out[6] = 0x00;
    out[7] = 0x01;
    out[8] = 0x40;
    out[9] = 0x40;
    out[10] = command;

    if (len > 0 && data != nullptr)
    {
        std::memcpy(&out[11], data, len);
    }

    const int written = hid_write(device_, out, sizeof(out));
    if (written < 0)
    {
        return false;
    }

    if (!waitReply)
    {
        return true;
    }

    uint8_t in[kPacketSize] = {};
    const int read = hid_read_timeout(device_, in, sizeof(in), 50);
    return read > 0;
}

bool JoyconHid::SetupDevice()
{
    uint8_t mode = 0x30;
    if (!SendSubcommand(0x03, &mode, 1, true))
    {
        return false;
    }

    uint8_t lights = hand_ == JoyconHand::Left ? 0x01 : 0x02;
    SendSubcommand(0x30, &lights, 1, false);
    return true;
}

void JoyconHid::ParseInputReport(const uint8_t* report, size_t len, JoyconRawState& outState) const
{
    if (len < 12)
    {
        return;
    }

    if (!(report[0] == 0x30 || report[0] == 0x21))
    {
        return;
    }

    const uint8_t right = report[3];
    const uint8_t shared = report[4];
    const uint8_t left = report[5];

    outState.y = (right & 0x01) != 0;
    outState.x = (right & 0x02) != 0;
    outState.b = (right & 0x04) != 0;
    outState.a = (right & 0x08) != 0;
    outState.sr = (right & 0x10) != 0;
    outState.sl = (right & 0x20) != 0;
    outState.r = (right & 0x40) != 0;
    outState.zr = (right & 0x80) != 0;

    outState.minus = (shared & 0x01) != 0;
    outState.plus = (shared & 0x02) != 0;
    outState.stick = (shared & 0x04) != 0;
    outState.home = (shared & 0x10) != 0;
    outState.capture = (shared & 0x20) != 0;

    outState.down = (left & 0x01) != 0;
    outState.up = (left & 0x02) != 0;
    outState.right = (left & 0x04) != 0;
    outState.left = (left & 0x08) != 0;
    outState.sr = outState.sr || (left & 0x10) != 0;
    outState.sl = outState.sl || (left & 0x20) != 0;
    outState.l = (left & 0x40) != 0;
    outState.zl = (left & 0x80) != 0;

    uint8_t a = 0;
    uint8_t b = 0;
    uint8_t c = 0;

    if (hand_ == JoyconHand::Left)
    {
        a = report[6];
        b = report[7];
        c = report[8];
    }
    else
    {
        a = report[9];
        b = report[10];
        c = report[11];
    }

    outState.rawStickX = static_cast<uint16_t>(a | ((b & 0x0F) << 8));
    outState.rawStickY = static_cast<uint16_t>((b >> 4) | (c << 4));
}

bool JoyconHid::Poll(JoyconRawState& outState)
{
    std::lock_guard<std::mutex> lock(mutex_);

    if (device_ == nullptr)
    {
        outState.connected = false;
        return false;
    }

    uint8_t in[kPacketSize] = {};
    bool gotSample = false;

    for (;;)
    {
        const int read = hid_read_timeout(device_, in, sizeof(in), 1);
        if (read < 0)
        {
            hid_close(device_);
            device_ = nullptr;
            connected_ = false;
            outState.connected = false;
            return false;
        }

        if (read == 0)
        {
            break;
        }

        ParseInputReport(in, static_cast<size_t>(read), outState);
        gotSample = true;
    }

    outState.connected = connected_;
    return connected_;
}
