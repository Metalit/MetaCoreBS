#include "game.hpp"
#include "beatsaber-hook/safeptr.hpp"
#include "System/Collections/IEnumerator.hpp"

#include "events.hpp"
#include "internals.hpp"
#include "main.hpp"
#include "types.hpp"
#include "metacore/unity.hpp"

#include "GlobalNamespace/FadeInOutController.hpp"
#include "GlobalNamespace/LevelCollectionNavigationController.hpp"
#include "GlobalNamespace/LevelCollectionViewController.hpp"
#include "GlobalNamespace/LevelSelectionFlowCoordinator.hpp"
#include "GlobalNamespace/LevelSelectionNavigationController.hpp"
#include "GlobalNamespace/ObservableVariableSO_1.hpp"
#include "GlobalNamespace/PlayerDataFileModel.hpp"
#include "GlobalNamespace/PlayerDataModel.hpp"
#include "UnityEngine/Resources.hpp"
#include "Zenject/SceneContext.hpp"
#include "Zenject/SceneContextRegistry.hpp"

using namespace GlobalNamespace;

MetaCore::Game::GameplayMode MetaCore::Game::GetGameplayMode() {
    return Internals::gameplayMode;
}

static std::set<std::string> scoreDisablers;

static std::set<std::string> cameraDisablers;

void MetaCore::Game::SetScoreSubmission(std::string mod, bool enable) {
    bool wasEmpty = scoreDisablers.empty();
    if (enable)
        scoreDisablers.erase(mod);
    else
        scoreDisablers.emplace(std::move(mod));
    if (scoreDisablers.empty() != wasEmpty)
        Events::Broadcast(Events::ScoreSubmission);
}

void MetaCore::Game::DisableScoreSubmissionOnce(std::string mod) {
    Events::AddCallback(Events::GameplaySceneEnded, [mod]() { SetScoreSubmission(std::move(mod), true); }, true);
    SetScoreSubmission(std::move(mod), false);
}

bool MetaCore::Game::IsScoreSubmissionDisabled() {
    return !scoreDisablers.empty();
}

std::set<std::string> const& MetaCore::Game::GetScoreSubmissionDisablers() {
    return scoreDisablers;
}

static safe_ptr<System::Collections::IEnumerator*> cameraFade;

static FadeInOutController* GetFadeInOut() {
    static UnityW<FadeInOutController> fadeInOutController;
    if (!fadeInOutController) {
        fadeInOutController = UnityEngine::Resources::FindObjectsOfTypeAll<FadeInOutController*>().front_or_default();
        if (fadeInOutController)
            MetaCore::Engine::SetOnDestroy(fadeInOutController, []() {
                cameraFade.clear();
                fadeInOutController = nullptr;
            });
    }
    if (!fadeInOutController)
        logger.warn("GetFadeInOut returning null");
    return fadeInOutController.unsafe_ptr();
}

static void UpdateFadeInOut(float duration) {
    auto controller = GetFadeInOut();
    if (!controller)
        return;
    const bool toFadeOut = MetaCore::Game::IsCameraFadedOut();
    const float target = toFadeOut ? 0.0f : 1.0f;
    const float current = controller->_easeValue->value;

    // Cancel only our previous animation. DelayCallback also runs on this controller.
    if (cameraFade) {
        controller->StopCoroutine(cameraFade.ptr());
        cameraFade.clear();
    }
    if (duration < 0)
        duration = toFadeOut ? controller->_defaultFadeOutDuration : controller->_defaultFadeInDuration;
    if (duration == 0 || current == target) {
        controller->inTransition = false;
        controller->_easeValue->value = target;
        return;
    }
    // A partially complete fade must reverse from the value already on screen.
    const float delay = toFadeOut ? 0.0f : controller->_fadeInStartDelay;
    auto curve = toFadeOut ? controller->_fadeOutCurve : controller->_fadeInCurve;
    cameraFade = controller->Fade(current, target, duration, delay, curve, nullptr);
    controller->StartCoroutine(cameraFade.ptr());
}

