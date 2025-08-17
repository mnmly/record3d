// swift-tools-version: 5.9
import PackageDescription

let package = Package(
    name: "Record3D",
    platforms: [
        .macOS(.v12),
        .iOS(.v13)
    ],
    products: [
        .library(
            name: "Record3D",
            targets: ["Record3D"]
        ),
        .library(
            name: "Record3DSwift",
            targets: ["Record3DSwift"]
        ),
        .executable(
            name: "Record3DExample",
            targets: ["Record3DExample"]
        )
    ],
    dependencies: [
		.package(url: "https://github.com/weichsel/ZIPFoundation.git", .upToNextMajor(from: "0.9.0"))
    ],
    targets: [
        .target(
            name: "Record3D",
            publicHeadersPath: "record3d/include",
            cxxSettings: [
                .headerSearchPath("record3d/../.."),
                .define("__APPLE__", .when(platforms: [.macOS])),
                .unsafeFlags(["-I/opt/homebrew/include"])
            ],
            linkerSettings: [
                .linkedLibrary("compression"),
                .linkedFramework("Foundation"),
                .linkedFramework("CoreGraphics"),
                .linkedFramework("ImageIO"),
                .unsafeFlags(["-L/opt/homebrew/lib", "-lusbmuxd-2.0", "-lplist-2.0", "-limobiledevice-glue-1.0"])
            ]
        ),
        // Modern Swift + C++ interop layer
        .target(
            name: "Record3DSwift",
            dependencies: [
                "Record3D",
                "ZIPFoundation"
            ],
            path: "Sources/Record3DSwift",
            swiftSettings: [
                .interoperabilityMode(.Cxx)
            ]
        ),
        .executableTarget(
            name: "Record3DExample",
            dependencies: ["Record3D", "Record3DSwift"],
            path: "Examples/Record3DExample",
            resources: [
                .copy("SwiftUIExample.entitlements")
            ],
            swiftSettings: [
                .interoperabilityMode(.Cxx)
            ],
        )
    ],
    cxxLanguageStandard: .cxx14
)
