#include "JoyconCalibration.h"
#include "JoyconConfig.h"
#include "JoyconHid.h"
#include "JoyconTypes.h"

#include <openvr_driver.h>

#include <array>
#include <cstring>
#include <memory>
#include <string>
#include <unordered_map>

namespace
{
const char* kTrackingSystemName = "lighthouse";
const char* kManufacturerName = "Valve";

vr::EVRInitError g_lastInitError = vr::VRInitError_None;

void DriverLog(const std::string& message)
{
    if (vr::VRDriverLog())
    {
        vr::VRDriverLog()->Log((std::string("[joyconinput] ") + message).c_str());
    }
}

const char* GetModelNumber(JoyconHand hand)
{
    return hand == JoyconHand::Left ? "Knuckles Left" : "Knuckles Right";
}

const char* GetRenderModel(JoyconHand hand)
{
    return hand == JoyconHand::Left
        ? "{indexcontroller}valve_controller_knu_1_0_left"
        : "{indexcontroller}valve_controller_knu_1_0_right";
}

const char* GetControllerType(JoyconHand hand)
{
    return hand == JoyconHand::Left ? "joycon_left" : "joycon_right";
}

const char* GetInputProfilePath(JoyconHand hand)
{
    return hand == JoyconHand::Left
        ? "{joyconinput}/input/joycon_left_profile.json"
        : "{joyconinput}/input/joycon_right_profile.json";
}

struct RuntimeState
{
    DriverConfig config;
    AnalogCalibration leftCalibration;
    AnalogCalibration rightCalibration;
    JoyconHid leftHid{JoyconHand::Left};
    JoyconHid rightHid{JoyconHand::Right};
    JoyconRawState leftRaw;
    JoyconRawState rightRaw;
};

class JoyconControllerDevice : public vr::ITrackedDeviceServerDriver
{
public:
    JoyconControllerDevice(JoyconHand hand, RuntimeState& runtime)
        : hand_(hand), runtime_(runtime)
    {
    }

    vr::EVRInitError Activate(uint32_t objectId) override
    {
        objectId_ = objectId;
        propertyContainer_ = vr::VRProperties()->TrackedDeviceToPropertyContainer(objectId_);

        vr::VRProperties()->SetStringProperty(propertyContainer_, vr::Prop_ModelNumber_String, GetModelNumber(hand_));
        vr::VRProperties()->SetStringProperty(propertyContainer_, vr::Prop_RenderModelName_String, GetRenderModel(hand_));
        vr::VRProperties()->SetStringProperty(propertyContainer_, vr::Prop_InputProfilePath_String, GetInputProfilePath(hand_));
        vr::VRProperties()->SetStringProperty(propertyContainer_, vr::Prop_SerialNumber_String, hand_ == JoyconHand::Left ? "JoyCon-L" : "JoyCon-R");
        vr::VRProperties()->SetStringProperty(propertyContainer_, vr::Prop_TrackingSystemName_String, kTrackingSystemName);
        vr::VRProperties()->SetStringProperty(propertyContainer_, vr::Prop_ManufacturerName_String, kManufacturerName);
        vr::VRProperties()->SetStringProperty(propertyContainer_, vr::Prop_ControllerType_String, GetControllerType(hand_));
        vr::VRProperties()->SetStringProperty(
            propertyContainer_,
            vr::Prop_RegisteredDeviceType_String,
            hand_ == JoyconHand::Left ? "valve/index_controllerLHR-JOYCON-L" : "valve/index_controllerLHR-JOYCON-R");
        vr::VRProperties()->SetInt32Property(
            propertyContainer_,
            vr::Prop_ControllerRoleHint_Int32,
            hand_ == JoyconHand::Left ? vr::TrackedControllerRole_LeftHand : vr::TrackedControllerRole_RightHand);
        vr::VRProperties()->SetInt32Property(
            propertyContainer_,
            vr::Prop_ControllerHandSelectionPriority_Int32,
            100);

        CreateInputComponents();
        return vr::VRInitError_None;
    }

    void Deactivate() override
    {
        objectId_ = vr::k_unTrackedDeviceIndexInvalid;
        propertyContainer_ = vr::k_ulInvalidPropertyContainer;
    }

