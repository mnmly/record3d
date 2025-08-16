#include "include/record3d.h"
#include <iostream>
#include <mutex>
#include <memory>
#include <cstring>
#include <vector>

// Internal C++ wrapper class
class Record3DWrapperImpl {
public:
    Record3DWrapperImpl() : stream_(), connected_(false), userData_(nullptr) {
        // Set up callbacks for the underlying Record3D stream
        stream_.onNewFrame = [this](const Record3D::BufferRGB& rgbFrame,
                                   const Record3D::BufferDepth& depthFrame,
                                   const Record3D::BufferConfidence& confFrame,
                                   const Record3D::BufferMisc& miscData,
                                   uint32_t rgbWidth,
                                   uint32_t rgbHeight,
                                   uint32_t depthWidth,
                                   uint32_t depthHeight,
                                   uint32_t confWidth,
                                   uint32_t confHeight,
                                   Record3D::DeviceType deviceType,
                                   Record3D::IntrinsicMatrixCoeffs K,
                                   Record3D::CameraPose cameraPose) {
            handleNewFrame(rgbFrame, depthFrame, confFrame, miscData,
                          rgbWidth, rgbHeight, depthWidth, depthHeight,
                          confWidth, confHeight, deviceType, K, cameraPose);
        };

        stream_.onStreamStopped = [this]() {
            handleStreamStopped();
        };
    }

    ~Record3DWrapperImpl() {
        disconnect();
    }

    bool connectToDevice(const Record3DDevice& device) {
        std::lock_guard<std::mutex> lock(mutex_);
        
        Record3D::DeviceInfo deviceInfo;
        deviceInfo.productId = device.productId;
        deviceInfo.udid = std::string(device.udid);
        deviceInfo.handle = device.handle;
        
        bool success = stream_.ConnectToDevice(deviceInfo);
        if (success) {
            connected_ = true;
            currentDevice_ = device;
        }
        
        return success;
    }

    void disconnect() {
        // Call Disconnect without holding any mutex
        stream_.Disconnect();
        
        // Then update our state
        std::lock_guard<std::mutex> lock(mutex_);
        connected_ = false;
    }

    bool isConnected() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return connected_;
    }

    void setFrameCallback(Record3DFrameCallback callback, void* userData) {
        std::lock_guard<std::mutex> lock(mutex_);
        frameCallback_ = callback;
        userData_ = userData;
    }

    void setStreamStoppedCallback(Record3DStreamStoppedCallback callback, void* userData) {
        std::lock_guard<std::mutex> lock(mutex_);
        streamStoppedCallback_ = callback;
        userData_ = userData;
    }

    Record3DDeviceType getCurrentDeviceType() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return convertDeviceType(currentDeviceType_);
    }

    Record3DDevice getCurrentDevice() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return currentDevice_;
    }

