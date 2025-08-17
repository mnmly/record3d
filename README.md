# [*Record3D – Point Cloud Animation and Streaming*](https://record3d.app/): the accompanying library 

**2024/05/27 Update**: Added confidence map streaming (introduced breaking changes). **To be used with Record3D 1.10 and newer.**

**2022/08/16 Update**: Added camera position streaming (introduced breaking changes). **To be used with Record3D 1.7.2 and newer.**

**2021/07/28 Update**: Introduced support for higher-quality RGB LiDAR streaming. **To be used with Record3D 1.6 and newer.**

**2020/09/17 Update**: Introduced LiDAR support. To be used with Record3D 1.4 and newer.

This project provides C++ and Python libraries for the [iOS Record3D app](https://record3d.app/) which allows you (among other features) to 
live-stream RGB**D** video from iOS devices with TrueDepth camera to a computer via USB cable.

## Prerequisites
  - Install [CMake](https://cmake.org/download/) >= **3.13.0** and make sure it is in `PATH`.
  - When on macOS and Windows, install [iTunes](https://www.apple.com/itunes/).
  - When on Linux, install [`libusbmuxd`](https://launchpad.net/ubuntu/+source/libusbmuxd) (`sudo apt install libusbmuxd-dev`). It should be installed by default on Ubuntu.
  
## Installing
The libraries are multiplatform — macOS, Linux and Windows are supported.

### Python
You can install either via `pip`:
    
    python -m pip install record3d

or build from source (run as admin/root):
    
    git clone https://github.com/marek-simonik/record3d
    cd record3d
    python setup.py install
    
### C++
After running the following, you will find compiled static library in the `build` folder and header files in the `include` folder.

**macOS and Linux**

    git clone https://github.com/marek-simonik/record3d
    cd record3d
    mkdir build && cd build
    cmake -DCMAKE_BUILD_TYPE=Release ..
    make -j8 record3d_cpp
    make install
    # now you can link against the `record3d_cpp` library in your project

**Windows**

    git clone https://github.com/marek-simonik/record3d
    cd record3d
    md build
    cd build
    cmake -DCMAKE_BUILD_TYPE=Release -G "Visual Studio 15 2017 Win64" ..
    # Open the generated Visual Studio Solution (.sln) fil and build the "`record3d_cpp`" Project

## Sample applications
There is a Python (`demo-main.py`) and C++ (`src/DemoMain.cpp`) sample project that demonstrates how to use the library to receive and display RGBD stream.

Before running the sample applications, connect your iOS device to your computer and open the Record3D iOS app. Go to the Settings tab and enable "USB Streaming mode".

### Python
After installing the `record3d` library, run `python demo-main.py` and press the record button to start streaming RGBD data.

### C++
You can build the C++ demo app by running the following (press the record button in the iOS app to start streaming RGBD data):

**macOS and Linux**

    git clone https://github.com/marek-simonik/record3d
    cd record3d
    mkdir build && cd build
    cmake -DCMAKE_BUILD_TYPE=Release ..
    make -j8 demo
    ./demo
    
**Windows**

    git clone https://github.com/marek-simonik/record3d
    cd record3d
    md build
    cd build
    cmake -DCMAKE_BUILD_TYPE=Release -G "Visual Studio 15 2017 Win64" ..
    # Open the generated Visual Studio Solution (.sln) file and run the "`demo`" Project

## Building macOS Framework

For macOS app distribution, you can build Record3D as a self-contained framework that bundles all dependencies.

### Prerequisites

Install the required dependencies via Homebrew:

```bash
brew install libusbmuxd libimobiledevice-glue libplist
```

### Building the Framework

```bash
git clone https://github.com/marek-simonik/record3d
cd record3d
mkdir build && cd build
cmake -DCMAKE_BUILD_TYPE=Release ..
make DistributionFramework
```

This creates `Record3D.framework` with:
- ✅ **Headers**: `Record3DStream.h`, `Record3DStructs.h` 
- ✅ **Self-contained**: All Homebrew dependencies bundled inside
- ✅ **Distribution-ready**: No external dependencies required

### Framework Structure

```
Record3D.framework/
├── Headers/                    # Public headers
│   ├── Record3DStream.h       # Main API
│   └── Record3DStructs.h      # Data structures  
├── Libraries/                 # Bundled dependencies
│   ├── libimobiledevice-glue-1.0.dylib
│   ├── libplist-2.0.dylib
│   └── libusbmuxd-2.0.dylib
├── Record3D                   # Framework binary
└── Resources/                 # Info.plist
```

### Using in Your App

1. **Add to Xcode**: Drag `Record3D.framework` into your project
2. **Import headers**:
   ```cpp
   #include <Record3D/Record3DStream.h>
   #include <Record3D/Record3DStructs.h>
   ```
3. **Use the API**:
   ```cpp
   Record3D::Record3DStream stream;
   auto devices = Record3D::Record3DStream::GetConnectedDevices();
   ```

### Build Options

- **Framework only**: `make Record3D`
- **With dependencies**: `make BundleDependencies` 
- **Complete build**: `make DistributionFramework` (recommended)

The framework works on any macOS system without requiring users to install Homebrew dependencies.

## Swift Package Manager

Record3D is available as a Swift Package on the `feature/swift-package` branch. Add it to your Xcode project:

1. **File → Add Package Dependencies**
2. **Enter URL**: `https://github.com/mnmly/record3d`
3. **Branch**: `feature/swift-package`
4. **Add Package**

### Swift API

The Swift package provides two main libraries:
- **Record3D**: Core C++ functionality
- **Record3DSwift**: Modern Swift wrapper with SwiftUI support

#### Real-time Streaming

```swift
import Record3DSwift

@StateObject private var streamManager = Record3DStreamManager()

// Connect to device
await streamManager.connectToFirstDevice()

// Handle frame data
streamManager.onFrameReceived = { frameData in
    let rgbData = frameData.rgbImageData
    let depthArray = frameData.depthArray
    let confidenceArray = frameData.confidenceArray
}

// Monitor connection state
streamManager.isConnected  // Published property for SwiftUI
streamManager.deviceType   // TrueDepth or LiDAR
```

#### R3D File Loading

```swift
import Record3DSwift

let loader = R3DFileLoader(fileURL: fileURL)
try loader.load()

let metadata = loader.getMetadata()
let frame = try loader.getFrame(at: frameIndex)
```

#### Device Management

```swift
import Record3D

// Discover connected devices
let devices = Record3D.getConnectedDevices()

// Check device capabilities
if streamManager.isTrueDepthDevice {
    // Handle Face ID camera features
}
if streamManager.isLiDARDevice {
    // Handle LiDAR-specific features
}
```

#### Metal Integration

```swift
// Create Metal textures from frame data
frameData.createOrUpdateTextures(
    device: metalDevice,
    depthTexture: &depthTexture,
    rgbTexture: &rgbTexture
)
```

**Requirements**: macOS 12+, iOS 13+, Xcode with C++ interoperability enabled
