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

// list<string> — classes/funções NÃO monitoradas (exclusion-list). Casa contra
// o nome da classe (ctor) do receiver/argumentos/retorno e contra o nome da
// função. Suporta curingas (*, ?) via base::MatchPattern (ex.: "HTML*Element").
// Vem com defaults de render HTML/DOM (ver RegisterProfilePrefs).
inline constexpr char kExcludedClasses[] =
    "hacker_browser.js_hook.excluded_classes";

// list<string> — URLs de SCRIPT (.js) NÃO monitoradas. Casa o script_url da
// chamada por curinga (*, ?) via base::MatchPattern (ex.: "*/polyfills*.js",
// "*ruxitagentjs*"). É mais barato que a exclusão por classe/função (descarta a
// chamada ANTES de codificar) e ideal p/ cortar frameworks/terceiros que vivem
// em arquivos separados. Vem com defaults (ver RegisterProfilePrefs).
inline constexpr char kExcludedScripts[] =
    "hacker_browser.js_hook.excluded_scripts";

// bool — liga o hook de FUNÇÕES NATIVAS (shim JS p/ fetch, crypto.*, btoa,
// JSON.stringify, XHR). INDEPENDENTE do kEnabled (funciona com o monitor de
// bytecode desligado). Off por padrão.
inline constexpr char kNativeHooks[] = "hacker_browser.js_hook.native_hooks";

// bool — exporta material de CryptoKeys extraíveis (segredos!). Off por padrão.
inline constexpr char kExportKeys[] = "hacker_browser.js_hook.export_keys";

// bool — captura o stacktrace (quem chamou quem) em cada chamada. On por padrão.
// Em páginas pesadas com o monitor de bytecode ligado, encarece cada chamada e
// aumenta o DB; desligue p/ capturar só nome/script/args/retorno.
inline constexpr char kStacktrace[] = "hacker_browser.js_hook.stacktrace";

// int — profundidade (nº de frames) do stacktrace capturado. Default 5.
inline constexpr char kStacktraceDepth[] =
    "hacker_browser.js_hook.stacktrace_depth";

// Registra as prefs acima (chamar no registro de prefs do profile).
void RegisterProfilePrefs(PrefRegistrySimple* registry);

}  // namespace hacker_js_hook::prefs

#endif  // COMPONENTS_HACKER_JS_HOOK_COMMON_JS_HOOK_PREFS_H_
