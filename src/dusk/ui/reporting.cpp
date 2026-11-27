#if BOREALIS_HAS_SENTRY

#include "reporting.hpp"

#include "button.hpp"
#include "ui.hpp"

#include <borealis/sentry.hpp>
#include <dolphin/gx/GXAurora.h>

namespace dusk::ui {

CrashReportWindow::CrashReportWindow() : WindowSmall("modal") {
    auto* header = append(mDialog, "modal-header");

    auto* title = append(header, "modal-title");
    append_text(title, "Envoyer les rapports de plantage");

    auto* headIcon = append(header, "icon");
    headIcon->SetClass("question-mark", true);

    auto* intro = append(mDialog, "modal-body");
    append_text(intro,
        "Dusklight peut envoyer tout seul des rapports de plantage aux développeurs. Ils contiennent :");
    for (const char* item :
        {
            "• la version du système",
            "• l'architecture du processeur",
            "• le modèle de carte graphique et la version du pilote",
            "• les chemins des fichiers (peuvent contenir votre nom d'utilisateur)",
            "• la trace d'exécution",
        })
    {
        append(intro, "br");
        append_text(intro, item);
    }
    append(intro, "br");
    append(intro, "br");
    append_text(intro, "Ce choix se change à tout moment dans le menu Options.");

    auto* grid = append(mDialog, "preset-grid");

    struct OptionInfo {
        const char* name;
        const char* desc;
        void (*apply)();
    };

    static constexpr OptionInfo kOptions[] = {
        {"Activer",
            "Envoyer les rapports de plantage aux développeurs de Dusklight. Ils contiendront les informations ci-dessus.",
            [] { borealis::sentry::set_consent(true); }},
        {"Désactiver",
            "Ne pas envoyer de rapports de plantage. Les problèmes que vous rencontrez seront peut-être plus durs à résoudre.",
            [] { borealis::sentry::set_consent(false); }},
    };

    for (const auto& option : kOptions) {
        auto* col = append(grid, "preset-option");

        auto btn = std::make_unique<Button>(col, Rml::String(option.name));
        btn->on_nav_command([this, apply = option.apply](Rml::Event&, NavCommand cmd) {
            if (cmd == NavCommand::Confirm) {
                apply();
                hide(true);
                mDoAud_seStartMenu(kSoundClick);
                return true;
            }
            return false;
        });
        mButtons.push_back(std::move(btn));

        auto* desc = append(col, "preset-description");
        append_text(desc, option.desc);
    }
}

bool CrashReportWindow::focus() {
    if (!mButtons.empty()) {
        return mButtons.back()->focus();
    }
    return false;
}

bool CrashReportWindow::handle_nav_command(Rml::Event& event, NavCommand cmd) {
    if (cmd == NavCommand::Cancel || cmd == NavCommand::Menu) {
        return true;
    }
    int direction = 0;
    if (cmd == NavCommand::Left) {
        direction = -1;
    } else if (cmd == NavCommand::Right) {
        direction = 1;
    } else {
        return false;
    }
    auto* target = event.GetTargetElement();
    for (int i = 0; i < static_cast<int>(mButtons.size()); ++i) {
        if (mButtons[i]->contains(target)) {
            const int next = i + direction;
            if (next >= 0 && next < static_cast<int>(mButtons.size())) {
                if (mButtons[next]->focus()) {
                    mDoAud_seStartMenu(kSoundItemFocus);
                    return true;
                }
            }
            return false;
        }
    }
    return false;
}

}  // namespace dusk::ui

#endif
