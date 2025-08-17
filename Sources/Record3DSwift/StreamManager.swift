//
//  StreamManager.swift
//  Record3DSwift
//
//  Modern Swift API using direct C++ interoperability
//

import Foundation
import Record3D
import OSLog

fileprivate let logger = Logger(subsystem: "com.mnmly.Record3DSwift", category: "StreamManager")

// MARK: - Modern Swift API

public class Record3DStreamManager: ObservableObject {
    
    // MARK: - Published Properties
    @Published public private(set) var isConnected = false
    @Published public private(set) var currentDeviceType: String = "Unknown"
    @Published public private(set) var currentDevice: Record3D.DeviceInfo?
    @Published public private(set) var frameRate: Double = 0.0
    @Published public private(set) var lastFrameTimestamp: Date?
    
    // MARK: - Private Properties
    private let streamManager: Record3D.StreamManagerRef
    private var frameCount: Int = 0
    private var lastFrameTime: Date?
    
    // MARK: - Callbacks
    public var onFrameReceived: ((Record3D.FrameData) -> Void)?
    public var onStreamStopped: (() -> Void)?
    public var onConnectionChanged: ((Bool) -> Void)?
    
    // MARK: - Initialization
    public init() {
        streamManager = Record3D.StreamManagerRef()
        setupCallbacks()
    }
    
    // MARK: - Setup
    private func setupCallbacks() {
        // Frame callback
        let selfPtr = Unmanaged.passUnretained(self).toOpaque()
        streamManager.setFrameCallback(frameCallbackFunction, selfPtr)
        streamManager.setStreamStoppedCallback(streamStoppedCallbackFunction, selfPtr)
    }
    
    // MARK: - Public API
    
    /// Get list of connected iOS devices
    public func getConnectedDevices() -> [Record3D.DeviceInfo] {
        return Array(Record3D.StreamManagerRef.getConnectedDevices())
    }
    
    /// Connect to a specific device
    public func connect(to device: Record3D.DeviceInfo) async -> Bool {
        let success = streamManager.connectToDevice(device)
        await connectionAttempted(success, device: device)
        return success
    }
    
    /// Connect to the first available device
    public func connectToFirstDevice() async -> Bool {
        let success = streamManager.connectToFirstDevice()
        await connectionAttempted(success, device: nil)
        return success
    }

    private func connectionAttempted(_ success: Bool, device: Record3D.DeviceInfo?) async{
        
        let device = device ?? self.streamManager.getCurrentDevice()
        if success {
            await MainActor.run {
                self.isConnected = true
                self.currentDevice = device
                let typeString: std.string = Record3D.StreamManagerRef.deviceTypeToString(
                    self.streamManager.getCurrentDeviceType()
                )
                self.currentDeviceType = String(typeString)
                self.onConnectionChanged?(true)
            }
            logger.info("Connected to device: \(device.udid)")
        } else {
            logger.error("Failed to connect to device: \(device.udid)")
        }
        
    }
    
    /// Disconnect from current device
    public func disconnect() {
        streamManager.disconnect()
        
        Task { @MainActor in
            self.isConnected = false
            self.currentDevice = nil
            self.currentDeviceType = "Unknown"
            self.frameRate = 0.0
            self.lastFrameTimestamp = nil
            self.frameCount = 0
            self.lastFrameTime = nil
            self.onConnectionChanged?(false)
        }
        
        logger.info("Disconnected from device")
    }
    
    /// Check if currently connected
    public var connected: Bool {
        return streamManager.isConnected()
    }
    
    // MARK: - Device Info
    
    /// Get current device type as enum
    public var deviceType: Record3D.DeviceType {
        return streamManager.getCurrentDeviceType()
    }
    
    /// Check if current device is TrueDepth camera
    public var isTrueDepthDevice: Bool {
        return Record3D.StreamManagerRef.isTrueDepthDevice(deviceType)
    }
    
    /// Check if current device is LiDAR camera
    public var isLiDARDevice: Bool {
        return Record3D.StreamManagerRef.isLiDARDevice(deviceType)
    }
    
    // MARK: - Statistics
    
    /// Get streaming statistics
    public struct StreamingStats {
        public let frameCount: Int
        public let frameRate: Double
        public let isConnected: Bool
        public let deviceType: String
        public let lastFrameTimestamp: Date?
    }
    
    public var stats: StreamingStats {
        return StreamingStats(
            frameCount: frameCount,
            frameRate: frameRate,
            isConnected: isConnected,
            deviceType: currentDeviceType,
            lastFrameTimestamp: lastFrameTimestamp
        )
    }
    
    // MARK: - Private Methods
    
    func handleNewFrame(_ frameData: Record3D.FrameData) {
        // Update frame statistics
        let now = Date()
        frameCount += 1
        
        if let lastTime = lastFrameTime {
            let deltaTime = now.timeIntervalSince(lastTime)
            if deltaTime > 0 {
                // Use exponential moving average for smoother frame rate
                let newFrameRate = 1.0 / deltaTime
                frameRate = frameRate == 0 ? newFrameRate : (frameRate * 0.9 + newFrameRate * 0.1)
            }
        }
        
        lastFrameTime = now
        
        // Update published properties on main thread
        Task { @MainActor in
            self.lastFrameTimestamp = now
        }
        
        // Call user callback
        onFrameReceived?(frameData)
    }
    
    func handleStreamStopped() {
        Task { @MainActor in
            self.isConnected = false
            self.currentDevice = nil
            self.currentDeviceType = "Unknown"
            self.frameRate = 0.0
        }
        
        logger.info("Stream stopped")
        onStreamStopped?()
    }
}

// MARK: - Convenience Extensions

extension Record3DStreamManager {
    
    /// Start streaming with closure-based callbacks
    public func startStreaming(
        onFrame: @escaping (Record3D.FrameData) -> Void,
        onStopped: @escaping () -> Void = {}
    ) {
        self.onFrameReceived = onFrame
        self.onStreamStopped = onStopped
    }
    
    /// Start streaming and automatically connect to first device
    public func startStreamingWithAutoConnect(
        onFrame: @escaping (Record3D.FrameData) -> Void,
        onStopped: @escaping () -> Void = {}
    ) async -> Bool {
        startStreaming(onFrame: onFrame, onStopped: onStopped)
        return await connectToFirstDevice()
    }
}

// MARK: - Global C callback functions
private func frameCallbackFunction(_ frameData: UnsafePointer<Record3D.FrameData>?, _ userData: UnsafeMutableRawPointer?) {
    guard let frameData = frameData,
          let userData = userData else { return }
    
    let manager = Unmanaged<Record3DStreamManager>.fromOpaque(userData).takeUnretainedValue()
    let frame = frameData.pointee
    
    DispatchQueue.main.async {
        manager.handleNewFrame(frame)
    }
}

private func streamStoppedCallbackFunction(_ userData: UnsafeMutableRawPointer?) {
    guard let userData = userData else { return }
    
    let manager = Unmanaged<Record3DStreamManager>.fromOpaque(userData).takeUnretainedValue()
    
    DispatchQueue.main.async {
        manager.handleStreamStopped()
    }
}

// MARK: - SwiftUI Integration

// @available(macOS 12.0, iOS 15.0, *)
// extension Record3DStreamManager {
    
//     /// Create a binding for the connection state
//     public var isConnectedBinding: Binding<Bool> {
//         Binding(
//             get: { self.isConnected },
//             set: { newValue in
//                 if newValue && !self.isConnected {
//                     Task { await self.connectToFirstDevice() }
//                 } else if !newValue && self.isConnected {
//                     self.disconnect()
//                 }
//             }
//         )
//     }
// }
