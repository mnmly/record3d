#include "Record3DStreamManager.h"
#include <iostream>

namespace Record3D {
    
    // StreamManager implementation
    StreamManager::StreamManager() 
        : stream_(std::make_unique<Record3D::Record3DStream>())
        , connected_(false)
        , currentDeviceType_(Record3D::R3D_DEVICE_TYPE__FACEID) {
        setupNativeCallbacks();
    }
    
    StreamManager::StreamManager(StreamManager&& other) noexcept
        : stream_(std::move(other.stream_))
        , mutex_()
        , connected_(other.connected_)
        , currentDevice_(std::move(other.currentDevice_))
        , currentDeviceType_(other.currentDeviceType_)
        , frameCallback_(std::move(other.frameCallback_))
        , streamStoppedCallback_(std::move(other.streamStoppedCallback_)) {
        
        // Set up callbacks for the moved stream
        if (stream_) {
            setupNativeCallbacks();
        }
        
        // Reset the other object
        other.connected_ = false;
        other.currentDeviceType_ = Record3D::R3D_DEVICE_TYPE__FACEID;
    }
    
    StreamManager& StreamManager::operator=(StreamManager&& other) noexcept {
        if (this != &other) {
            // Disconnect current stream
            if (stream_) {
                stream_->Disconnect();
            }
            
            // Move data
            stream_ = std::move(other.stream_);
            connected_ = other.connected_;
            currentDevice_ = std::move(other.currentDevice_);
            currentDeviceType_ = other.currentDeviceType_;
            frameCallback_ = std::move(other.frameCallback_);
            streamStoppedCallback_ = std::move(other.streamStoppedCallback_);
            
            // Set up callbacks for the moved stream
            if (stream_) {
                setupNativeCallbacks();
            }
            
            // Reset the other object
            other.connected_ = false;
            other.currentDeviceType_ = Record3D::R3D_DEVICE_TYPE__FACEID;
        }
        return *this;
    }
    
    StreamManager::~StreamManager() {
        disconnect();
    }
    
    std::vector<Record3D::DeviceInfo> StreamManager::getConnectedDevices() {
        return Record3D::Record3DStream::GetConnectedDevices();
    }
    
    bool StreamManager::connectToDevice(const Record3D::DeviceInfo& device) {
        std::lock_guard<std::mutex> lock(mutex_);
        
        if (connected_) {
            return false; // Already connected
        }
        
        bool success = stream_->ConnectToDevice(device);
        
        if (success) {
            connected_ = true;
            currentDevice_ = device;
        }
        
        return success;
    }
    
    bool StreamManager::connectToFirstDevice() {
        auto devices = getConnectedDevices();
        
        if (devices.empty()) {
            std::cerr << "No iOS devices found. Ensure you have connected your iDevice via USB to this computer." << std::endl;
            return false;
        }
        
        std::cout << "Found " << devices.size() << " iOS device(s):" << std::endl;
        std::cout << "\tDevice ID: " << devices[0].productId
                  << "\n\tUDID: " << devices[0].udid << "\n" << std::endl;
        
        std::cout << "Trying to connect to device with ID " << devices[0].productId << "." << std::endl;
        
        bool connected = connectToDevice(devices[0]);
        if (connected) {
            std::cout << "Connected and starting to stream. Enable USB streaming in the Record3D iOS app." << std::endl;
        } else {
            std::cerr << "Could not connect to iDevice. Make sure you have opened the Record3D iOS app." << std::endl;
        }
        
        return connected;
    }
    
    void StreamManager::disconnect() {
        if (stream_) {
            stream_->Disconnect();
        }
        
        std::lock_guard<std::mutex> lock(mutex_);
        connected_ = false;
    }
    
