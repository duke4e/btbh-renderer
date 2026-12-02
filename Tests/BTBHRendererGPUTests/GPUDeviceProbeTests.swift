import XCTest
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

    /// The pipeline cache through Swift (since 0.27.0): no path is `.off`; a path is `.empty` then `.loaded` with an
    /// SDL built with patches/sdl-vk-pipeline-cache.patch, `.unavailable` (nothing written) without it or on Metal.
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

        let folder = FileManager.default.temporaryDirectory
            .appendingPathComponent("btbh-pipeline-cache-swift-\(UUID().uuidString)")
        try FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
        defer { try? FileManager.default.removeItem(at: folder) }
        let file = folder.appendingPathComponent("pipelines.bin")

        let first = try GPUDeviceProbe(request: request, debugMode: false, pipelineCachePath: file.path)
        let status = try XCTUnwrap(first.pipelineCacheStatus)
        switch status.state {
        case .unavailable:
            XCTAssertTrue([.sdlUnpatched, .notVulkan].contains(status.reason), "\(status.reason)")
            XCTAssertTrue(status.message.hasPrefix("unavailable ("))
            XCTAssertTrue(first.savePipelineCache())
            first.shutdown()
            XCTAssertFalse(FileManager.default.fileExists(atPath: file.path))
        case .empty:
            XCTAssertEqual(status.reason, .noFile)
            XCTAssertGreaterThan(status.driverBytesAtLoad, 0)
            // (Nothing made yet: the empty cache's data is written, the file a valid one.)
            XCTAssertTrue(first.savePipelineCache())
            let saved = try XCTUnwrap(first.pipelineCacheStatus)
            XCTAssertEqual(saved.saves, 1)
            XCTAssertTrue(saved.saveMessage.hasPrefix("saved "))
            first.shutdown()
            XCTAssertTrue(FileManager.default.fileExists(atPath: file.path))
            XCTAssertFalse(FileManager.default.fileExists(atPath: file.path + ".tmp"))
            let second = try GPUDeviceProbe(request: request, debugMode: false, pipelineCachePath: file.path)
            let loaded = try XCTUnwrap(second.pipelineCacheStatus)
            XCTAssertEqual(loaded.state, .loaded)
            XCTAssertEqual(loaded.reason, .noReason)
            XCTAssertEqual(loaded.fileBytes, saved.savedBytes)
            XCTAssertTrue(loaded.message.hasPrefix("loaded: "))
            second.shutdown()
        default:
            XCTFail("unexpected pipeline cache state \(status.state): \(status.message)")
        }
    }
}
