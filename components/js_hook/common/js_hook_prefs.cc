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

}  // namespace

void RegisterProfilePrefs(PrefRegistrySimple* registry) {
  // Desligado por padrão: "toda função em tudo" travaria o navegador até o
  // usuário escolher alvos em chrome://settings/hook.
  registry->RegisterBooleanPref(kEnabled, false);
  registry->RegisterListPref(kMonitoredUrls);
  registry->RegisterBooleanPref(kExportKeys, false);

  base::ListValue excluded;
  for (const char* c : kDefaultExcludedClasses) {
    excluded.Append(c);
  }
  registry->RegisterListPref(kExcludedClasses, std::move(excluded));
}

}  // namespace hacker_js_hook::prefs
