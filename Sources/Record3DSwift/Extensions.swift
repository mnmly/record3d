// MARK: - Convenience Extensions for Frame Data
import Foundation
import CoreGraphics
import OSLog
#if canImport(Cocoa)
import Cocoa
#endif
import Record3D
import Metal

fileprivate let logger = Logger(subsystem: "com.record3d.Record3D", category: "Record3D.FrameData")

extension Record3D.FrameData {
    
    // R3D File support properties
    var frameNumber: Int? {
        // This would need to be stored externally or passed as parameter
        return nil
    }
    
    var timestamp: Double? {
        // This would need to be stored externally or passed as parameter  
        return nil
    }
    
    var isFromR3DFile: Bool {
        // Simple heuristic: R3D files typically have different characteristics
        // This is a placeholder - you might want to set this externally
        return false
    }
    var rgbImageData: Data? {
        guard rgbData != nil else { return nil }
        let bytesPerPixel = 3 // RGB (3 channels) based on C++ code using STBI_rgb
        let totalBytes = Int(rgbWidth * rgbHeight) * bytesPerPixel
        return Data(bytes: rgbData, count: totalBytes)
    }
    
    var depthArray: [Float] {
        guard depthData != nil else { return [] }
        let count = Int(depthWidth * depthHeight)
        let buffer = UnsafeBufferPointer(start: depthData, count: count)
        return Array(buffer)
    }
    
    var confidenceArray: [UInt8]? {
        guard confidenceData != nil else { return nil }
        let count = Int(confidenceWidth * confidenceHeight)
        let buffer = UnsafeBufferPointer(start: confidenceData, count: count)
        return Array(buffer)
    }
    
    /// Creates or updates depth and RGB textures for point cloud rendering
    public func createOrUpdateTextures(device: MTLDevice,
                                depthTexture: inout MTLTexture?,
                                rgbTexture: inout MTLTexture?) -> Bool {

        guard !depthArray.isEmpty,
              rgbImageData != nil else {
            return false
        }
        
        // Create or validate depth texture
        if depthTexture == nil ||
            depthTexture!.width != Int(depthWidth) ||
            depthTexture!.height != Int(depthHeight) {
            
            let depthDescriptor = MTLTextureDescriptor.texture2DDescriptor(
                pixelFormat: .r32Float,
                width: Int(depthWidth),
                height: Int(depthHeight),
                mipmapped: false
            )
            depthDescriptor.usage = [.shaderRead]
            depthDescriptor.storageMode = .shared
            
            depthTexture = device.makeTexture(descriptor: depthDescriptor)
        }
        
        // Create or validate RGB texture - NOTE: Using RGB format, not RGBA
        if rgbTexture == nil ||
            rgbTexture!.width != Int(rgbWidth) ||
            rgbTexture!.height != Int(rgbHeight) {
            
            let rgbDescriptor = MTLTextureDescriptor.texture2DDescriptor(
                pixelFormat: .rgba8Unorm, // Metal doesn't have rgb8, so we'll convert to RGBA
                width: Int(rgbWidth),
                height: Int(rgbHeight),
                mipmapped: false
            )
            rgbDescriptor.usage = [.shaderRead]
            rgbDescriptor.storageMode = .shared
            
            rgbTexture = device.makeTexture(descriptor: rgbDescriptor)
        }
        
        guard let depthTex = depthTexture,
              let rgbTex = rgbTexture else {
            return false
        }
        
        // Update depth texture
        let depthValues = depthArray
        depthTex.replace(region: MTLRegionMake2D(0, 0, Int(depthWidth), Int(depthHeight)),
                         mipmapLevel: 0,
                         withBytes: depthValues,
                         bytesPerRow: Int(depthWidth) * MemoryLayout<Float>.size)
        
        rgbTex.replace(region: MTLRegion(origin: MTLOrigin(x: 0, y: 0, z: 0),
                              size: MTLSize(width: Int(rgbWidth), height: Int(rgbHeight), depth: 1)),
                       mipmapLevel: 0,
                       withBytes: rgbData,
                       bytesPerRow: Int(rgbWidth) * 4)
        return true
    }
    
#if canImport(Cocoa)
    func createOrUpdateImages(depthImage: inout NSImage?,
                             rgbImage: inout NSImage?) -> Bool {
        
        guard !depthArray.isEmpty,
             rgbImageData != nil else {
            return false
        }
        
        // Create depth image
        if let newDepthImage = createDepthImage() {
            depthImage = newDepthImage
        } else {
            return false
        }
        return true
    }