    bool StreamManager::isConnected() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return connected_;
    }
    
    void StreamManager::setFrameCallback(FrameCallbackFn callback) {
        std::lock_guard<std::mutex> lock(mutex_);
        frameCallback_ = std::move(callback);
    }
    
    void StreamManager::setStreamStoppedCallback(StreamStoppedCallbackFn callback) {
        std::lock_guard<std::mutex> lock(mutex_);
        streamStoppedCallback_ = std::move(callback);
    }
    
    Record3D::DeviceType StreamManager::getCurrentDeviceType() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return currentDeviceType_;
    }
    
    Record3D::DeviceInfo StreamManager::getCurrentDevice() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return currentDevice_;
    }
    
    bool StreamManager::isTrueDepthDevice(Record3D::DeviceType deviceType) {
        return deviceType == Record3D::R3D_DEVICE_TYPE__FACEID;
    }
    
    bool StreamManager::isLiDARDevice(Record3D::DeviceType deviceType) {
        return deviceType == Record3D::R3D_DEVICE_TYPE__LIDAR;
    }
    
    std::string StreamManager::deviceTypeToString(Record3D::DeviceType deviceType) {
        switch (deviceType) {
            case Record3D::R3D_DEVICE_TYPE__FACEID:
                return "TrueDepth";
            case Record3D::R3D_DEVICE_TYPE__LIDAR:
                return "LiDAR";
            default:
                return "Unknown";
        }
    }
    
    void StreamManager::setupNativeCallbacks() {
        if (!stream_) return;
        
        stream_->onNewFrame = [this](
            const Record3D::BufferRGB& rgbFrame,
            const Record3D::BufferDepth& depthFrame,
            const Record3D::BufferConfidence& confFrame,
            const Record3D::BufferMisc& miscData,
            uint32_t rgbWidth, uint32_t rgbHeight,
            uint32_t depthWidth, uint32_t depthHeight,
            uint32_t confWidth, uint32_t confHeight,
            Record3D::DeviceType deviceType,
            Record3D::IntrinsicMatrixCoeffs K,
            Record3D::CameraPose cameraPose) {
            
            // Update current device type
            currentDeviceType_ = deviceType;
            
            // Call Swift callback if set
            FrameCallbackFn callback;
            {
                std::lock_guard<std::mutex> lock(mutex_);
                callback = frameCallback_;
            }
            
            if (callback) {
                // Convert depth data to float array
                const float* depthFloatData = reinterpret_cast<const float*>(depthFrame.data());
                
                // Create frame data structure
                FrameData frameData;
                frameData.rgbData = rgbFrame.data();
                frameData.rgbWidth = rgbWidth;
                frameData.rgbHeight = rgbHeight;
                
                frameData.depthData = depthFloatData;
                frameData.depthWidth = depthWidth;
                frameData.depthHeight = depthHeight;
                
                frameData.confidenceData = confFrame.data();
                frameData.confidenceWidth = confWidth;
                frameData.confidenceHeight = confHeight;
                
                frameData.deviceType = deviceType;
                frameData.intrinsics = K;
                frameData.cameraPose = cameraPose;
                
                callback(frameData);
            }
        };
         
        stream_->onStreamStopped = [this]() {
            {
                std::lock_guard<std::mutex> lock(mutex_);
                connected_ = false;
            }
            
            StreamStoppedCallbackFn callback;
            {
                std::lock_guard<std::mutex> lock(mutex_);
                callback = streamStoppedCallback_;
            }
            
            if (callback) {
                callback();
            }
        };
    }
    
    // StreamManagerRef implementation (Swift-friendly wrapper)
    StreamManagerRef::StreamManagerRef() 
        : manager_(std::make_shared<StreamManager>()) {
    }
    
    StreamManagerRef::StreamManagerRef(const StreamManagerRef& other)
        : manager_(other.manager_) {
    }
    
    StreamManagerRef& StreamManagerRef::operator=(const StreamManagerRef& other) {
        if (this != &other) {
            manager_ = other.manager_;
        }
        return *this;
    }
    
    std::vector<Record3D::DeviceInfo> StreamManagerRef::getConnectedDevices(){
        return StreamManager::getConnectedDevices();
    }
    
    bool StreamManagerRef::connectToDevice(const Record3D::DeviceInfo& device) const {
        return manager_->connectToDevice(device);
    }
    
    bool StreamManagerRef::connectToFirstDevice() const {
        return manager_->connectToFirstDevice();
    }
    
    void StreamManagerRef::disconnect() const {
        manager_->disconnect();
    }
    
    bool StreamManagerRef::isConnected() const {
        return manager_->isConnected();
    }
    
    void StreamManagerRef::setFrameCallback(FrameCallback callback, void* context) const {
        if (callback) {
            // Create std::function that calls the C function pointer with context
            auto stdCallback = [callback, context](const FrameData& frameData) {
                callback(&frameData, context);
            };
            manager_->setFrameCallback(std::move(stdCallback));
        } else {
            manager_->setFrameCallback(nullptr);
        }
    }

    void StreamManagerRef::setStreamStoppedCallback(StreamStoppedCallback callback, void* context) const {
        if (callback) {
            // Create std::function that calls the C function pointer with context
            auto stdCallback = [callback, context]() {
                callback(context);
            };
            manager_->setStreamStoppedCallback(std::move(stdCallback));
        } else {
            manager_->setStreamStoppedCallback(nullptr);
        }
    }
    
    Record3D::DeviceType StreamManagerRef::getCurrentDeviceType() const {
        return manager_->getCurrentDeviceType();
    }
    
    Record3D::DeviceInfo StreamManagerRef::getCurrentDevice() const {
        return manager_->getCurrentDevice();
    }
    
    bool StreamManagerRef::isTrueDepthDevice(Record3D::DeviceType deviceType) {
        return StreamManager::isTrueDepthDevice(deviceType);
    }
    
    bool StreamManagerRef::isLiDARDevice(Record3D::DeviceType deviceType) {
        return StreamManager::isLiDARDevice(deviceType);
    }
    
    std::string StreamManagerRef::deviceTypeToString(Record3D::DeviceType deviceType) {
        return StreamManager::deviceTypeToString(deviceType);
    }
    
} // namespace Record3D
