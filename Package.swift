// swift-tools-version: 5.10
import PackageDescription
import Foundation

var rendererTargets: [Target] = [
    .target(
        name: "BTBHRendererCore",
        path: "Sources/BTBHRendererCore",
        publicHeadersPath: "include"
    ),
    .target(
        name: "BTBHRenderer",
        dependencies: ["BTBHRendererCore"],
        path: "Sources/BTBHRenderer",
        swiftSettings: [
            // The game keeps Debug builds playable; per-frame adapter work must
            // not remain at -Onone while the rest of the frame is optimized.
            .unsafeFlags(["-O"], .when(configuration: .debug))
        ]
    ),
    .target(
        name: "BTBHRendererGPUCore",
        path: "Sources/BTBHRendererGPUCore",
        publicHeadersPath: "include",
        cSettings: [
            .headerSearchPath("../../include"),
            .headerSearchPath("../../src/gpu"),
            .headerSearchPath("../../external/SDL/include"),
            .headerSearchPath("../../external/raylib/src/external"),
            .headerSearchPath("assimp-config"),
            .headerSearchPath("../../external/assimp/include"),
            .define("ASSIMP_DLL", .when(platforms: [.windows])),
            .define(
                "BTBH_GPU_HAS_ASSIMP",
                .when(platforms: [.macOS, .windows, .linux])
            ),
            .unsafeFlags(
                ["-fno-implicit-module-maps"],
                .when(platforms: [.macOS])
            ),
            // Keep assertions and debug symbols, but do not run cgltf/stb_image
            // at -O0 while the game imports its startup model set.
            .unsafeFlags(["-O"], .when(configuration: .debug))
        ],
        linkerSettings: [
            .linkedLibrary("SDL3-static", .when(platforms: [.windows])),
            .linkedLibrary("SDL3", .when(platforms: [.macOS, .linux])),
            .linkedLibrary("assimp", .when(platforms: [.macOS, .linux])),
            // Static SDL3 and Assimp from tools/build-gpu-game-linux.sh. SDL3 opens
            // X11, Wayland, ALSA/PulseAudio/PipeWire and Vulkan itself at runtime.
            .linkedLibrary("stdc++", .when(platforms: [.linux])),
            .linkedLibrary("z", .when(platforms: [.linux])),
            .linkedLibrary("m", .when(platforms: [.linux])),
            .linkedLibrary("dl", .when(platforms: [.linux])),
            .linkedLibrary("pthread", .when(platforms: [.linux])),
            .linkedLibrary("c++", .when(platforms: [.macOS])),
            .linkedLibrary("z", .when(platforms: [.macOS])),
            .linkedLibrary(
                "assimp-vc143-mt",
                .when(platforms: [.windows])
            ),
            .linkedLibrary("winmm", .when(platforms: [.windows])),
            .linkedLibrary("kernel32", .when(platforms: [.windows])),
            .linkedLibrary("gdi32", .when(platforms: [.windows])),
            .linkedLibrary("user32", .when(platforms: [.windows])),
            .linkedLibrary("shell32", .when(platforms: [.windows])),
            .linkedLibrary("ole32", .when(platforms: [.windows])),
            .linkedLibrary("oleaut32", .when(platforms: [.windows])),
            .linkedLibrary("imm32", .when(platforms: [.windows])),
            .linkedLibrary("version", .when(platforms: [.windows])),
            .linkedLibrary("setupapi", .when(platforms: [.windows])),
            .linkedLibrary("uuid", .when(platforms: [.windows])),
            .linkedLibrary("iconv", .when(platforms: [.macOS])),
            .linkedFramework("Foundation", .when(platforms: [.macOS])),
            .linkedFramework("Cocoa", .when(platforms: [.macOS])),
            .linkedFramework("CoreVideo", .when(platforms: [.macOS])),
            .linkedFramework("CoreMedia", .when(platforms: [.macOS])),
            .linkedFramework("IOKit", .when(platforms: [.macOS])),
            .linkedFramework("ForceFeedback", .when(platforms: [.macOS])),
            .linkedFramework("Carbon", .when(platforms: [.macOS])),
            .linkedFramework("CoreAudio", .when(platforms: [.macOS])),
            .linkedFramework("AudioToolbox", .when(platforms: [.macOS])),
            .linkedFramework("AVFoundation", .when(platforms: [.macOS])),
            .linkedFramework("GameController", .when(platforms: [.macOS])),
            .linkedFramework("CoreHaptics", .when(platforms: [.macOS])),
            .linkedFramework(
                "UniformTypeIdentifiers",
                .when(platforms: [.macOS])
            ),
            .linkedFramework("Metal", .when(platforms: [.macOS])),
            .linkedFramework("QuartzCore", .when(platforms: [.macOS]))
        ]
    ),
    .target(
        name: "BTBHRendererGPU",
        dependencies: ["BTBHRenderer", "BTBHRendererGPUCore"],
        path: "Sources/BTBHRendererGPU",
        swiftSettings: [
            .unsafeFlags(["-O"], .when(configuration: .debug))
        ]
    ),
    // The core's private rules for its tests (since 0.27.1): in no product, so nothing it exports reaches a host. The
    // tests used to call a hidden symbol of the core, which swiftbuild (Swift 6.4's default) can't link.
    .target(
        name: "BTBHRendererCoreTestSupport",
        dependencies: ["BTBHRendererCore"],
        path: "Tests/BTBHRendererCoreTestSupport",
        publicHeadersPath: "include"
    ),
    .testTarget(
        name: "BTBHRendererTests",
        dependencies: ["BTBHRenderer", "BTBHRendererCoreTestSupport"],
        path: "Tests/BTBHRendererTests"
    )
]

if ProcessInfo.processInfo.environment["BTBH_ENABLE_GPU_TESTS"] == "1" {
    rendererTargets.append(
        .testTarget(
            name: "BTBHRendererGPUTests",
            dependencies: [
                "BTBHRendererGPU",
                "BTBHRendererGPUCore",
            ],
            path: "Tests/BTBHRendererGPUTests"
        )
    )
}

let package = Package(
    name: "BTBHRenderer",
    platforms: [.macOS(.v12)],
    products: [
        .library(name: "BTBHRenderer", targets: ["BTBHRenderer"]),
        .library(name: "BTBHRendererGPU", targets: ["BTBHRendererGPU"])
    ],
    targets: rendererTargets
)