    void EnterStandby() override {}

    void* GetComponent(const char* pchComponentNameAndVersion) override
    {
        (void)pchComponentNameAndVersion;
        return nullptr;
    }

    void DebugRequest(const char* pchRequest, char* pchResponseBuffer, uint32_t unResponseBufferSize) override
    {
        (void)pchRequest;
        if (unResponseBufferSize > 0)
        {
            pchResponseBuffer[0] = '\0';
        }
    }

    vr::DriverPose_t GetPose() override
    {
        vr::DriverPose_t pose{};
        pose.poseIsValid = true;
        pose.result = vr::TrackingResult_Running_OK;
        pose.deviceIsConnected = true;
        pose.qWorldFromDriverRotation.w = 1.0;
        pose.qDriverFromHeadRotation.w = 1.0;
        pose.qRotation.w = 1.0;

        pose.vecPosition[0] = hand_ == JoyconHand::Left ? -0.20 : 0.20;
        pose.vecPosition[1] = -0.25;
        pose.vecPosition[2] = -0.45;

        return pose;
    }

    void Update()
    {
        if (objectId_ == vr::k_unTrackedDeviceIndexInvalid)
        {
            return;
        }

        JoyconRawState& state = hand_ == JoyconHand::Left ? runtime_.leftRaw : runtime_.rightRaw;
        const HandConfig& cfg = hand_ == JoyconHand::Left ? runtime_.config.left : runtime_.config.right;
        const AnalogCalibration& cal = hand_ == JoyconHand::Left ? runtime_.leftCalibration : runtime_.rightCalibration;

        const auto calibrated = JoyconCalibration::Apply(
            cal,
            state.rawStickX,
            state.rawStickY,
            cfg.invertX,
            cfg.invertY,
            cfg.analogDeadzoneNormalized);

        state.normStickX = calibrated[0];
        state.normStickY = calibrated[1];

        for (const auto& raw : rawButtonHandles_)
        {
            vr::VRDriverInput()->UpdateBooleanComponent(raw.second, ReadButtonValue(state, raw.first), 0.0);
        }

        for (const auto& kvp : cfg.buttonBindings)
        {
            if (kvp.second == VrBooleanAction::Unused)
            {
                continue;
            }

            const bool pressed = ReadButtonValue(state, kvp.first);
            auto handleIt = actionHandles_.find(kvp.second);
            if (handleIt != actionHandles_.end())
            {
                vr::VRDriverInput()->UpdateBooleanComponent(handleIt->second, pressed, 0.0);
            }
        }

        const bool triggerPressed = hand_ == JoyconHand::Left ? state.zl : state.zr;
        vr::VRDriverInput()->UpdateScalarComponent(
            triggerValueHandle_,
            triggerPressed ? 1.0f : 0.0f,
            0.0);

        vr::VRDriverInput()->UpdateScalarComponent(thumbXHandle_, state.normStickX, 0.0);
        vr::VRDriverInput()->UpdateScalarComponent(thumbYHandle_, state.normStickY, 0.0);

        vr::VRServerDriverHost()->TrackedDevicePoseUpdated(objectId_, GetPose(), sizeof(vr::DriverPose_t));
    }

private:
    bool ReadButtonValue(const JoyconRawState& state, const std::string& buttonName) const
    {
        if (buttonName == "minus") return state.minus;
        if (buttonName == "plus") return state.plus;
        if (buttonName == "capture") return state.capture;
        if (buttonName == "home") return state.home;
        if (buttonName == "a") return state.a;
        if (buttonName == "b") return state.b;
        if (buttonName == "x") return state.x;
        if (buttonName == "y") return state.y;
        if (buttonName == "left") return state.left;
        if (buttonName == "right") return state.right;
        if (buttonName == "up") return state.up;
        if (buttonName == "down") return state.down;
        if (buttonName == "l") return state.l;
        if (buttonName == "r") return state.r;
        if (buttonName == "zl") return state.zl;
        if (buttonName == "zr") return state.zr;
        if (buttonName == "sl") return state.sl;
        if (buttonName == "sr") return state.sr;
        if (buttonName == "stick") return state.stick;
        return false;
    }