private:
    void handleNewFrame(const Record3D::BufferRGB& rgbFrame,
                       const Record3D::BufferDepth& depthFrame,
                       const Record3D::BufferConfidence& confFrame,
                       const Record3D::BufferMisc& miscData,
                       uint32_t rgbWidth,
                       uint32_t rgbHeight,
                       uint32_t depthWidth,
                       uint32_t depthHeight,
                       uint32_t confWidth,
                       uint32_t confHeight,
                       Record3D::DeviceType deviceType,
                       Record3D::IntrinsicMatrixCoeffs K,
                       Record3D::CameraPose cameraPose) {
        
        currentDeviceType_ = deviceType;
        
        Record3DFrameCallback callback;
        void* userData;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            callback = frameCallback_;
            userData = userData_;
        }
        
        if (callback) {
            // Convert depth data from uint8_t buffer to float array
            const float* depthFloatData = reinterpret_cast<const float*>(depthFrame.data());
            
            Record3DFrameData frameData;
            frameData.rgbData = rgbFrame.data();
            frameData.rgbWidth = rgbWidth;
            frameData.rgbHeight = rgbHeight;
            
            frameData.depthData = depthFloatData;
            frameData.depthWidth = depthWidth;
            frameData.depthHeight = depthHeight;
            
            
            frameData.confidenceData = confFrame.data();
            frameData.confidenceWidth = confWidth;
            frameData.confidenceHeight = confHeight;
            
            frameData.deviceType = convertDeviceType(deviceType);
            frameData.intrinsics = convertIntrinsics(K);
            frameData.cameraPose = convertCameraPose(cameraPose);
            
            callback(&frameData, userData);
        }
    }

    void handleStreamStopped() {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            connected_ = false;
        }
        Record3DStreamStoppedCallback callback;
        void* userData;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            callback = streamStoppedCallback_;
            userData = userData_;
        }
        if (callback) {
            callback(userData);
        }

    }

    Record3DDeviceType convertDeviceType(Record3D::DeviceType deviceType) const {
        switch (deviceType) {
            case Record3D::R3D_DEVICE_TYPE__FACEID:
                return RECORD3D_DEVICE_TRUEDEPTH;
            case Record3D::R3D_DEVICE_TYPE__LIDAR:
                return RECORD3D_DEVICE_LIDAR;
            default:
                return RECORD3D_DEVICE_TRUEDEPTH;
        }
    }

    Record3DIntrinsics convertIntrinsics(const Record3D::IntrinsicMatrixCoeffs& K) const {
        Record3DIntrinsics intrinsics;
        intrinsics.fx = K.fx;
        intrinsics.fy = K.fy;
        intrinsics.tx = K.tx;
        intrinsics.ty = K.ty;
        return intrinsics;
    }

    Record3DCameraPose convertCameraPose(const Record3D::CameraPose& pose) const {
        Record3DCameraPose cameraPose;
        cameraPose.qx = pose.qx;
        cameraPose.qy = pose.qy;
        cameraPose.qz = pose.qz;
        cameraPose.qw = pose.qw;
        cameraPose.tx = pose.tx;
        cameraPose.ty = pose.ty;
        cameraPose.tz = pose.tz;
        return cameraPose;
    }

    Record3D::Record3DStream stream_;
    mutable std::mutex mutex_;
    bool connected_;
    Record3DDevice currentDevice_{};
    Record3D::DeviceType currentDeviceType_{Record3D::R3D_DEVICE_TYPE__FACEID};
    void* userData_;
    
    Record3DFrameCallback frameCallback_{nullptr};
    Record3DStreamStoppedCallback streamStoppedCallback_{nullptr};
};

// Opaque pointer structure for C interface
struct Record3DWrapper {
    std::unique_ptr<Record3DWrapperImpl> impl;
    
    Record3DWrapper() : impl(std::make_unique<Record3DWrapperImpl>()) {}
};

// // C interface implementations
// extern "C" {

Record3DWrapper* record3d_create(void) {
    try {
        return new Record3DWrapper();
    } catch (...) {
        return nullptr;
    }
}

void record3d_destroy(Record3DWrapper* wrapper) {
    delete wrapper;
}

int record3d_get_connected_devices(Record3DDevice* devices, int maxDevices) {
    if (!devices || maxDevices <= 0) {
        return 0;
    }
    
    try {
        auto nativeDevices = Record3D::Record3DStream::GetConnectedDevices();
        int numDevices = std::min(static_cast<int>(nativeDevices.size()), maxDevices);
        
        for (int i = 0; i < numDevices; i++) {
            devices[i].productId = nativeDevices[i].productId;
            devices[i].handle = nativeDevices[i].handle;
            
            // Copy UDID string safely
            size_t udidLength = std::min(nativeDevices[i].udid.length(), sizeof(devices[i].udid) - 1);
            std::memcpy(devices[i].udid, nativeDevices[i].udid.c_str(), udidLength);
            devices[i].udid[udidLength] = '\0';
        }
        
        return numDevices;
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << std::endl;
        return 0;
    }
}

