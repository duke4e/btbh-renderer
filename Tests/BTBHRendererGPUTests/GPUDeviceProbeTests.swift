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

    /// The lean surface detail's bake through Swift (since 0.34.0, RFC 0031): a device without the flag says so and
    /// holds nothing; an explicit one says so; a missing shader throws the renderer's words and holds nothing; with
    /// the shader folder, the bake is `.baked` (4,194,300 bytes, held by the device), again `.held` at no cost; a
    /// device shut down has no status and throws.
    func testLeanDetailBakeThroughSwift() throws {
        let request = GPUBackendRequest.platformDefault
        let plain = try GPUDeviceProbe(request: request, debugMode: false)
        let none = try XCTUnwrap(plain.leanDetailStatus)
        XCTAssertEqual(none.source, .notHeld)
        XCTAssertFalse(none.isHeld)
        XCTAssertFalse(none.isExplicit)
        XCTAssertEqual(none.refusedCalls, 0)
        XCTAssertEqual(none.bytes, 0)
        plain.shutdown()

        let probe = try GPUDeviceProbe(request: request, debugMode: false, leanDetailExplicit: true)
        let fresh = try XCTUnwrap(probe.leanDetailStatus)
        XCTAssertTrue(fresh.isExplicit)
        XCTAssertEqual(fresh.source, .notHeld)
        // (The files named as the call wants them, in the device's format, in a folder that isn't there.)
        let shaderExtension = request == .vulkan ? "spv" : "metallib"
        let missing = FileManager.default.temporaryDirectory
            .appendingPathComponent("btbh-lean-detail-\(UUID().uuidString)")
        let missingBake = missing.appendingPathComponent("production_detail_bake.frag.\(shaderExtension)").path
        let missingPost = missing.appendingPathComponent("production_post.vert.\(shaderExtension)").path
        XCTAssertThrowsError(try probe.bakeLeanDetail(
            bakeFragmentShaderPath: missingBake,
            postVertexShaderPath: missingPost
        )) { error in
            guard case let GPULeanDetailBakeError.failed(result, message) = error else {
                return XCTFail("\(error)")
            }
            XCTAssertEqual(result, Int32(truncatingIfNeeded: BTBH_GPU_INVALID_ARGUMENT.rawValue))
            XCTAssertTrue(
                message.hasPrefix("btbh_gpu_device_bake_lean_detail: production_detail_bake.frag.\(shaderExtension), "),
                message
            )
        }
        let failed = try XCTUnwrap(probe.leanDetailStatus)
        XCTAssertFalse(failed.isHeld)
        XCTAssertEqual(failed.bytes, 0)

        guard let folder = ProcessInfo.processInfo.environment["BTBH_GPU_SHADER_DIR"] else {
            probe.shutdown()
            throw XCTSkip("BTBH_GPU_SHADER_DIR names no shader folder for the bake")
        }
        let directory = URL(fileURLWithPath: folder)
        func path(_ name: String) -> String {
            directory.appendingPathComponent("\(name).\(shaderExtension)").path
        }
        let baked = try probe.bakeLeanDetail(
            bakeFragmentShaderPath: path("production_detail_bake.frag"),
            postVertexShaderPath: path("production_post.vert")
        )
        XCTAssertEqual(baked.source, .baked)
        XCTAssertTrue(baked.isHeld)
        XCTAssertTrue(baked.isHeldByDevice)
        XCTAssertEqual(baked.bytes, 4_194_300)
        XCTAssertGreaterThan(baked.milliseconds, 0)
        XCTAssertTrue(baked.message.hasPrefix("baked by btbh_gpu_device_bake_lean_detail in "), baked.message)
        let again = try probe.bakeLeanDetail(
            bakeFragmentShaderPath: path("production_detail_bake.frag"),
            postVertexShaderPath: path("production_post.vert")
        )
        XCTAssertEqual(again.source, .held)
        XCTAssertEqual(again.milliseconds, 0)
        let status = try XCTUnwrap(probe.leanDetailStatus)
        XCTAssertEqual(status.source, .baked)
        XCTAssertEqual(status.milliseconds, baked.milliseconds)
        probe.shutdown()
        XCTAssertNil(probe.leanDetailStatus)
        XCTAssertThrowsError(try probe.bakeLeanDetail(
            bakeFragmentShaderPath: path("production_detail_bake.frag"),
            postVertexShaderPath: path("production_post.vert")
        )) { error in
            XCTAssertEqual(error as? GPULeanDetailBakeError, .failed(
                result: Int32(truncatingIfNeeded: BTBH_GPU_INVALID_ARGUMENT.rawValue),
                message: "btbh_gpu_device_bake_lean_detail: the device is NULL or shut down"
            ))
        }
    }
}
