//
//  R3DFileLoader.swift
//  PointCloudKit
//


import Record3D
import Foundation
import Compression
import Metal
import OSLog
import ZIPFoundation
#if canImport(Cocoa)
import Cocoa
#endif

fileprivate let logger = Logger(subsystem: "com.mnmly.PointCloudKit", category: "R3DFileLoader")

public struct R3DMetadata: Codable {
    
    public let fps: Double
    public let frameData: Record3D.FrameData
    public let poses: [Record3D.CameraPose]?
    public let frameTimestamps: [Double]?
    public let intrinsics: Record3D.IntrinsicMatrixCoeffs? // K matrix
    public let perFrameIntrinsicCoeffs: [Record3D.IntrinsicMatrixCoeffs]? // Per-frame intrinsics
    public let initPose: Record3D.CameraPose?
    public let cameraType: Record3D.DeviceType?
    
    // Computed properties
    public var frameCount: Int {
        return frameTimestamps?.count ?? poses?.count ?? 0
    }
    
    public var confidenceWidth: Int? {
        return Int(frameData.depthWidth) // Usually same as depth
    }
    
    public var confidenceHeight: Int? {
        return Int(frameData.depthHeight) // Usually same as depth
    }
    
    private enum CodingKeys: String, CodingKey {
        case fps
        case rgbWidth = "w"
        case rgbHeight = "h"
        case depthWidth = "dw"
        case depthHeight = "dh"
        case poses
        case frameTimestamps
        case intrinsics = "K"
        case perFrameIntrinsicCoeffs
        case initPose
        case cameraType
    }
    
    public init(from decoder: Decoder) throws {
        let container = try decoder.container(keyedBy: CodingKeys.self)
        
        // Decode simple properties
        fps = try container.decode(Double.self, forKey: .fps)
        frameTimestamps = try container.decodeIfPresent([Double].self, forKey: .frameTimestamps)
        
        cameraType = try container.decode(Int.self, forKey: .cameraType) == 0 ? Record3D.R3D_DEVICE_TYPE__FACEID : Record3D.R3D_DEVICE_TYPE__LIDAR
        
        // Decode and compose FrameData from individual width/height values
        let rgbWidth = try container.decode(UInt32.self, forKey: .rgbWidth)
        let rgbHeight = try container.decode(UInt32.self, forKey: .rgbHeight)
        let depthWidth = try container.decode(UInt32.self, forKey: .depthWidth)
        let depthHeight = try container.decode(UInt32.self, forKey: .depthHeight)
        
        var frameData = Record3D.FrameData()
        frameData.rgbWidth = rgbWidth
        frameData.rgbHeight = rgbHeight
        frameData.depthWidth = depthWidth
        frameData.depthHeight = depthHeight
        
        self.frameData = frameData

        // Decode poses array and convert to CameraPose objects
        if let posesArray = try container.decodeIfPresent([[Float]].self, forKey: .poses) {
            poses = posesArray.map { pose in
                Record3D.CameraPose(pose)
            }
        } else {
            poses = nil
        }
        
        // Decode intrinsics and convert to IntrinsicMatrixCoeffs
        if let intrinsicsArray = try container.decodeIfPresent([Float].self, forKey: .intrinsics) {
            // Global K matrix: [fx, 0, cx, 0, fy, cy, 0, 0, 1]
            intrinsics = Record3D.IntrinsicMatrixCoeffs(fx: intrinsicsArray[0], fy: intrinsicsArray[4], tx: intrinsicsArray[4], ty: intrinsicsArray[5])
        } else {
            intrinsics = nil
        }
        
        // Decode per-frame intrinsics
        if let perFrameArray = try container.decodeIfPresent([[Float]].self, forKey: .perFrameIntrinsicCoeffs) {
            perFrameIntrinsicCoeffs = perFrameArray.map {
                Record3D.IntrinsicMatrixCoeffs($0)
            }
        } else {
            perFrameIntrinsicCoeffs = nil
        }
        
        // Decode init pose
        if let initPoseArray = try container.decodeIfPresent([Float].self, forKey: .initPose) {
            initPose = Record3D.CameraPose(initPoseArray)
        } else {
            initPose = nil
        }
    }
    
