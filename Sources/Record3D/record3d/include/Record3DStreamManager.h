#pragma once

#include "Record3DStream.h"
#include "Record3DStructs.h"
#include <functional>
#include <vector>
#include <memory>
#include <mutex>

namespace Record3D {
    
    // Swift-friendly frame data structure using the existing Record3D types
    struct FrameData {
        // RGB data
        const uint8_t* rgbData;
        uint32_t rgbWidth;
        uint32_t rgbHeight;
        
        // Depth data (as float array)
        const float* depthData;
        uint32_t depthWidth;
        uint32_t depthHeight;
        
        // Confidence data (optional)
        const uint8_t* confidenceData;
        uint32_t confidenceWidth;
        uint32_t confidenceHeight;
        
        // Camera information using existing Record3D structures
        Record3D::DeviceType deviceType;
        Record3D::IntrinsicMatrixCoeffs intrinsics;
        Record3D::CameraPose cameraPose;
        
        // Default constructor
        FrameData() = default;
        
        // Copy constructor
        FrameData(const FrameData& other) = default;
        
        // Copy assignment
        FrameData& operator=(const FrameData& other) = default;
        
        // Move constructor
        FrameData(FrameData&& other) noexcept = default;
        
        // Move assignment
        FrameData& operator=(FrameData&& other) noexcept = default;
        
        // Destructor
        ~FrameData() = default;
        
        // Convenience methods
        bool hasConfidenceData() const { 
            return confidenceData != nullptr && confidenceWidth > 0 && confidenceHeight > 0; 
        }
        
        bool isTrueDepthDevice() const { 
            return deviceType == Record3D::R3D_DEVICE_TYPE__FACEID;
        }
        
        bool isLiDARDevice() const { 
            return deviceType == Record3D::R3D_DEVICE_TYPE__LIDAR;
        }
    };
    
    // Swift-friendly callback types using std::function
    using FrameCallbackFn = std::function<void(const FrameData& frameData)>;
    using StreamStoppedCallbackFn = std::function<void()>;

    typedef void (*FrameCallback)(const FrameData* frameData, void* context);
    typedef void (*StreamStoppedCallback)(void* context);
    
    // Main streaming class - designed to be Swift-compatible
    class StreamManager {
    public:
        // Default constructor
        StreamManager();
        
        // Explicitly delete copy constructor and assignment to prevent accidental copies
        StreamManager(const StreamManager&) = delete;
        StreamManager& operator=(const StreamManager&) = delete;
        
        // Move constructor and assignment
        StreamManager(StreamManager&& other) noexcept;
        StreamManager& operator=(StreamManager&& other) noexcept;
        
        // Destructor
        ~StreamManager();
        
        // Device management
        static std::vector<Record3D::DeviceInfo> getConnectedDevices();
        
        // Connection management
        bool connectToDevice(const Record3D::DeviceInfo& device);
        bool connectToFirstDevice();
        void disconnect();
        bool isConnected() const;
        
        // Callback management
        void setFrameCallback(FrameCallbackFn callback);
        void setStreamStoppedCallback(StreamStoppedCallbackFn callback);
        
        // Device info
        Record3D::DeviceType getCurrentDeviceType() const;
        Record3D::DeviceInfo getCurrentDevice() const;
        
        // Utility methods for device types
        static bool isTrueDepthDevice(Record3D::DeviceType deviceType);
        static bool isLiDARDevice(Record3D::DeviceType deviceType);
        static std::string deviceTypeToString(Record3D::DeviceType deviceType);
        
    private:
        void setupNativeCallbacks();
        
        std::unique_ptr<Record3D::Record3DStream> stream_;
        mutable std::mutex mutex_;
        bool connected_;
        Record3D::DeviceInfo currentDevice_;
        Record3D::DeviceType currentDeviceType_;
        
        FrameCallbackFn frameCallback_;
        StreamStoppedCallbackFn streamStoppedCallback_;
    };
    
    // Swift-friendly wrapper class that uses reference semantics
    // This class is designed specifically for Swift interoperability
    class StreamManagerRef {
    public:
        // Constructor
        StreamManagerRef();
        
        // Copy constructor - shares the same underlying manager
        StreamManagerRef(const StreamManagerRef& other);
        
        // Copy assignment - shares the same underlying manager
        StreamManagerRef& operator=(const StreamManagerRef& other);
        
        // Destructor
        ~StreamManagerRef() = default;
        
        // Device management
        static std::vector<Record3D::DeviceInfo> getConnectedDevices();
        
        // Connection management
        bool connectToDevice(const Record3D::DeviceInfo& device) const;
        bool connectToFirstDevice() const;
        void disconnect() const;
        bool isConnected() const;
        
        // Callback management
        void setFrameCallback(FrameCallback callback, void* context) const;
        void setStreamStoppedCallback(StreamStoppedCallback callback, void* context) const;
        
        // Device info
        Record3D::DeviceType getCurrentDeviceType() const;
        Record3D::DeviceInfo getCurrentDevice() const;
        
        // Utility methods for device types
        static bool isTrueDepthDevice(Record3D::DeviceType deviceType);
        static bool isLiDARDevice(Record3D::DeviceType deviceType);
        static std::string deviceTypeToString(Record3D::DeviceType deviceType);
        
    private:
        std::shared_ptr<StreamManager> manager_;
    };
    
} // namespace Record3D
