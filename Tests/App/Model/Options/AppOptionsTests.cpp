#include <catch2/catch_test_macros.hpp>

#include "App/Model/Options/AppOptions.h"
#include "Render/Renderer/Renderer.h"

#include <array>
#include <cstddef>
#include <span>
#include <string_view>
#include <vector>

using namespace lmx;
using namespace lmx::app;

//======================================================================================================================
TEST_CASE("session startup is limited to the windowed editor", "[app][options]") {
    const auto windowed = parseAppOptions(std::array<std::string_view, 1>{"--session"});
    REQUIRE(windowed.has_value());
    CHECK(windowed->session);
    const auto defaults = parseAppOptions({});
    REQUIRE(defaults.has_value());
    CHECK_FALSE(defaults->session);
    for (const auto mode : {"--screenshot", "--capture-sequence", "--measure"}) {
        const std::array<std::string_view, 3> arguments{"--session", mode, "x.png"};
        const auto parsed = parseAppOptions(arguments);
        REQUIRE_FALSE(parsed.has_value());
        CHECK(parsed.error().message.find("windowed editor") != std::string::npos);
        const std::array<std::string_view, 3> reversed{mode, "x.png", "--session"};
        const auto reversedParsed = parseAppOptions(reversed);
        REQUIRE_FALSE(reversedParsed.has_value());
        CHECK(reversedParsed.error().message.find("windowed editor") != std::string::npos);
    }
}

//======================================================================================================================
TEST_CASE("app options default to a windowed Sponza scene", "[app][options]") {
    const AppOptionsResult result = parseAppOptions({});

    REQUIRE(result);
    REQUIRE(result->mode == RunMode::Windowed);
    REQUIRE(lmx::scenes::sceneIdString(result->initialScene) == "sponza");
    REQUIRE(result->screenshotPath.empty());
    REQUIRE(result->maximized);
    REQUIRE(result->renderScale == 1.0f);
}

//======================================================================================================================
TEST_CASE("--windowed clears the maximized default", "[app][options]") {
    constexpr std::array arguments = {std::string_view{"--windowed"}};
    const AppOptionsResult result = parseAppOptions(arguments);

    REQUIRE(result);
    REQUIRE_FALSE(result->maximized);
}

//======================================================================================================================
TEST_CASE("--windowed composes with --scene", "[app][options]") {
    constexpr std::array arguments = {std::string_view{"--scene"}, std::string_view{"material-lab"},
                                      std::string_view{"--windowed"}};
    const AppOptionsResult result = parseAppOptions(arguments);

    REQUIRE(result);
    REQUIRE_FALSE(result->maximized);
    REQUIRE(lmx::scenes::sceneIdString(result->initialScene) == "material-lab");
}

//======================================================================================================================
TEST_CASE("--windowed is irrelevant but accepted in screenshot mode", "[app][options]") {
    constexpr std::array arguments = {std::string_view{"--windowed"},
                                      std::string_view{"--screenshot"},
                                      std::string_view{"capture.bmp"}};
    const AppOptionsResult result = parseAppOptions(arguments);

    REQUIRE(result);
    REQUIRE(result->mode == RunMode::Screenshot);
    REQUIRE_FALSE(result->maximized);
    REQUIRE(result->screenshotPath == "capture.bmp");
}

//======================================================================================================================
TEST_CASE("app options select screenshot mode and a stable scene ID", "[app][options]") {
    constexpr std::array arguments = {std::string_view{"--scene"}, std::string_view{"sponza"},
                                      std::string_view{"--screenshot"},
                                      std::string_view{"capture.bmp"}};
    const AppOptionsResult result = parseAppOptions(arguments);

    REQUIRE(result);
    REQUIRE(result->mode == RunMode::Screenshot);
    REQUIRE(lmx::scenes::sceneIdString(result->initialScene) == "sponza");
    REQUIRE(result->screenshotPath == "capture.bmp");
}

//======================================================================================================================
TEST_CASE("an empty screenshot path preserves windowed mode", "[app][options]") {
    constexpr std::array arguments = {std::string_view{"--screenshot"}, std::string_view{""}};
    const AppOptionsResult result = parseAppOptions(arguments);

    REQUIRE(result);
    REQUIRE(result->mode == RunMode::Windowed);
    REQUIRE(result->screenshotPath.empty());
}

//======================================================================================================================
TEST_CASE("app options reject unknown scene IDs", "[app][options]") {
    constexpr std::array arguments = {std::string_view{"--scene"}, std::string_view{"Sponza"}};
    const AppOptionsResult result = parseAppOptions(arguments);

    REQUIRE_FALSE(result);
    REQUIRE(result.error().message ==
            "unknown scene ID 'Sponza'; valid IDs: sponza, material-lab, temporal-lab, "
            "san-miguel, visibility-lab, light-lab");
}

