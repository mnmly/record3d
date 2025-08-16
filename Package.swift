// swift-tools-version: 5.9
import PackageDescription

let package = Package(
    name: "Record3D",
    platforms: [
        .macOS(.v10_15),
        .iOS(.v13)
    ],
    products: [
        .library(
            name: "Record3D",
            targets: ["Record3D"]
        )
    ],
    targets: [
        .target(
            name: "Record3D",
            publicHeadersPath: "record3d/include",
            cxxSettings: [
                .define("__APPLE__", .when(platforms: [.macOS])),
                .unsafeFlags(["-I/opt/homebrew/include"])
            ],
            linkerSettings: [
                .linkedFramework("Foundation"),
                // .linkedFramework("Compression"),
                .linkedFramework("CoreGraphics"),
                .linkedFramework("ImageIO"),
                .unsafeFlags(["-L/opt/homebrew/lib", "-lusbmuxd-2.0", "-lplist-2.0", "-limobiledevice-glue-1.0"])
            ]
        )
    ],
    cxxLanguageStandard: .cxx14
)