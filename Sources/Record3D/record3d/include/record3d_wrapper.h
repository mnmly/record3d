#ifndef RECORD3D_WRAPPER_H
#define RECORD3D_WRAPPER_H

#include <stdint.h>
#include <stdbool.h>

// Forward declarations
typedef struct Record3DWrapper Record3DWrapper;

// Device information structure (C-compatible)
typedef struct {
    uint32_t productId;
    char udid[256];
    uint32_t handle;
} Record3DDevice;

// Camera intrinsics structure
typedef struct {
    float fx;
    float fy;
    float tx;
    float ty;
} Record3DIntrinsics;

// Camera pose structure
typedef struct {
    float qx, qy, qz, qw;  // Quaternion
    float tx, ty, tz;       // Translation
} Record3DCameraPose;

// Device type enumeration
typedef enum {
    RECORD3D_DEVICE_TRUEDEPTH = 0,
    RECORD3D_DEVICE_LIDAR = 1
} Record3DDeviceType;

// Frame data structure (C-compatible)
typedef struct {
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
    
    // Camera information
    Record3DDeviceType deviceType;
    Record3DIntrinsics intrinsics;
    Record3DCameraPose cameraPose;
} Record3DFrameData;

// Callback function types
typedef void (*Record3DFrameCallback)(const Record3DFrameData* frameData, void* userData);
typedef void (*Record3DStreamStoppedCallback)(void* userData);

// Core API functions
/**
 * Create a new Record3D wrapper instance
 * @return Pointer to wrapper instance, or NULL on failure
 */
Record3DWrapper* record3d_create(void);

/**
 * Destroy a Record3D wrapper instance
 * @param wrapper Pointer to wrapper instance
 */
void record3d_destroy(Record3DWrapper* wrapper);

/**
 * Get list of connected iOS devices
 * @param devices Pointer to array that will be filled with device info
 * @param maxDevices Maximum number of devices to return
 * @return Number of devices found
 */
int record3d_get_connected_devices(Record3DDevice* devices, int maxDevices);

/**
 * Connect to a specific device
 * @param wrapper Pointer to wrapper instance
 * @param device Pointer to device to connect to
 * @return true if connection successful, false otherwise
 */
bool record3d_connect_to_device(Record3DWrapper* wrapper, const Record3DDevice* device);

/**
 * Connect to the first available device
 * @param wrapper Pointer to wrapper instance
 * @return true if connection successful, false otherwise
 */
bool record3d_connect_to_first_device(Record3DWrapper* wrapper);

/**
 * Disconnect from current device
 * @param wrapper Pointer to wrapper instance
 */
void record3d_disconnect(Record3DWrapper* wrapper);

/**
 * Check if currently connected to a device
 * @param wrapper Pointer to wrapper instance
 * @return true if connected, false otherwise
 */
bool record3d_is_connected(Record3DWrapper* wrapper);

/**
 * Set callback for new frame events
 * @param wrapper Pointer to wrapper instance
 * @param callback Function to be called when new frame arrives
 * @param userData User data to pass to callback
 */
void record3d_set_frame_callback(Record3DWrapper* wrapper, Record3DFrameCallback callback, void* userData);

/**
 * Set callback for stream stopped events
 * @param wrapper Pointer to wrapper instance
 * @param callback Function to be called when stream stops
 * @param userData User data to pass to callback
 */
void record3d_set_stream_stopped_callback(Record3DWrapper* wrapper, Record3DStreamStoppedCallback callback, void* userData);

/**
 * Get the current device type
 * @param wrapper Pointer to wrapper instance
 * @return Device type enum
 */
Record3DDeviceType record3d_get_current_device_type(Record3DWrapper* wrapper);

/**
 * Get information about the currently connected device
 * @param wrapper Pointer to wrapper instance
 * @param device Pointer to device structure to fill
 * @return true if device info was retrieved, false if not connected
 */
bool record3d_get_current_device(Record3DWrapper* wrapper, Record3DDevice* device);

// Utility functions
/**
 * Check if device type is TrueDepth camera
 * @param deviceType Device type to check
 * @return true if TrueDepth, false otherwise
 */
bool record3d_is_truedepth_camera(Record3DDeviceType deviceType);

/**
 * Check if device type is LiDAR camera
 * @param deviceType Device type to check
 * @return true if LiDAR, false otherwise
 */
bool record3d_is_lidar_camera(Record3DDeviceType deviceType);

/**
 * Get string representation of device type
 * @param deviceType Device type
 * @param buffer Buffer to write string to
 * @param bufferSize Size of buffer
 * @return Number of characters written (excluding null terminator)
 */
int record3d_device_type_to_string(Record3DDeviceType deviceType, char* buffer, int bufferSize);

#endif // RECORD3D_WRAPPER_H