//======================================================================================================================
TEST_CASE("app options reject missing option values", "[app][options]") {
    constexpr std::array screenshot = {std::string_view{"--screenshot"}};
    constexpr std::array scene = {std::string_view{"--scene"}};

    const AppOptionsResult screenshotResult = parseAppOptions(screenshot);
    const AppOptionsResult sceneResult = parseAppOptions(scene);

    REQUIRE_FALSE(screenshotResult);
    REQUIRE(screenshotResult.error().message ==
            "--screenshot needs an output path: App --screenshot <out.png|out.bmp>");
    REQUIRE_FALSE(sceneResult);
    REQUIRE(sceneResult.error().message ==
            "--scene needs an ID or document path: App --scene "
            "<sponza|material-lab|temporal-lab|san-miguel|visibility-lab|"
            "light-lab|path>");
}

//======================================================================================================================
TEST_CASE("app options reject unknown arguments", "[app][options]") {
    constexpr std::array arguments = {std::string_view{"--unknown"}};
    const AppOptionsResult result = parseAppOptions(arguments);

    REQUIRE_FALSE(result);
    REQUIRE(result.error().message ==
            "unknown argument '--unknown'; usage: App [--screenshot <out.png|out.bmp>] [--scene "
            "<sponza|material-lab|temporal-lab|san-miguel|visibility-lab|"
            "light-lab|path>"
            "] [--windowed] [--session] [--appearance <auto|light|dark>] "
            "[--open-window <performance|graph|gallery|session>] "
            "[--frames <N>] [--temporal <off|raw|taa|metalfx>] "
            "[--temporal-view <off|motion|reprojection|reprojected|rejection|weight|age>] "
            "[--render-scale <0.5..1.0>] [--capture-sequence <directory> --warmup <N> "
            "--capture-format <png|bmp>] [--measure <out.json> --unscored] "
            "[--visibility <cull|off>] [--classify <cpu|gpu>] [--classify-check] "
            "[--submission <direct|indirect|batched>] "
            "[--lab-instances <1..1048576>] [--lab-occluders <0..1024>] "
            "[--lab-layout <ground|lattice>] "
            "[--lab-lights <1..4096>] [--lab-light-pile <0..4096>] "
            "[--light-check] [--light-view <off|count|overflow|missed>] [--local-lights "
            "<off|direct|clustered>] [--local-light-rig <on|off>] "
            "[--occlusion <on|off>] [--occlusion-check] [--hzb-level <k>] "
            "[--measure-camera <track|initial>] "
            "(--screenshot saves the last of N frames; --capture-sequence saves N frames "
            "after W unsaved warmup frames)");
}

//======================================================================================================================
TEST_CASE("app options default to one frame with native TAA on", "[app][options]") {
    const AppOptionsResult result = parseAppOptions({});

    REQUIRE(result);
    REQUIRE(result->frames == 1);
    REQUIRE(result->temporal == TemporalMode::Taa);
    REQUIRE(result->temporalView == render::TemporalDebugView::Off);
}

//======================================================================================================================
TEST_CASE("--frames sets the frame count", "[app][options]") {
    constexpr std::array arguments = {std::string_view{"--frames"}, std::string_view{"4"}};
    const AppOptionsResult result = parseAppOptions(arguments);

    REQUIRE(result);
    REQUIRE(result->frames == 4);
}

//======================================================================================================================
TEST_CASE("--frames rejects zero, negative and non-numeric counts", "[app][options]") {
    constexpr std::array zero = {std::string_view{"--frames"}, std::string_view{"0"}};
    constexpr std::array negative = {std::string_view{"--frames"}, std::string_view{"-1"}};
    constexpr std::array nonNumeric = {std::string_view{"--frames"}, std::string_view{"four"}};

    const AppOptionsResult zeroResult = parseAppOptions(zero);
    const AppOptionsResult negativeResult = parseAppOptions(negative);
    const AppOptionsResult nonNumericResult = parseAppOptions(nonNumeric);

    REQUIRE_FALSE(zeroResult);
    REQUIRE(zeroResult.error().message ==
            "--frames needs a positive integer: App --frames <N> (N >= 1)");
    REQUIRE_FALSE(negativeResult);
    REQUIRE(negativeResult.error().message ==
            "--frames needs a positive integer: App --frames <N> (N >= 1)");
    REQUIRE_FALSE(nonNumericResult);
    REQUIRE(nonNumericResult.error().message ==
            "--frames needs a positive integer: App --frames <N> (N >= 1)");
}

//======================================================================================================================
TEST_CASE("--frames needs a value", "[app][options]") {
    constexpr std::array arguments = {std::string_view{"--frames"}};
    const AppOptionsResult result = parseAppOptions(arguments);

    REQUIRE_FALSE(result);
    REQUIRE(result.error().message == "--frames needs a count: App --frames <N> (N >= 1)");
}

//======================================================================================================================
TEST_CASE("bare --temporal means taa", "[app][options]") {
    constexpr std::array arguments = {std::string_view{"--temporal"}};
    const AppOptionsResult result = parseAppOptions(arguments);

    REQUIRE(result);
    REQUIRE(result->temporal == TemporalMode::Taa);
    REQUIRE(result->temporalView == render::TemporalDebugView::Off);
}

