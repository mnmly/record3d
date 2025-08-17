import Foundation
import Record3D
import Record3DSwift

struct Record3DExample {
    static func main() async {
        print("Starting Record3D Example...")
        
        let manager = Record3DStreamManager()
        manager.onConnectionChanged = { connected in
            print(connected)
        }
        
//        let stream = Record3D.Record3DStream()
        
        // Your Record3D code here
        // For example:
//        do {
//            // Initialize Record3D stream
//            let stream = Record3DStream()
//            
//            // Configure and start streaming
//            // stream.startStreaming()
//            
//            print("Record3D initialized successfully")
//            
//            // Keep the program running if needed
//            // You can add a run loop or async operations here
//            
//            // Example: Wait for user input
//            print("Press Enter to exit...")
//            _ = readLine()
//            
//        } catch {
//            print("Error initializing Record3D: \(error)")
//        }
//        
//        print("Record3D Example finished.")
    }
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
//                streamManager.onFrameReceived = { [weak self] frameData in
//                    // Process frame data
//                    self?.processFrame(frameData)
//                }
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
        
        
//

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
