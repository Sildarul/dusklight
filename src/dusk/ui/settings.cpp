#include "settings.hpp"

#include "bool_button.hpp"
#include "controller_config.hpp"
#include "graphics_tuner.hpp"
#include "menu_bar.hpp"
#include "modal.hpp"
#include "number_button.hpp"
#include "pane.hpp"
#include "prelaunch.hpp"
#include "saves_window.hpp"
#include "touch_controls_editor.hpp"
#include "ui.hpp"

#include "dusk/app_info.hpp"
#include "dusk/audio/DuskAudioSystem.h"
#include "dusk/audio/DuskDsp.hpp"
#include "dusk/config.hpp"
#include "dusk/data.hpp"
#include "dusk/discord_presence.hpp"
#include "dusk/hotkeys.h"
#include "dusk/imgui/ImGuiEngine.hpp"
#include "dusk/language.hpp"
#include "dusk/livesplit.h"
#include "dusk/presentation.hpp"
#include "dusk/speedrun.h"

#include <aurora/gfx.h>
#include <aurora/lib/window.hpp>
#include <borealis/file_select.hpp>
#include <borealis/io.hpp>
#if BOREALIS_HAS_SENTRY
#include <borealis/sentry.hpp>
#endif
#include <fmt/format.h>
#include <SDL3/SDL_filesystem.h>

#include <algorithm>
#include <filesystem>

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

#if defined(TARGET_ANDROID) || defined(__ANDROID__) ||                                             \
    (defined(__APPLE__) && TARGET_OS_IOS && !TARGET_OS_MACCATALYST)
#define TOUCH_CONTROLS_AVAILABLE true
#else
#define TOUCH_CONTROLS_AVAILABLE false
#endif

namespace dusk::ui {
namespace {

constexpr std::array kCardFileTypes = {
    "Image de carte",
    "Dossier GCI",
};

constexpr std::array kFpsOverlayCornerNames = {
    "En haut à gauche",
    "En haut à droite",
    "En bas à gauche",
    "En bas à droite",
};

constexpr std::array kInterpolationModes = {
    "Désactivé",
    "Limité",
    "Illimité",
};

constexpr std::array kAudioOutputModeNames = {
    "Stéréo (enceintes)",
    "Stéréo (casque)",
    "Surround 5.1",
    "Surround 7.1",
};

constexpr std::array kLetterboxModes = {
    "Désactivé",
    "Activé",
    "Seulement en jeu",
    "Seulement en cinématique",
};

constexpr std::array kTouchTargetingLabels = {
    "Hybride",
    "Maintenir",
    "Bascule",
};

constexpr std::array kTouchTargetingDescriptions = {
    "Touchez une fois pour verrouiller quand une cible est trouvée. Touchez deux fois quand il n'y en a pas pour maintenir L.",
    "L reste enfoncé seulement tant que votre doigt est sur le bouton.",
    "Touchez L pour le garder enfoncé. Touchez encore pour le relâcher.",
};

constexpr std::array kGyroInputModeLabels = {
    "Capteur",
    "Souris",
};

constexpr std::array kMenuScalingModeLabels = {
    "GameCube",
    "Wii",
    "Dusklight",
};

constexpr std::array kAlwaysGreatspinModes = {
    "Désactivé",
    "Après l'apprentissage",
    "Toujours",
};

constexpr std::array kMagicArmorModes = {
    "Normal",
    "Sur dégâts",
    "Défense doublée",
    "Invincible",
    "Cosmétique",
};

bool try_parse_backend(std::string_view backend, AuroraBackend& outBackend) {
    if (backend == "auto") {
        outBackend = BACKEND_AUTO;
        return true;
    }
    if (backend == "d3d11") {
        outBackend = BACKEND_D3D11;
        return true;
    }
    if (backend == "d3d12") {
        outBackend = BACKEND_D3D12;
        return true;
    }
    if (backend == "metal") {
        outBackend = BACKEND_METAL;
        return true;
    }
    if (backend == "vulkan") {
        outBackend = BACKEND_VULKAN;
        return true;
    }
    if (backend == "opengl") {
        outBackend = BACKEND_OPENGL;
        return true;
    }
    if (backend == "opengles") {
        outBackend = BACKEND_OPENGLES;
        return true;
    }
    if (backend == "webgpu") {
        outBackend = BACKEND_WEBGPU;
        return true;
    }
    if (backend == "null") {
        outBackend = BACKEND_NULL;
        return true;
    }

    return false;
}

std::string_view backend_name(AuroraBackend backend) {
    switch (backend) {
    default:
        return "Auto";
    case BACKEND_D3D12:
        return "D3D12";
    case BACKEND_D3D11:
        return "D3D11";
    case BACKEND_METAL:
        return "Metal";
    case BACKEND_VULKAN:
        return "Vulkan";
    case BACKEND_OPENGL:
        return "OpenGL";
    case BACKEND_OPENGLES:
        return "OpenGL ES";
    case BACKEND_WEBGPU:
        return "WebGPU";
    case BACKEND_NULL:
        return "Null";
    }
}

std::string_view backend_id(AuroraBackend backend) {
    switch (backend) {
    default:
        return "auto";
    case BACKEND_D3D12:
        return "d3d12";
    case BACKEND_D3D11:
        return "d3d11";
    case BACKEND_METAL:
        return "metal";
    case BACKEND_VULKAN:
        return "vulkan";
    case BACKEND_OPENGL:
        return "opengl";
    case BACKEND_OPENGLES:
        return "opengles";
    case BACKEND_WEBGPU:
        return "webgpu";
    case BACKEND_NULL:
        return "null";
    }
}

std::vector<AuroraBackend> available_backends() {
    std::vector<AuroraBackend> backends;
    backends.emplace_back(BACKEND_AUTO);
    size_t backendCount = 0;
    const AuroraBackend* raw = aurora_get_available_backends(&backendCount);
    for (size_t i = 0; i < backendCount; ++i) {
        // Do not expose NULL
        if (raw[i] != BACKEND_NULL) {
            backends.emplace_back(raw[i]);
        }
    }
    return backends;
}

AuroraBackend configured_backend() {
    AuroraBackend configuredBackend = BACKEND_AUTO;
    const auto configuredId = getSettings().backend.graphicsBackend.getValue();
    if (!try_parse_backend(configuredId, configuredBackend)) {
        configuredBackend = BACKEND_AUTO;
    }
    return configuredBackend;
}

bool is_graphics_backend_restart_pending() {
    return getSettings().backend.graphicsBackend.getValue() !=
           prelaunch_state().initialGraphicsBackend;
}

Rml::String graphics_backend_display_name() {
    if (is_graphics_backend_restart_pending()) {
        return Rml::String{backend_name(configured_backend())};
    }
    return Rml::String{backend_name(aurora_get_backend())};
}

Rml::String configured_data_path_display_name() {
    const auto path = data::abbreviated_path_string(data::configured_data_path());
    if (path.empty()) {
        return "(aucun)";
    }

    auto display = borealis::io::display_name(path);
    if (display.empty()) {
        return path;
    }
    return display;
}

class DataFolderPathText : public Component {
public:
    explicit DataFolderPathText(Rml::Element* parent)
        : Component(append(parent, "data-folder-path")) {
        append_text_element(mRoot, "small", "Dossier de données actuel :");
        mPath = append(mRoot, "file-path");
    }