    public func encode(to encoder: Encoder) throws {
        var container = encoder.container(keyedBy: CodingKeys.self)
        
        // Encode simple properties
        try container.encode(fps, forKey: .fps)
        try container.encodeIfPresent(frameTimestamps, forKey: .frameTimestamps)
        try container.encode(cameraType?.rawValue, forKey: .cameraType)
        
        // Encode FrameData as individual properties
        try container.encode(frameData.rgbWidth, forKey: .rgbWidth)
        try container.encode(frameData.rgbHeight, forKey: .rgbHeight)
        try container.encode(frameData.depthWidth, forKey: .depthWidth)
        try container.encode(frameData.depthHeight, forKey: .depthHeight)
        
        // Encode poses as array of arrays
        if let poses = poses {
            let posesArray = poses.map { $0.matrixArray }
            try container.encode(posesArray, forKey: .poses)
        }
        
        // Encode intrinsics as array
        if let intrinsics = intrinsics {
            try container.encode(intrinsics.coefficientsArray, forKey: .intrinsics)
        }
        
        // Encode per-frame intrinsics
        if let perFrameIntrinsicCoeffs = perFrameIntrinsicCoeffs {
            let coeffsArray = perFrameIntrinsicCoeffs.map { $0.coefficientsArray }
            try container.encode(coeffsArray, forKey: .perFrameIntrinsicCoeffs)
        }
        
        // Encode init pose
        if let initPose = initPose {
            try container.encode(initPose.matrixArray, forKey: .initPose)
        }
    }
}

//public struct R3DFrame {
//    public let frameNumber: Int
//    public let rgbData: Data
//    public let depthData: [Float]
//    public let confidenceData: [UInt8]?
//    public let timestamp: Double?
//    public let pose: [Double]?
//}

public class R3DFileLoader {
    private let fileURL: URL
    private var extractedURL: URL?
    private var metadata: R3DMetadata?
    private var rgbdFolderURL: URL?
    
    public init(fileURL: URL) {
        self.fileURL = fileURL
    }
    
    deinit {
        cleanup()
    }
    
    // MARK: - Public API
    
    public func load() throws {
        try extractR3DFile()
        try loadMetadata()
    }
    
    public func getMetadata() -> R3DMetadata? {
        return metadata
    }
    
    // Internal storage for frame data to ensure memory lifetime
    private var currentFrameStorage: (rgbData: Data, depthData: [Float], confidenceData: [UInt8]?) = (Data(), [], nil)
    