    void CreateInputComponents()
    {
        vr::VRInputComponentHandle_t handle = 0;

        vr::VRDriverInput()->CreateBooleanComponent(propertyContainer_, "/input/system/click", &handle);
        actionHandles_[VrBooleanAction::System] = handle;
        vr::VRDriverInput()->CreateBooleanComponent(propertyContainer_, "/input/application_menu/click", &handle);
        actionHandles_[VrBooleanAction::Menu] = handle;
        vr::VRDriverInput()->CreateBooleanComponent(propertyContainer_, "/input/a/click", &handle);
        actionHandles_[VrBooleanAction::A] = handle;
        vr::VRDriverInput()->CreateBooleanComponent(propertyContainer_, "/input/b/click", &handle);
        actionHandles_[VrBooleanAction::B] = handle;
        vr::VRDriverInput()->CreateBooleanComponent(propertyContainer_, "/input/x/click", &handle);
        actionHandles_[VrBooleanAction::X] = handle;
        vr::VRDriverInput()->CreateBooleanComponent(propertyContainer_, "/input/y/click", &handle);
        actionHandles_[VrBooleanAction::Y] = handle;
        vr::VRDriverInput()->CreateBooleanComponent(propertyContainer_, "/input/grip/click", &handle);
        actionHandles_[VrBooleanAction::Grip] = handle;
        vr::VRDriverInput()->CreateBooleanComponent(propertyContainer_, "/input/trigger/click", &handle);
        actionHandles_[VrBooleanAction::TriggerClick] = handle;
        vr::VRDriverInput()->CreateBooleanComponent(propertyContainer_, "/input/thumbstick/click", &handle);
        actionHandles_[VrBooleanAction::ThumbstickClick] = handle;

        const auto createRaw = [this](const char* path, const char* name)
        {
            vr::VRInputComponentHandle_t rawHandle = 0;
            vr::VRDriverInput()->CreateBooleanComponent(propertyContainer_, path, &rawHandle);
            rawButtonHandles_[name] = rawHandle;
        };

        createRaw("/input/joycon_minus/click", "minus");
        createRaw("/input/joycon_plus/click", "plus");
        createRaw("/input/joycon_capture/click", "capture");
        createRaw("/input/joycon_home/click", "home");
        createRaw("/input/joycon_up/click", "up");
        createRaw("/input/joycon_down/click", "down");
        createRaw("/input/joycon_left/click", "left");
        createRaw("/input/joycon_right/click", "right");
        createRaw("/input/joycon_l/click", "l");
        createRaw("/input/joycon_r/click", "r");
        createRaw("/input/joycon_zl/click", "zl");
        createRaw("/input/joycon_zr/click", "zr");
        createRaw("/input/joycon_sl/click", "sl");
        createRaw("/input/joycon_sr/click", "sr");
        createRaw("/input/joycon_a/click", "a");
        createRaw("/input/joycon_b/click", "b");
        createRaw("/input/joycon_x/click", "x");
        createRaw("/input/joycon_y/click", "y");
        createRaw("/input/joycon_stick/click", "stick");

        vr::VRDriverInput()->CreateScalarComponent(
            propertyContainer_,
            "/input/trigger/value",
            &triggerValueHandle_,
            vr::VRScalarType_Absolute,
            vr::VRScalarUnits_NormalizedOneSided);

        vr::VRDriverInput()->CreateScalarComponent(
            propertyContainer_,
            "/input/thumbstick/x",
            &thumbXHandle_,
            vr::VRScalarType_Absolute,
            vr::VRScalarUnits_NormalizedTwoSided);

        vr::VRDriverInput()->CreateScalarComponent(
            propertyContainer_,
            "/input/thumbstick/y",
            &thumbYHandle_,
            vr::VRScalarType_Absolute,
            vr::VRScalarUnits_NormalizedTwoSided);
    }

private:
    JoyconHand hand_;
    RuntimeState& runtime_;
    uint32_t objectId_ = vr::k_unTrackedDeviceIndexInvalid;
    vr::PropertyContainerHandle_t propertyContainer_ = vr::k_ulInvalidPropertyContainer;
    std::unordered_map<VrBooleanAction, vr::VRInputComponentHandle_t> actionHandles_;
    std::unordered_map<std::string, vr::VRInputComponentHandle_t> rawButtonHandles_;
    vr::VRInputComponentHandle_t triggerValueHandle_ = 0;
    vr::VRInputComponentHandle_t thumbXHandle_ = 0;
    vr::VRInputComponentHandle_t thumbYHandle_ = 0;
};

class JoyconServerDriverProvider : public vr::IServerTrackedDeviceProvider
{
public:
    vr::EVRInitError Init(vr::IVRDriverContext* pDriverContext) override
    {
        VR_INIT_SERVER_DRIVER_CONTEXT(pDriverContext);

        std::string configPath = "config/config.json";
        runtime_.config = JoyconConfig::LoadFromFile(configPath);

        runtime_.leftCalibration = AnalogCalibration{};
        runtime_.rightCalibration = AnalogCalibration{};

        if (!runtime_.config.joyConCalPath.empty())
        {
            if (auto left = JoyconCalibration::LoadFromJoyConCalJson(runtime_.config.joyConCalPath, JoyconHand::Left))
            {
                runtime_.leftCalibration = *left;
            }
            if (auto right = JoyconCalibration::LoadFromJoyConCalJson(runtime_.config.joyConCalPath, JoyconHand::Right))
            {
                runtime_.rightCalibration = *right;
            }
        }

        runtime_.leftHid.Connect();
        runtime_.rightHid.Connect();

        left_ = std::make_unique<JoyconControllerDevice>(JoyconHand::Left, runtime_);
        right_ = std::make_unique<JoyconControllerDevice>(JoyconHand::Right, runtime_);

        vr::VRServerDriverHost()->TrackedDeviceAdded("JoyCon-L", vr::TrackedDeviceClass_Controller, left_.get());
        vr::VRServerDriverHost()->TrackedDeviceAdded("JoyCon-R", vr::TrackedDeviceClass_Controller, right_.get());

        DriverLog("Initialized");
        return vr::VRInitError_None;
    }