    func createDepthImage() -> NSImage? {
        guard !depthArray.isEmpty else { return nil }
        
        let width = Int(depthWidth)
        let height = Int(depthHeight)
        let bytesPerPixel = 4 // RGBA for output
        
        // Convert depth values to grayscale RGBA
        var rgbaData = [UInt8]()
        rgbaData.reserveCapacity(width * height * bytesPerPixel)
        
        // Find min/max for normalization, filtering out invalid values
        let validDepths = depthArray.filter { $0.isFinite && $0 >= 0 }
        guard !validDepths.isEmpty else { return nil }
        
        let minDepth = validDepths.min() ?? 0
        let maxDepth = validDepths.max() ?? 1
        let depthRange = maxDepth - minDepth
        
        for depthValue in depthArray {
            var grayValue: UInt8 = 0
            
            // Handle invalid depth values
            if depthValue.isFinite && depthValue >= 0 {
                // Normalize depth to 0-1 range
                let normalized = depthRange > 0 ? (depthValue - minDepth) / depthRange : 0
                let clampedNormalized = max(0, min(1, normalized))
                grayValue = UInt8(clampedNormalized * 255)
            }
            // Invalid depths (NaN, infinity, negative) will remain 0 (black)
            
            // Add RGBA values (grayscale, so R=G=B)
            rgbaData.append(grayValue) // R
            rgbaData.append(grayValue) // G
            rgbaData.append(grayValue) // B
            rgbaData.append(255)       // A
        }
        
        return createNSImageFromRGBA(data: rgbaData, width: width, height: height)
    }

    
    func createNSImage(from data: UnsafePointer<UInt8>, width: Int, height: Int) -> NSImage? {
        
        // Convert RGB to RGBA
        let rgbaPointer = data
        
        // Create CGImage from RGBA data
        let colorSpace = CGColorSpace(name: CGColorSpace.sRGB)!
        let bitmapInfo = CGBitmapInfo.byteOrder32Big.union(CGBitmapInfo(rawValue: CGImageAlphaInfo.premultipliedLast.rawValue))
        let bytesPerRow = width * 4
        
        guard let context = CGContext(data: UnsafeMutableRawPointer(mutating: rgbaPointer),
                                      width: width,
                                      height: height,
                                      bitsPerComponent: 8,
                                      bytesPerRow: bytesPerRow,
                                      space: colorSpace,
                                      bitmapInfo: bitmapInfo.rawValue) else {
            logger.error("Failed to create CGContext")
            return nil
        }
        
        guard let cgImage = context.makeImage() else {
            logger.error("Failed to create CGImage from context")
            return nil
        }
        
        // Create NSImage from CGImage
        let nsImage = NSImage(cgImage: cgImage, size: NSSize(width: width, height: height))
        return nsImage
    }
    
    func createNSImageFromRGBA(data: [UInt8], width: Int, height: Int) -> NSImage? {
        let bytesPerPixel = 4
        let bytesPerRow = width * bytesPerPixel
        
        guard data.count == width * height * bytesPerPixel else {
            logger.error("RGBA data size mismatch: expected \(width * height * bytesPerPixel), got \(data.count)")
            return nil
        }
        
        // Create CGDataProvider from the data
        guard let dataProvider = CGDataProvider(data: Data(data) as CFData) else {
            return nil
        }
        
        // Create CGImage
        guard let cgImage = CGImage(
            width: width,
            height: height,
            bitsPerComponent: 8,
            bitsPerPixel: 32,
            bytesPerRow: bytesPerRow,
            space: CGColorSpaceCreateDeviceRGB(),
            bitmapInfo: CGBitmapInfo(rawValue: CGImageAlphaInfo.premultipliedLast.rawValue),
            provider: dataProvider,
            decode: nil,
            shouldInterpolate: false,
            intent: .defaultIntent
        ) else {
            return nil
        }
        
        // Create NSImage from CGImage
        let nsImage = NSImage(cgImage: cgImage, size: NSSize(width: width, height: height))
        return nsImage
    }
#endif
}

extension Record3D.DeviceInfo {
    public var udidString: String {
//        let cString = withUnsafePointer(to: self.udid) { ptr in
//            return ptr.withMemoryRebound(to: CChar.self, capacity: 256) { $0 }
//        }
        return String(udid)
    }
}

extension Record3D.CameraPose {
    init (_ pose: [Float]) {
        precondition(pose.count == 7, "CameraPose requires exactly 7 float values: [qx, qy, qz, qw, tx, ty, tz]")
        self.init(qx: pose[0], qy: pose[1], qz: pose[2], qw: pose[3], tx: pose[4], ty: pose[5], tz: pose[6])
    }
    
    var matrixArray: [Float] {
        get {
            return [qx, qy, qz, qw, tx, ty, tz]
        }
    }
    
}


extension Record3D.IntrinsicMatrixCoeffs {
    init (_ coeffs: [Float]) {
        precondition(coeffs.count == 4, "IntrinsicMatrixCoeffs requires exactly 4 float values: [fx, fy, tx, ty]")
        self.init(fx: coeffs[0], fy: coeffs[1], tx: coeffs[2], ty: coeffs[3])
    }
    
    var coefficientsArray: [Float] {
        get {
            return [fx, fy, tx, ty]
        }
    }
}
