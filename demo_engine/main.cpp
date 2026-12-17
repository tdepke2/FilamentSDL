#include <DebugNormals.h>
#include <filament_app/App.h>
#include <filament_app/Gui.h>
#include <filament_app/IBL.h>
#include <FilamentMmdLoader.h>
#include <GltfTest.h>

#include <camutils/Manipulator.h>
#include <filament/Camera.h>
#include <filament/Engine.h>
#include <filament/IndexBuffer.h>
#include <filament/LightManager.h>
#include <filament/Material.h>
#include <filament/RenderableManager.h>
#include <filament/Scene.h>
#include <filament/Texture.h>
#include <filament/TransformManager.h>
#include <filament/VertexBuffer.h>
#include <filament/View.h>
#include <filament/Viewport.h>
#include <filameshio/MeshReader.h>
#include <gltfio/FilamentAsset.h>

#include <math/mat4.h>
#include <math/vec3.h>
#include <spdlog/fmt/fmt.h>
#include <utils/EntityManager.h>
#include <utils/NameComponentManager.h>

#include <chrono>
#include <filesystem>
#include <imgui.h>
#include <iostream>
#include <SDL3/SDL.h>

#include <generated/resources/resources.h>

namespace fs = std::filesystem;
namespace math = filament::math;

int main(int argc, char* argv[]) {
    auto app = filament_app::App::Builder().build();
    app.init("Filament Test");
    auto gui = app.createGui();

    auto engine = app.getEngine();
    filament::View* view = engine->createView();
    filament::Scene* scene = engine->createScene();

    view->setScene(scene);

    auto camera = utils::EntityManager::get().create();
    auto cam = engine->createCamera(camera);
    cam->setExposure(16.0f, 1 / 125.0f, 100.0f);
    view->setCamera(cam);

    using CameraManipulator = filament::camutils::Manipulator<float>;
    auto cameraMan = CameraManipulator::Builder()
        .targetPosition(0.0f, 0.0f, -4.0f)
        .orbitHomePosition(0.0f, 0.0f, 1.0f)
        .flightPanSpeed(0.004f, 0.004f)
        .flightMoveDamping(15.0f)
        .build(filament::camutils::Mode::FREE_FLIGHT);


    engine->enableAccurateTranslations();

    view->setShadowType(filament::ShadowType::PCF);
    view->setVsmShadowOptions({ .anisotropy = 0 });
    view->setDithering(filament::Dithering::TEMPORAL);
    view->setAntiAliasing(filament::AntiAliasing::FXAA);
    view->setMultiSampleAntiAliasingOptions({ .enabled = true, .sampleCount = 4 });
    view->setAmbientOcclusionOptions({ .upsampling = filament::View::QualityLevel::HIGH, .enabled = true });
    view->setBloomOptions({ .enabled = true });

    auto sunlight = utils::EntityManager::get().create();
    filament::LightManager::Builder(filament::LightManager::Type::SUN)
        .color(filament::Color::toLinear<filament::ACCURATE>({ 0.98, 0.92, 0.89}))
        .intensity(100000.0f)
        .direction(normalize(math::float3(0.6, -1.0, -0.8)))
        .castShadows(true)
        .sunAngularRadius(0.545f)
        .sunHaloSize(10.0f)
        .sunHaloFalloff(80.0f)
        .build(*engine, sunlight);
    scene->addEntity(sunlight);

    std::unique_ptr<DebugNormals> sceneOrigin;
    {
        math::float3 vertex(0.0f, 0.0f, 0.0f);
        math::quatf normal(1.0f, 0.0f, 0.0f, 0.0f);
        sceneOrigin = DebugNormals::create(engine, reinterpret_cast<const std::byte*>(&vertex), reinterpret_cast<const std::byte*>(&normal), 12 + 16, 1);
    }
    scene->addEntity(sceneOrigin->getRenderable());

    std::unique_ptr<GltfTest> gltfTest;
    //gltfTest = GltfTest::create(engine, fs::path(argv[1]).make_preferred());

    auto ibl = std::make_unique<filament_app::IBL>(*engine);
    if (!ibl->loadFromEquirect("assets/environments/lightroom_14b.hdr")) {
        std::cerr << "Could not load the specified IBL.\n";
        ibl.reset();
    } else {
        //ibl->mSkybox->setLayerMask(0x7, 0x4);
        scene->setSkybox(ibl->mSkybox);
        scene->setIndirectLight(ibl->mIndirectLight);

        //ibl->mIndirectLight->setIntensity(100000);
    }

    auto& tcm = engine->getTransformManager();
    if (gltfTest) {
        gltfTest->addToScene(scene);
    }


    FilamentMmdLoader mmdLoader(engine);
    PmxAsset pmxAsset;
    try {
        fs::path filename = fs::path("bcube.pmx").make_preferred(); //fs::path(u8"../blender_mmd_tools/samples/pmx/初音ミク.pmx").make_preferred();
        auto x = filename.u8string();
        fmt::println("the filename is {}", std::string(x.begin(), x.end()));
        pmxAsset = mmdLoader.createPmxAsset(filename);

        scene->addEntity(pmxAsset.renderable);
        tcm.setTransform(tcm.getInstance(pmxAsset.renderable), math::mat4::translation(math::float3(0.0f, 0.0f, -4.0f)) * math::mat4::scaling(0.1f));

    } catch(const std::exception& ex) {
        fmt::println("Exception: {}", ex.what());
    }

    auto testMeshDat = GltfTest::loadFileBytes("model.filamesh");
    if (testMeshDat.empty()) {
        std::cout << "failed to load model.filamesh\n";
    }
    // FIXME: not a safe way to load mesh, we need to be using the callback to transfer ownership of the mesh data.
    auto testMesh = filamesh::MeshReader::loadMeshFromBuffer(engine, testMeshDat.data(), testMeshDat.size(), nullptr, nullptr, pmxAsset.materialInstance);
    scene->addEntity(testMesh.renderable);

    //auto debugNormals = DebugNormals::create(engine, pmxAsset.vert, pmxAsset.vert + 12, pmxAsset.stride, pmxAsset.count);
    //scene->addEntity(debugNormals->getRenderable());
    //tcm.setTransform(tcm.getInstance(debugNormals->getRenderable()), math::mat4::translation(math::float3(0.0f, 0.0f, -4.0f)) * math::mat4::scaling(0.1f));


    auto windowResized = [&app, &view, &cameraMan, &cam]() {
        uint32_t renderWidth, renderHeight;
        app.getWindowSizeInPixels(&renderWidth, &renderHeight);

        view->setViewport({ 0, 0, renderWidth, renderHeight });
        cameraMan->setViewport(renderWidth, renderHeight);

        double focalLength = 28.0f;
        double near = 0.1f;
        double far = 100.0f;
        double aspectRatio = static_cast<double>(renderWidth) / renderHeight;
        cam->setLensProjection(focalLength, aspectRatio, near, far);
    };
    windowResized();

    auto mapKeyToCameraMotion = [](SDL_Scancode scancode, CameraManipulator::Key* key) {
        if (scancode == SDL_SCANCODE_W) {
            *key = CameraManipulator::Key::FORWARD;
        } else if (scancode == SDL_SCANCODE_A) {
            *key = CameraManipulator::Key::LEFT;
        } else if (scancode == SDL_SCANCODE_S) {
            *key = CameraManipulator::Key::BACKWARD;
        } else if (scancode == SDL_SCANCODE_D) {
            *key = CameraManipulator::Key::RIGHT;
        } else if (scancode == SDL_SCANCODE_SPACE) {
            *key = CameraManipulator::Key::UP;
        } else if (scancode == SDL_SCANCODE_LSHIFT) {
            *key = CameraManipulator::Key::DOWN;
        } else {
            return false;
        }
        return true;
    };

    SDL_Event event;
    bool closeWindow = false;
    while (!closeWindow) {
        while (SDL_PollEvent(&event)) {
            if (app.processEvent(&event)) {
                continue;
            }

            if (event.type == SDL_EVENT_QUIT) {
                closeWindow = true;
            } else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
                cameraMan->grabBegin(static_cast<int>(event.button.x), static_cast<int>(-event.button.y), false);
            } else if (event.type == SDL_EVENT_MOUSE_BUTTON_UP) {
                cameraMan->grabEnd();
            } else if (event.type == SDL_EVENT_MOUSE_MOTION) {
                cameraMan->grabUpdate(static_cast<int>(event.motion.x), static_cast<int>(-event.motion.y));
            } else if (event.type == SDL_EVENT_MOUSE_WHEEL) {
                cameraMan->scroll(0, 0, event.wheel.y * (cameraMan->getMode() == filament::camutils::Mode::FREE_FLIGHT ? 10.0f : -20.0f));
            } else if (event.type == SDL_EVENT_KEY_DOWN) {
                CameraManipulator::Key key;
                if (mapKeyToCameraMotion(event.key.scancode, &key)) {
                    cameraMan->keyDown(key);
                }
            } else if (event.type == SDL_EVENT_KEY_UP) {
                CameraManipulator::Key key;
                if (mapKeyToCameraMotion(event.key.scancode, &key)) {
                    cameraMan->keyUp(key);
                }
            } else if (event.type == SDL_EVENT_WINDOW_RESIZED) {
                windowResized();
            }
        }

        if (!app.renderIsReady()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            continue;
        }

        double now = static_cast<double>(SDL_GetPerformanceCounter()) / SDL_GetPerformanceFrequency();
        static double lastTime = 0.0;

        cameraMan->update(now - lastTime);
        //cam->lookAt({2, 2, 2}, {0, 0, 0}, {0, 1, 0});
        math::float3 eye, center, up;
        cameraMan->getLookAt(&eye, &center, &up);
        cam->lookAt(eye, center, up);


        if (gltfTest) {
            gltfTest->update(scene, now);
        }

        /*auto& tcm = engine->getTransformManager();
        tcm.setTransform(tcm.getInstance(asset->getEntities()[0]),
          math::mat4f::rotation(now,
                  math::float3{ 0, 0, 1 }));*/



        gui->startFrame();

        // Some ImGui UI to test.
        ImGui::ShowDemoWindow();

        if (ImGui::CollapsingHeader("Stats")) {
            ImGui::Indent();
            if (gltfTest) {
                ImGui::Text("%zu entities in the asset", gltfTest->asset_->getEntityCount());
            }
            ImGui::Text("%zu renderables (excluding UI)", scene->getRenderableCount());
            ImGui::Text("%f time", now);
            ImGui::Unindent();
        }

        gui->endFrame();
        app.startRender(view);

        lastTime = now;
    }

    sceneOrigin.reset();
    gltfTest.reset();
    engine->destroy(sunlight);

    engine->destroy(testMesh.renderable);
    pmxAsset.destroy(engine);
    //debugNormals.reset();

    engine->destroy(view);
    engine->destroy(scene);
    engine->destroyCameraComponent(camera);
    utils::EntityManager::get().destroy(camera);
    delete cameraMan;
    ibl.reset();

    return 0;
}