    void update() override {
        const Rml::String path = data::abbreviated_path_string(data::configured_data_path());
        if (path != mCurrentPath) {
            set_text_content(mPath, path);
            mCurrentPath = path;
        }
        Component::update();
    }

private:
    Rml::Element* mPath = nullptr;
    Rml::String mCurrentPath;
};

void show_data_folder_error_modal(std::string_view message) {
    auto dismiss = [](Modal& modal) {
        mDoAud_seStartMenu(kSoundWindowClose);
        modal.pop();
    };
    push_document(std::make_unique<Modal>(Modal::Props{
        .title = "Dossier de données inchangé",
        .bodyText = Rml::String{message},
        .actions =
            {
                ModalAction{
                    .label = "OK",
                    .onPressed = dismiss,
                },
            },
        .onDismiss = dismiss,
        .icon = "warning",
    }));
    if (auto* doc = top_document()) {
        doc->focus();
    }
}

void data_folder_dialog_callback(borealis::file_select::Result result) {
    if (result.status == borealis::file_select::Status::Canceled) {
        return;
    }
    if (result.status != borealis::file_select::Status::Selected || result.locations.empty()) {
        show_data_folder_error_modal("Dusklight n'a pas pu ouvrir le sélecteur de dossier.");
        return;
    }

    std::string dataPathError;
    if (data::set_custom_data_path(result.locations.front(), &dataPathError)) {
        mDoAud_seStartMenu(kSoundItemChange);
        return;
    }

    if (dataPathError.empty()) {
        dataPathError =
            fmt::format("{} n'a pas pu utiliser le dossier choisi comme dossier de données.", AppName);
    }
    show_data_folder_error_modal(dataPathError);
}

const Rml::String kInternalResolutionHelpText =
    "Règle la résolution utilisée pour le rendu du jeu. Plus elle est haute, plus la carte graphique est sollicitée.";
const Rml::String kShadowResolutionHelpText =
    "Règle la résolution des ombres. Plus elle est haute, plus les ombres sont belles, mais la carte graphique et la mémoire travaillent davantage.";
const Rml::String kResamplerHelpText =
    "Règle la méthode d'échantillonnage utilisée pour mettre la résolution interne à l'échelle de l'affichage final.";
const Rml::String kBloomHelpText =
    "Règle l'effet de halo lumineux (bloom). Classique utilise le bloom d'origine ; Dusklight utilise un bloom de meilleure qualité.";
const Rml::String kBloomBrightnessHelpText =
    "Règle l'intensité du bloom. Plus elle est haute, plus les zones claires rayonnent.";
const Rml::String kDepthOfFieldHelpText =
    "Règle l'effet de profondeur de champ. Classique utilise l'effet d'origine ; Dusklight utilise une profondeur de champ de meilleure qualité.";
const Rml::String kUnlockFramerateHelpText =
    "<br/>Calcule des images intermédiaires pour monter la fréquence d'images.<br/><br/>Peut causer de petits défauts visuels ou des accrocs dans les animations.";
const Rml::String kTextureReplacementHelpText =
    "Active les textures de remplacement installées.";

int float_setting_percent(ConfigVar<float>& var) {
    return static_cast<int>(var.getValue() * 100.0f + 0.5f);
}

bool gyro_enabled() {
    return getSettings().game.enableGyroAim || getSettings().game.enableGyroRollgoal;
}

Rml::String touch_targeting_label(TouchTargeting targeting) {
    const auto index = static_cast<size_t>(targeting);
    if (index >= kTouchTargetingLabels.size()) {
        return "Inconnu";
    }
    return kTouchTargetingLabels[index];
}

struct ConfigBoolProps {
    Rml::String key;
    Rml::String icon;
    Rml::String helpText;
    std::function<void(bool)> onChange;
    std::function<bool()> isDisabled;
};

SelectButton& config_bool_select(
    Pane& leftPane, Pane& rightPane, ConfigVar<bool>& var, ConfigBoolProps props) {
    auto& button = leftPane.add_child<BoolButton>(BoolButton::Props{
        .key = std::move(props.key),
        .icon = std::move(props.icon),
        .getValue = [&var] { return var.getValue(); },
        .setValue =
            [&var, callback = std::move(props.onChange)](bool value) {
                if (value == var.getValue()) {
                    return;
                }
                var.setValue(value);
                config::save();
                if (callback) {
                    callback(value);
                }
            },
        .isDisabled = std::move(props.isDisabled),
        .isModified = [&var] { return var.getValue() != var.getDefaultValue(); },
    });
    leftPane.register_control(
        button, rightPane, [helpText = std::move(props.helpText)](Pane& pane) {
            pane.clear();
            pane.add_rml(helpText);
        });
    return button;
}

void add_speedrun_disabled_option(Pane& leftPane, Pane& rightPane, ConfigVar<bool>& var,
    const Rml::String& key, const Rml::String& helpText) {
    config_bool_select(leftPane, rightPane, var, {
        .key = key,
        .helpText = helpText,
        .isDisabled = [] { return speedrun::isActive(); },
    });
}

SelectButton& config_percent_select(Pane& leftPane, Pane& rightPane, ConfigVar<float>& var,
    Rml::String key, Rml::String helpText, int min, int max, int step = 5,
    std::function<bool()> isDisabled = {}) {
    auto& button = leftPane.add_child<NumberButton>(NumberButton::Props{
        .key = std::move(key),
        .getValue = [&var] { return float_setting_percent(var); },
        .setValue =
            [&var, min, max](int value) {
                var.setValue(std::clamp(value, min, max) / 100.0f);
                config::save();
            },
        .isDisabled = std::move(isDisabled),
        .isModified = [&var] { return var.getValue() != var.getDefaultValue(); },
        .min = min,
        .max = max,
        .step = step,
        .suffix = "%",
    });
    leftPane.register_control(button, rightPane, [helpText = std::move(helpText)](Pane& pane) {
        pane.clear();
        pane.add_rml(helpText);
    });
    return button;
}

SelectButton& config_int_select(Pane& leftPane, Pane& rightPane, ConfigVar<int>& var,
    Rml::String key, Rml::String helpText, int min, int max, int step = 5,
    std::function<bool()> isDisabled = {}, std::function<void(int)> onChange = {},
    std::string suffix = "") {
    auto& button = leftPane.add_child<NumberButton>(NumberButton::Props{
        .key = std::move(key),
        .getValue = [&var] { return var.getValue(); },
        .setValue =
            [&var, min, max, callback = std::move(onChange)](int value) {
                const int clampedValue = std::clamp(value, min, max);
                var.setValue(clampedValue);
                config::save();
                if (callback) {
                    callback(clampedValue);
                }
            },
        .isDisabled = std::move(isDisabled),
        .isModified = [&var] { return var.getValue() != var.getDefaultValue(); },
        .min = min,
        .max = max,
        .step = step,
        .suffix = suffix,
    });
    leftPane.register_control(button, rightPane, [helpText = std::move(helpText)](Pane& pane) {
        pane.clear();
        pane.add_text(helpText);
    });
    return button;
}

void graphics_tuner_control(Window& window, Pane& leftPane, Pane& rightPane,
    const GraphicsTunerProps& props) {
    const auto setting = GraphicsSetting::of(props.option);
    leftPane.register_control(
        leftPane
            .add_select_button({
                .key = props.title,
                .getValue = [setting] { return setting.text(); },
                .isModified = [setting] { return setting.isModified(); },
                .submit = false,
            })
            .on_nav_command([&window, props](Rml::Event&, NavCommand cmd) {
                if (cmd == NavCommand::Confirm || cmd == NavCommand::Left ||
                    cmd == NavCommand::Right) {
                    window.push(std::make_unique<GraphicsTuner>(props));
                    return true;
                }
                return false;
            }),
        rightPane, [helpText = props.helpText](Pane& pane) {
            pane.clear();
            pane.add_text(helpText);
        });
}

}  // namespace

SettingsWindow::SettingsWindow(bool prelaunch) : mPrelaunch(prelaunch) {
    if (prelaunch) {
        add_tab("Lancement", [this](Rml::Element* content) {
            auto& leftPane = add_child<Pane>(content, Pane::Type::Controlled);
            auto& rightPane = add_child<Pane>(content, Pane::Type::Uncontrolled);

            leftPane.register_control(
                leftPane
                    .add_select_button({
                        .key = "Image disque",
                        .getValue =
                            [] {
                                const auto& path = prelaunch_state().configuredDiscPath;
                                std::string display;
                                if (path.empty()) {
                                    display = "(aucun)";
                                } else {
                                    display = borealis::io::display_name(path);
                                    if (display.empty()) {
                                        display = path;
                                    }
                                }
                                return display;
                            },
                        .isModified =
                            [] {
                                const auto& state = prelaunch_state();
                                const auto& active = state.activeDiscPath;
                                return !active.empty() && state.configuredDiscPath != active;
                            },
                    })
                    .on_pressed([] { open_iso_picker(); }),
                rightPane, [](Pane& pane) {
                    pane.add_rml("Choisit l'image disque que Dusklight utilise pour lancer le jeu.<br/><br/>Nécessite un redémarrage.");
                });
            if (data::manager().capabilities().canChangeLocation &&
                borealis::file_select::capabilities().canOpenFolder)
            {
                leftPane.register_control(
                    leftPane.add_select_button({
                        .key = "Dossier de données",
                        .getValue = [] { return configured_data_path_display_name(); },
                        .isModified = [] { return data::is_data_path_restart_pending(); },
                    }),
                    rightPane, [](Pane& pane) {
                        pane.add_text("Le dossier de données est l'endroit où Dusklight range les réglages, les sauvegardes, les journaux, les textures de remplacement et les autres données de l'appli.");
                        pane.add_child<DataFolderPathText>();
#if DUSK_CAN_OPEN_DATA_FOLDER
                        pane.add_button("Ouvrir le dossier de données").on_pressed([] {
                            if (data::open_data_path()) {
                                mDoAud_seStartMenu(kSoundClick);
                            }
                        });
#endif
                        pane.add_button("Changer de dossier de données").on_pressed([] {
                            const auto defaultLocation =
                                borealis::io::fs_path_to_string(data::configured_data_path());
                            borealis::file_select::open_folder(
                                {
                                    .parentWindow = aurora::window::get_sdl_window(),
                                    .defaultLocation = defaultLocation,
                                    .requireRealPath = true,
                                },
                                &data_folder_dialog_callback);
                        });
#if defined(_WIN32)
                        pane.add_button("Mode portable").on_pressed([] {
                            if (data::set_portable_data_path()) {
                                mDoAud_seStartMenu(kSoundItemChange);
                            }
                        });
#endif
                        pane.add_button(
                                {
                                    .text = "Rétablir par défaut",
                                    .isDisabled = [] { return data::is_default_data_path(); },
                                })
                            .on_pressed([] {
                                if (data::reset_data_path()) {
                                    mDoAud_seStartMenu(kSoundItemChange);
                                }
                            });
                        pane.add_rml("Les données seront déplacées automatiquement au redémarrage.");
                    });
            }
            leftPane.register_control(
                leftPane.add_select_button({
                    .key = "Langue",
                    .getValue =
                        [] {
                            return language::language_name(getSettings().game.language.getValue());
                        },
                    .isDisabled =
                        [] {
                            const auto& state = prelaunch_state();
                            if (!state.configuredDiscCanLaunch) {
                                return true;
                            }
                            return language::available_languages(state.configuredDiscInfo).size() <= 1;
                        },
                    .isModified =
                        [] {
                            return getSettings().game.language.getValue() !=
                                   prelaunch_state().initialLanguage;
                        },
                }),
                rightPane, [](Pane& pane) {
                    const auto& state = prelaunch_state();
                    const auto languages = state.configuredDiscCanLaunch
                                               ? language::available_languages(state.configuredDiscInfo)
                                               : language::available_languages({});
                    for (const GameLanguage language : languages) {
                        pane.add_button({
                                            .text = language::language_name(language),
                                            .isSelected =
                                                [language] {
                                                    return getSettings().game.language.getValue() ==
                                                           language;
                                                },
                                        })
                            .on_pressed([language] {
                                mDoAud_seStartMenu(kSoundItemChange);
                                getSettings().game.language.setValue(language);
                                config::save();
                            });
                    }
                    pane.add_rml("<br/>Nécessite un redémarrage.");
                });
            leftPane.register_control(
                leftPane.add_select_button({
                    .key = "Moteur graphique",
                    .getValue = [] { return graphics_backend_display_name(); },
                    .isModified = [] { return is_graphics_backend_restart_pending(); },
                }),
                rightPane, [](Pane& pane) {
                    const auto availableBackends = available_backends();
                    for (const auto backend : availableBackends) {
                        pane
                            .add_button({
                                .text = Rml::String{backend_name(backend)},
                                .isSelected = [backend] { return configured_backend() == backend; },
                            })
                            .on_pressed([backend] {
                                mDoAud_seStartMenu(kSoundItemChange);
                                getSettings().backend.graphicsBackend.setValue(
                                    std::string{backend_id(backend)});
                                config::save();
                            });
                    }
                    pane.add_rml("<br/>Nécessite un redémarrage.");
                });
            leftPane.register_control(
                leftPane.add_select_button({
                    .key = "Type de sauvegarde",
                    .getValue =
                        [] {
                            return kCardFileTypes[getSettings().backend.cardFileType.getValue()];
                        },
                    .isModified =
                        [] {
                            return getSettings().backend.cardFileType.getValue() !=
                                   prelaunch_state().initialCardFileType;
                        },
                }),
                rightPane, [](Pane& pane) {
                    for (int i = 0; i < kCardFileTypes.size(); i++) {
                        pane
                            .add_button({
                                .text = kCardFileTypes[i],
                                .isSelected =
                                    [i] {
                                        return getSettings().backend.cardFileType.getValue() == i;
                                    },
                            })
                            .on_pressed([i] {
                                mDoAud_seStartMenu(kSoundItemChange);
                                getSettings().backend.cardFileType.setValue(i);
                                config::save();
                            });
                    }
                });
            add_save_files_control(leftPane, rightPane);
        });
    }

    add_tab("Vidéo", [this](Rml::Element* content) {
        auto& leftPane = add_child<Pane>(content, Pane::Type::Controlled);
        auto& rightPane = add_child<Pane>(content, Pane::Type::Uncontrolled);

        leftPane.add_section("Affichage");

        leftPane.register_control(leftPane.add_button("Basculer en plein écran").on_pressed([] {
            mDoAud_seStartMenu(kSoundItemChange);
            getSettings().video.enableFullscreen.setValue(!getSettings().video.enableFullscreen);
            VISetWindowFullscreen(getSettings().video.enableFullscreen);
            config::save();
        }),
            rightPane, [](Pane& pane) { pane.clear(); });
        leftPane.register_control(leftPane.add_button("Rétablir la taille de fenêtre").on_pressed([] {
            mDoAud_seStartMenu(kSoundItemChange);
            getSettings().video.enableFullscreen.setValue(false);
            VISetWindowFullscreen(false);
            VISetWindowSize(FB_WIDTH * 2, FB_HEIGHT * 2);
            VICenterWindow();
        }),
            rightPane, [](Pane& pane) { pane.clear(); });
        config_bool_select(leftPane, rightPane, getSettings().video.enableVsync,
            {
                .key = "Activer la VSync",
                .helpText = "Cale la fréquence d'images sur le rafraîchissement de l'écran.",
                .onChange = [](bool value) { aurora_enable_vsync(value); },
            });
        config_bool_select(leftPane, rightPane, getSettings().video.lockAspectRatio,
            {
                .key = "Verrouiller en 4:3",
                .helpText = "Garde le format d'image du jeu d'origine.",
                .onChange =
                    [](bool value) {
                        AuroraSetViewportPolicy(
                            value ? AURORA_VIEWPORT_FIT : AURORA_VIEWPORT_STRETCH);
                    },
            });
        config_bool_select(leftPane, rightPane, getSettings().game.pauseOnFocusLost,
            {
                .key = "Pause hors fenêtre",
                .helpText = "Met le jeu en pause quand la fenêtre n'est plus active.",
                .isDisabled = [] { return IsMobile || speedrun::isActive(); },
            });
        leftPane.register_control(
            leftPane.add_select_button({
                .key = "Compteur d'images/s",
                .getValue =
                    [] {
                        if (!getSettings().video.enableFpsOverlay.getValue()) {
                            return Rml::String{"Désactivé"};
                        }
                        const int idx = getSettings().video.fpsOverlayCorner.getValue();
                        return Rml::String{kFpsOverlayCornerNames[idx]};
                    },
                .isModified =
                    [] {
                        const auto& enable = getSettings().video.enableFpsOverlay;
                        const auto& corner = getSettings().video.fpsOverlayCorner;
                        return enable.getValue() != enable.getDefaultValue() ||
                               (enable.getValue() && corner.getValue() != corner.getDefaultValue());
                    },
            }),
            rightPane, [](Pane& pane) {
                pane.add_button(
                        {
                            .text = "Désactivé",
                            .isSelected =
                                [] { return !getSettings().video.enableFpsOverlay.getValue(); },
                        })
                    .on_pressed([] {
                        mDoAud_seStartMenu(kSoundItemChange);
                        getSettings().video.enableFpsOverlay.setValue(false);
                        config::save();
                    });
                for (int i = 0; i < static_cast<int>(kFpsOverlayCornerNames.size()); ++i) {
                    pane.add_button(
                            {
                                .text = kFpsOverlayCornerNames[i],
                                .isSelected =
                                    [i] {
                                        return getSettings().video.enableFpsOverlay.getValue() &&
                                               getSettings().video.fpsOverlayCorner.getValue() == i;
                                    },
                            })
                        .on_pressed([i] {
                            mDoAud_seStartMenu(kSoundItemChange);
                            getSettings().video.enableFpsOverlay.setValue(true);
                            getSettings().video.fpsOverlayCorner.setValue(i);
                            config::save();
                        });
                }
                pane.add_rml(
                    "<br/>Affiche le nombre d'images par seconde dans un coin de l'écran pendant le jeu.");
            });
        config_bool_select(leftPane, rightPane, getSettings().video.rememberWindowSize,
            {
                .key = "Retenir la taille de fenêtre",
                .helpText = "Enregistre la taille de fenêtre de la dernière session et la reprend à l'ouverture de Dusklight.",
                .onChange =
                    [](bool value) {
                        if (value && !getSettings().video.enableFullscreen) {
                            const auto windowSize = aurora::window::get_window_size();
                            getSettings().video.lastWindowWidth.setValue(windowSize.width);
                            getSettings().video.lastWindowHeight.setValue(windowSize.height);
                            config::save();
                        }
                    },
                .isDisabled = [] { return IsMobile; },
            });

        config_int_select(leftPane, rightPane, getSettings().video.uiScale,
            "Taille de l'interface", 
            "Agrandit ou réduit l'interface de Dusklight par rapport à l'échelle de l'écran. Sans effet sur l'interface et l'affichage du jeu.",
            50, 200, 25, {}, {}, "%");

        leftPane.add_section("Résolution");
        graphics_tuner_control(*this, leftPane, rightPane,
            GraphicsTunerProps{
                .option = GraphicsOption::InternalResolution,
                .title = "Résolution interne",
                .helpText = kInternalResolutionHelpText,
            });
        graphics_tuner_control(*this, leftPane, rightPane,
            GraphicsTunerProps{
                .option = GraphicsOption::ShadowResolution,
                .title = "Résolution des ombres",
                .helpText = kShadowResolutionHelpText,
            });
        graphics_tuner_control(*this, leftPane, rightPane,
            GraphicsTunerProps{
                .option = GraphicsOption::Resampler,
                .title = "Rééchantillonnage",
                .helpText = kResamplerHelpText,
            });

        leftPane.add_section("Post-traitement");
        graphics_tuner_control(*this, leftPane, rightPane,
            GraphicsTunerProps{
                .option = GraphicsOption::BloomMode,
                .title = "Bloom",
                .helpText = kBloomHelpText,
            });
        graphics_tuner_control(*this, leftPane, rightPane,
            GraphicsTunerProps{
                .option = GraphicsOption::BloomMultiplier,
                .title = "Intensité du bloom",
                .helpText = kBloomBrightnessHelpText,
            });
        graphics_tuner_control(*this, leftPane, rightPane,
            GraphicsTunerProps{
                .option = GraphicsOption::DepthOfFieldMode,
                .title = "Profondeur de champ",
                .helpText = kDepthOfFieldHelpText,
            });

        leftPane.add_section("Rendu");
        graphics_tuner_control(*this, leftPane, rightPane,
            GraphicsTunerProps{
                .option = GraphicsOption::TextureReplacements,
                .title = "Textures de remplacement",
                .helpText = kTextureReplacementHelpText,
            });
        leftPane.register_control(
            leftPane.add_select_button({
                .key = "Débloquer les images/s",
                .getValue =
                    [] {
                        return kInterpolationModes[static_cast<u8>(
                            getSettings().game.enableFrameInterpolation.getValue())];
                    },
                .isModified =
                    [] {
                        return getSettings().game.enableFrameInterpolation.getValue() !=
                               getSettings().game.enableFrameInterpolation.getDefaultValue();
                    },
            }),
            rightPane, [](Pane& pane) {
                for (int i = 0; i < kInterpolationModes.size(); i++) {
                    pane.add_button({
                            .text = kInterpolationModes[i],
                            .isSelected =
                                [i] {
                                    return getSettings().game.enableFrameInterpolation.getValue() == static_cast<FrameInterpMode>(i);
                                },
                        })
                        .on_pressed([i] {
                            mDoAud_seStartMenu(kSoundItemChange);
                            getSettings().game.enableFrameInterpolation.setValue(static_cast<FrameInterpMode>(i));
                            presentation::update_frame_rate_preference();
                            config::save();
                        });
                }
                pane.add_rml(kUnlockFramerateHelpText);
            });
        config_int_select(leftPane, rightPane, getSettings().video.maxFrameRate,
            "Limite d'images/s", "Limite la fréquence d'images à la valeur choisie.", 30, 540, 1,
            [] { return getSettings().game.enableFrameInterpolation.getValue() != FrameInterpMode::Capped; },
            [](int) { presentation::update_frame_rate_preference(); });
        config_bool_select(leftPane, rightPane, getSettings().game.enableMapBackground,
            {
                .key = "Ombre de la mini-carte",
                .helpText = "Dessine une ombre épaisse autour de la mini-carte. Peut ralentir le jeu."
            });
        config_bool_select(leftPane, rightPane, getSettings().game.disableCutscenePillarboxing,
            {
                .key = "Sans bandes latérales",
                .helpText = "Retire les bandes noires à gauche et à droite de l'écran pendant certaines cinématiques, surtout sur écran ultra-large. Ce qui dépasse le cadrage d'origine peut présenter des défauts.",
            });
        leftPane.register_control(
            leftPane.add_select_button({
                .key = "Sans bandes haut/bas",
                .getValue =
                    [] {
                        return kLetterboxModes[static_cast<u8>(getSettings().game.disableLetterboxing.getValue())];
                    },
                .isModified =
                    [] {
                        return getSettings().game.disableLetterboxing.getValue() !=
                               getSettings().game.disableLetterboxing.getDefaultValue();
                    },
            }),
            rightPane, [](Pane& pane) {
                for (int i = 0; i < static_cast<int>(kLetterboxModes.size()); i++) {
                    pane.add_button({
                            .text = kLetterboxModes[i],
                            .isSelected =
                                [i] {
                                    return getSettings().game.disableLetterboxing.getValue() == static_cast<LetterboxMode>(i);
                                },
                        })
                        .on_pressed([i] {
                            mDoAud_seStartMenu(kSoundItemChange);
                            getSettings().game.disableLetterboxing.setValue(static_cast<LetterboxMode>(i));
                            config::save();
                        });
                }
                pane.add_rml(
                    "<br/>Retire les bandes noires en haut et en bas pendant la visée L, la visée d'objet, les cinématiques, les dialogues, etc.");
            });
    });

    add_tab("Commandes", [this](Rml::Element* content) {
        auto& leftPane = add_child<Pane>(content, Pane::Type::Controlled);
        auto& rightPane = add_child<Pane>(content, Pane::Type::Uncontrolled);

        auto addOption = [&](const Rml::String& key, ConfigVar<bool>& value,
                             const Rml::String& helpText, std::function<bool()> isDisabled = {}) {
            config_bool_select(leftPane, rightPane, value,
                {
                    .key = key,
                    .helpText = helpText,
                    .isDisabled = std::move(isDisabled),
                });
        };

        leftPane.add_section("Commandes");
        leftPane.register_control(
            leftPane.add_group_button({.text = "Configurer les commandes"}).on_pressed([this] {
                push(std::make_unique<ControllerConfigWindow>());
            }),
            rightPane, [](Pane& pane) {
                pane.clear();
                pane.add_text("Ouvre la configuration des touches.");
            });
        config_bool_select(leftPane, rightPane, getSettings().game.allowBackgroundInput,
            {
                .key = "Commandes en arrière-plan",
                .helpText = "Accepte les commandes même quand la fenêtre du jeu n'est pas active.",
                .onChange = [](bool value) { aurora_set_background_input(value); },
            });

#if TOUCH_CONTROLS_AVAILABLE
        leftPane.add_section("Tactile");
        addOption("Commandes tactiles", getSettings().game.enableTouchControls,
            "Affiche des commandes à l'écran pour les écrans tactiles.<br/><br/>Appuyez et glissez sur la gauche de l'écran pour vous déplacer, et sur la droite pour diriger la caméra.");
        auto& customizeTouchLayout = leftPane.add_group_button(GroupButton::Props{
            .text = "Personnaliser la disposition",
            .isDisabled = [] { return !getSettings().game.enableTouchControls; },
        });
        leftPane.register_control(customizeTouchLayout.on_pressed(
                                      [this] { push(std::make_unique<TouchControlsEditor>()); }),
            rightPane, [](Pane& pane) {
                pane.clear();
                pane.add_text("Ouvre l'éditeur de disposition des commandes tactiles.");
            });
        leftPane.register_control(
            leftPane.add_select_button({
                .key = "Visée tactile",
                .getValue =
                    [] {
                        return touch_targeting_label(getSettings().game.touchTargeting.getValue());
                    },
                .isDisabled = [] { return !getSettings().game.enableTouchControls; },
                .isModified =
                    [] {
                        const auto& targeting = getSettings().game.touchTargeting;
                        return targeting.getValue() != targeting.getDefaultValue();
                    },
            }),
            rightPane, [](Pane& pane) {
                pane.clear();
                for (int i = 0; i < static_cast<int>(kTouchTargetingLabels.size()); ++i) {
                    pane.add_button({
                            .text = kTouchTargetingLabels[i],
                            .isSelected =
                                [i] {
                                    return getSettings().game.touchTargeting.getValue() ==
                                           static_cast<TouchTargeting>(i);
                                },
                        })
                        .on_pressed([i] {
                            mDoAud_seStartMenu(kSoundItemChange);
                            getSettings().game.touchTargeting.setValue(
                                static_cast<TouchTargeting>(i));
                            config::save();
                        });
                }
                pane.add_rml(fmt::format("<br/>Hybride : {}<br/>Maintenir : {}<br/>Bascule : {}",
                    kTouchTargetingDescriptions[0], kTouchTargetingDescriptions[1],
                    kTouchTargetingDescriptions[2]));
            });
        config_percent_select(leftPane, rightPane, getSettings().game.touchCameraXSensitivity,
            "Sensibilité X caméra tactile",
            "Règle la sensibilité horizontale de la caméra tactile.<br/><br/>Ne concerne que le tactile.",
            25, 400, 5, [] { return !getSettings().game.enableTouchControls; });
        config_percent_select(leftPane, rightPane, getSettings().game.touchCameraYSensitivity,
            "Sensibilité Y caméra tactile",
            "Règle la sensibilité verticale de la caméra tactile.<br/><br/>Ne concerne que le tactile.", 25,
            400, 5, [] { return !getSettings().game.enableTouchControls; });
#endif

        leftPane.add_section("Caméra");
        addOption("Caméra libre", getSettings().game.freeCamera,
            "Active la caméra libre : vous dirigez entièrement la caméra avec le stick C.");
        config_percent_select(leftPane, rightPane, getSettings().game.freeCameraXSensitivity,
            "Sensibilité X caméra libre",
            "Règle la sensibilité horizontale de la caméra libre.<br/><br/>Ne concerne que le stick.",
            50, 200, 5, [] { return !getSettings().game.freeCamera; });
        config_percent_select(leftPane, rightPane, getSettings().game.freeCameraYSensitivity,
            "Sensibilité Y caméra libre",
            "Règle la sensibilité verticale de la caméra libre.<br/><br/>Ne concerne que le stick.",
            50, 200, 5, [] { return !getSettings().game.freeCamera; });
        addOption("Inverser l'axe X caméra", getSettings().game.invertCameraXAxis,
            "Inverse le mouvement horizontal de la caméra.<br/><br/>Ne concerne que le stick.");
        addOption("Inverser l'axe Y caméra", getSettings().game.invertCameraYAxis,
            "Inverse le mouvement vertical de la caméra.<br/><br/>Ne concerne que le stick.",
            [] { return !getSettings().game.freeCamera; });
        addOption("Inverser l'axe X subjectif", getSettings().game.invertFirstPersonXAxis,
            "Inverse le mouvement horizontal en visant avec un objet ou en vue subjective.<br/><br/>Ne concerne que le stick.");
        addOption("Inverser l'axe Y subjectif", getSettings().game.invertFirstPersonYAxis,
            "Inverse le mouvement vertical en visant avec un objet ou en vue subjective.<br/><br/>Ne concerne que le stick.");

        leftPane.add_section("Gyroscope");
        addOption("Visée au gyroscope", getSettings().game.enableGyroAim,
            "Active le gyroscope en vue libre, pour guider un faucon et pour viser avec les objets compatibles.<br/><br/>Objets compatibles : Lance-pierre, Boomerang, Arc du héros, Grappin(s), Boulet et Bâton Anima.");
        addOption("Rollgoal au gyroscope", getSettings().game.enableGyroRollgoal,
            "Active le gyroscope pour le Rollgoal du chalet d'Hena.");
        config_percent_select(leftPane, rightPane, getSettings().game.gyroSensitivityY,
            "Sensibilité verticale gyro", "Règle la sensibilité verticale de la visée au gyroscope.", 25, 400, 5,
            [] { return !gyro_enabled(); });
        config_percent_select(leftPane, rightPane, getSettings().game.gyroSensitivityX,
            "Sensibilité horizontale gyro", "Règle la sensibilité horizontale de la visée au gyroscope.", 25, 400, 5,
            [] { return !gyro_enabled(); });
        config_percent_select(leftPane, rightPane, getSettings().game.gyroSensitivityRollgoal,
            "Sensibilité du Rollgoal", "Règle la force avec laquelle le gyroscope incline le plateau du Rollgoal.",
            25, 400, 5,
            [] { return !getSettings().game.enableGyroRollgoal; });
        config_percent_select(leftPane, rightPane, getSettings().game.gyroDeadband, "Zone morte gyro",
            "Ignore les petits mouvements du gyroscope pour limiter la dérive et les tremblements.", 0, 50, 1,
            [] { return !gyro_enabled(); });
        config_percent_select(leftPane, rightPane, getSettings().game.gyroSmoothing,
            "Lissage gyro", "Plus la valeur est haute, plus le mouvement du gyroscope est lissé.", 0, 100, 1,
            [] { return !gyro_enabled(); });
        addOption("Inverser la verticale gyro", getSettings().game.gyroInvertPitch,
            "Inverse la visée verticale au gyroscope.", [] { return !gyro_enabled(); });
        addOption("Inverser l'horizontale gyro", getSettings().game.gyroInvertYaw,
            "Inverse la visée horizontale au gyroscope.", [] { return !gyro_enabled(); });

        leftPane.add_section("Souris");
        addOption("Visée à la souris", getSettings().game.enableMouseAim,
            "Active la souris en vue libre, pour guider un faucon et pour viser avec les objets compatibles.<br/><br/>Objets compatibles : Lance-pierre, Boomerang, Arc du héros, Grappin(s), Boulet et Bâton Anima.");
        addOption("Caméra à la souris", getSettings().game.enableMouseCamera,
            "Active la souris pour diriger la caméra derrière Link.");
        config_percent_select(leftPane, rightPane, getSettings().game.mouseAimSensitivity,
            "Sensibilité visée souris", "Règle la sensibilité de la visée à la souris.", 25, 400, 5,
            [] { return !getSettings().game.enableMouseAim; });
        config_percent_select(leftPane, rightPane, getSettings().game.mouseCameraSensitivity,
            "Sensibilité caméra souris", "Règle la sensibilité de la caméra à la souris.", 25, 400, 5,
            [] { return !getSettings().game.enableMouseCamera; });
        addOption("Inverser Y souris", getSettings().game.invertMouseY,
            "Inverse le mouvement vertical de la souris, pour la visée et la caméra.",
            [] { return !getSettings().game.enableMouseAim || !getSettings().game.enableMouseCamera; });

        leftPane.add_section("Jeu");
        addOption("Souris/tactile dans les menus", getSettings().game.enableMenuPointer,
            "Active la souris et le tactile dans les menus du jeu compatibles.");
        addOption("Inverser l'axe X vol/nage", getSettings().game.invertAirSwimX,
            "Inverse le mouvement horizontal en vol ou à la nage.");
        addOption("Inverser l'axe Y vol/nage", getSettings().game.invertAirSwimY,
            "Inverse le mouvement vertical en vol ou à la nage.");
        addOption("Inverser la sélection directe", getSettings().game.swapDirectSelect,
            "Inverse les commandes de la sélection directe sur la roue des objets : la sélection directe devient la règle, et on maintient L pour faire tourner la roue.");

        leftPane.add_section("Outils");
        addOption("Touche turbo", getSettings().game.enableTurboKeybind,
            "Maintenez Tab pour accélérer le jeu jusqu'à 4 fois.",
            [] { return speedrun::isActive(); });
        addOption("Touche de réinitialisation (" + Rml::String{hotkeys::DO_RESET} + ")",
            getSettings().game.enableResetKeybind,
            "Appuyez sur " + Rml::String{hotkeys::DO_RESET} + " pour réinitialiser le jeu.");
    });

    add_tab("Audio", [this](Rml::Element* content) {
        auto& leftPane = add_child<Pane>(content, Pane::Type::Controlled);
        auto& rightPane = add_child<Pane>(content, Pane::Type::Uncontrolled);

        leftPane.add_section("Sortie");
        leftPane.register_control(
            leftPane.add_select_button({
                .key = "Mode de sortie",
                .getValue = [] {
                    const auto idx = static_cast<int>(getSettings().audio.outputMode.getValue());
                    return Rml::String{kAudioOutputModeNames[idx]};
                },
                .isModified = [] {
                    const auto& setting = getSettings().audio.outputMode;
                    return setting.getValue() != setting.getDefaultValue();
                },
            }), rightPane, [](Pane& pane) {
                for (int i = 0; i < static_cast<int>(kAudioOutputModeNames.size()); ++i) {
                    pane.add_button({
                        .text = kAudioOutputModeNames[i],
                        .isSelected = [i] {
                            const auto& setting = getSettings().audio.outputMode;
                            return setting.getValue() == static_cast<AudioOutputMode>(i);
                        },
                    }).on_pressed([i] {
                        mDoAud_seStartMenu(kSoundItemChange);
                        getSettings().audio.outputMode.setValue(static_cast<AudioOutputMode>(i));
                        config::save();
                        audio::Reinitialize();
                    });
                }
            });

        // TODO: Individual sliders for Sub Music, Sound Effects, and Fanfare.
        leftPane.add_section("Volume");
        leftPane.register_control(
            leftPane.add_child<NumberButton>(NumberButton::Props{
                .key = "Volume général",
                .getValue = [] { return getSettings().audio.masterVolume.getValue(); },
                .setValue =
                    [](int value) {
                        getSettings().audio.masterVolume.setValue(value);
                        config::save();
                        audio::SetMasterVolume(audio::MasterVolumeToLinear(value / 100.0f));
                    },
                .isModified =
                    [] {
                        return getSettings().audio.masterVolume.getValue() !=
                               getSettings().audio.masterVolume.getDefaultValue();
                    },
                .max = 100,
                .suffix = "%",
            }),
            rightPane, [](Pane& pane) {
                pane.clear();
                pane.add_text("Règle le volume de tous les sons du jeu.");
            });
        leftPane.register_control(
            leftPane.add_child<NumberButton>(NumberButton::Props{
                .key = "Volume de la musique",
                .getValue = [] { return getSettings().audio.mainMusicVolume.getValue(); },
                .setValue =
                    [](int value) {
                        getSettings().audio.mainMusicVolume.setValue(value);
                        config::save();
                    },
                .isModified =
                    [] {
                        return getSettings().audio.mainMusicVolume.getValue() !=
                               getSettings().audio.mainMusicVolume.getDefaultValue();
                    },
                .max = 100,
                .suffix = "%",
            }),
            rightPane, [](Pane& pane) {
                pane.clear();
                pane.add_text("Règle le volume de toutes les musiques du jeu.");
            });

        leftPane.add_section("Effets");
        config_bool_select(leftPane, rightPane, getSettings().audio.enableReverb,
            {
                .key = "Activer la réverbération",
                .helpText = "Active l'effet de réverbération dans le son du jeu.",
                .onChange = [](bool value) { audio::SetEnableReverb(value); },
            });
        config_bool_select(leftPane, rightPane, getSettings().audio.menuSounds,
            {
                .key = "Sons du menu Dusklight",
                .helpText = "Joue des bruitages quand on navigue dans le menu de Dusklight.",
            });

        leftPane.add_section("Réglages fins");
        config_bool_select(leftPane, rightPane, getSettings().game.noLowHpSound,
            {
                .key = "Sans bip de vie faible",
                .helpText = "Coupe le bip quand il reste peu de cœurs.",
            });
        config_bool_select(leftPane, rightPane, getSettings().game.midnasLamentNonStop,
            {
                .key = "Lamentation de Midona sans pause",
                .helpText = "Empêche la musique des ennemis de couper la Lamentation de Midona.",
            });
    });

    add_tab("Jeu", [this](Rml::Element* content) {
        auto& leftPane = add_child<Pane>(content, Pane::Type::Controlled);
        auto& rightPane = add_child<Pane>(content, Pane::Type::Uncontrolled);

        auto addOption = [&](const Rml::String& key, ConfigVar<bool>& value,
                             const Rml::String& helpText) {
            config_bool_select(leftPane, rightPane, value,
                {
                    .key = key,
                    .helpText = helpText,
                });
        };
        auto addSpeedrunDisabledOption = [&](const Rml::String& key, ConfigVar<bool>& value,
                                             const Rml::String& helpText) {
            add_speedrun_disabled_option(leftPane, rightPane, value, key, helpText);
        };

        leftPane.add_section("Général");
        addOption("Mode miroir", getSettings().game.enableMirrorMode,
            "Inverse le monde de gauche à droite, comme la version Wii.");
        addOption("Affichage réduit", getSettings().game.minimalHUD,
            "Masque les éléments principaux de l'affichage du jeu.<br/>Pour une immersion plus forte.");
        config_percent_select(leftPane, rightPane, getSettings().game.hudScale,
            "Taille de l'affichage",
            "Règle la taille de l'affichage en jeu (cœurs, boutons, mini-carte, etc.). Sans effet sur les boîtes de dialogue et les menus.",
            50, 200, 5,
            [] { return getSettings().game.minimalHUD.getValue(); });
        addOption("Bugs de la Wii 1.0", getSettings().game.restoreWiiGlitches,
            "Remet les bugs corrigés depuis la Wii USA 1.0, la toute première version sortie.");
        addOption("Poupée de Link qui tourne", getSettings().game.enableLinkDollRotation,
            "Permet de faire tourner Link avec le stick C dans le menu Collection.");
        addOption("Masquer les statues de hibou", getSettings().game.removeQuestMapMarkers,
            "Retire les statues de hibou déjà faites de la carte et de la mini-carte.");

        leftPane.add_section("Difficulté");
        leftPane.register_control(
            leftPane.add_child<NumberButton>(NumberButton::Props{
                .key = "Multiplicateur de dégâts",
                .getValue = [] { return getSettings().game.damageMultiplier.getValue(); },
                .setValue =
                    [](int value) {
                        getSettings().game.damageMultiplier.setValue(value);
                        config::save();
                    },
                .isDisabled = [] { return speedrun::isActive(); },
                .isModified =
                    [] {
                        return getSettings().game.damageMultiplier.getValue() !=
                               getSettings().game.damageMultiplier.getDefaultValue();
                    },
                .min = 1,
                .max = 8,
                .suffix = "×",
            }),
            rightPane, [](Pane& pane) {
                pane.clear();
                pane.add_text("Multiplie les dégâts reçus.");
            });
        addSpeedrunDisabledOption(
            "Mort instantanée", getSettings().game.instantDeath, "Le moindre coup vous tue.");
        addSpeedrunDisabledOption("Pas de cœurs à ramasser", getSettings().game.noHeartDrops,
            "Les cœurs ne tombent plus des ennemis, des jarres et d'ailleurs.");

        leftPane.add_section("Confort de jeu");
        addOption("Bourses plus grandes", getSettings().game.biggerWallets,
            "Contenance des bourses comme dans la version HD (500, 1000, 2000).");
        addOption("Sans cinématique de rubis", getSettings().game.disableRupeeCutscenes,
            "Les rubis ne déclenchent plus de cinématique une fois ramassés la première fois.");
        addSpeedrunDisabledOption("Transitions plus rapides", getSettings().game.fastTransitions,
            "Raccourcit les transitions quand on change de lieu.");
        addOption("Escalade plus rapide", getSettings().game.fastClimbing,
            "Grimpe plus vite aux échelles et aux lianes, comme la version HD.");
        addOption("Larmes de lumière plus rapides", getSettings().game.fastTears,
            "Les Larmes de lumière lâchées par les insectes des ténèbres sortent plus vite, comme la version HD.");
        addSpeedrunDisabledOption("Sauvegarde auto", getSettings().game.autoSave,
            "Sauvegarde le jeu quand on arrive dans une nouvelle zone ou qu'on ouvre une porte de donjon.");
        addOption("Sauvegarde instantanée", getSettings().game.instantSaves,
            "Supprime l'attente pendant l'écriture sur la carte mémoire.");
        addOption("B maintenu = texte instantané", getSettings().game.instantText,
            "Fait défiler le texte d'un coup en maintenant B.");
        addSpeedrunDisabledOption("Maintenir pour marteler", getSettings().game.holdToMash,
            "Maintenez le bouton indiqué pour qu'il soit martelé tout seul.");
        addOption("Sans ratage d'escalade", getSettings().game.noMissClimbing,
            "Link ne joue plus l'animation où il peine à s'accrocher aux rebords ou aux lianes.");
        addOption("Pas de rubis rendus", getSettings().game.noReturnRupees,
            "Ramasse toujours les rubis, même quand la bourse est pleine.");
        addOption("Pas de recul de l'épée", getSettings().game.noSwordRecoil,
            "Link ne recule plus quand son épée frappe un mur.");
        addOption("Pas de 2e poisson pour le chat", getSettings().game.no2ndFishForCat,
            "Plus besoin de pêcher un deuxième poisson pour le chat de Sera.");
        addOption("Pêche au bouton", getSettings().game.buttonFishing,
            "Permet de pêcher avec le bouton où la canne à pêche est assignée.");
        addOption("Esprits sur la carte", getSettings().game.enhancedMapMenus,
            "Affiche sur la carte le nombre d'âmes d'Esprits trouvées / au total pour chaque région.");
        addSpeedrunDisabledOption("Chant du soleil (R+X)", getSettings().game.sunsSong,
            "Permet à Link loup de hurler pour changer le moment de la journée.");
        addOption("Transformation rapide (R+Y)", getSettings().game.enableQuickTransform,
            "Se transforme d'un coup en appuyant sur R et Y en même temps.");
        addOption("Réticule de visée", getSettings().game.aimingReticle,
            "Affiche le réticule de visée pour l'arc et le lance-pierre.");

        leftPane.add_section("Speedrun");
        config_bool_select(leftPane, rightPane, getSettings().game.speedrunMode,
            {
                .key = "Mode speedrun",
                .helpText =
                    "Ajoute le mode de jeu Speedrun au menu de lancement de Dusklight.",
                .onChange =
                    [this](bool enabled) {
                        if (enabled) {
                            speedrun::registerSpeedrunGameMode();
                        } else {
                            if (speedrun::isActive()) {
                                pop();
                            }
                            speedrun::unregisterSpeedrunGameMode();
                        }
                        MenuBar::refresh_tabs();
                    },
            });
        config_bool_select(leftPane, rightPane, getSettings().game.liveSplitEnabled,
            {
                .key = "Connexion LiveSplit",
                .helpText = "Se connecte au serveur LiveSplit sur localhost:16834. Pour que ça marche, faites un clic droit sur LiveSplit et activez Control -> Start TCP Server. Pour voir l'IGT dans LiveSplit, réglez la comparaison sur Game Time.",
                .onChange =
                    [](bool enabled) {
                        if (enabled) {
                            speedrun::connectLiveSplit();
                        } else {
                            speedrun::disconnectLiveSplit();
                        }
                    },
                .isDisabled = [] { return IsMobile || !speedrun::isActive(); },
            });
        config_bool_select(leftPane, rightPane, getSettings().game.showSpeedrunRTATimer,
            {
                .key = "Afficher le RTA",
                .helpText = "Affiche le chrono RTA (temps réel). L'IGT (temps de jeu) est toujours visible.",
                .isDisabled = [] { return !speedrun::isActive(); },
            });
    });

    add_tab("Triches", [this](Rml::Element* content) {
        auto& leftPane = add_child<Pane>(content, Pane::Type::Controlled);
        auto& rightPane = add_child<Pane>(content, Pane::Type::Uncontrolled);

        auto addCheat = [&](const Rml::String& key, ConfigVar<bool>& value,
                            const Rml::String& helpText) {
            add_speedrun_disabled_option(leftPane, rightPane, value, key, helpText);
        };

        leftPane.add_section("Ressources");
        addCheat("Cœurs infinis", getSettings().game.infiniteHearts, "Garde votre vie au maximum.");
        addCheat(
            "Flèches infinies", getSettings().game.infiniteArrows, "Garde votre stock de flèches plein.");
        addCheat("Graines infinies", getSettings().game.infiniteSeeds, "Garde vos munitions de lance-pierre (graines) au maximum.");
        addCheat("Bombes infinies", getSettings().game.infiniteBombs, "Garde tous les sacs de bombes pleins.");
        addCheat("Huile infinie", getSettings().game.infiniteOil, "Garde la lanterne pleine d'huile.");
        addCheat("Oxygène infini", getSettings().game.infiniteOxygen,
            "Garde la jauge d'oxygène sous l'eau pleine.");
        addCheat(
            "Rubis infinis", getSettings().game.infiniteRupees, "Garde votre bourse de rubis pleine.");
        addCheat("Objets permanents", getSettings().game.enableIndefiniteItemDrops,
            "Les objets lâchés, comme les rubis et les cœurs, ne disparaissent plus.");

        leftPane.add_section("Capacités");

        addCheat(
            "Saut lunaire (R+A)", getSettings().game.moonJump, "Maintenez R et A pour vous élever dans les airs.");
        addCheat(
            "Attaque tournoyante facile (R+B)", getSettings().game.easyQuickSpin, "Maintenez R pour faire une attaque tournoyante à chaque coup avec B.");

        addCheat("Super grappin", getSettings().game.superClawshot,
            "Étend le grappin au-delà des règles normales du jeu.");
        leftPane.register_control(
            leftPane.add_select_button({
                .key = "Super attaque tournoyante permanente",
                .getValue =
                    [] {
                        return kAlwaysGreatspinModes[static_cast<u8>(
                            getSettings().game.alwaysGreatspin.getValue())];
                    },
                .isDisabled = [] { return dusk::speedrun::isActive(); },
                .isModified =
                    [] {
                        return getSettings().game.alwaysGreatspin.getValue() !=
                               getSettings().game.alwaysGreatspin.getDefaultValue();
                    },
            }),
            rightPane, [](Pane& pane) {
                for (int i = 0; i < static_cast<int>(kAlwaysGreatspinModes.size()); i++) {
                    pane.add_button({
                            .text = kAlwaysGreatspinModes[i],
                            .isSelected =
                                [i] {
                                    return getSettings().game.alwaysGreatspin.getValue() ==
                                           static_cast<AlwaysGreatspinMode>(i);
                                },
                        })
                        .on_pressed([i] {
                            mDoAud_seStartMenu(kSoundItemChange);
                            getSettings().game.alwaysGreatspin.setValue(
                                static_cast<AlwaysGreatspinMode>(i));
                            config::save();
                        });
                }
                pane.add_rml("<br/>Permet la super attaque tournoyante sans avoir toute sa vie.");
            });
        addCheat("Bottes de plomb rapides", getSettings().game.enableFastIronBoots,
            "Accélère les déplacements quand Link est alourdi : bottes de plomb, boulet en main, armure magique sans rubis, etc.");
        addCheat("Transformation partout", getSettings().game.canTransformAnywhere,
            "Permet de se transformer même sous le regard des habitants.");
        addCheat("Roulade rapide", getSettings().game.fastRoll,
            "Rend l'animation et le déplacement de la roulade de Link deux fois plus rapides.");
        addCheat("Aéroroue rapide", getSettings().game.fastSpinner,
            "Accélère l'Aéroroue en maintenant R.");
        leftPane.register_control(
            leftPane.add_select_button({
                .key = "Comportement de l'armure magique",
                .getValue =
                    [] {
                        return kMagicArmorModes[static_cast<u8>(
                            getSettings().game.armorRupeeDrain.getValue())];
                    },
                .isDisabled = [] { return speedrun::isActive(); },
                .isModified =
                    [] {
                        return getSettings().game.armorRupeeDrain.getValue() !=
                               getSettings().game.armorRupeeDrain.getDefaultValue();
                    },
            }),
            rightPane, [](Pane& pane) {
                for (int i = 0; i < kMagicArmorModes.size(); i++) {
                    pane.add_button({
                            .text = kMagicArmorModes[i],
                            .isSelected =
                                [i] {
                                    return getSettings().game.armorRupeeDrain.getValue() == static_cast<MagicArmorMode>(i);
                                },
                        })
                        .on_pressed([i] {
                            mDoAud_seStartMenu(kSoundItemChange);
                            getSettings().game.armorRupeeDrain.setValue(static_cast<MagicArmorMode>(i));
                            config::save();
                        });
                }
                pane.add_rml(
                    "<br/>Règle le comportement de l'armure magique.");
            });
        addCheat("Ennemis invincibles", getSettings().game.invincibleEnemies,
            "Les ennemis ne subissent plus de dégâts.");
    });

    add_tab("Interface", [this](Rml::Element* content) {
        auto& leftPane = add_child<Pane>(content, Pane::Type::Controlled);
        auto& rightPane = add_child<Pane>(content, Pane::Type::Uncontrolled);

        leftPane.add_section("Dusklight");
#if DUSK_CAN_OPEN_DATA_FOLDER
        leftPane.register_control(
            leftPane.add_button("Ouvrir le dossier de données").on_pressed([] {
                mDoAud_seStartMenu(kSoundClick);
                data::open_data_path();
            }),
            rightPane, [](Pane& pane) {
                pane.add_text(
                    "Ouvre le dossier où Dusklight range les réglages, les sauvegardes, les journaux, les textures de remplacement et les autres données de l'appli.");
            });
#endif
        leftPane.register_control(leftPane.add_button("Revenir au menu principal").on_pressed([this] {
            mDoAud_seStartMenu(kSoundClick);
            pop();
            prelaunch_state().returnToPrelaunchOnReset = true;
            JUTGamePad::C3ButtonReset::sResetSwitchPushing = true;
        }),
            rightPane, [](Pane& pane) {
                pane.add_text("Redémarre Dusklight sur le menu de lancement pour changer les réglages, les modes de jeu ou les mods.");
            });
        leftPane.register_control(
            leftPane.add_select_button({
                .key = "Notifications",
                .getValue = [] {
                    const bool ach = getSettings().game.enableAchievementToasts.getValue();
                    const bool ctl = getSettings().game.enableControllerToasts.getValue();
                    if (!ach && !ctl) {
                        return Rml::String{"Désactivé"};
                    }
                    if (ach && ctl) {
                        return Rml::String{"Toutes"};
                    }
                    return Rml::String{"Certaines"};
                },
                .isModified = [] {
                    const auto& ach = getSettings().game.enableAchievementToasts;
                    const auto& ctl = getSettings().game.enableControllerToasts;
                    return ach.getValue() != ach.getDefaultValue() || ctl.getValue() != ctl.getDefaultValue();
                },
            }),
            rightPane, [](Pane& pane) {
                pane.clear();
                pane.add_button("Tout cocher").on_pressed([] {
                    mDoAud_seStartMenu(kSoundItemChange);
                    getSettings().game.enableAchievementToasts.setValue(true);
                    getSettings().game.enableControllerToasts.setValue(true);
                    config::save();
                });
                pane.add_button("Tout décocher").on_pressed([] {
                    mDoAud_seStartMenu(kSoundItemChange);
                    getSettings().game.enableAchievementToasts.setValue(false);
                    getSettings().game.enableControllerToasts.setValue(false);
                    config::save();
                });

                pane.add_section("Types");
                pane.add_button(
                    {
                        .text = "Succès",
                        .isSelected =
                        [] {
                            return getSettings().game.enableAchievementToasts.getValue();
                        },
                    })
                    .on_pressed([] {
                        mDoAud_seStartMenu(kSoundItemChange);
                        auto& v = getSettings().game.enableAchievementToasts;
                        v.setValue(!v.getValue());
                        config::save();
                    });
                pane.add_button(
                    {
                        .text = "Appareil manquant",
                        .isSelected =
                            [] { return getSettings().game.enableControllerToasts.getValue(); },
                    })
                    .on_pressed([] {
                        mDoAud_seStartMenu(kSoundItemChange);
                        auto& v = getSettings().game.enableControllerToasts;
                        v.setValue(!v.getValue());
                        config::save();
                    });
                pane.add_rml("<br/>Choisit les notifications qui peuvent s'afficher.");
            });
#if BOREALIS_HAS_SENTRY
        auto& crashReporting = leftPane.add_child<BoolButton>(BoolButton::Props{
            .key = "Rapports de plantage",
            .getValue =
                [] { return borealis::sentry::get_consent() == borealis::sentry::Consent::Given; },
            .setValue = [](bool enabled) { borealis::sentry::set_consent(enabled); },
            .isDisabled =
                [] {
                    return borealis::sentry::get_consent() ==
                           borealis::sentry::Consent::Unavailable;
                },
            .isModified = [] { return false; },
        });
        leftPane.register_control(crashReporting, rightPane, [](Pane& pane) {
            pane.clear();
            pane.add_rml("Dusklight peut envoyer tout seul des rapports de plantage aux développeurs. Ils contiennent :<br/>• la version du système<br/>• l'architecture du processeur<br/>• le modèle de carte graphique et la version du pilote<br/>• les chemins des fichiers (peuvent contenir votre nom d'utilisateur)<br/>• la trace d'exécution");
        });
#endif
        config_bool_select(leftPane, rightPane, getSettings().backend.skipPreLaunchUI,
            {
                .key = "Sauter le menu de Dusklight",
                .helpText =
                    "Au démarrage, saute le menu principal et lance directement le jeu si une image disque est disponible.<br/><br/>Note : si un mod ajoute des modes de jeu, ce réglage est ignoré.",
            });
        config_bool_select(leftPane, rightPane, getSettings().backend.showPipelineCompilation,
            {
                .key = "Afficher la compilation des shaders",
                .helpText = "Affiche un message quand les shaders sont compilés pour votre matériel.",
            });
        config_bool_select(leftPane, rightPane, getSettings().backend.checkForUpdates,
            {
                .key = "Chercher les mises à jour",
                .helpText = "Vérifie au démarrage sur GitHub si une nouvelle version de Dusklight est sortie.<br/><br/>Aucune donnée personnelle n'est envoyée ni collectée.",
            });
#if BOREALIS_HAS_DISCORD
        config_bool_select(leftPane, rightPane, getSettings().game.enableDiscordPresence,
            {
                .key = "Activer Discord Rich Presence",
                .helpText = "Permet à Dusklight de s'afficher sur Discord : Discord montre votre statut en jeu.",
                .onChange = [](bool enabled) {
                    if (enabled) {
                        discord::initialize();
                    } else {
                        discord::shutdown();
                    }
                },
            });
#endif
        config_bool_select(leftPane, rightPane, getSettings().backend.enableAdvancedSettings,
            {
                .key = "Réglages avancés",
                .icon = "warning",
                .helpText = "Affiche les réglages avancés et les outils de débogage avec Maj+F1.<br/><br/><icon class=\"warning\"/> ATTENTION : les outils de débogage peuvent facilement casser votre partie. Ne les utilisez pas sur une sauvegarde normale !",
                .onChange = [](bool) { MenuBar::refresh_tabs(); },
                .isDisabled = [] { return speedrun::isActive(); },
            });
        config_bool_select(leftPane, rightPane, getSettings().game.showInputViewer,
            {
                .key = "Afficher les commandes",
                .helpText = "Affiche à l'écran les boutons pressés pendant le jeu.",
            });
        config_bool_select(leftPane, rightPane, getSettings().game.showInputViewerGyro,
            {
                .key = "Afficher le gyroscope",
                .helpText = "Affiche les valeurs du gyroscope dans l'affichage des commandes.",
                .isDisabled = [] { return !getSettings().game.showInputViewer; },
            });
        leftPane.add_section("Jeu");
        leftPane.register_control(
            leftPane.add_select_button({
                .key = "Mise à l'échelle des menus",
                .getValue =
                    [] {
                        return kMenuScalingModeLabels[static_cast<u8>(
                            getSettings().game.menuScalingMode.getValue())];
                    },
                .isModified =
                    [] {
                        const auto& mode = getSettings().game.menuScalingMode;
                        return mode.getValue() != mode.getDefaultValue();
                    },
            }),
            rightPane, [](Pane& pane) {
                for (int i = 0; i < static_cast<int>(kMenuScalingModeLabels.size()); ++i) {
                    pane
                        .add_button({
                            .text = kMenuScalingModeLabels[i],
                            .isSelected =
                                [i] {
                                    return getSettings().game.menuScalingMode.getValue() ==
                                           static_cast<MenuScaling>(i);
                                },
                        })
                        .on_pressed([i] {
                            mDoAud_seStartMenu(kSoundItemChange);
                            getSettings().game.menuScalingMode.setValue(
                                static_cast<MenuScaling>(i));
                            config::save();
                        });
                }
                pane.add_rml("<br/>Change la façon dont les menus Collection et Sélection de partie s'adaptent au format de l'écran.");
            });
        config_bool_select(leftPane, rightPane, getSettings().game.hideTvSettingsScreen,
            {
                .key = "Sauter l'écran de réglage TV",
                .helpText = "Saute l'écran de calibrage TV affiché au chargement d'une sauvegarde.",
            });
        add_speedrun_disabled_option(leftPane, rightPane, getSettings().game.recordingMode,
            "Mode enregistrement",
            "Masque l'affichage du jeu et coupe toutes les musiques.<br/><br/>Pratique pour filmer.");
    });

    add_tab("Outils", [this](Rml::Element* content) {
        auto& leftPane = add_child<Pane>(content, Pane::Type::Controlled);
        auto& rightPane = add_child<Pane>(content, Pane::Type::Uncontrolled);

        leftPane.add_section("Link");
        add_speedrun_disabled_option(leftPane, rightPane, getSettings().game.enableMoveLinkCombo,
            "Déplacer Link (L+R+Y)",
            "Active la combinaison L+R+Y pour déplacer Link librement.");
        add_speedrun_disabled_option(leftPane, rightPane, getSettings().game.enableTeleportCombo,
            "Téléportation (R+croix haut/bas)",
            "R+croix haut mémorise la position de Link.<br/>R+croix bas l'y ramène.");
    });
}

void SettingsWindow::update() {
    if (mPrelaunch && top_document() == this) {
        try_push_verification_modal(*this);
        try_push_language_unavailable_modal(*this);
    }

    Window::update();
}

void SettingsWindow::hide(bool close) {
    config::save();
    Window::hide(close);
}

}  // namespace dusk::ui
