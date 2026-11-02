// Ver js_hook_prefs.h (#0009).
#include "components/hacker_js_hook/common/js_hook_prefs.h"

#include "base/values.h"
#include "components/prefs/pref_registry_simple.h"

namespace hacker_js_hook::prefs {

namespace {

// Defaults da exclusion-list: ruído de renderização HTML / objetos DOM / CSSOM
// / eventos / observers / APIs de layout. Casa contra o nome da classe (ctor)
// do receiver, dos argumentos e do valor de retorno (e contra o nome da
// função). Curingas (*, ?) são aceitos. O usuário edita em
// chrome://settings/hook.
constexpr const char* kDefaultExcludedClasses[] = {
    // Árvore DOM / elementos.
    "HTMLElement", "HTML*Element", "HTMLDocument", "HTMLCollection",
    "SVGElement", "SVG*Element", "Element", "Node", "NodeList", "NamedNodeMap",
    "Attr", "CharacterData", "Text", "Comment", "Document", "DocumentFragment",
    "DocumentType", "ShadowRoot", "Range", "StaticRange", "Selection",
    // DOM* (DOMRect, DOMTokenList, DOMStringMap, DOMMatrix, DOMPoint, ...).
    "DOM*",
    // CSSOM / estilos.
    "CSS*", "StyleSheet", "StyleSheetList", "MediaList",
    // Eventos.
    "*Event", "EventTarget",
    // Observers.
    "MutationObserver", "MutationRecord", "IntersectionObserver*",
    "ResizeObserver*",
    // Performance / timing.
    "Performance*",
    // Canvas / imagem / layout.
    "CanvasRenderingContext2D", "CanvasGradient", "CanvasPattern", "Path2D",
    "ImageData", "ImageBitmap",
    // Ambiente da janela.
    "Window", "Navigator", "Location", "History", "Screen", "VisualViewport",
    // Coleções internas comuns de framework.
    "WeakMap", "WeakSet",
    // Plumbing/ruído de VOLUME sem valor de monitoramento, casando por NOME de
    // função (medido em SPAs reais; ver docs/CUSTOM.md #0009):
    //   _0x*                -> runtime de ofuscação (decodificadores de string
    //                          chamados em loop; ~56% das chamadas numa página).
    //   __webpack_require__* -> resolvedor de módulos do webpack.
    //   Zone.js (Angular)    -> agendador de tarefas/microtasks.
    "_0x*", "__webpack_require__*",
    "scheduleTask", "invokeTask", "runTask", "_transitionTo",
    "_updateTaskCount", "drainMicroTaskQueue", "runGuarded",
};

// Defaults da exclusion-list de SCRIPTS: frameworks e, principalmente,
// analytics/telemetria de terceiros que vivem em arquivos .js SEPARADOS do
// bundle do app (medido em SPAs reais: ~40% das chamadas). NÃO inclui o bundle
// principal (main.*.js), que tem a lógica do app. Casa o script_url por curinga
// (os hashes no nome mudam a cada deploy). O usuário edita em
// chrome://settings/hook.
constexpr const char* kDefaultExcludedScripts[] = {
    // Framework em arquivos separados (não o bundle principal do app).
    // ATENÇÃO: NÃO excluir node_modules em bloco — libs de CRIPTO (tweetnacl,
    // @noble, forge, crypto-js, jsencrypt, ...) vivem em node_modules e são
    // exatamente o que interessa num teste de segurança. Excluímos só os chunks
    // dos frameworks de RUÍDO, mantendo as demais libs visíveis.
    "*/polyfills*.js", "*src_bootstrap*",
    "*node_modules_angular*", "*node_modules_rxjs*", "*node_modules_ngrx*",
    "*node_modules_apollo*", "*node_modules_zone*", "*node_modules_material*",
    "*node_modules_cdk*",
    // Analytics / telemetria / RUM de terceiros.
    "*ruxitagentjs*",           // Dynatrace
    "*googletagmanager.com/*",  // Google Tag Manager
    "*adobedtm.com/*",          // Adobe Launch / DTM
    "*go-mpulse.net/*",         // Akamai mPulse
    "*boomerang*",              // Boomerang RUM
    "*hotjar*",                 // Hotjar
};

}  // namespace

void RegisterProfilePrefs(PrefRegistrySimple* registry) {
  // Desligado por padrão: "toda função em tudo" travaria o navegador até o
  // usuário escolher alvos em chrome://settings/hook.
  registry->RegisterBooleanPref(kEnabled, false);
  registry->RegisterListPref(kMonitoredUrls);
  registry->RegisterBooleanPref(kNativeHooks, false);
  registry->RegisterBooleanPref(kExportKeys, false);
  registry->RegisterBooleanPref(kStacktrace, true);
  registry->RegisterIntegerPref(kStacktraceDepth, 5);

  base::ListValue excluded;
  for (const char* c : kDefaultExcludedClasses) {
    excluded.Append(c);
  }
  registry->RegisterListPref(kExcludedClasses, std::move(excluded));

  base::ListValue excluded_scripts;
  for (const char* c : kDefaultExcludedScripts) {
    excluded_scripts.Append(c);
  }
  registry->RegisterListPref(kExcludedScripts, std::move(excluded_scripts));
}

}  // namespace hacker_js_hook::prefs
