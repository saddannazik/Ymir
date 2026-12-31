#include "update_checker_service.hpp"

#include <app/i18n.hpp>
#include <app/settings.hpp>
#include <app/visionmir_version.hpp>
#include <app/shared_context.hpp>

#include <ymir/util/dev_log.hpp>
#include <ymir/util/thread_name.hpp>
#include <ymir/version.hpp>

#include <util/std_lib.hpp>

#include <semver.hpp>

#include <fmt/chrono.h>
#include <fmt/format.h>
#include <fmt/std.h>

#include <mutex>

namespace app::services {

UpdateCheckerService::~UpdateCheckerService() {
    Stop();
}

void UpdateCheckerService::Start(SharedContext &context, Settings &settings, std::function<void()> onUpdateAvailable) {
    m_running = true;
    m_thread = std::thread(
        [&, onUpdateAvailable = std::move(onUpdateAvailable)] { ThreadLoop(context, settings, onUpdateAvailable); });
}

void UpdateCheckerService::Stop() {
    m_running = false;
    m_event.Set();
    if (m_thread.joinable()) {
        m_thread.join();
    }
}

void UpdateCheckerService::CheckForUpdates(bool skipCache) {
    m_mode = skipCache ? UpdateCheckMode::OnlineNoCache : UpdateCheckMode::Online;
    m_event.Set();
}

void UpdateCheckerService::ThreadLoop(SharedContext &context, Settings &settings,
                                      std::function<void()> onUpdateAvailable) {
    util::SetCurrentThreadName("Update checker thread");
    (void)settings;

    // Visionmir: compares with Visionmir's own version and looks only at Visionmir's releases
    static const semver::version<> currVersion{static_cast<unsigned>(Visionmir_VERSION_MAJOR),
                                               static_cast<unsigned>(Visionmir_VERSION_MINOR),
                                               static_cast<unsigned>(Visionmir_VERSION_PATCH)};

    while (m_running) {
        context.updates.inProgress = false;
        m_event.Wait();
        m_event.Reset();
        if (!m_running) {
            break;
        }
        const auto mode = m_mode;
        const bool showMessages = mode == UpdateCheckMode::OnlineNoCache;
        context.updates.inProgress = true;
        {
            std::unique_lock lock{context.locks.targetUpdate};
            context.targetUpdate = std::nullopt;
        }

        if (showMessages) {
            context.DisplayMessage(TR("Procurando atualizações..."));
        }

        const auto updaterCachePath = context.profile.GetPath(ProfilePath::PersistentState) / "updates";
        auto result = context.updateChecker.Check(ReleaseChannel::Stable, updaterCachePath, mode);
        if (result) {
            std::unique_lock lock{context.locks.updates};
            context.updates.latestStable = result.updateInfo;
            devlog::info<grp::updater>("Visionmir latest version: {}", result.updateInfo.version.to_string());
        } else if (showMessages) {
            // Visionmir: a plain message instead of the technical one (which is in English)
            devlog::info<grp::updater>("Update check failed: {}", result.errorMessage);
            if (result.errorMessage.find("tag_name") != std::string::npos) {
                context.DisplayMessage(TR("Ainda não há nenhuma versão do Visionmir publicada no GitHub."));
            } else {
                context.DisplayMessage(
                    TR("Não foi possível procurar atualizações. Confira a internet e tente de novo mais tarde."));
            }
        }

        if (result && result.updateInfo.version > currVersion) {
            {
                std::unique_lock lock{context.locks.targetUpdate};
                context.targetUpdate = {.info = result.updateInfo, .channel = ReleaseChannel::Stable};
            }
            context.DisplayMessage(fmt::format(fmt::runtime(TR("Versão {} do Visionmir disponível")),
                                               VisionmirVersionText(result.updateInfo.version)));
            onUpdateAvailable();
        } else if (showMessages && result) {
            context.DisplayMessage(TR("Você já está usando a versão mais recente."));
        }
    }
}

} // namespace app::services