    public func getFrame(at index: Int) throws -> Record3D.FrameData {
        guard let rgbdURL = rgbdFolderURL,
              let metadata = metadata else {
            throw R3DError.notLoaded
        }
        
        guard index >= 0 && index < metadata.frameCount else {
            throw R3DError.frameOutOfBounds(index)
        }
        
        var frameData = metadata.frameData
        
        // Load RGB image
        let rgbURL = rgbdURL.appendingPathComponent("\(index).jpg")
        let rgbImageData = try Data(contentsOf: rgbURL)
        
        // Convert JPEG to RGBA for compatibility with existing pipeline
        #if canImport(Cocoa)
        guard let nsImage = NSImage(data: rgbImageData),
              let cgImage = nsImage.cgImage(forProposedRect: nil, context: nil, hints: nil) else {
            throw R3DError.imageDecodingFailed
        }
        
        let rgbaData = try convertImageToRGBA(cgImage: cgImage)
        #else
        throw R3DError.unsupportedPlatform
        #endif
        
        // Load and decompress depth data
        let depthURL = rgbdURL.appendingPathComponent("\(index).depth")
        let depthData = try loadAndDecompressDepth(from: depthURL)
        
        // Load confidence data (optional)
        let confURL = rgbdURL.appendingPathComponent("\(index).conf")
        var confidenceData: [UInt8]? = nil
        if FileManager.default.fileExists(atPath: confURL.path) {
            confidenceData = try loadAndDecompressConfidence(from: confURL)
        }
        
        // Store data to ensure memory lifetime
        currentFrameStorage = (rgbaData, depthData, confidenceData)
        
        // Populate Record3DFrameData struct
        currentFrameStorage.rgbData.withUnsafeBytes { rgbBytes in
            frameData.rgbData = rgbBytes.bindMemory(to: UInt8.self).baseAddress
        }
        currentFrameStorage.depthData.withUnsafeBufferPointer { depthBuffer in
            frameData.depthData = depthBuffer.baseAddress
        }
        
        // Confidence data (optional)
        if let confData = currentFrameStorage.confidenceData {
            confData.withUnsafeBufferPointer { confBuffer in
                frameData.confidenceData = confBuffer.baseAddress
            }
            frameData.confidenceWidth = UInt32(metadata.confidenceWidth ?? 0)
            frameData.confidenceHeight = UInt32(metadata.confidenceHeight ?? 0)
        } else {
            frameData.confidenceData = nil
            frameData.confidenceWidth = 0
            frameData.confidenceHeight = 0
        }
        
        // Camera pose from R3D metadata
        if let pose = metadata.poses?[index] {
            frameData.cameraPose = pose
        }
        
        // Intrinsics from R3D metadata
        if let perFrameCoeffs = metadata.perFrameIntrinsicCoeffs?[index] {
            frameData.intrinsics = perFrameCoeffs
        }
        
        return frameData
    }
    
    public func cleanup() {
        if let extractedURL = extractedURL {
            try? FileManager.default.removeItem(at: extractedURL)
            self.extractedURL = nil
        }
    }
    
    // MARK: - Private Methods
    
    private func extractR3DFile() throws {
        // Create temporary directory
        let tempDir = FileManager.default.temporaryDirectory.appendingPathComponent(UUID().uuidString)
        try FileManager.default.createDirectory(at: tempDir, withIntermediateDirectories: true)
        self.extractedURL = tempDir
        
        do {
            try FileManager.default.unzipItem(at: fileURL, to: tempDir)
        } catch {
            throw R3DError.extractionFailed
        }
        
        // Find rgbd folder
        let rgbdURL = tempDir.appendingPathComponent("rgbd")
        guard FileManager.default.fileExists(atPath: rgbdURL.path) else {
            throw R3DError.invalidR3DStructure
        }
        
        self.rgbdFolderURL = rgbdURL
        logger.info("Successfully extracted R3D file to \(tempDir.path)")
    }
    
    private func loadMetadata() throws {
        guard let extractedURL = extractedURL else {
            throw R3DError.notExtracted
        }
        
        let metadataURL = extractedURL.appendingPathComponent("metadata")
        let metadataData = try Data(contentsOf: metadataURL)
        
        let decoder = JSONDecoder()
        self.metadata = try decoder.decode(R3DMetadata.self, from: metadataData)
        
        logger.info("Loaded R3D metadata: \(self.metadata!.frameCount) frames at \(self.metadata!.fps) fps")
        logger.info("RGB: \(self.metadata!.frameData.rgbWidth)x\(self.metadata!.frameData.rgbHeight), Depth: \(self.metadata!.frameData.depthWidth)x\(self.metadata!.frameData.depthHeight)")
        if let poses = metadata!.poses {
            logger.info("Camera poses: \(poses.count) frames")
        }
        if let intrinsics = metadata!.intrinsics {
            logger.info("Global intrinsics: fx=\(intrinsics.fx), fy=\(intrinsics.fy)")
        }
    }
    