//======================================================================================================================
TEST_CASE("--temporal accepts off, raw and taa", "[app][options]") {
    constexpr std::array off = {std::string_view{"--temporal"}, std::string_view{"off"}};
    constexpr std::array raw = {std::string_view{"--temporal"}, std::string_view{"raw"}};
    constexpr std::array taa = {std::string_view{"--temporal"}, std::string_view{"taa"}};

    const AppOptionsResult offResult = parseAppOptions(off);
    const AppOptionsResult rawResult = parseAppOptions(raw);
    const AppOptionsResult taaResult = parseAppOptions(taa);

    REQUIRE(offResult);
    REQUIRE(offResult->temporal == TemporalMode::Off);
    REQUIRE(rawResult);
    REQUIRE(rawResult->temporal == TemporalMode::Raw);
    REQUIRE(taaResult);
    REQUIRE(taaResult->temporal == TemporalMode::Taa);
}

//======================================================================================================================
// A following token starting with "--" is the next option, not a value -- --temporal defaults to
// taa when followed immediately by another flag.
TEST_CASE("--temporal followed by another flag defaults to taa", "[app][options]") {
    constexpr std::array arguments = {std::string_view{"--temporal"},
                                      std::string_view{"--windowed"}};
    const AppOptionsResult result = parseAppOptions(arguments);

    REQUIRE(result);
    REQUIRE(result->temporal == TemporalMode::Taa);
    REQUIRE_FALSE(result->maximized);
}

//======================================================================================================================
TEST_CASE("--temporal rejects an unknown value, naming the accepted ones", "[app][options]") {
    constexpr std::array arguments = {std::string_view{"--temporal"}, std::string_view{"sideways"}};
    const AppOptionsResult result = parseAppOptions(arguments);

    REQUIRE_FALSE(result);
    REQUIRE(result.error().message ==
            "--temporal needs one of off|raw|taa|metalfx, got 'sideways'");
}

//======================================================================================================================
TEST_CASE("--temporal-view accepts every named diagnostic without changing the mode",
          "[app][options]") {
    constexpr std::array off = {std::string_view{"--temporal-view"}, std::string_view{"off"}};
    constexpr std::array motion = {std::string_view{"--temporal-view"}, std::string_view{"motion"}};
    constexpr std::array reprojection = {std::string_view{"--temporal-view"},
                                         std::string_view{"reprojection"}};
    constexpr std::array reprojected = {std::string_view{"--temporal-view"},
                                        std::string_view{"reprojected"}};
    constexpr std::array rejection = {std::string_view{"--temporal-view"},
                                      std::string_view{"rejection"}};
    constexpr std::array weight = {std::string_view{"--temporal-view"}, std::string_view{"weight"}};
    constexpr std::array age = {std::string_view{"--temporal-view"}, std::string_view{"age"}};

    const AppOptionsResult offResult = parseAppOptions(off);
    const AppOptionsResult motionResult = parseAppOptions(motion);
    const AppOptionsResult reprojectionResult = parseAppOptions(reprojection);
    const AppOptionsResult reprojectedResult = parseAppOptions(reprojected);
    const AppOptionsResult rejectionResult = parseAppOptions(rejection);
    const AppOptionsResult weightResult = parseAppOptions(weight);
    const AppOptionsResult ageResult = parseAppOptions(age);

    REQUIRE(offResult);
    REQUIRE(offResult->temporal == TemporalMode::Taa);
    REQUIRE(offResult->temporalView == render::TemporalDebugView::Off);
    REQUIRE(motionResult);
    REQUIRE(motionResult->temporal == TemporalMode::Taa);
    REQUIRE(motionResult->temporalView == render::TemporalDebugView::MotionVectors);
    REQUIRE(reprojectionResult);
    REQUIRE(reprojectionResult->temporalView == render::TemporalDebugView::ReprojectionError);
    REQUIRE(reprojectedResult);
    REQUIRE(reprojectedResult->temporalView == render::TemporalDebugView::ReprojectedHistory);
    REQUIRE(rejectionResult);
    REQUIRE(rejectionResult->temporalView == render::TemporalDebugView::RejectionMask);
    REQUIRE(weightResult);
    REQUIRE(weightResult->temporalView == render::TemporalDebugView::BlendWeight);
    REQUIRE(ageResult);
    REQUIRE(ageResult->temporalView == render::TemporalDebugView::HistoryAge);
}

//======================================================================================================================
TEST_CASE("--temporal-view rejects an unknown value, naming the accepted ones", "[app][options]") {
    constexpr std::array arguments = {std::string_view{"--temporal-view"},
                                      std::string_view{"sideways"}};
    const AppOptionsResult result = parseAppOptions(arguments);

    REQUIRE_FALSE(result);
    REQUIRE(result.error().message ==
            "--temporal-view needs one of "
            "off|motion|reprojection|reprojected|rejection|weight|age, got 'sideways'");
}