bool record3d_connect_to_device(Record3DWrapper* wrapper, const Record3DDevice* device) {
    if (!wrapper || !device) {
        return false;
    }
    
    try {
        return wrapper->impl->connectToDevice(*device);
    } catch (...) {
        return false;
    }
}

bool record3d_connect_to_first_device(Record3DWrapper* wrapper) {
    if (!wrapper) {
        return false;
    }
    
    try {
        Record3DDevice devices[1];
        int numDevices = record3d_get_connected_devices(devices, 1);
        
        if (numDevices == 0) {
            std::cerr << "No iOS devices found. Ensure you have connected your iDevice via USB to this computer." << std::endl;
            return false;
        }
        
        std::cout << "Found " << numDevices << " iOS device(s):" << std::endl;
        std::cout << "\tDevice ID: " << devices[0].productId
                  << "\n\tUDID: " << devices[0].udid << "\n" << std::endl;
        
        std::cout << "Trying to connect to device with ID " << devices[0].productId << "." << std::endl;
        
        bool connected = wrapper->impl->connectToDevice(devices[0]);
        if (connected) {
            std::cout << "Connected and starting to stream. Enable USB streaming in the Record3D iOS app (https://record3d.app/) in case you don't see RGBD stream." << std::endl;
        } else {
            std::cerr << "Could not connect to iDevice. Make sure you have opened the Record3D iOS app (https://record3d.app/)." << std::endl;
        }
        
        return connected;
    } catch (...) {
        return false;
    }
}

void record3d_disconnect(Record3DWrapper* wrapper) {
    if (wrapper) {
        wrapper->impl->disconnect();
    }
}

bool record3d_is_connected(Record3DWrapper* wrapper) {
    if (!wrapper) {
        return false;
    }
    
    try {
        return wrapper->impl->isConnected();
    } catch (...) {
        return false;
    }
}

void record3d_set_frame_callback(Record3DWrapper* wrapper, Record3DFrameCallback callback, void* userData) {
    if (wrapper) {
        wrapper->impl->setFrameCallback(callback, userData);
    }
}

void record3d_set_stream_stopped_callback(Record3DWrapper* wrapper, Record3DStreamStoppedCallback callback, void* userData) {
    if (wrapper) {
        wrapper->impl->setStreamStoppedCallback(callback, userData);
    }
}

Record3DDeviceType record3d_get_current_device_type(Record3DWrapper* wrapper) {
    if (!wrapper) {
        return RECORD3D_DEVICE_TRUEDEPTH;
    }
    
    try {
        return wrapper->impl->getCurrentDeviceType();
    } catch (...) {
        return RECORD3D_DEVICE_TRUEDEPTH;
    }
}

bool record3d_get_current_device(Record3DWrapper* wrapper, Record3DDevice* device) {
    if (!wrapper || !device) {
        return false;
    }
    
    try {
        *device = wrapper->impl->getCurrentDevice();
        return true;
    } catch (...) {
        return false;
    }
}

bool record3d_is_truedepth_camera(Record3DDeviceType deviceType) {
    return deviceType == RECORD3D_DEVICE_TRUEDEPTH;
}

bool record3d_is_lidar_camera(Record3DDeviceType deviceType) {
    return deviceType == RECORD3D_DEVICE_LIDAR;
}

int record3d_device_type_to_string(Record3DDeviceType deviceType, char* buffer, int bufferSize) {
    if (!buffer || bufferSize <= 0) {
        return 0;
    }
    
    const char* typeString;
    switch (deviceType) {
        case RECORD3D_DEVICE_TRUEDEPTH:
            typeString = "TrueDepth";
            break;
        case RECORD3D_DEVICE_LIDAR:
            typeString = "LiDAR";
            break;
        default:
            typeString = "Unknown";
            break;
    }
    
    size_t length = std::strlen(typeString);
    size_t copyLength = std::min(length, static_cast<size_t>(bufferSize - 1));
    
    std::memcpy(buffer, typeString, copyLength);
    buffer[copyLength] = '\0';
    
    return static_cast<int>(copyLength);
}

// } // extern "C"
