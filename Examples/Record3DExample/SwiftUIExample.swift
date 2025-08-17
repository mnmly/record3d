import Foundation
import Record3D
import Record3DSwift

struct Record3DExample {
    static func main() async {
        print("Starting Record3D Example...")
        
        let manager = Record3DStreamManager()
        
        manager.onFrameReceived = { [weak self] frameData in

        }
        manager.onStreamStopped = { [weak self] in
            
        }
        manager.onConnectionChanged = { [weak self] connected in
            
        }
    }

    // func onFrame(frameData: Record3D.FrameData) {
    //     guard let device = MTLCreateSystemDefaultDevice(),
    //         frameData.createOrUpdateTextures(device: device, depthTexture: &self.depthTexture, rgbTexture: &self.rgbTexture) else { return }
    //     if self.previousDeviceType != frameData.deviceType {
    //         self.node = self.setupNode(frameData: frameData)
    //         self.previousDeviceType = frameData.deviceType
    //     }
    // }
}

struct ContentView: View {
    @StateObject private var streamManager = Record3DStreamManager()
    @State private var frameCount = 0
    @State private var devices: [Record3D.DeviceInfo] = []
    
    var body: some View {
        VStack(spacing: 20) {
            // Status display
            VStack {
                Text("Record3D Stream")
                    .font(.title)
                Text("Status: \(streamManager.isConnected ? "Connected" : "Disconnected")")
                    .foregroundColor(streamManager.isConnected ? .green : .red)
                
                Text("Device: \(streamManager.currentDeviceType)")
                Text("Frame Rate: \(String(format: "%.1f", streamManager.frameRate)) fps")
                Text("Frames: \(frameCount)")
            }
        }
        .onAppear {
            Task {
                await setupStreaming()
            }
        }
    }
    
    private func setupStreaming() async {

        let devices = streamManager.getConnectedDevices()
        if devices.count > 0 {
            await streamManager.connectToFirstDevice()
        }
        streamManager.onStreamStopped = {
            print("Stream stopped")
        }
        
        streamManager.onConnectionChanged = { isConnected in
            print("Connection changed: \(isConnected)")
        }
        
    
        let metadataURL = URL(fileURLWithPath: "/Users/mnmly/Downloads/2025-07-31--10-37-03 copy/metadata")
        do {
            let metadataData = try Data(contentsOf: metadataURL)
            let decoder = JSONDecoder()
            let metadata = try decoder.decode(R3DMetadata.self, from: metadataData)
            print(metadata)
        } catch {
            print(error)
        }
        
        let r3dURL = URL(fileURLWithPath: "/Users/mnmly/Downloads/2025-07-31--10-37-03.r3d")

        let loader = R3DFileLoader(fileURL: r3dURL)
        do {
            try loader.load()
            let frame = try loader.getFrame(at: 0)
            print(frame)
        } catch {
            print(error)
        }
    }

}


import SwiftUI

@main
struct Record3DApp: App {
    var body: some Scene {
        WindowGroup {
            ContentView()
        }
    }
}