//======================================================================================================================
TEST_CASE("--temporal-view needs a value", "[app][options]") {
    constexpr std::array arguments = {std::string_view{"--temporal-view"}};
    const AppOptionsResult result = parseAppOptions(arguments);

    REQUIRE_FALSE(result);
    REQUIRE(result.error().message == "--temporal-view needs a value: App --temporal-view "
                                      "<off|motion|reprojection|reprojected|rejection|weight|age>");
}

//======================================================================================================================
TEST_CASE("--temporal off combined with a non-off view is an error naming both flags",
          "[app][options]") {
    constexpr std::array arguments = {std::string_view{"--temporal"}, std::string_view{"off"},
                                      std::string_view{"--temporal-view"},
                                      std::string_view{"motion"}};
    const AppOptionsResult result = parseAppOptions(arguments);

    REQUIRE_FALSE(result);
    REQUIRE(result.error().message ==
            "--temporal off conflicts with --temporal-view motion: the temporal path must run to "
            "draw a diagnostic view");
}

//======================================================================================================================
TEST_CASE("--temporal off combined with --temporal-view off is not an error", "[app][options]") {
    constexpr std::array arguments = {std::string_view{"--temporal"}, std::string_view{"off"},
                                      std::string_view{"--temporal-view"}, std::string_view{"off"}};
    const AppOptionsResult result = parseAppOptions(arguments);

    REQUIRE(result);
    REQUIRE(result->temporal == TemporalMode::Off);
    REQUIRE(result->temporalView == render::TemporalDebugView::Off);
}

//======================================================================================================================
TEST_CASE("repeated --temporal and --temporal-view keep the last value", "[app][options]") {
    constexpr std::array arguments = {
        std::string_view{"--temporal"},      std::string_view{"raw"},
        std::string_view{"--temporal-view"}, std::string_view{"motion"},
        std::string_view{"--temporal"},      std::string_view{"taa"},
        std::string_view{"--temporal-view"}, std::string_view{"age"},
    };
    const AppOptionsResult result = parseAppOptions(arguments);

    REQUIRE(result);
    REQUIRE(result->temporal == TemporalMode::Taa);
    REQUIRE(result->temporalView == render::TemporalDebugView::HistoryAge);
}

//======================================================================================================================
TEST_CASE("--render-scale accepts the boundary value 0.5", "[app][options]") {
    constexpr std::array arguments = {std::string_view{"--render-scale"}, std::string_view{"0.5"}};
    const AppOptionsResult result = parseAppOptions(arguments);

    REQUIRE(result);
    REQUIRE(result->renderScale == 0.5f);
}

//======================================================================================================================
TEST_CASE("--render-scale rejects a value below the accepted range", "[app][options]") {
    constexpr std::array arguments = {std::string_view{"--render-scale"}, std::string_view{"0.4"}};
    const AppOptionsResult result = parseAppOptions(arguments);

    REQUIRE_FALSE(result);
    REQUIRE(result.error().message == "--render-scale needs a value in [0.5, 1.0], got '0.4'");
}

//======================================================================================================================
TEST_CASE("--render-scale rejects a value above the accepted range", "[app][options]") {
    constexpr std::array arguments = {std::string_view{"--render-scale"}, std::string_view{"1.5"}};
    const AppOptionsResult result = parseAppOptions(arguments);

    REQUIRE_FALSE(result);
    REQUIRE(result.error().message == "--render-scale needs a value in [0.5, 1.0], got '1.5'");
}

//======================================================================================================================
TEST_CASE("--render-scale needs a value", "[app][options]") {
    constexpr std::array arguments = {std::string_view{"--render-scale"}};
    const AppOptionsResult result = parseAppOptions(arguments);

    REQUIRE_FALSE(result);
    REQUIRE(result.error().message ==
            "--render-scale needs a value: App --render-scale <0.5..1.0>");
}

//======================================================================================================================
TEST_CASE("--render-scale below 1.0 conflicts with --temporal off", "[app][options]") {
    constexpr std::array arguments = {std::string_view{"--temporal"}, std::string_view{"off"},
                                      std::string_view{"--render-scale"}, std::string_view{"0.75"}};
    const AppOptionsResult result = parseAppOptions(arguments);

    REQUIRE_FALSE(result);
    REQUIRE(result.error().message ==
            "--temporal off conflicts with --render-scale: the temporal path must run to "
            "reconstruct a render scale below 1.0");
}

//======================================================================================================================
TEST_CASE("--render-scale 1.0 combined with --temporal off is not an error", "[app][options]") {
    constexpr std::array arguments = {std::string_view{"--temporal"}, std::string_view{"off"},
                                      std::string_view{"--render-scale"}, std::string_view{"1.0"}};
    const AppOptionsResult result = parseAppOptions(arguments);

    REQUIRE(result);
    REQUIRE(result->temporal == TemporalMode::Off);
    REQUIRE(result->renderScale == 1.0f);
}

