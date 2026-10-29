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

}  // namespace hacker_js_hook::switches

#endif  // COMPONENTS_HACKER_JS_HOOK_COMMON_JS_HOOK_SWITCHES_H_