    void Cleanup() override
    {
        right_.reset();
        left_.reset();
        runtime_.leftHid.Disconnect();
        runtime_.rightHid.Disconnect();
        DriverLog("Cleanup complete");
    }

    const char* const* GetInterfaceVersions() override
    {
        return vr::k_InterfaceVersions;
    }

    void RunFrame() override
    {
        if (!runtime_.leftHid.Poll(runtime_.leftRaw) && !runtime_.leftRaw.connected)
        {
            runtime_.leftHid.Connect();
        }

        if (!runtime_.rightHid.Poll(runtime_.rightRaw) && !runtime_.rightRaw.connected)
        {
            runtime_.rightHid.Connect();
        }

        if (left_)
        {
            left_->Update();
        }
        if (right_)
        {
            right_->Update();
        }
    }

    bool ShouldBlockStandbyMode() override
    {
        return false;
    }

    void EnterStandby() override {}
    void LeaveStandby() override {}

private:
    RuntimeState runtime_;
    std::unique_ptr<JoyconControllerDevice> left_;
    std::unique_ptr<JoyconControllerDevice> right_;
};

JoyconServerDriverProvider g_serverProvider;

} // namespace

#if defined(_WIN32)
#define HMD_DLL_EXPORT extern "C" __declspec(dllexport)
#else
#define HMD_DLL_EXPORT extern "C"
#endif

HMD_DLL_EXPORT void* HmdDriverFactory(const char* pInterfaceName, int* pReturnCode)
{
    if (pReturnCode)
    {
        *pReturnCode = vr::VRInitError_Init_InterfaceNotFound;
    }

    if (0 == std::strcmp(vr::IServerTrackedDeviceProvider_Version, pInterfaceName))
    {
        if (pReturnCode)
        {
            *pReturnCode = vr::VRInitError_None;
        }
        return &g_serverProvider;
    }

    if (pReturnCode)
    {
        *pReturnCode = g_lastInitError;
    }
    return nullptr;
}