//======================================================================================================================
// The CLI text is generated from the catalog (Source/App/Model/Options/AppOptions.cpp's
// sceneIdList), not a second hardcoded list -- this pins the catalog's own order/content so the two
// cannot drift.
TEST_CASE("the scene catalog's stable IDs match what the CLI advertises", "[app][options]") {
    const std::array<std::string_view, 6> expected = {
        "sponza", "material-lab", "temporal-lab", "san-miguel", "visibility-lab", "light-lab"};
    const std::span<const std::string_view> ids = lmx::scenes::sceneStableIds();

    REQUIRE(ids.size() == expected.size());
    for (size_t i = 0; i < expected.size(); ++i) {
        REQUIRE(ids[i] == expected[i]);
    }
}

//======================================================================================================================
TEST_CASE("app options keep the last repeated values and ignore a bare separator",
          "[app][options]") {
    constexpr std::array arguments = {
        std::string_view{"--scene"},      std::string_view{"sponza"},
        std::string_view{"--"},           std::string_view{"--scene"},
        std::string_view{"material-lab"}, std::string_view{"--screenshot"},
        std::string_view{"first.bmp"},    std::string_view{"--screenshot"},
        std::string_view{"last.bmp"},
    };
    const AppOptionsResult result = parseAppOptions(arguments);

    REQUIRE(result);
    REQUIRE(result->mode == RunMode::Screenshot);
    REQUIRE(lmx::scenes::sceneIdString(result->initialScene) == "material-lab");
    REQUIRE(result->screenshotPath == "last.bmp");
}

//======================================================================================================================
TEST_CASE("--temporal metalfx selects vendor reconstruction in either run mode", "[app][options]") {
    const std::array arguments = {std::string_view{"--temporal"}, std::string_view{"metalfx"}};
    const auto result = parseAppOptions(arguments);
    REQUIRE(result);
    REQUIRE(result->mode == RunMode::Windowed);
    REQUIRE(result->temporal == TemporalMode::Vendor);
    REQUIRE(temporalReconstructionMode(result->temporal) ==
            render::ReconstructionMode::VendorTemporal);
    REQUIRE(temporalReconstructionMode(TemporalMode::Taa) == render::ReconstructionMode::NativeTaa);
    REQUIRE(temporalReconstructionMode(TemporalMode::Raw) == render::ReconstructionMode::Raw);

    const std::array screenshot = {
        std::string_view{"--temporal"},     std::string_view{"metalfx"},
        std::string_view{"--screenshot"},   std::string_view{"vendor.bmp"},
        std::string_view{"--render-scale"}, std::string_view{"0.5"}};
    const auto offscreen = parseAppOptions(screenshot);
    REQUIRE(offscreen);
    REQUIRE(offscreen->temporal == TemporalMode::Vendor);
    REQUIRE(offscreen->renderScale == 0.5f);
}

//======================================================================================================================
TEST_CASE("vendor command-line diagnostics accept engine views and reject native internals",
          "[app][options]") {
    for (std::string_view view : {"off", "motion", "reprojection", "reprojected"}) {
        const std::array arguments = {std::string_view{"--temporal"}, std::string_view{"metalfx"},
                                      std::string_view{"--temporal-view"}, view};
        CAPTURE(view);
        REQUIRE(parseAppOptions(arguments));
    }
    for (std::string_view view : {"rejection", "weight", "age"}) {
        for (bool modeFirst : {true, false}) {
            const std::array modeThenView = {std::string_view{"--temporal"},
                                             std::string_view{"metalfx"},
                                             std::string_view{"--temporal-view"}, view};
            const std::array viewThenMode = {std::string_view{"--temporal-view"}, view,
                                             std::string_view{"--temporal"},
                                             std::string_view{"metalfx"}};
            const auto result = parseAppOptions(modeFirst ? modeThenView : viewThenMode);
            CAPTURE(view, modeFirst);
            REQUIRE_FALSE(result);
            REQUIRE(result.error().message.contains("native reconstruction"));
        }
    }
}

//======================================================================================================================
TEST_CASE("capture sequences separate saved frames from warmup", "[app][options]") {
    const std::array arguments = {
        std::string_view{"--capture-sequence"}, std::string_view{"sequence"},
        std::string_view{"--frames"},           std::string_view{"120"},
        std::string_view{"--warmup"},           std::string_view{"32"},
        std::string_view{"--temporal"},         std::string_view{"metalfx"}};
    const auto result = parseAppOptions(arguments);
    REQUIRE(result);
    REQUIRE(result->mode == RunMode::CaptureSequence);
    REQUIRE(result->captureSequencePath == "sequence");
    REQUIRE(result->frames == 120);
    REQUIRE(result->warmup == 32);
    REQUIRE(result->temporal == TemporalMode::Vendor);
}

