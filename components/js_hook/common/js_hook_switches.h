// Switches de linha de comando do JS Call Hook (#0009). Ver docs/JS_HOOK.md.
// Overlay para src/components/hacker_js_hook/common/.
#ifndef COMPONENTS_HACKER_JS_HOOK_COMMON_JS_HOOK_SWITCHES_H_
#define COMPONENTS_HACKER_JS_HOOK_COMMON_JS_HOOK_SWITCHES_H_

namespace hacker_js_hook::switches {

// Caminho do arquivo .sqlite. Se ausente, usa ~/hacker-js-hook.sqlite.
inline constexpr char kJsHookDb[] = "hacker-js-hook-db";

// Allowlist override: padrões de URL separados por vírgula (ex.: "*.a.com,b.com").
// A configuração normal é por chrome://settings/hook (pref); esta flag força.
inline constexpr char kJsHookAllow[] = "hacker-js-hook-allow";

// Exporta o material de CryptoKeys extraíveis (exportKey, async). Off por padrão.
inline constexpr char kJsHookExportKeys[] = "hacker-js-hook-export-keys";

// Exclusion-list: padrões de classe/função separados por vírgula que NÃO são
// monitorados (ex.: "HTML*Element,CSS*,*Event"). Empurrado pelo browser a
// partir da pref kExcludedClasses de chrome://settings/hook.
inline constexpr char kJsHookExclude[] = "hacker-js-hook-exclude";

// Exclusion-list de SCRIPTS: padrões de URL (.js) separados por vírgula cujas
// chamadas NÃO são monitoradas (ex.: "*/polyfills*.js,*ruxitagentjs*").
// Empurrado pelo browser a partir da pref kExcludedScripts.
inline constexpr char kJsHookExcludeScripts[] = "hacker-js-hook-exclude-scripts";

// Liga o hook de FUNÇÕES NATIVAS (shim JS: fetch, crypto.getRandomValues,
// btoa/atob, JSON.stringify, crypto.subtle.*, XHR). Independente do hook de
// bytecode. Empurrado pelo browser a partir da pref kNativeHooks.
inline constexpr char kJsHookNative[] = "hacker-js-hook-native";

// Profundidade do stacktrace capturado por chamada (nº de frames). Valor 0
// DESLIGA a captura de stacktrace. Empurrado pelo browser a partir das prefs
// kStacktrace (liga/desliga) + kStacktraceDepth (profundidade).
inline constexpr char kJsHookStackDepth[] = "hacker-js-hook-stack-depth";

}  // namespace hacker_js_hook::switches

#endif  // COMPONENTS_HACKER_JS_HOOK_COMMON_JS_HOOK_SWITCHES_H_
