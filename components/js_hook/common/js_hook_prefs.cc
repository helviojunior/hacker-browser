// Ver js_hook_prefs.h (#0009).
#include "components/hacker_js_hook/common/js_hook_prefs.h"

#include "components/prefs/pref_registry_simple.h"

namespace hacker_js_hook::prefs {

void RegisterProfilePrefs(PrefRegistrySimple* registry) {
  // Desligado por padrão: "toda função em tudo" travaria o navegador até o
  // usuário escolher alvos em chrome://settings/hook.
  registry->RegisterBooleanPref(kEnabled, false);
  registry->RegisterListPref(kMonitoredUrls);
  registry->RegisterBooleanPref(kExportKeys, false);
}

}  // namespace hacker_js_hook::prefs