    private func loadAndDecompressDepth(from url: URL) throws -> [Float] {
        let compressedData = try Data(contentsOf: url)
        
        // Decompress using lzfse
        let decompressedData = try compressedData.withUnsafeBytes { bytes in
            let buffer = UnsafeMutablePointer<UInt8>.allocate(capacity: bytes.count * 10) // Estimate
            defer { buffer.deallocate() }
            
            let decompressedSize = compression_decode_buffer(
                buffer, bytes.count * 10,
                bytes.bindMemory(to: UInt8.self).baseAddress!, bytes.count,
                nil, COMPRESSION_LZFSE
            )
            
            guard decompressedSize > 0 else {
                throw R3DError.decompressionFailed
            }
            
            return Data(bytes: buffer, count: decompressedSize)
        }
        
        // Convert to Float array
        return decompressedData.withUnsafeBytes { bytes in
            let floatBuffer = bytes.bindMemory(to: Float.self)
            return Array(floatBuffer)
        }
    }
    
    private func loadAndDecompressConfidence(from url: URL) throws -> [UInt8] {
        let compressedData = try Data(contentsOf: url)
        
        // Decompress using lzfse
        return try compressedData.withUnsafeBytes { bytes in
            let buffer = UnsafeMutablePointer<UInt8>.allocate(capacity: bytes.count * 10) // Estimate
            defer { buffer.deallocate() }
            
            let decompressedSize = compression_decode_buffer(
                buffer, bytes.count * 10,
                bytes.bindMemory(to: UInt8.self).baseAddress!, bytes.count,
                nil, COMPRESSION_LZFSE
            )
            
            guard decompressedSize > 0 else {
                throw R3DError.decompressionFailed
            }
            
            return Array(UnsafeBufferPointer(start: buffer, count: decompressedSize))
        }
    }
    
    #if canImport(Cocoa)
    private func convertImageToRGBA(cgImage: CGImage) throws -> Data {
        let width = cgImage.width
        let height = cgImage.height
        let bytesPerPixel = 4
        let bytesPerRow = width * bytesPerPixel
        
        var rgbaData = Data(count: width * height * bytesPerPixel)
        
        rgbaData.withUnsafeMutableBytes { bytes in
            guard let context = CGContext(
                data: bytes.baseAddress,
                width: width,
                height: height,
                bitsPerComponent: 8,
                bytesPerRow: bytesPerRow,
                space: CGColorSpaceCreateDeviceRGB(),
                bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue
            ) else {
                return
            }
            
            context.draw(cgImage, in: CGRect(x: 0, y: 0, width: width, height: height))
        }
        
        return rgbaData
    }
    #endif
}

// MARK: - Error Types

public enum R3DError: Error, LocalizedError {
    case extractionFailed
    case invalidR3DStructure
    case notExtracted
    case notLoaded
    case frameOutOfBounds(Int)
    case decompressionFailed
    case textureCreationFailed
    case imageDecodingFailed
    case unsupportedPlatform
    
    public var errorDescription: String? {
        switch self {
        case .extractionFailed:
            return "Failed to extract R3D file"
        case .invalidR3DStructure:
            return "Invalid R3D file structure"
        case .notExtracted:
            return "R3D file has not been extracted"
        case .notLoaded:
            return "R3D file has not been loaded"
        case .frameOutOfBounds(let index):
            return "Frame index \(index) is out of bounds"
        case .decompressionFailed:
            return "Failed to decompress data"
        case .textureCreationFailed:
            return "Failed to create Metal texture"
        case .imageDecodingFailed:
            return "Failed to decode image data"
        case .unsupportedPlatform:
            return "Unsupported platform"
        }
    }
}

// MARK: - Utility Extensions

extension Array {
    subscript(safe index: Index) -> Element? {
        return indices.contains(index) ? self[index] : nil
    }
}