//======================================================================================================================
TEST_CASE("capture options reject conflicting output and invalid warmup", "[app][options]") {
    const std::vector<std::vector<std::string_view>> invalid = {
        {"--capture-sequence"},
        {"--capture-sequence", ""},
        {"--capture-sequence", "--frames"},
        {"--capture-sequence", "seq", "--screenshot", "out.bmp"},
        {"--warmup", "32"},
        {"--capture-sequence", "seq", "--warmup", "-1"},
        {"--capture-sequence", "seq", "--warmup", "1.5"},
        {"--capture-sequence", "seq", "--render-scale", "nan"},
        {"--capture-sequence", "seq", "--render-scale", "inf"},
        {"--capture-sequence", "seq", "--warmup", "4294967295", "--frames", "1"}};
    for (const auto& arguments : invalid) {
        REQUIRE_FALSE(parseAppOptions(arguments));
    }
    const std::array valid = {std::string_view{"--capture-sequence"}, std::string_view{"seq"},
                              std::string_view{"--warmup"}, std::string_view{"0"}};
    const auto result = parseAppOptions(valid);
    REQUIRE(result);
    REQUIRE(result->warmup == 0);
    REQUIRE(result->frames == 1);
}

//======================================================================================================================
TEST_CASE("screenshot extension declares its container", "[app][options]") {
    for (std::string_view filename : {"out.png", "out.bmp"}) {
        const std::array arguments = {std::string_view{"--screenshot"}, filename};
        const auto result = parseAppOptions(arguments);
        REQUIRE(result);
        REQUIRE(result->screenshotPath == filename);
    }
    for (std::string_view filename : {"out.tga", "out", "out.jpeg"}) {
        const std::array arguments = {std::string_view{"--screenshot"}, filename};
        const auto result = parseAppOptions(arguments);
        REQUIRE_FALSE(result);
        REQUIRE(result.error().message.contains(".png"));
        REQUIRE(result.error().message.contains(".bmp"));
    }
}

//======================================================================================================================
TEST_CASE("sequence container defaults to PNG and accepts an explicit BMP override",
          "[app][options]") {
    const std::array defaults = {std::string_view{"--capture-sequence"}, std::string_view{"seq"}};
    const auto defaultResult = parseAppOptions(defaults);
    REQUIRE(defaultResult);
    REQUIRE(defaultResult->captureFormat == CaptureFormat::Png);
    for (std::string_view format : {"png", "bmp"}) {
        const std::array arguments = {std::string_view{"--capture-sequence"},
                                      std::string_view{"seq"}, std::string_view{"--capture-format"},
                                      format};
        const auto result = parseAppOptions(arguments);
        REQUIRE(result);
        REQUIRE(captureFormatName(result->captureFormat) == format);
    }
    for (const auto& arguments : std::vector<std::vector<std::string_view>>{
             {"--capture-sequence", "seq", "--capture-format"},
             {"--capture-sequence", "seq", "--capture-format", "tga"},
             {"--capture-format", "png"}}) {
        REQUIRE_FALSE(parseAppOptions(arguments));
    }
    const std::array repeated = {std::string_view{"--capture-sequence"}, std::string_view{"seq"},
                                 std::string_view{"--capture-format"},   std::string_view{"bmp"},
                                 std::string_view{"--capture-format"},   std::string_view{"png"}};
    const auto result = parseAppOptions(repeated);
    REQUIRE(result);
    REQUIRE(result->captureFormat == CaptureFormat::Png);
}

//======================================================================================================================
TEST_CASE("--lab-lights and --lab-light-pile default and parse with --scene light-lab",
          "[app][options]") {
    const auto defaults = parseAppOptions({});
    REQUIRE(defaults);
    REQUIRE(defaults->labLights == 256);
    REQUIRE(defaults->labLightPile == 0);

    const std::array arguments = {
        std::string_view{"--scene"},          std::string_view{"light-lab"},
        std::string_view{"--lab-lights"},     std::string_view{"128"},
        std::string_view{"--lab-light-pile"}, std::string_view{"16"}};
    const auto result = parseAppOptions(arguments);
    REQUIRE(result);
    REQUIRE(result->labLights == 128);
    REQUIRE(result->labLightPile == 16);
}

//======================================================================================================================
TEST_CASE("--lab-lights and --lab-light-pile reject out-of-range values", "[app][options]") {
    const std::vector<std::vector<std::string_view>> invalid{
        {"--scene", "light-lab", "--lab-lights", "0"},
        {"--scene", "light-lab", "--lab-lights", "4097"},
        {"--scene", "light-lab", "--lab-lights", "-1"},
        {"--scene", "light-lab", "--lab-light-pile", "-1"},
        {"--scene", "light-lab", "--lab-light-pile", "4097"},
        {"--lab-lights"},
        {"--lab-light-pile"},
    };
    for (const auto& args : invalid) {
        CAPTURE(args);
        REQUIRE_FALSE(parseAppOptions(args));
    }
}

//======================================================================================================================
TEST_CASE("--lab-lights and --lab-light-pile require --scene light-lab", "[app][options]") {
    const std::vector<std::vector<std::string_view>> invalid{
        {"--lab-lights", "128"},
        {"--scene", "visibility-lab", "--lab-lights", "128"},
        {"--lab-light-pile", "16"},
        {"--scene", "visibility-lab", "--lab-light-pile", "16"},
    };
    for (const auto& args : invalid) {
        CAPTURE(args);
        REQUIRE_FALSE(parseAppOptions(args));
    }
}