void MetaCore::Game::SetCameraFadeOut(std::string mod, bool fadeOut, float fadeDuration) {
    bool wasEmpty = cameraDisablers.empty();
    if (fadeOut)
        cameraDisablers.emplace(std::move(mod));
    else
        cameraDisablers.erase(mod);
    if (wasEmpty != cameraDisablers.empty())
        UpdateFadeInOut(fadeDuration);
}

bool MetaCore::Game::IsCameraFadedOut() {
    return !cameraDisablers.empty();
}

void MetaCore::Game::PlaySongPreview(UnityEngine::AudioClip* audio, float volume, float start, float duration) {
    GetMainFlowCoordinator()
        ->_soloFreePlayFlowCoordinator->levelSelectionNavigationController->_levelCollectionNavigationController->_levelCollectionViewController
        ->_songPreviewPlayer->CrossfadeTo(audio, volume, start, duration, nullptr);
}

BeatmapCharacteristicCollection* MetaCore::Game::GetCharacteristics() {
    return GetPlayerData()->_playerDataFileModel->_beatmapCharacteristicCollection;
}

EnvironmentsListModel* MetaCore::Game::GetEnvironments() {
    return GetPlayerData()->_playerDataFileModel->_environmentsListModel;
}

PlayerDataModel* MetaCore::Game::GetPlayerData() {
    return GetMainFlowCoordinator()->_playerDataModel;
}

UnityEngine::Material* MetaCore::Game::GetCurvedCornersMaterial() {
    static UnityW<UnityEngine::Material> material;
    if (!material)
        material = UnityEngine::Resources::FindObjectsOfTypeAll<UnityEngine::Material*>().front([](auto mat) {
            return mat->name == std::string("UINoGlowRoundEdge");
        });
    return material;
}

MenuTransitionsHelper* MetaCore::Game::GetMenuTransitionsHelper() {
    if (auto main = GetMainFlowCoordinator())
        return main->_menuTransitionsHelper;
    logger.warn("GetMenuTransitionsHelper returning null");
    return nullptr;
}

MainFlowCoordinator* MetaCore::Game::GetMainFlowCoordinator() {
    static UnityW<MainFlowCoordinator> mainFlowCoordinator;
    if (!mainFlowCoordinator) {
        mainFlowCoordinator = UnityEngine::Resources::FindObjectsOfTypeAll<MainFlowCoordinator*>().front_or_default();
        if (mainFlowCoordinator)
            Engine::SetOnDestroy(mainFlowCoordinator, []() { mainFlowCoordinator = nullptr; });
    }
    if (!mainFlowCoordinator)
        logger.warn("GetMainFlowCoordinator returning null");
    return mainFlowCoordinator.unsafe_ptr();
}

MainSystemInit* MetaCore::Game::GetMainSystemInit() {
    static UnityW<MainSystemInit> mainSystemInit;
    if (!mainSystemInit) {
        mainSystemInit = UnityEngine::Resources::FindObjectsOfTypeAll<MainSystemInit*>().front_or_default();
        if (mainSystemInit)
            Engine::SetOnDestroy(mainSystemInit, []() { mainSystemInit = nullptr; });
    }
    if (!mainSystemInit)
        logger.warn("GetMainSystemInit returning null");
    return mainSystemInit.unsafe_ptr();
}

Zenject::DiContainer* MetaCore::Game::GetAppDiContainer() {
    // notable alternative is
    // Zenject::ProjectContext::Instance()->_container->Resolve<Zenject::SceneContextRegistry*>()->GetContextForScene("QuestInit")->_container
    static UnityW<UnityEngine::GameObject> appSceneContext;
    if (!appSceneContext) {
        appSceneContext = UnityEngine::GameObject::Find("AppCoreSceneContext");
        if (appSceneContext)
            Engine::SetOnDestroy(appSceneContext, []() { appSceneContext = nullptr; });
    }
    auto container = appSceneContext ? appSceneContext->GetComponent<Zenject::SceneContext*>()->_container : nullptr;
    if (!container)
        logger.warn("GetAppDiContainer returning null");
    return container;
}
