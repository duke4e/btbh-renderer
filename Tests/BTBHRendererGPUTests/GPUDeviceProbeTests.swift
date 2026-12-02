import XCTest
import BTBHRendererGPUCore
@testable import BTBHRendererGPU

@preconcurrency @MainActor
final class GPUDeviceProbeTests: XCTestCase {
    func testPlatformProbeCreatesOnlyTheRequestedGPUDevice() throws {
        let request = GPUBackendRequest.platformDefault
        let probe = try GPUDeviceProbe(request: request, debugMode: true)
        XCTAssertEqual(probe.diagnostics.requestedDriver, request.driverName)
        XCTAssertEqual(probe.diagnostics.actualDriver, request.driverName)
        XCTAssertTrue(probe.diagnostics.hardwareAccelerated)
        XCTAssertEqual(probe.diagnostics.missingFeatureMask, 0)
        XCTAssertNotEqual(probe.diagnostics.supportedFeatureMask, 0)

        probe.shutdown()
        probe.shutdown()
        XCTAssertTrue(probe.isShutdown)
    }

    /// A first canvas present on the window: the canvas's pipelines (made on its first present, whatever it draws).
    private func presentEmptyCanvas(_ probe: GPUWindowProbe) throws {
        let request = GPUBackendRequest.platformDefault
        let shaderExtension = request == .vulkan ? "spv" : "metallib"
        let shaderFormat = request == .vulkan ? BTBH_GPU_SHADER_FORMAT_SPIRV : BTBH_GPU_SHADER_FORMAT_METALLIB
        let environment = ProcessInfo.processInfo.environment
        let directory = URL(fileURLWithPath: environment["BTBH_GPU_SHADER_DIR"] ?? "")
        func path(_ name: String) -> String {
            directory.appendingPathComponent("\(name).\(shaderExtension)").path
        }
        try probe.presentCanvas(
            vertexShaderPath: path("production_canvas.vert"),
            fragmentShaderPath: path("production_canvas.frag"),
            texturedFragmentShaderPath: path("production_canvas_textured.frag"),
            shaderFormat: shaderFormat,
            vertices: [],
            batches: [],
            passes: [.init(firstBatch: 0, batchCount: 0, target: nil, clearColor: nil, screenClearToken: nil)]
        )
    }

    /// The pipeline cache through Swift (since 0.27.0): no path is `.off`; a path is `.empty` (an empty cache isn't
    /// written), then a canvas's pipelines saved and `.loaded` with an SDL built with patches/sdl-vk-pipeline-cache.patch,
    /// `.unavailable` (nothing written) without it or on Metal.
    func testPipelineCacheStatusAndSave() throws {
        let request = GPUBackendRequest.platformDefault
        let plain = try GPUDeviceProbe(request: request, debugMode: false)
        let off = try XCTUnwrap(plain.pipelineCacheStatus)
        XCTAssertEqual(off.state, .off)
        XCTAssertEqual(off.reason, .noReason)
        XCTAssertEqual(off.message, "")
        XCTAssertTrue(plain.savePipelineCache())
        plain.shutdown()
        XCTAssertNil(plain.pipelineCacheStatus)
        XCTAssertFalse(plain.savePipelineCache())
        guard ProcessInfo.processInfo.environment["BTBH_GPU_SHADER_DIR"] != nil else {
            throw XCTSkip("BTBH_GPU_SHADER_DIR names no shader folder for the canvas")
        }

        let folder = FileManager.default.temporaryDirectory
            .appendingPathComponent("btbh-pipeline-cache-swift-\(UUID().uuidString)")
        try FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
        defer { try? FileManager.default.removeItem(at: folder) }
        let file = folder.appendingPathComponent("pipelines.bin")

        let first = try GPUWindowProbe(
            request: request,
            title: "BTBH pipeline cache",
            width: 64,
            height: 64,
            hidden: true,
            debugMode: false,
            pipelineCachePath: file.path
        )
        let status = try XCTUnwrap(first.pipelineCacheStatus)
        switch status.state {
        case .unavailable:
            XCTAssertTrue([.sdlUnpatched, .notVulkan].contains(status.reason), "\(status.reason)")
            XCTAssertTrue(status.message.hasPrefix("unavailable ("))
            try presentEmptyCanvas(first)
            XCTAssertTrue(first.savePipelineCache())
            first.shutdown()
            XCTAssertEqual(try FileManager.default.contentsOfDirectory(atPath: folder.path), [])
        case .empty:
            XCTAssertEqual(status.reason, .noFile)
            XCTAssertGreaterThan(status.driverBytesAtLoad, 0)
            // (Nothing made yet: an empty cache isn't written.)
            XCTAssertTrue(first.savePipelineCache())
            let empty = try XCTUnwrap(first.pipelineCacheStatus)
            XCTAssertEqual(empty.saves, 0)
            XCTAssertEqual(empty.unchangedSaves, 1)
            XCTAssertTrue(empty.saveMessage.contains("the driver's cache is empty"), empty.saveMessage)
            XCTAssertFalse(FileManager.default.fileExists(atPath: file.path))
            try presentEmptyCanvas(first)
            XCTAssertTrue(first.savePipelineCache())
            let saved = try XCTUnwrap(first.pipelineCacheStatus)
            XCTAssertEqual(saved.saves, 1)
            XCTAssertTrue(saved.saveMessage.hasPrefix("saved "), saved.saveMessage)
            first.shutdown()
            // (The file, and no temporary beside it.)
            XCTAssertEqual(try FileManager.default.contentsOfDirectory(atPath: folder.path), ["pipelines.bin"])
            let second = try GPUDeviceProbe(request: request, debugMode: false, pipelineCachePath: file.path)
            let loaded = try XCTUnwrap(second.pipelineCacheStatus)
            XCTAssertEqual(loaded.state, .loaded)
            XCTAssertEqual(loaded.reason, .noReason)
            XCTAssertGreaterThanOrEqual(loaded.fileBytes, saved.savedBytes)
            XCTAssertGreaterThan(loaded.driverBytesAtLoad, empty.driverBytesAtLoad)
            XCTAssertTrue(loaded.message.hasPrefix("loaded: "))
            second.shutdown()
        default:
            XCTFail("unexpected pipeline cache state \(status.state): \(status.message)")
        }
    }
}