//======================================================================================================================
TEST_CASE("--lab-lights plus --lab-light-pile must not exceed the local light capacity",
          "[app][options]") {
    const std::array arguments = {
        std::string_view{"--scene"},          std::string_view{"light-lab"},
        std::string_view{"--lab-lights"},     std::string_view{"4096"},
        std::string_view{"--lab-light-pile"}, std::string_view{"1"}};
    const auto result = parseAppOptions(arguments);
    REQUIRE_FALSE(result);
    REQUIRE(result.error().message == "--lab-lights plus --lab-light-pile must not exceed 4096");
}

//======================================================================================================================
TEST_CASE("local light options default to Clustered and the authored Sponza rig",
          "[app][options]") {
    const auto defaults = parseAppOptions({});
    REQUIRE(defaults);
    REQUIRE(defaults->localLightMode == lmx::engine::LocalLightMode::Clustered);
    REQUIRE(defaults->localLightRig);
    for (const auto& [text, mode] :
         std::array{std::pair{"off", lmx::engine::LocalLightMode::Off},
                    std::pair{"direct", lmx::engine::LocalLightMode::Direct},
                    std::pair{"clustered", lmx::engine::LocalLightMode::Clustered}}) {
        const std::array<std::string_view, 2> args{"--local-lights", text};
        const auto parsed = parseAppOptions(args);
        REQUIRE(parsed);
        REQUIRE(parsed->localLightMode == mode);
    }
    const std::array<std::string_view, 4> args{"--scene", "sponza", "--local-light-rig", "on"};
    const auto enabled = parseAppOptions(args);
    REQUIRE(enabled);
    REQUIRE(enabled->localLightRig);
    for (const auto name : {"light-lab", "material-lab", "temporal-lab"}) {
        const std::array<std::string_view, 2> sceneArgs{"--scene", name};
        const auto other = parseAppOptions(sceneArgs);
        REQUIRE(other);
        REQUIRE_FALSE(other->localLightRig);
    }
}

//======================================================================================================================
TEST_CASE("local light flags reject malformed values and rig use outside Sponza",
          "[app][options]") {
    for (const auto& args :
         std::vector<std::vector<std::string_view>>{{"--local-lights"},
                                                    {"--local-lights", "invalid"},
                                                    {"--local-light-rig"},
                                                    {"--local-light-rig", "invalid"}}) {
        CAPTURE(args);
        REQUIRE_FALSE(parseAppOptions(args));
    }
    const std::array<std::string_view, 2> args{"--local-light-rig", "off"};
    const auto disabled = parseAppOptions(args);
    REQUIRE(disabled);
    REQUIRE_FALSE(disabled->localLightRig);
}

//======================================================================================================================
TEST_CASE("lighting diagnostics require clustered unscored and exclusive views",
          "[app][options][light-check]") {
    const auto parse = [](std::initializer_list<std::string_view> args) {
        return parseAppOptions(std::span(args.begin(), args.size()));
    };
    REQUIRE(parse({"--local-lights", "clustered", "--light-check"}));
    REQUIRE(parse({"--local-lights", "clustered", "--light-view", "missed", "--temporal", "off"}));
    REQUIRE(parse({"--light-check"}));
    REQUIRE(parse({"--light-view", "count"}));
    REQUIRE_FALSE(parse({"--local-lights", "direct", "--light-check"}));
    REQUIRE_FALSE(parse({"--local-lights", "off", "--light-view", "count"}));
    REQUIRE_FALSE(parse({"--local-lights", "clustered", "--light-view", "invalid"}));
    REQUIRE_FALSE(parse(
        {"--local-lights", "clustered", "--light-view", "missed", "--temporal-view", "motion"}));
    REQUIRE_FALSE(parse({"--local-lights", "clustered", "--light-view", "count", "--classify",
                         "gpu", "--occlusion", "on", "--hzb-level", "0"}));
    REQUIRE_FALSE(parse({"--local-lights", "clustered", "--light-check", "--measure", "out.json"}));
    REQUIRE_FALSE(
        parse({"--local-lights", "clustered", "--light-view", "missed", "--measure", "out.json"}));
    REQUIRE(parse({"--local-lights", "clustered", "--light-check", "--light-view", "missed",
                   "--measure", "out.json", "--unscored"}));
}

//======================================================================================================================
TEST_CASE("--scene accepts a document path and rig override without a catalog group",
          "[app][options][scene-doc]") {
    constexpr std::array arguments = {
        std::string_view{"--scene"}, std::string_view{"/tmp/custom.scene.gltf"},
        std::string_view{"--local-light-rig"}, std::string_view{"on"}};
    const auto result = parseAppOptions(arguments);
    REQUIRE(result);
    REQUIRE(scenes::sceneIdString(result->initialScene) == "/tmp/custom.scene.gltf");
    REQUIRE_FALSE(result->initialScene.isCatalog());
}

