// Prefs do JS Call Hook (#0009), geridas em chrome://settings/hook.
// Ver docs/JS_HOOK.md. Overlay para src/components/hacker_js_hook/common/.
#ifndef COMPONENTS_HACKER_JS_HOOK_COMMON_JS_HOOK_PREFS_H_
#define COMPONENTS_HACKER_JS_HOOK_COMMON_JS_HOOK_PREFS_H_

class PrefRegistrySimple;

namespace hacker_js_hook::prefs {

// bool — liga/desliga global da instrumentação.
inline constexpr char kEnabled[] = "hacker_browser.js_hook.enabled";

// list<string> — padrões de URL monitorados (ex.: "*.alvo.com/*").
inline constexpr char kMonitoredUrls[] = "hacker_browser.js_hook.monitored_urls";

// bool — exporta material de CryptoKeys extraíveis (segredos!). Off por padrão.
inline constexpr char kExportKeys[] = "hacker_browser.js_hook.export_keys";

// Registra as prefs acima (chamar no registro de prefs do profile).
void RegisterProfilePrefs(PrefRegistrySimple* registry);

}  // namespace hacker_js_hook::prefs

#endif  // COMPONENTS_HACKER_JS_HOOK_COMMON_JS_HOOK_PREFS_H_