//======================================================================================================================
TEST_CASE("appearance selects an optional windowed editor preference", "[app][options][ux4]") {
    REQUIRE_FALSE(parseAppOptions({})->appearance.has_value());
    for (const auto& [name, appearance] :
         std::array{std::pair{"auto", Appearance::Auto}, std::pair{"light", Appearance::Light},
                    std::pair{"dark", Appearance::Dark}}) {
        const std::array<std::string_view, 2> arguments{"--appearance", name};
        const auto result = parseAppOptions(arguments);
        REQUIRE(result);
        REQUIRE(result->mode == RunMode::Windowed);
        REQUIRE(result->appearance == appearance);
    }
    for (const auto& args :
         std::vector<std::vector<std::string_view>>{{"--appearance"},
                                                    {"--appearance", ""},
                                                    {"--appearance", "Light"},
                                                    {"--appearance", "invalid"}}) {
        REQUIRE_FALSE(parseAppOptions(args));
    }
    const std::array<std::string_view, 5> repeated{"--appearance", "dark", "--windowed",
                                                   "--appearance", "light"};
    REQUIRE(parseAppOptions(repeated)->appearance == Appearance::Light);
}

//======================================================================================================================
TEST_CASE("appearance rejects offscreen modes naming the windowed editor", "[app][options][ux4]") {
    for (const auto mode : {"--screenshot", "--capture-sequence", "--measure"}) {
        for (const bool appearanceFirst : {false, true}) {
            const std::array<std::string_view, 4> first{"--appearance", "light", mode, "out.png"};
            const std::array<std::string_view, 4> last{mode, "out.png", "--appearance", "light"};
            const auto result = parseAppOptions(appearanceFirst ? first : last);
            REQUIRE_FALSE(result);
            REQUIRE(result.error().message.contains("windowed editor"));
        }
    }
}

//======================================================================================================================
TEST_CASE("--open-window opens a detached tool window", "[app][options]") {
    const std::array<std::string_view, 5> arguments{"--windowed", "--open-window", "performance",
                                                    "--open-window", "graph"};
    const auto parsed = parseAppOptions(arguments);
    REQUIRE(parsed);
    CHECK_FALSE(parsed->maximized);
    CHECK(parsed->openWindows ==
          std::vector{DetachedWindow::Performance, DetachedWindow::RenderGraph});

    const std::array<std::string_view, 6> others{"--open-window", "gallery",       "--open-window",
                                                 "session",       "--open-window", "gallery"};
    const auto repeated = parseAppOptions(others);
    REQUIRE(repeated);
    CHECK(repeated->openWindows == std::vector{DetachedWindow::StyleGallery,
                                               DetachedWindow::Session,
                                               DetachedWindow::StyleGallery});
    const auto defaults = parseAppOptions({});
    REQUIRE(defaults);
    CHECK(defaults->openWindows.empty());
}

//======================================================================================================================
TEST_CASE("--open-window rejects unknown names and headless runs", "[app][options]") {
    for (const auto value : {"console", "", "--windowed"}) {
        const std::array<std::string_view, 2> arguments{"--open-window", value};
        const auto parsed = parseAppOptions(arguments);
        REQUIRE_FALSE(parsed);
        CHECK(parsed.error().message.find("performance|graph|gallery|session") !=
              std::string::npos);
    }
    const auto missing = parseAppOptions(std::array<std::string_view, 1>{"--open-window"});
    REQUIRE_FALSE(missing);
    CHECK(missing.error().message.find("performance|graph|gallery|session") != std::string::npos);
    for (const auto mode : {"--screenshot", "--capture-sequence", "--measure"}) {
        const std::array<std::string_view, 4> arguments{mode, "out.png", "--open-window",
                                                        "performance"};
        const auto parsed = parseAppOptions(arguments);
        REQUIRE_FALSE(parsed);
        CHECK(parsed.error().message == "--open-window is only available in the windowed editor");
        const std::array<std::string_view, 4> reversed{"--open-window", "performance", mode,
                                                       "out.png"};
        const auto reversedParsed = parseAppOptions(reversed);
        REQUIRE_FALSE(reversedParsed);
        CHECK(reversedParsed.error().message ==
              "--open-window is only available in the windowed editor");
    }
}

//======================================================================================================================
TEST_CASE("--rhi-validation is refused in Release builds", "[app][options]") {
    CHECK_FALSE(parseAppOptions({})->rhiValidation);
    const auto enabled = parseAppOptions(std::array<std::string_view, 1>{"--rhi-validation"});
#ifdef NDEBUG
    REQUIRE_FALSE(enabled);
    CHECK(enabled.error().message == "--rhi-validation needs a Debug build");
#else
    REQUIRE(enabled);
    CHECK(enabled->rhiValidation);
    const auto screenshot = parseAppOptions(
        std::array<std::string_view, 3>{"--rhi-validation", "--screenshot", "out.png"});
    REQUIRE(screenshot);
    CHECK(screenshot->rhiValidation);
    for (const auto arguments :
         {std::array<std::string_view, 3>{"--rhi-validation", "--measure", "out.json"},
          std::array<std::string_view, 3>{"--measure", "out.json", "--rhi-validation"}}) {
        const auto measurement = parseAppOptions(arguments);
        REQUIRE(measurement);
        CHECK_FALSE(measurement->rhiValidation);
    }
#endif
}
