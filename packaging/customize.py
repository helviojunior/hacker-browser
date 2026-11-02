#!/usr/bin/env python3
"""Aplica as customizações do Hacker Browser no fonte do Chromium (./src).

É IDEMPOTENTE e deve ser rodado a cada atualização do upstream (`make sync`):
o build (packaging/build.sh) o chama antes do `gn gen`. A fonte de verdade de
cada customização são os arquivos na RAIZ do repositório — editar o navegador é
editar esses arquivos, não o fonte do Chromium à mão:

    BRAND     nome do produto            -> #0001 (BRANDING)
    ABOUT     texto do "Sobre"/créditos  -> #0002 (chromium_strings.grd)
    UA        User-Agent (com {VERSION}) -> #0003 (user_agent_utils.cc)
    VERSION   versão do produto (sufixo do UA)

Se algum ÂNCORA tiver mudado no upstream (arquivo/trecho não encontrado), o
script falha com erro — é o sinal para revisar docs/CUSTOM.md e reajustar, em
vez de produzir um build sem as customizações. Pule com SKIP_CUSTOMIZE=1.

Decisão do UA (docs/CUSTOM.md #0003): {VERSION} -> versão REAL do Chromium, e
no fim do UA entra o sufixo do produto "<Token>/<versão do VERSION>".
"""
from __future__ import annotations  # 'X | None' em anotações sob Python 3.9

import os
import re
import sys
from pathlib import Path

ROOT = Path(os.environ.get('ROOT', Path(__file__).resolve().parents[1]))
SRC = Path(os.environ.get('SRC', ROOT / 'src'))

BRANDING = SRC / 'chrome' / 'app' / 'theme' / 'chromium' / 'BRANDING'
STRINGS_GRD = SRC / 'chrome' / 'app' / 'chromium_strings.grd'
UA_CC = SRC / 'components' / 'embedder_support' / 'user_agent_utils.cc'

UA_MARK_BEGIN = '// >>> HACKER_BROWSER_UA (docs/CUSTOM.md #0003) — gerado por packaging/customize.py'
UA_MARK_END = '// <<< HACKER_BROWSER_UA'

# #0001b — nome do produto na UI (IDS_PRODUCT_NAME) + tagline do primeiro uso
PROFILES_GRDP = SRC / 'chrome' / 'app' / 'profiles_strings.grdp'
FRE_TAGLINE = 'Hacker Browser helps you to be unstoppable'
# #0002 — a linha "Customized by" vai na licença do Sobre (HTML cru, c/ <br>).
COMPONENTS_STRINGS_GRD = SRC / 'components' / 'components_chromium_strings.grd'

# #0004 — aceitar qualquer certificado
CHROME_MAIN_DELEGATE = SRC / 'chrome' / 'app' / 'chrome_main_delegate.cc'
BAD_FLAGS = SRC / 'chrome' / 'browser' / 'ui' / 'startup' / 'bad_flags_prompt.cc'
# #0013 — dica no diálogo "Page Unresponsive" (hook JS deixa a SPA lenta)
GENERATED_RESOURCES_GRD = SRC / 'chrome' / 'app' / 'generated_resources.grd'
CERT_MB = '// >>> HACKER_BROWSER_IGNORE_CERT (docs/CUSTOM.md #0004)'
CERT_ME = '// <<< HACKER_BROWSER_IGNORE_CERT'

# #0012 — força --no-sandbox e --disable-gpu sempre (no startup)
FORCE_FLAGS_MB = '// >>> HACKER_BROWSER_FORCE_FLAGS (docs/CUSTOM.md #0012)'
FORCE_FLAGS_ME = '// <<< HACKER_BROWSER_FORCE_FLAGS'

# #0005 — ignorar HSTS
TRANSPORT_SECURITY = SRC / 'net' / 'http' / 'transport_security_state.cc'

# #0011 — desligar AppContainer/LPAC (portátil roda sem o ACE no diretório)
SANDBOX_WIN = SRC / 'sandbox' / 'policy' / 'win' / 'sandbox_win.cc'

# #0006 — remover UI de certificado/TLS
SECURITY_TS = (SRC / 'chrome' / 'browser' / 'resources' / 'settings' / 'privacy_page'
               / 'security' / 'security_page.html.ts')
SECURITY_CSS = (SRC / 'chrome' / 'browser' / 'resources' / 'settings' / 'privacy_page'
                / 'security' / 'security_page.css')
HIDE_UI_IDS = ['manageCertificatesLinkRow', 'secureConnectionsSection', 'httpsOnlyModeToggle']
UI_MB = '/* >>> HACKER_BROWSER_HIDE_TLS_UI (docs/CUSTOM.md #0006) */'
UI_ME = '/* <<< HACKER_BROWSER_HIDE_TLS_UI */'

# #0008 — New Tab Page customizada
NTP_UI = SRC / 'chrome' / 'browser' / 'ui' / 'webui' / 'new_tab_page' / 'new_tab_page_ui.cc'
BG_IMAGE = ROOT / 'assets' / 'images' / 'background_image.png'
NEWTAB_TEMPLATE = ROOT / 'packaging' / 'newtab' / 'newtab.template.html'
NTP_MB = '// >>> HACKER_BROWSER_NTP (docs/CUSTOM.md #0008)'
NTP_ME = '// <<< HACKER_BROWSER_NTP'

# #0009 — JS Call Hook (overlay do módulo + engates mínimos no upstream)
JS_HOOK_SRC_DIR = ROOT / 'components' / 'js_hook'          # canônico (repo)
JS_HOOK_DST_DIR = SRC / 'components' / 'hacker_js_hook'     # overlay (src)
JS_HOOK_DB_TAG = 'HackerJsHook'                            # tag do sql::Database
SQL_HISTOGRAMS = (SRC / 'tools' / 'metrics' / 'histograms' / 'metadata' / 'sql'
                  / 'histograms.xml')
BROWSER_PREFS = SRC / 'chrome' / 'browser' / 'prefs' / 'browser_prefs.cc'
BROWSER_PREFS_BUILD = SRC / 'chrome' / 'browser' / 'prefs' / 'BUILD.gn'
FRAME_BINDERS = SRC / 'chrome' / 'browser' / 'chrome_browser_interface_binders.cc'
SW_BINDERS = (SRC / 'chrome' / 'browser'
              / 'chrome_content_browser_client_receiver_bindings.cc')
CHROME_BROWSER_BUILD = SRC / 'chrome' / 'browser' / 'BUILD.gn'
JS_HOOK_MB = '// >>> HACKER_BROWSER_JS_HOOK (docs/CUSTOM.md #0009)'
JS_HOOK_ME = '// <<< HACKER_BROWSER_JS_HOOK'

# #0009 estágio 2 — fork do V8
V8 = SRC / 'v8'
V8_HB_HEADER_SRC = JS_HOOK_SRC_DIR / 'v8' / 'v8-hackerbrowser.h'
V8_HB_HEADER_DST = V8 / 'include' / 'v8-hackerbrowser.h'
V8_HB_RT_SRC = JS_HOOK_SRC_DIR / 'v8' / 'runtime-hackerbrowser.cc'
V8_HB_RT_DST = V8 / 'src' / 'runtime' / 'runtime-hackerbrowser.cc'
V8_RUNTIME_H = V8 / 'src' / 'runtime' / 'runtime.h'
V8_FLAGS = V8 / 'src' / 'flags' / 'flag-definitions.h'
V8_BUILD = V8 / 'BUILD.gn'
V8_BYTECODE_GEN = V8 / 'src' / 'interpreter' / 'bytecode-generator.cc'
V8_ENTER_MB = '// >>> HACKER_BROWSER_JS_HOOK_ENTER (docs/CUSTOM.md #0009)'
V8_ENTER_ME = '// <<< HACKER_BROWSER_JS_HOOK_ENTER'
V8_EXIT_MB = '// >>> HACKER_BROWSER_JS_HOOK_EXIT (docs/CUSTOM.md #0009)'
V8_EXIT_ME = '// <<< HACKER_BROWSER_JS_HOOK_EXIT'

# #0009 — binders de dedicated/shared worker (camada content/)
CONTENT_BINDERS = SRC / 'content' / 'browser' / 'browser_interface_binders.cc'
CONTENT_BROWSER_BUILD = SRC / 'content' / 'browser' / 'BUILD.gn'
CONTENT_BROWSER_DEPS = SRC / 'content' / 'browser' / 'DEPS'
WORKER_DED_MB = '// >>> HACKER_BROWSER_JS_HOOK_DEDICATED (docs/CUSTOM.md #0009)'
WORKER_DED_ME = '// <<< HACKER_BROWSER_JS_HOOK_DEDICATED'
WORKER_SHR_MB = '// >>> HACKER_BROWSER_JS_HOOK_SHARED (docs/CUSTOM.md #0009)'
WORKER_SHR_ME = '// <<< HACKER_BROWSER_JS_HOOK_SHARED'

# #0009 — collector no Blink + propagação de config
BLINK_COLLECTOR_H_SRC = JS_HOOK_SRC_DIR / 'blink' / 'js_hook_collector.h'
BLINK_COLLECTOR_CC_SRC = JS_HOOK_SRC_DIR / 'blink' / 'js_hook_collector.cc'
BLINK_V8_DIR = (SRC / 'third_party' / 'blink' / 'renderer' / 'bindings' / 'core'
                / 'v8')
BINDINGS_GNI = (SRC / 'third_party' / 'blink' / 'renderer' / 'bindings'
                / 'bindings.gni')
BINDINGS_V8_BUILD = BLINK_V8_DIR / 'BUILD.gn'
V8_INITIALIZER = BLINK_V8_DIR / 'v8_initializer.cc'
LOCAL_WINDOW_PROXY = BLINK_V8_DIR / 'local_window_proxy.cc'
CHROME_CBC = SRC / 'chrome' / 'browser' / 'chrome_content_browser_client.cc'
JS_HOOK_CFG_MB = '// >>> HACKER_BROWSER_JS_HOOK_CFG (docs/CUSTOM.md #0009)'
JS_HOOK_CFG_ME = '// <<< HACKER_BROWSER_JS_HOOK_CFG'
JS_HOOK_INIT_MB = '// >>> HACKER_BROWSER_JS_HOOK_INIT (docs/CUSTOM.md #0009)'
JS_HOOK_INIT_ME = '// <<< HACKER_BROWSER_JS_HOOK_INIT'
JS_HOOK_NATIVE_MB = '// >>> HACKER_BROWSER_JS_HOOK_NATIVE (docs/CUSTOM.md #0009)'
JS_HOOK_NATIVE_ME = '// <<< HACKER_BROWSER_JS_HOOK_NATIVE'

# #0009 estágio 1b — página chrome://settings/hook
SETTINGS_DIR = SRC / 'chrome' / 'browser' / 'resources' / 'settings'
SETTINGS_HOOK_SRC = JS_HOOK_SRC_DIR / 'settings'
ROUTE_TS = SETTINGS_DIR / 'route.ts'
ROUTER_TS = SETTINGS_DIR / 'router.ts'
SETTINGS_MENU_HTML = SETTINGS_DIR / 'settings_menu' / 'settings_menu.html.ts'
SETTINGS_MAIN_HTML = SETTINGS_DIR / 'settings_main' / 'settings_main.html.ts'
SETTINGS_MAIN_TS = SETTINGS_DIR / 'settings_main' / 'settings_main.ts'
SETTINGS_BUILD = SETTINGS_DIR / 'BUILD.gn'
SETTINGS_STRINGS_PROVIDER = (SRC / 'chrome' / 'browser' / 'ui' / 'webui'
                             / 'settings' / 'settings_localized_strings_provider.cc')
PREFS_UTIL = (SRC / 'chrome' / 'browser' / 'extensions' / 'api'
              / 'settings_private' / 'prefs_util.cc')
JS_HOOK_PREFS_MB = '// >>> HACKER_BROWSER_JS_HOOK_PREFS (docs/CUSTOM.md #0009)'
JS_HOOK_PREFS_ME = '// <<< HACKER_BROWSER_JS_HOOK_PREFS'

# #0010 — extensão de proxy embutida (component extension): pré-instalada,
# sempre habilitada, com pin no toolbar por padrão.
PROXY_SRC_DIR = ROOT / 'proxy_src'
PROXY_DST_DIR = SRC / 'chrome' / 'browser' / 'resources' / 'hacker_proxy'
PROXY_EXT_ID = 'gfkodojckfbfepeeabdhhfbjkpnigjeg'
COMPONENT_EXT_GRD = (SRC / 'chrome' / 'browser' / 'resources'
                     / 'component_extension_resources.grd')
COMPONENT_LOADER_CC = SRC / 'chrome' / 'browser' / 'extensions' / 'component_loader.cc'
COMPONENT_LOADER_H = SRC / 'chrome' / 'browser' / 'extensions' / 'component_loader.h'
EXT_CONSTANTS_H = SRC / 'chrome' / 'common' / 'extensions' / 'extension_constants.h'
COMPONENT_ALLOWLIST_CC = (SRC / 'chrome' / 'browser' / 'extensions'
                          / 'component_extensions_allowlist' / 'allowlist.cc')
EXTENSION_PREFS_CC = SRC / 'extensions' / 'browser' / 'extension_prefs.cc'
PREF_NAMES_H = SRC / 'extensions' / 'browser' / 'pref_names.h'
UI_UTIL_CC = SRC / 'extensions' / 'browser' / 'ui_util.cc'


class CustomizeError(RuntimeError):
    pass


def _read_root(name: str) -> str:
    path = ROOT / name
    if not path.is_file():
        raise CustomizeError(f'arquivo de insumo ausente: {path}')
    return path.read_text(encoding='utf-8').strip('\n')


def _cstr(s: str) -> str:
    """s como literal de string C++ (escapa \\ e ")."""
    return '"' + s.replace('\\', '\\\\').replace('"', '\\"') + '"'


def _md_to_text(s: str) -> str:
    """Converte links markdown [texto](url) -> 'texto (url)' (o .grd é texto puro,
    não renderiza markdown). URL igual ao texto vira só o texto."""
    def repl(m):
        label, url = m.group(1), m.group(2)
        return label if label == url else f'{label} ({url})'
    return re.sub(r'\[([^\]]+)\]\(([^)]+)\)', repl, s)


def _strip_block(text: str, mb: str, me: str) -> str:
    """Remove um bloco marcado (mb..me + \\n), para reaplicação idempotente."""
    return re.sub(re.escape(mb) + r'.*?' + re.escape(me) + r'\n', '', text, flags=re.DOTALL)


def _inject_after_sig(text: str, sig_pattern: str, block: str,
                      mb: str, me: str, where) -> str:
    """Insere `block` logo após o '{' de uma definição (âncora `sig_pattern`).
    Idempotente: remove um bloco nosso anterior inclusive o '\\n' e a indentação
    à frente do marcador (senão acumularia linhas em branco a cada run)."""
    text = re.sub(r'\n[ \t]*' + re.escape(mb) + r'.*?' + re.escape(me) + r'\n',
                  '', text, flags=re.DOTALL)
    m = re.search(sig_pattern, text)
    if not m:
        raise CustomizeError(f'{where}: âncora não encontrada ({sig_pattern})')
    at = m.end()
    return text[:at] + '\n' + block + text[at:]


def _replace_body(text: str, sig_pattern: str, new_body: str, where) -> str:
    """Troca o CORPO de uma função (entre '{' e o '}' casado) por `new_body`.
    Evita o 'dead code' de um return antecipado. Corpos simples (sem chaves em
    strings/comentários) — o caso das funções de HSTS."""
    m = re.search(sig_pattern, text)
    if not m:
        raise CustomizeError(f'{where}: âncora não encontrada ({sig_pattern})')
    start = m.end()                         # logo após o '{' da assinatura
    depth, i = 1, start
    while i < len(text) and depth:
        if text[i] == '{':
            depth += 1
        elif text[i] == '}':
            depth -= 1
        i += 1
    if depth:
        raise CustomizeError(f'{where}: chave de fechamento não encontrada')
    return text[:start] + new_body + text[i - 1:]


# -- #0001: nome do produto (BRANDING) --------------------------------------

def customize_branding(brand: str, bundle_id: str) -> int:
    if not BRANDING.is_file():
        raise CustomizeError(f'não encontrado: {BRANDING}')
    text = BRANDING.read_text(encoding='utf-8')
    changes = 0
    fields = {'PRODUCT_FULLNAME': brand, 'PRODUCT_SHORTNAME': brand}
    if bundle_id:
        fields['MAC_BUNDLE_ID'] = bundle_id
    for key, value in fields.items():
        pattern = re.compile(rf'^({re.escape(key)}=).*$', re.MULTILINE)
        if not pattern.search(text):
            raise CustomizeError(f'{BRANDING}: chave {key}= não encontrada (âncora mudou?)')
        new_text, n = pattern.subn(lambda m: m.group(1) + value, text)
        if n and new_text != text:
            changes += 1
        text = new_text
    BRANDING.write_text(text, encoding='utf-8')
    return changes


# -- #0002: nota de customização no "Sobre" (chromium_strings.grd) ----------

def customize_about(about: str) -> int:
    """Acrescenta ao copyright do "Sobre" as linhas 'Customized by ...' do ABOUT.

    O nome do produto e o texto base já saem do BRANDING (#0001) e das strings
    padrão do Chromium (que coincidem com o ABOUT). O único acréscimo é a(s)
    linha(s) de customização.
    """
    lines = [ln.strip() for ln in about.splitlines() if ln.strip()]
    # Titular do copyright do ABOUT: "Copyright <ano> <TITULAR>. All rights reserved."
    holder = None
    for ln in lines:
        m = re.match(r'copyright\s+\S+\s+(.+?)\.\s*all rights reserved', ln, re.I)
        if m:
            holder = m.group(1).strip()
            break
    # Linha "Customized by ..." como HTML (link <a>), escapada p/ o .grd.
    note_html = None
    for ln in lines:
        if ln.lower().startswith('customized by'):
            m2 = re.search(r'\[([^\]]+)\]\(([^)]+)\)', ln)
            if m2:
                label, url = m2.group(1), m2.group(2)
                note_html = (f'Customized by &lt;a target="_blank" href="{url}"'
                             f'&gt;{label}&lt;/a&gt;')
            else:
                note_html = _md_to_text(ln)
            break
    if not holder and not note_html:
        return 0
    changes = 0

    # (a) titular do copyright (IDS_ABOUT_VERSION_COPYRIGHT, todos os ramos).
    if holder and STRINGS_GRD.is_file():
        text = STRINGS_GRD.read_text(encoding='utf-8')
        block = re.compile(
            r'(<message name="IDS_ABOUT_VERSION_COPYRIGHT".*?>)(.*?)(</message>)',
            re.DOTALL)

        def _xform(mm):
            nb = re.sub(
                r'(</ph>)[^.]*?(\.\s*All [Rr]ights [Rr]eserved)',
                lambda x: f'{x.group(1)} {holder}{x.group(2)}',
                mm.group(2), count=1, flags=re.DOTALL)
            return mm.group(1) + nb + mm.group(3)

        new_text = block.sub(_xform, text)
        if new_text != text:
            STRINGS_GRD.write_text(new_text, encoding='utf-8')
            changes += 1

    # (b) "Customized by" na LICENÇA do Sobre (IDS_VERSION_UI_LICENSE, HTML cru),
    #     numa linha própria com <br><br>. Preserva a referência ao projeto.
    if note_html and COMPONENTS_STRINGS_GRD.is_file():
        lic = COMPONENTS_STRINGS_GRD.read_text(encoding='utf-8')
        lblock = re.compile(
            r'(<message name="IDS_VERSION_UI_LICENSE"[^>]*>)(.*?)(</message>)',
            re.DOTALL)
        m = lblock.search(lic)
        if m and 'Customized by' not in m.group(2):
            new_body = re.sub(
                r'^(\s*)(\S)',
                lambda x: x.group(1) + note_html + '&lt;br&gt;&lt;br&gt;' + x.group(2),
                m.group(2), count=1, flags=re.DOTALL)
            lic = lic[:m.start(2)] + new_body + lic[m.end(2):]
            COMPONENTS_STRINGS_GRD.write_text(lic, encoding='utf-8')
            changes += 1

    return changes


# -- #0001b: nome do produto na UI + tagline do primeiro uso ----------------

def customize_product_name(brand: str) -> int:
    """Troca o nome do produto 'Chromium' -> BRAND nas strings de UI. A maioria
    da UI ('About X', 'Start X', 'Get help with X', títulos de janela) usa o
    placeholder de IDS_PRODUCT_NAME/IDS_SHORT_PRODUCT_NAME, então trocar o corpo
    dessas mensagens cobre quase tudo. NÃO mexe em 'The Chromium Authors' nem
    nos links do projeto Chromium (ver #0002)."""
    changes = 0
    grd = STRINGS_GRD.read_text(encoding='utf-8')
    orig = grd
    # Corpo das mensagens de nome do produto (ramo Chromium; o ramo
    # chrome-for-testing tem outro conteúdo e não casa).
    for ids in ('IDS_PRODUCT_NAME', 'IDS_SHORT_PRODUCT_NAME'):
        grd = re.sub(
            r'(<message name="' + ids + r'"[^>]*>\s*)Chromium(\s*</message>)',
            r'\g<1>' + brand + r'\g<2>', grd)
    if grd != orig:
        STRINGS_GRD.write_text(grd, encoding='utf-8')
        changes += 1

    # Strings de MARCA literais: a maioria da UI de primeiro uso/FRE/perfis usa
    # "Chromium" cru nos arquivos de branding (chromium_strings.grd e
    # settings_chromium_strings.grdp), não o placeholder. Troca "Chromium" ->
    # BRAND preservando: o nome do SO (ChromiumOS / Chromium OS), os créditos do
    # projeto (Chromium Authors / Projects / open source / Embedded). Idempotente
    # (após a troca não sobra "Chromium" fora das exceções).
    brand_re = re.compile(
        r'Chromium(?!OS)(?! OS\b)(?! Authors)(?! Projects?)'
        r'(?! open source)(?! Embedded)(?!<)')
    for path in (STRINGS_GRD,
                 SRC / 'chrome' / 'app' / 'settings_chromium_strings.grdp'):
        if not path.is_file():
            continue
        t = path.read_text(encoding='utf-8')
        nt = brand_re.sub(brand, t)
        if nt != t:
            path.write_text(nt, encoding='utf-8')
            changes += 1

    # Tagline do primeiro uso (IDS_FRE_WELCOME_TITLE) — algo inspirador.
    if PROFILES_GRDP.is_file():
        gp = PROFILES_GRDP.read_text(encoding='utf-8')
        if 'The browser that gets more done' in gp:
            gp = gp.replace('The browser that gets more done', FRE_TAGLINE)
            PROFILES_GRDP.write_text(gp, encoding='utf-8')
            changes += 1
    return changes


# -- #0003: User-Agent (user_agent_utils.cc) --------------------------------

def _ua_body(template: str, suffix: str) -> str:
    """CORPO completo (entre as chaves) de GetUserAgent() com o UA customizado.

    Substitui o corpo inteiro (via _replace_body) em vez de injetar um return
    antecipado — assim não sobra 'dead code' (-Wunreachable-code) depois do
    nosso return. Honra um --user-agent explícito antes de forçar a marca."""
    parts = template.split('{VERSION}')
    if len(parts) == 1:                           # sem placeholder de versão
        expr = f'  return {_cstr(template + suffix)};'
        decl = ''
    else:
        head = parts[0]
        tail = '{VERSION}'.join(parts[1:])        # tolera múltiplos {VERSION}
        decl = '  const std::string v(version_info::GetVersionNumber());\n'
        expr = f'  return {_cstr(head)} + v + {_cstr(tail + suffix)};'
    return (f'\n  {UA_MARK_BEGIN}\n'
            '  // Honra --user-agent explícito; senão força o UA da marca.\n'
            '  std::optional<std::string> custom_ua = GetUserAgentFromCommandLine();\n'
            '  if (custom_ua.has_value()) {\n'
            '    return custom_ua.value();\n'
            '  }\n'
            f'{decl}'
            f'{expr}\n'
            f'  {UA_MARK_END}\n')


def _ensure_include(text: str, inc: str, where) -> str:
    """Garante que a linha de #include `inc` exista (adiciona após o 1º #include)."""
    if inc in text:
        return text
    m = re.search(r'^#include [<"].*[>"]\s*$', text, re.MULTILINE)
    if not m:
        raise CustomizeError(f'{where}: nenhum #include para ancorar {inc}')
    return text[:m.end()] + '\n' + inc + text[m.end():]


def _ensure_version_info_include(text: str) -> str:
    return _ensure_include(text, '#include "components/version_info/version_info.h"', UA_CC)


def customize_user_agent(template: str, suffix: str) -> int:
    if not UA_CC.is_file():
        raise CustomizeError(f'não encontrado: {UA_CC}')
    orig = UA_CC.read_text(encoding='utf-8')
    text = _ensure_version_info_include(orig)
    # Troca o corpo inteiro de GetUserAgent() (sem dead code).
    text = _replace_body(
        text, r'std::string\s+GetUserAgent\s*\([^;{]*\)\s*\{',
        _ua_body(template, suffix), 'GetUserAgent')
    # GetUserAgentInternal() (ns anônimo) deixa de ser chamado -> evita
    # -Wunused-function marcando-o [[maybe_unused]]. Idempotente.
    text = re.sub(
        r'(?<!\[\[maybe_unused\]\] )(?P<sig>std::string\s+GetUserAgentInternal\s*\(\s*\)\s*\{)',
        r'[[maybe_unused]] \g<sig>', text, count=1)
    if text != orig:
        UA_CC.write_text(text, encoding='utf-8')
        return 1
    return 0


# -- #0004: aceitar qualquer certificado ------------------------------------

def customize_ignore_cert_errors() -> int:
    changes = 0
    # (a) Força --ignore-certificate-errors em todos os processos, no startup.
    if not CHROME_MAIN_DELEGATE.is_file():
        raise CustomizeError(f'não encontrado: {CHROME_MAIN_DELEGATE}')
    text = CHROME_MAIN_DELEGATE.read_text(encoding='utf-8')
    block = (
        f'  {CERT_MB}\n'
        '  // Aceitar qualquer certificado: força --ignore-certificate-errors\n'
        '  // em todos os processos. Gerado por packaging/customize.py.\n'
        '  // Usa o literal da flag (switches::kIgnoreCertificateErrors vive em\n'
        '  // components/network_session_configurator, fora do DEPS de chrome/app).\n'
        '  {\n'
        '    constexpr char kHbIgnoreCertErrors[] = "ignore-certificate-errors";\n'
        '    base::CommandLine* hb_cl = base::CommandLine::ForCurrentProcess();\n'
        '    if (!hb_cl->HasSwitch(kHbIgnoreCertErrors)) {\n'
        '      hb_cl->AppendSwitch(kHbIgnoreCertErrors);\n'
        '    }\n'
        '  }\n'
        f'  {CERT_ME}\n')
    new = _inject_after_sig(
        text,
        r'std::optional<int>\s+ChromeMainDelegate::BasicStartupComplete\s*\(\s*\)\s*\{',
        block, CERT_MB, CERT_ME, CHROME_MAIN_DELEGATE)
    if new != text:
        CHROME_MAIN_DELEGATE.write_text(new, encoding='utf-8')
        changes += 1
    # (b) Remove o aviso de "flag não suportada" (bad flags).
    if not BAD_FLAGS.is_file():
        raise CustomizeError(f'não encontrado: {BAD_FLAGS}')
    bf = BAD_FLAGS.read_text(encoding='utf-8')
    new_bf, n = re.subn(r'^[ \t]*switches::kIgnoreCertificateErrors,[ \t]*\r?\n',
                        '', bf, flags=re.MULTILINE)
    if n:                                   # n==0 na 2ª run: já removido (idempotente)
        BAD_FLAGS.write_text(new_bf, encoding='utf-8')
        changes += 1
    return changes


# -- #0012: força --no-sandbox e --disable-gpu sempre -----------------------

def customize_force_flags() -> int:
    """#0012: força --no-sandbox e --disable-gpu em todos os processos.

    Na sessão RDP/headless (e em VMs sem GPU) o sandbox do Windows impede o
    renderer de CONTEÚDO de renderizar (tela em branco) e o hook de funções
    nativas (#0009) nunca roda nessas páginas. Forçamos --no-sandbox e
    --disable-gpu no startup (ChromeMainDelegate::BasicStartupComplete, o mesmo
    ponto do #0004) p/ que o browser de teste renderize e capture de forma
    confiável em qualquer ambiente. Idempotente (guard HasSwitch + marcador)."""
    if not CHROME_MAIN_DELEGATE.is_file():
        raise CustomizeError(f'não encontrado: {CHROME_MAIN_DELEGATE}')
    text = CHROME_MAIN_DELEGATE.read_text(encoding='utf-8')
    block = (
        f'  {FORCE_FLAGS_MB}\n'
        '  // Browser de teste: força --no-sandbox e --disable-gpu em todos os\n'
        '  // processos (renderiza/captura mesmo em RDP/VM sem GPU, onde o\n'
        '  // sandbox deixa o conteúdo em branco). Gerado por customize.py.\n'
        '  // Literais das flags (sandbox/gpu vivem fora do DEPS de chrome/app).\n'
        '  {\n'
        '    constexpr char kHbNoSandbox[] = "no-sandbox";\n'
        '    constexpr char kHbDisableGpu[] = "disable-gpu";\n'
        '    base::CommandLine* hb_cl = base::CommandLine::ForCurrentProcess();\n'
        '    if (!hb_cl->HasSwitch(kHbNoSandbox)) {\n'
        '      hb_cl->AppendSwitch(kHbNoSandbox);\n'
        '    }\n'
        '    if (!hb_cl->HasSwitch(kHbDisableGpu)) {\n'
        '      hb_cl->AppendSwitch(kHbDisableGpu);\n'
        '    }\n'
        '  }\n'
        f'  {FORCE_FLAGS_ME}\n')
    new = _inject_after_sig(
        text,
        r'std::optional<int>\s+ChromeMainDelegate::BasicStartupComplete\s*\(\s*\)\s*\{',
        block, FORCE_FLAGS_MB, FORCE_FLAGS_ME, CHROME_MAIN_DELEGATE)
    if new != text:
        CHROME_MAIN_DELEGATE.write_text(new, encoding='utf-8')
        return 1
    return 0


def customize_hangmonitor_hint() -> int:
    """#0013: adiciona dica ao diálogo "Page Unresponsive".

    Com o hook de chamadas JS (#0009) ligado, cada função JS é instrumentada e a
    SPA (ex.: Angular) fica tão lenta que o Chrome mostra "Page Unresponsive".
    Anexamos ao corpo (IDS_BROWSER_HANGMONITOR_RENDERER) a explicação e a
    sugestão de clicar em "Wait". Idempotente (marcador no próprio texto)."""
    if not GENERATED_RESOURCES_GRD.is_file():
        raise CustomizeError(f'não encontrado: {GENERATED_RESOURCES_GRD}')
    text = GENERATED_RESOURCES_GRD.read_text(encoding='utf-8')
    hint = (' O Hacker Browser está monitorando as chamadas JavaScript desta '
            'página (hook JS ligado), o que normalmente deixa o site lento — '
            'clique em "Wait" e aguarde.')
    if 'monitorando as chamadas JavaScript' in text:
        return 0
    pairs = [
        ('You can wait for it to become responsive or exit the page.',
         'You can wait for it to become responsive or exit the page.' + hint),
        ('You can wait for them to become responsive or exit the pages.',
         'You can wait for them to become responsive or exit the pages.' + hint),
    ]
    orig = text
    for old, new in pairs:
        if old not in text:
            raise CustomizeError(
                f'string do hang dialog não encontrada: {old!r} (layout mudou?)')
        text = text.replace(old, new, 1)
    if text != orig:
        GENERATED_RESOURCES_GRD.write_text(text, encoding='utf-8')
        return 1
    return 0


def customize_hide_nosandbox_warning() -> int:
    """#0012: suprime o banner "unsupported command-line flag: --no-sandbox".

    Como o #0012 força --no-sandbox sempre, o Chrome exibiria permanentemente o
    infobar de "bad flags". Removemos kNoSandbox da lista kBadFlags[] em
    bad_flags_prompt.cc para que o aviso não apareça. Idempotente (marcador)."""
    if not BAD_FLAGS.is_file():
        raise CustomizeError(f'não encontrado: {BAD_FLAGS}')
    text = BAD_FLAGS.read_text(encoding='utf-8')
    marker = '// HACKER_BROWSER #0012: kNoSandbox fora do aviso'
    if marker in text:
        return 0
    orig = text
    needle = '    sandbox::policy::switches::kNoSandbox,\n'
    if needle not in text:
        raise CustomizeError(
            'kNoSandbox não encontrado em bad_flags_prompt.cc (layout mudou?)')
    repl = (
        f'    {marker} (flag forçada sempre pelo #0012).\n'
        '    // sandbox::policy::switches::kNoSandbox,\n')
    text = text.replace(needle, repl, 1)
    if text != orig:
        BAD_FLAGS.write_text(text, encoding='utf-8')
        return 1
    return 0


# -- #0005: ignorar HSTS -----------------------------------------------------

def customize_disable_hsts() -> int:
    if not TRANSPORT_SECURITY.is_file():
        raise CustomizeError(f'não encontrado: {TRANSPORT_SECURITY}')
    text = TRANSPORT_SECURITY.read_text(encoding='utf-8')
    orig = text
    text = _replace_body(
        text,
        r'bool\s+TransportSecurityState::ShouldSSLErrorsBeFatal\s*\([^{]*\)\s*\{',
        '\n  // HACKER_BROWSER (docs/CUSTOM.md #0005): erros de SSL/HSTS nunca fatais.\n'
        '  return false;\n',
        'ShouldSSLErrorsBeFatal')
    text = _replace_body(
        text,
        r'bool\s+TransportSecurityState::ShouldUpgradeToSSL\s*\([^{]*\)\s*\{',
        '\n  // HACKER_BROWSER (docs/CUSTOM.md #0005): ignora HSTS — sem upgrade forçado.\n'
        '  return false;\n',
        'ShouldUpgradeToSSL')
    if text != orig:
        TRANSPORT_SECURITY.write_text(text, encoding='utf-8')
        return 1
    return 0


# -- #0006: remover UI de certificado/TLS (oculta via CSS) -------------------

def customize_hide_tls_ui() -> int:
    if not SECURITY_TS.is_file() or not SECURITY_CSS.is_file():
        raise CustomizeError('arquivos da security page não encontrados (layout mudou?)')
    ts = SECURITY_TS.read_text(encoding='utf-8')
    missing = [i for i in HIDE_UI_IDS if f'id="{i}"' not in ts]
    if missing:
        raise CustomizeError(f'IDs da UI não encontrados (upstream mudou?): {missing}')
    orig = SECURITY_CSS.read_text(encoding='utf-8')
    base = _strip_block(orig, UI_MB, UI_ME).rstrip('\n') + '\n'
    selector = ',\n'.join(f'#{i}' for i in HIDE_UI_IDS)
    block = (f'\n{UI_MB}\n'
             '/* Oculta certificados e TLS/HTTPS das configurações. */\n'
             f'{selector} {{\n  display: none !important;\n}}\n'
             f'{UI_ME}\n')
    new = base + block
    if new != orig:
        SECURITY_CSS.write_text(new, encoding='utf-8')
        return 1
    return 0


# -- #0008: New Tab Page customizada ----------------------------------------

def _newtab_html(brand: str, version: str) -> str | None:
    """HTML final da NTP (template + imagem de fundo embutida). None se faltar
    a imagem/template, ou se o Pillow não estiver disponível."""
    if not (BG_IMAGE.is_file() and NEWTAB_TEMPLATE.is_file()):
        return None
    try:
        import base64
        import io
        from PIL import Image
    except ImportError as e:
        print(f'    NTP: Pillow ausente ({e}) — pulando', file=sys.stderr)
        return None
    img = Image.open(BG_IMAGE).convert('RGB')
    maxw = 1920
    if img.width > maxw:
        img = img.resize((maxw, round(img.height * maxw / img.width)), Image.Resampling.LANCZOS)
    buf = io.BytesIO()
    img.save(buf, format='JPEG', quality=82, optimize=True)
    bg = 'data:image/jpeg;base64,' + base64.b64encode(buf.getvalue()).decode('ascii')

    words = brand.split()
    brand_html = (f'{" ".join(words[:-1])} <span class="accent">{words[-1]}</span>'
                  if len(words) > 1 else f'<span class="accent">{brand}</span>')
    html = NEWTAB_TEMPLATE.read_text(encoding='utf-8')
    for k, v in (('{{BG}}', bg), ('{{BRAND_HTML}}', brand_html),
                 ('{{BRAND}}', brand), ('{{VERSION}}', version)):
        html = html.replace(k, v)
    return html


# Bloco C++ injetado na data source da NTP (__HTML__ é trocado pelo HTML final).
_NTP_BLOCK = '''  // >>> HACKER_BROWSER_NTP (docs/CUSTOM.md #0008) — New Tab Page customizada
  // Serve o HTML gerado de assets/images/background_image.png no lugar da NTP
  // padrão, e relaxa o CSP (imagem data:, estilos inline, form de busca).
  // Gerado por packaging/customize.py.
  source->OverrideContentSecurityPolicy(
      network::mojom::CSPDirectiveName::ImgSrc, "img-src data: 'self';");
  source->OverrideContentSecurityPolicy(
      network::mojom::CSPDirectiveName::StyleSrc, "style-src 'unsafe-inline' 'self';");
  source->OverrideContentSecurityPolicy(
      network::mojom::CSPDirectiveName::ScriptSrc, "script-src 'unsafe-inline' 'self';");
  source->OverrideContentSecurityPolicy(
      network::mojom::CSPDirectiveName::FormAction, "form-action https: 'self';");
  // Mecanismo de busca PADRÃO do perfil (respeita chrome://settings/search).
  // __HBQ__ é o placeholder do termo; o JS da página o troca pelo digitado.
  std::string hb_search_tpl = "https://duckduckgo.com/?q=__HBQ__";
  if (TemplateURLService* hb_turl =
          TemplateURLServiceFactory::GetForProfile(profile)) {
    if (const TemplateURL* hb_dsp = hb_turl->GetDefaultSearchProvider()) {
      const TemplateURLRef& hb_ref = hb_dsp->url_ref();
      if (hb_ref.SupportsReplacement(hb_turl->search_terms_data())) {
        hb_search_tpl = hb_ref.ReplaceSearchTerms(
            TemplateURLRef::SearchTermsArgs(u"__HBQ__"),
            hb_turl->search_terms_data());
      }
    }
  }
  source->SetRequestFilter(
      base::BindRepeating([](const std::string& path) {
        return path.empty() || path == "new_tab_page.html";
      }),
      base::BindRepeating(
          [](std::string search_tpl, const std::string& path,
             content::WebUIDataSource::GotDataCallback callback) {
            static constexpr char kHackerBrowserNtpHtml[] =
                R"HBNTP(__HTML__)HBNTP";
            std::string html(kHackerBrowserNtpHtml,
                             sizeof(kHackerBrowserNtpHtml) - 1);
            size_t hb_pos = html.find("__HB_SEARCH_TPL__");
            if (hb_pos != std::string::npos) {
              html.replace(hb_pos, 17, search_tpl);
            }
            std::move(callback).Run(
                base::MakeRefCounted<base::RefCountedString>(std::move(html)));
          },
          hb_search_tpl));
  // <<< HACKER_BROWSER_NTP
'''


def customize_newtab(brand: str, version: str) -> int:
    html = _newtab_html(brand, version)
    if html is None:
        return 0                                  # sem assets: pula
    if 'HBNTP' in html or ')HBNTP"' in html:
        raise CustomizeError('NTP: HTML contém o delimitador do raw-string (HBNTP)')
    # Prévia para abrir no navegador durante o desenvolvimento.
    try:
        prev = ROOT / '.cache' / 'newtab.html'
        prev.parent.mkdir(parents=True, exist_ok=True)
        prev.write_text(html, encoding='utf-8')
    except OSError:
        pass
    if not NTP_UI.is_file():
        raise CustomizeError(f'não encontrado: {NTP_UI}')
    orig = NTP_UI.read_text(encoding='utf-8')
    text = _ensure_include(orig, '#include "base/memory/ref_counted_memory.h"', NTP_UI)
    text = _ensure_include(text, '#include "base/functional/bind.h"', NTP_UI)
    text = _ensure_include(
        text, '#include "chrome/browser/search_engines/template_url_service_factory.h"',
        NTP_UI)
    text = _ensure_include(
        text, '#include "components/search_engines/template_url.h"', NTP_UI)
    text = _ensure_include(
        text, '#include "components/search_engines/template_url_service.h"', NTP_UI)
    block = _NTP_BLOCK.replace('__HTML__', html)
    text = _inject_after_sig(
        text, r'IDR_NEW_TAB_PAGE_NEW_TAB_PAGE_HTML\s*\);',
        block, NTP_MB, NTP_ME, NTP_UI)
    if text != orig:
        NTP_UI.write_text(text, encoding='utf-8')
        return 1
    return 0


# -- #0007: ícones do navegador (a partir de assets/logo/logo.png) ----------

def customize_icons() -> int:
    """Regenera os ícones do tema a partir de assets/logo/logo.png (Pillow).
    Pula com aviso se o Pillow não estiver disponível (não quebra o branding)."""
    try:
        import icons  # packaging/icons.py
    except ImportError as e:
        print(f'    ícones: Pillow ausente ({e}) — pulando (pip install Pillow)',
              file=sys.stderr)
        return 0
    return icons.generate()


# -- #0009: JS Call Hook ----------------------------------------------------

def _overlay_tree(src_dir: Path, dst_dir: Path, skip: tuple = ()) -> int:
    """Copia src_dir -> dst_dir recursivamente (idempotente: só grava o que
    mudou). Retorna o nº de arquivos escritos."""
    if not src_dir.is_dir():
        raise CustomizeError(f'módulo não encontrado: {src_dir}')
    changes = 0
    for root, _dirs, files in os.walk(src_dir):
        rel = Path(root).relative_to(src_dir)
        for fn in sorted(files):
            if fn in skip:
                continue
            data = (Path(root) / fn).read_bytes()
            dst = dst_dir / rel / fn
            if not dst.is_file() or dst.read_bytes() != data:
                dst.parent.mkdir(parents=True, exist_ok=True)
                dst.write_bytes(data)
                changes += 1
    return changes


def _gn_add_deps(text: str, target_sig: str, deps, where) -> str:
    """Insere `deps` na primeira lista `deps = [` do alvo GN casado por
    target_sig. Idempotente: pula deps já presentes no arquivo (labels novos e
    únicos — presença basta)."""
    m = re.search(target_sig, text)
    if not m:
        raise CustomizeError(f'{where}: alvo GN não encontrado ({target_sig})')
    dm = re.search(r'\bdeps\s*=\s*\[', text[m.end():])
    if not dm:
        raise CustomizeError(f'{where}: `deps = [` não encontrado após o alvo')
    at = m.end() + dm.end()
    add = ''.join(f'\n    "{d}",' for d in deps if f'"{d}"' not in text)
    return text if not add else text[:at] + add + text[at:]


def _js_hook_binder_block(context_type, mb: str, me: str) -> str:
    """Bloco C++ (com marcadores) que registra o JsHookRecorder num BinderMap.
    context_type é o 1º parâmetro do binder (RenderFrameHost*, …) ou None para
    um BinderMap sem contexto (workers no content/)."""
    if context_type:
        lam = (f'      []({context_type},\n'
               '         mojo::PendingReceiver<hacker_js_hook::mojom::JsHookRecorder> r) {\n')
    else:
        lam = ('      [](mojo::PendingReceiver<hacker_js_hook::mojom::JsHookRecorder>'
               ' r) {\n')
    return (
        f'  {mb}\n'
        '  map->Add<hacker_js_hook::mojom::JsHookRecorder>(base::BindRepeating(\n'
        f'{lam}'
        '        hacker_js_hook::JsHookRecorderImpl::GetInstance()->Bind(\n'
        '            std::move(r));\n'
        '      }));\n'
        f'  {me}\n')


def customize_js_hook() -> int:
    changes = 0

    # (1) Overlay do módulo: components/js_hook -> src/components/hacker_js_hook.
    changes += _overlay_tree(JS_HOOK_SRC_DIR, JS_HOOK_DST_DIR,
                             skip=('README.md',))

    # (2) Registra a tag do sql::Database em histograms.xml (validada em
    #     tempo de compilação pela macro consteval do sql::Database::Tag).
    if not SQL_HISTOGRAMS.is_file():
        raise CustomizeError(f'não encontrado: {SQL_HISTOGRAMS}')
    hx = SQL_HISTOGRAMS.read_text(encoding='utf-8')
    variant = f'  <variant name="{JS_HOOK_DB_TAG}" summary="{JS_HOOK_DB_TAG}"/>'
    if variant not in hx:
        new_hx, n = re.subn(r'(<variants name="DatabaseTag">\n)',
                            r'\1' + variant + '\n', hx, count=1)
        if not n:
            raise CustomizeError(f'{SQL_HISTOGRAMS}: <variants name="DatabaseTag"> não encontrado')
        SQL_HISTOGRAMS.write_text(new_hx, encoding='utf-8')
        changes += 1

    # (3) Registra as prefs do profile em browser_prefs.cc.
    if not BROWSER_PREFS.is_file():
        raise CustomizeError(f'não encontrado: {BROWSER_PREFS}')
    bp = BROWSER_PREFS.read_text(encoding='utf-8')
    orig_bp = bp
    bp = _ensure_include(
        bp, '#include "components/hacker_js_hook/common/js_hook_prefs.h"',
        BROWSER_PREFS)
    call = '  hacker_js_hook::prefs::RegisterProfilePrefs(registry);'
    if call not in bp:
        anchor = '  // User prefs. Please keep this list alphabetized.\n'
        if anchor not in bp:
            raise CustomizeError(f'{BROWSER_PREFS}: âncora de prefs não encontrada')
        bp = bp.replace(anchor, anchor + call + '\n', 1)
    if bp != orig_bp:
        BROWSER_PREFS.write_text(bp, encoding='utf-8')
        changes += 1
    # dep GN do browser_prefs (alvo source_set("impl")).
    bpb = BROWSER_PREFS_BUILD.read_text(encoding='utf-8')
    new_bpb = _gn_add_deps(bpb, r'source_set\("impl"\)\s*\{',
                          ['//components/hacker_js_hook:common'],
                          BROWSER_PREFS_BUILD)
    if new_bpb != bpb:
        BROWSER_PREFS_BUILD.write_text(new_bpb, encoding='utf-8')
        changes += 1

    # (4) Binder do JsHookRecorder para FRAMES (chrome layer).
    changes += _patch_js_hook_binder(
        FRAME_BINDERS,
        r'void\s+PopulateChromeFrameBinders\s*\([^{]*\)\s*\{',
        'content::RenderFrameHost*')
    # (5) Binder para SERVICE WORKERS (chrome layer).
    changes += _patch_js_hook_binder(
        SW_BINDERS,
        r'RegisterBrowserInterfaceBindersForServiceWorker\s*\([^{]*\)\s*\{',
        'const content::ServiceWorkerVersionBaseInfo&')

    # (6) deps GN do alvo source_set("core") (compila os dois binders).
    cbb = CHROME_BROWSER_BUILD.read_text(encoding='utf-8')
    new_cbb = _gn_add_deps(
        cbb, r'source_set\("core"\)\s*\{',
        ['//components/hacker_js_hook:browser',
         '//components/hacker_js_hook/mojom'],
        CHROME_BROWSER_BUILD)
    if new_cbb != cbb:
        CHROME_BROWSER_BUILD.write_text(new_cbb, encoding='utf-8')
        changes += 1

    # (7) fork do V8 (estágio 2): intrinsics + flag + prólogo/epílogo.
    changes += _js_hook_v8()

    # (8) binders de dedicated/shared worker (camada content/).
    changes += _js_hook_content_workers()

    # (9) collector no Blink + propagação de config (prefs -> switches).
    changes += _js_hook_collector()

    # (10) página chrome://settings/hook (estágio 1b).
    changes += _js_hook_settings()

    return changes


def _patch_js_hook_binder(path: Path, func_sig: str, context_type,
                          mb: str = JS_HOOK_MB, me: str = JS_HOOK_ME) -> int:
    if not path.is_file():
        raise CustomizeError(f'não encontrado: {path}')
    text = path.read_text(encoding='utf-8')
    orig = text
    text = _ensure_include(
        text, '#include "components/hacker_js_hook/browser/js_hook_recorder_impl.h"',
        path)
    text = _ensure_include(
        text, '#include "components/hacker_js_hook/mojom/js_hook.mojom.h"', path)
    text = _inject_after_sig(text, func_sig,
                             _js_hook_binder_block(context_type, mb, me),
                             mb, me, path)
    if text != orig:
        path.write_text(text, encoding='utf-8')
        return 1
    return 0


def _js_hook_content_workers() -> int:
    """Binders de dedicated/shared worker — camada content/ (não há hook do
    embedder para esses tipos; num fork patcha-se o content direto)."""
    changes = 0
    # (a) DEPS: permite o include do nosso componente no content/browser.
    deps = CONTENT_BROWSER_DEPS.read_text(encoding='utf-8')
    if '+components/hacker_js_hook' not in deps:
        m = re.search(r'^([ \t]*)"\+components/discardable_memory/common",[ \t]*\n',
                      deps, re.MULTILINE)
        if not m:
            raise CustomizeError(f'{CONTENT_BROWSER_DEPS}: âncora de DEPS não encontrada')
        indent = m.group(1)
        deps = (deps[:m.end()] + f'{indent}"+components/hacker_js_hook",\n' +
                deps[m.end():])
        CONTENT_BROWSER_DEPS.write_text(deps, encoding='utf-8')
        changes += 1
    # (b) binders (marcadores distintos: mesmo arquivo).
    changes += _patch_js_hook_binder(
        CONTENT_BINDERS, r'void\s+PopulateDedicatedWorkerBinders\s*\([^{]*\)\s*\{',
        None, WORKER_DED_MB, WORKER_DED_ME)
    changes += _patch_js_hook_binder(
        CONTENT_BINDERS, r'void\s+PopulateSharedWorkerBinders\s*\([^{]*\)\s*\{',
        None, WORKER_SHR_MB, WORKER_SHR_ME)
    # (c) dep GN no source_set("browser").
    bg = CONTENT_BROWSER_BUILD.read_text(encoding='utf-8')
    new_bg = _gn_add_deps(bg, r'source_set\("browser"\)\s*\{',
                          ['//components/hacker_js_hook:browser',
                           '//components/hacker_js_hook/mojom'],
                          CONTENT_BROWSER_BUILD)
    if new_bg != bg:
        CONTENT_BROWSER_BUILD.write_text(new_bg, encoding='utf-8')
        changes += 1
    return changes


def _js_hook_cfg_block() -> str:
    return (
        f'  {JS_HOOK_CFG_MB}\n'
        '  const bool hb_mon = prefs->GetBoolean(hacker_js_hook::prefs::kEnabled);\n'
        '  const bool hb_native =\n'
        '      prefs->GetBoolean(hacker_js_hook::prefs::kNativeHooks);\n'
        '  // Config COMPARTILHADA (allowlist/export-keys/exclusões) vale para os\n'
        '  // dois hooks; empurramos se QUALQUER um estiver ligado. O hook nativo\n'
        '  // (shim JS) é INDEPENDENTE do monitor de bytecode.\n'
        '  if (hb_mon || hb_native) {\n'
        '    std::vector<std::string> hb_pats;\n'
        '    for (const base::Value& hb_v :\n'
        '         prefs->GetList(hacker_js_hook::prefs::kMonitoredUrls)) {\n'
        '      if (hb_v.is_string()) hb_pats.push_back(hb_v.GetString());\n'
        '    }\n'
        '    if (!hb_pats.empty()) {\n'
        '      command_line->AppendSwitchASCII(hacker_js_hook::switches::kJsHookAllow,\n'
        '                                      base::JoinString(hb_pats, ","));\n'
        '    }\n'
        '    if (prefs->GetBoolean(hacker_js_hook::prefs::kExportKeys)) {\n'
        '      command_line->AppendSwitch(hacker_js_hook::switches::kJsHookExportKeys);\n'
        '    }\n'
        '    std::vector<std::string> hb_excl;\n'
        '    for (const base::Value& hb_v :\n'
        '         prefs->GetList(hacker_js_hook::prefs::kExcludedClasses)) {\n'
        '      if (hb_v.is_string()) hb_excl.push_back(hb_v.GetString());\n'
        '    }\n'
        '    if (!hb_excl.empty()) {\n'
        '      command_line->AppendSwitchASCII(hacker_js_hook::switches::kJsHookExclude,\n'
        '                                      base::JoinString(hb_excl, ","));\n'
        '    }\n'
        '    std::vector<std::string> hb_excl_scripts;\n'
        '    for (const base::Value& hb_v :\n'
        '         prefs->GetList(hacker_js_hook::prefs::kExcludedScripts)) {\n'
        '      if (hb_v.is_string()) hb_excl_scripts.push_back(hb_v.GetString());\n'
        '    }\n'
        '    if (!hb_excl_scripts.empty()) {\n'
        '      command_line->AppendSwitchASCII(\n'
        '          hacker_js_hook::switches::kJsHookExcludeScripts,\n'
        '          base::JoinString(hb_excl_scripts, ","));\n'
        '    }\n'
        '    // Stacktrace: profundidade efetiva numa flag só (0 = desligado).\n'
        '    const int hb_depth =\n'
        '        prefs->GetBoolean(hacker_js_hook::prefs::kStacktrace)\n'
        '            ? prefs->GetInteger(hacker_js_hook::prefs::kStacktraceDepth)\n'
        '            : 0;\n'
        '    command_line->AppendSwitchASCII(\n'
        '        hacker_js_hook::switches::kJsHookStackDepth,\n'
        '        std::to_string(hb_depth));\n'
        '  }\n'
        '  if (hb_native) {\n'
        '    command_line->AppendSwitch(hacker_js_hook::switches::kJsHookNative);\n'
        '  }\n'
        '  if (hb_mon) {\n'
        '    // Liga a emissão no V8 sem sobrescrever um --js-flags já presente.\n'
        '    std::string hb_js =\n'
        '        command_line->GetSwitchValueASCII(blink::switches::kJavaScriptFlags);\n'
        '    command_line->RemoveSwitch(blink::switches::kJavaScriptFlags);\n'
        '    command_line->AppendSwitchASCII(\n'
        '        blink::switches::kJavaScriptFlags,\n'
        '        hb_js.empty() ? "--hacker_js_hook_trace"\n'
        '                      : base::StrCat({hb_js, ",--hacker_js_hook_trace"}));\n'
        '  }\n'
        f'  {JS_HOOK_CFG_ME}\n')


def _js_hook_collector() -> int:
    changes = 0

    # (a) copia os 2 arquivos do collector para dentro do Blink.
    for src_f, dst_f in [
            (BLINK_COLLECTOR_H_SRC, BLINK_V8_DIR / 'js_hook_collector.h'),
            (BLINK_COLLECTOR_CC_SRC, BLINK_V8_DIR / 'js_hook_collector.cc')]:
        if not src_f.is_file():
            raise CustomizeError(f'template do collector ausente: {src_f}')
        data = src_f.read_bytes()
        if not dst_f.is_file() or dst_f.read_bytes() != data:
            dst_f.write_bytes(data)
            changes += 1

    # (b) bindings.gni: lista as fontes do collector.
    gni = BINDINGS_GNI.read_text(encoding='utf-8')
    if 'js_hook_collector.cc' not in gni:
        m = re.search(r'^([ \t]*)"core/v8/v8_initializer\.h",[ \t]*\n', gni,
                      re.MULTILINE)
        if not m:
            raise CustomizeError(f'{BINDINGS_GNI}: âncora v8_initializer.h não encontrada')
        ind = m.group(1)
        ins = (f'{ind}"core/v8/js_hook_collector.cc",\n'
               f'{ind}"core/v8/js_hook_collector.h",\n')
        gni = gni[:m.end()] + ins + gni[m.end():]
        BINDINGS_GNI.write_text(gni, encoding='utf-8')
        changes += 1

    # (c) deps GN do alvo blink_core_sources("v8").
    bg = BINDINGS_V8_BUILD.read_text(encoding='utf-8')
    new_bg = _gn_add_deps(bg, r'blink_core_sources\("v8"\)\s*\{',
                          ['//components/hacker_js_hook/mojom',
                           '//components/hacker_js_hook:renderer'],
                          BINDINGS_V8_BUILD)
    if new_bg != bg:
        BINDINGS_V8_BUILD.write_text(new_bg, encoding='utf-8')
        changes += 1

    # (d) v8_initializer.cc: registra o callback em InitializeV8Common.
    vi = V8_INITIALIZER.read_text(encoding='utf-8')
    orig_vi = vi
    vi = _ensure_include(
        vi,
        '#include "third_party/blink/renderer/bindings/core/v8/js_hook_collector.h"',
        V8_INITIALIZER)
    if 'InstallHackerBrowserJsHook' not in vi:
        anchor = '  isolate->SetMicrotasksPolicy(v8::MicrotasksPolicy::kScoped);\n'
        if anchor not in vi:
            raise CustomizeError(f'{V8_INITIALIZER}: âncora SetMicrotasksPolicy não encontrada')
        vi = vi.replace(
            anchor,
            anchor + f'  {JS_HOOK_INIT_MB}\n'
            '  InstallHackerBrowserJsHook();\n'
            f'  {JS_HOOK_INIT_ME}\n', 1)
    if vi != orig_vi:
        V8_INITIALIZER.write_text(vi, encoding='utf-8')
        changes += 1

    # (d2) local_window_proxy.cc: instala o hook de funções NATIVAS no contexto
    #      do mundo principal (document-start), INDEPENDENTE do bytecode.
    lwp = LOCAL_WINDOW_PROXY.read_text(encoding='utf-8')
    orig_lwp = lwp
    lwp = _ensure_include(
        lwp,
        '#include "third_party/blink/renderer/bindings/core/v8/js_hook_collector.h"',
        LOCAL_WINDOW_PROXY)
    # Idempotente E ATUALIZÁVEL: remove um bloco nosso anterior (incl. indent) e
    # re-injeta o atual (senão uma mudança na chamada não entra em rebuilds).
    lwp = re.sub(r'[ \t]*' + re.escape(JS_HOOK_NATIVE_MB) + r'.*?' +
                 re.escape(JS_HOOK_NATIVE_ME) + r'\n', '', lwp, flags=re.DOTALL)
    anchor = '    probe::DidCreateMainWorldContext(GetFrame());\n'
    if anchor not in lwp:
        raise CustomizeError(
            f'{LOCAL_WINDOW_PROXY}: âncora DidCreateMainWorldContext não encontrada')
    lwp = lwp.replace(
        anchor,
        anchor + f'    {JS_HOOK_NATIVE_MB}\n'
        '    HackerBrowserMaybeInstallNativeHooks(GetIsolate(), context);\n'
        f'    {JS_HOOK_NATIVE_ME}\n', 1)
    if lwp != orig_lwp:
        LOCAL_WINDOW_PROXY.write_text(lwp, encoding='utf-8')
        changes += 1

    # (e) chrome_content_browser_client.cc: propaga a config p/ os renderers.
    cbc = CHROME_CBC.read_text(encoding='utf-8')
    orig_cbc = cbc
    for inc in ['#include "components/hacker_js_hook/common/js_hook_prefs.h"',
                '#include "components/hacker_js_hook/common/js_hook_switches.h"',
                '#include "third_party/blink/public/common/switches.h"',
                '#include "base/strings/strcat.h"']:
        cbc = _ensure_include(cbc, inc, CHROME_CBC)
    cbc = _inject_after_sig(
        cbc,
        r'void\s+AppendExtraCommandLineSwitchesFromPrefs\s*\([^{]*\)\s*\{',
        _js_hook_cfg_block(), JS_HOOK_CFG_MB, JS_HOOK_CFG_ME, CHROME_CBC)
    if cbc != orig_cbc:
        CHROME_CBC.write_text(cbc, encoding='utf-8')
        changes += 1

    return changes


def _v8_enter_block() -> str:
    # ATENÇÃO: NÃO marshale registradores aqui (receiver/parâmetros via
    # MoveRegister). Fazê-lo no prólogo corrompe o register frame do
    # interpretador e deixa registradores com o valor ZAP do V8 (0xbeadbeef/
    # 0xaa...), causando AV (STATUS_ACCESS_VIOLATION) ora no encoder do hook,
    # ora na própria execução do script. Espelhamos EXATAMENTE o padrão do
    # kTraceEnter stock do V8 (um CallRuntime sem args); o
    # Runtime_HackerBrowserTraceEnter lê o receiver + argumentos reais do frame
    # JS do chamador (fonte autoritativa, sempre válida).
    return (f'  {V8_ENTER_MB}\n'
            '  if (v8_flags.hacker_js_hook_trace) {\n'
            '    builder()->CallRuntime(Runtime::kHackerBrowserTraceEnter);\n'
            '  }\n'
            f'  {V8_ENTER_ME}\n')


def _v8_exit_block() -> str:
    return (f'  {V8_EXIT_MB}\n'
            '  if (v8_flags.hacker_js_hook_trace) {\n'
            '    RegisterAllocationScope hb_scope(this);\n'
            '    Register hb_result = register_allocator()->NewRegister();\n'
            '    builder()->StoreAccumulatorInRegister(hb_result).CallRuntime(\n'
            '        Runtime::kHackerBrowserTraceExit, hb_result);\n'
            '  }\n'
            f'  {V8_EXIT_ME}\n')


def _js_hook_v8() -> int:
    changes = 0
    # (a) copia o header público e o runtime .cc para dentro do V8.
    for src_f, dst_f in [(V8_HB_HEADER_SRC, V8_HB_HEADER_DST),
                         (V8_HB_RT_SRC, V8_HB_RT_DST)]:
        if not src_f.is_file():
            raise CustomizeError(f'template V8 ausente: {src_f}')
        data = src_f.read_bytes()
        if not dst_f.is_file() or dst_f.read_bytes() != data:
            dst_f.write_bytes(data)
            changes += 1

    # (b) runtime.h: declara os dois intrinsics após F(TraceExit, 1, 1).
    rt = V8_RUNTIME_H.read_text(encoding='utf-8')
    if 'HackerBrowserTraceEnter' not in rt:
        new_rt, n = re.subn(
            r'(  F\(TraceExit, 1, 1\)[ \t]*\\\n)',
            r'\1  F(HackerBrowserTraceEnter, -1, 1)                            \\\n'
            r'  F(HackerBrowserTraceExit, 1, 1)                               \\\n',
            rt, count=1)
        if not n:
            raise CustomizeError(f'{V8_RUNTIME_H}: âncora F(TraceExit) não encontrada')
        V8_RUNTIME_H.write_text(new_rt, encoding='utf-8')
        changes += 1

    # (c) flag-definitions.h: a flag que liga a emissão do prólogo/epílogo.
    fl = V8_FLAGS.read_text(encoding='utf-8')
    if 'hacker_js_hook_trace' not in fl:
        anchor = 'DEFINE_BOOL(trace, false, "trace javascript function calls")\n'
        if anchor not in fl:
            raise CustomizeError(f'{V8_FLAGS}: âncora DEFINE_BOOL(trace) não encontrada')
        fl = fl.replace(
            anchor,
            anchor +
            'DEFINE_BOOL(hacker_js_hook_trace, false,\n'
            '            "Hacker Browser (#0009): instrument every JS function call")\n',
            1)
        V8_FLAGS.write_text(fl, encoding='utf-8')
        changes += 1

    # (d) BUILD.gn: fonte do runtime + header público.
    bg = V8_BUILD.read_text(encoding='utf-8')
    orig_bg = bg
    if '"src/runtime/runtime-hackerbrowser.cc"' not in bg:
        bg = bg.replace('    "src/runtime/runtime-test.cc",\n',
                        '    "src/runtime/runtime-test.cc",\n'
                        '    "src/runtime/runtime-hackerbrowser.cc",\n', 1)
    if '"include/v8-hackerbrowser.h"' not in bg:
        bg = bg.replace('    "include/v8-isolate.h",\n',
                        '    "include/v8-isolate.h",\n'
                        '    "include/v8-hackerbrowser.h",\n', 1)
    if bg != orig_bg:
        V8_BUILD.write_text(bg, encoding='utf-8')
        changes += 1

    # (e) bytecode-generator.cc: prólogo (entrada) e epílogo (retorno).
    orig_bc = V8_BYTECODE_GEN.read_text(encoding='utf-8')
    bc = _inject_after_sig(
        orig_bc,
        r'if \(v8_flags\.trace\) builder\(\)->CallRuntime\(Runtime::kTraceEnter\);',
        _v8_enter_block(), V8_ENTER_MB, V8_ENTER_ME, V8_BYTECODE_GEN)
    bc = _inject_after_sig(
        bc, r'void\s+BytecodeGenerator::BuildReturn\s*\([^)]*\)\s*\{',
        _v8_exit_block(), V8_EXIT_MB, V8_EXIT_ME, V8_BYTECODE_GEN)
    if bc != orig_bc:
        V8_BYTECODE_GEN.write_text(bc, encoding='utf-8')
        changes += 1

    return changes


def _insert_after_text(path: Path, anchor: str, insert: str, guard: str) -> int:
    """Insere `insert` logo após `anchor`. Idempotente: no-op se `guard` já
    está no arquivo. Falha ruidosa se a âncora sumiu."""
    text = path.read_text(encoding='utf-8')
    if guard in text:
        return 0
    if anchor not in text:
        raise CustomizeError(f'{path}: âncora não encontrada (settings/hook)')
    path.write_text(text.replace(anchor, anchor + insert, 1), encoding='utf-8')
    return 1


_HOOK_ROUTE_ANCHOR = """    r.PERFORMANCE = r.BASIC.createSection(
        '/performance', 'performance',
        loadTimeData.getString('performancePageTitle'));
  }"""
_HOOK_ROUTE_INSERT = """

  r.HOOK = r.BASIC.createSection(
      '/hook', 'hook', loadTimeData.getString('hookPageTitle'));"""

_HOOK_MENU_ANCHOR = """        <a role="menuitem" id="performance" href="/performance"
            class="cr-nav-menu-item"
            ?hidden="${this.shouldHideMenuItem_(this.pageVisibility_?.performance)}">
          <cr-icon icon="settings:speed"></cr-icon>
          <span class="menu-label">$i18n{performancePageTitle}</span>
          <cr-ripple></cr-ripple>
        </a>"""
_HOOK_MENU_INSERT = """

        <a role="menuitem" id="hook" href="/hook" class="cr-nav-menu-item">
          <cr-icon icon="settings:security"></cr-icon>
          <span class="menu-label">$i18n{hookPageTitle}</span>
          <cr-ripple></cr-ripple>
        </a>"""

_HOOK_VIEW_ANCHOR = """  ${cache(this.showPage_(this.pageVisibility_?.performance) ? html`
    <div slot="view" id="performance">
      ${cache(this.renderPlugin_(this.routes_.PERFORMANCE) ? html`
        <settings-performance-page-index ?in-search-mode="${this.inSearchMode_}">
        </settings-performance-page-index>
      ` : '')}
    </div>
  ` : '')}"""
_HOOK_VIEW_INSERT = """

  <div slot="view" id="hook">
    ${cache(this.renderPlugin_(this.routes_.HOOK) ? html`
      <settings-hook-page ?in-search-mode="${this.inSearchMode_}">
      </settings-hook-page>
    ` : '')}
  </div>"""

_HOOK_STRINGS_DEF = """void AddHookStrings(content::WebUIDataSource* html_source) {
  // Hacker Browser (#0009) — strings de chrome://settings/hook (literais p/
  // não tocar o .grd; o lookup de $i18n{...}/loadTimeData é o mesmo).
  html_source->AddString("hookPageTitle", u"Hook");
  html_source->AddString("hookEnabledLabel", u"Monitor JavaScript calls");
  html_source->AddString(
      "hookEnabledSubLabel",
      u"Record every JS function call from the URLs below to a local SQLite "
      u"database (~/hacker-js-hook.sqlite).");
  html_source->AddString("hookNativeLabel", u"Enable native function hooks");
  html_source->AddString(
      "hookNativeSubLabel",
      u"Also hook native browser functions (fetch, XHR, crypto.getRandomValues, "
      u"crypto.subtle.*, btoa/atob, JSON.stringify) via a JS shim injected at "
      u"document start. Works even when the JS-call monitor above is off. "
      u"Captures the request payloads and crypto the bytecode hook cannot see.");
  html_source->AddString("hookUrlsLabel", u"Monitored URL patterns");
  html_source->AddString(
      "hookUrlsSubLabel",
      u"Only pages whose host matches a pattern are instrumented "
      u"(e.g. *.target.com).");
  html_source->AddString("hookAddUrlPlaceholder", u"*.target.com");
  html_source->AddString("hookAddUrlButton", u"Add");
  html_source->AddString("hookRemoveUrl", u"Remove");
  html_source->AddString("hookExcludeScriptsLabel", u"Excluded scripts (URLs)");
  html_source->AddString(
      "hookExcludeScriptsSubLabel",
      u"Calls originating from a script whose URL matches a pattern are NOT "
      u"recorded (checked before anything else). Wildcards allowed "
      u"(e.g. */polyfills*.js, *ruxitagentjs*). Pre-filled with common "
      u"third-party analytics and separate framework bundles.");
  html_source->AddString("hookAddExcludeScriptPlaceholder", u"*/polyfills*.js");
  html_source->AddString("hookExcludeLabel", u"Excluded classes / functions");
  html_source->AddString(
      "hookExcludeSubLabel",
      u"Calls whose class (receiver, argument or return value) or function "
      u"name matches a pattern are NOT recorded. Wildcards allowed "
      u"(e.g. HTML*Element, CSS*, *Event). Pre-filled with HTML/DOM render "
      u"and framework noise (webpack, Zone.js, obfuscation runtime).");
  html_source->AddString("hookAddExcludePlaceholder", u"HTML*Element");
  html_source->AddString("hookExportKeysLabel", u"Export key material");
  html_source->AddString(
      "hookExportKeysWarning",
      u"Also capture private keys and certificates the page handles. Secrets "
      u"are written to disk unencrypted. Authorized testing only.");
  html_source->AddString("hookStacktraceLabel", u"Capture stack trace");
  html_source->AddString(
      "hookStacktraceSubLabel",
      u"Record the call stack (who called whom) for every captured call. "
      u"Increases per-call cost and database size on heavy pages when the "
      u"bytecode monitor is on; turn off to keep only name/script/args/return.");
  html_source->AddString("hookStackDepthLabel", u"Stack trace depth (frames)");
}

"""


def _js_hook_settings() -> int:
    changes = 0
    # (a) copia a página (3 arquivos) para settings/hook_page/.
    for fn in ('hook_page.ts', 'hook_page.html.ts', 'hook_page.css'):
        src_f = SETTINGS_HOOK_SRC / fn
        dst_f = SETTINGS_DIR / 'hook_page' / fn
        if not src_f.is_file():
            raise CustomizeError(f'página do hook ausente: {src_f}')
        data = src_f.read_bytes()
        if not dst_f.is_file() or dst_f.read_bytes() != data:
            dst_f.parent.mkdir(parents=True, exist_ok=True)
            dst_f.write_bytes(data)
            changes += 1

    # (b) rota + interface.
    changes += _insert_after_text(ROUTE_TS, _HOOK_ROUTE_ANCHOR,
                                  _HOOK_ROUTE_INSERT, 'r.HOOK =')
    changes += _insert_after_text(ROUTER_TS, '  PERFORMANCE: Route;\n',
                                  '  HOOK: Route;\n', 'HOOK: Route;')
    # (c) item no menu lateral.
    changes += _insert_after_text(SETTINGS_MENU_HTML, _HOOK_MENU_ANCHOR,
                                  _HOOK_MENU_INSERT, 'id="hook"')
    # (d) view no container principal (o id "hook" DEVE casar a section).
    changes += _insert_after_text(SETTINGS_MAIN_HTML, _HOOK_VIEW_ANCHOR,
                                  _HOOK_VIEW_INSERT, 'id="hook"')
    # (e) import do elemento (define o custom element).
    changes += _insert_after_text(
        SETTINGS_MAIN_TS,
        "import '../performance_page/performance_page_index.js';\n",
        "import '../hook_page/hook_page.js';\n", 'hook_page/hook_page.js')
    # (f) BUILD.gn: ts_files + css_files.
    changes += _insert_after_text(
        SETTINGS_BUILD, '    "downloads_page/downloads_page.ts",\n',
        '    "hook_page/hook_page.html.ts",\n    "hook_page/hook_page.ts",\n',
        'hook_page/hook_page.ts"')
    changes += _insert_after_text(
        SETTINGS_BUILD, '    "downloads_page/downloads_page.css",\n',
        '    "hook_page/hook_page.css",\n', 'hook_page/hook_page.css"')
    # (g) strings (C++): define AddHookStrings e chama no agregador.
    # Idempotente E ATUALIZÁVEL: se AddHookStrings já existe (build anterior),
    # SUBSTITUI a definição pela atual. Senão, uma string nova não entra e um
    # $i18n{...} sem string registrada quebra ReplaceTemplateExpressionsInJS
    # (NOTREACHED -> STATUS_BREAKPOINT no renderer de chrome://settings).
    # (O corpo da função só tem AddString("...", u"..."); sem chaves aninhadas,
    #  então o regex casa até o primeiro "}\n\n".)
    sp = SETTINGS_STRINGS_PROVIDER.read_text(encoding='utf-8')
    orig_sp = sp
    if 'void AddHookStrings(' in sp:
        sp = re.sub(
            r'void AddHookStrings\(content::WebUIDataSource\* html_source\) '
            r'\{.*?\n\}\n\n',
            lambda _m: _HOOK_STRINGS_DEF, sp, count=1, flags=re.DOTALL)
    else:
        def_anchor = ('void AddDownloadsStrings(content::WebUIDataSource* '
                      'html_source) {')
        if def_anchor not in sp:
            raise CustomizeError(f'{SETTINGS_STRINGS_PROVIDER}: âncora AddDownloadsStrings não encontrada')
        sp = sp.replace(def_anchor, _HOOK_STRINGS_DEF + def_anchor, 1)
        call_anchor = '  AddDownloadsStrings(html_source);\n'
        sp = sp.replace(call_anchor,
                        call_anchor + '  AddHookStrings(html_source);\n', 1)
    if sp != orig_sp:
        SETTINGS_STRINGS_PROVIDER.write_text(sp, encoding='utf-8')
        changes += 1

    # (h) allowlist do settingsPrivate: sem isso a UI de settings NÃO lê nem
    #     escreve as prefs (o toggle não persiste e o "Add" da lista não faz
    #     nada — era o bug do botão Add).
    pu = PREFS_UTIL.read_text(encoding='utf-8')
    orig_pu = pu
    pu = _ensure_include(
        pu, '#include "components/hacker_js_hook/common/js_hook_prefs.h"', PREFS_UTIL)
    # Idempotente E ATUALIZÁVEL: remove um bloco nosso anterior (incl. indent) e
    # re-injeta o atual, senão prefs novas (p.ex. kExcludedScripts) não entram
    # na allowlist do settingsPrivate e a UI não lê/escreve elas.
    pu = re.sub(r'[ \t]*' + re.escape(JS_HOOK_PREFS_MB) + r'.*?' +
                re.escape(JS_HOOK_PREFS_ME) + r'\n', '', pu, flags=re.DOTALL)
    anchor = '  s_allowlist = new PrefsUtil::TypedPrefMap();\n'
    if anchor not in pu:
        raise CustomizeError(f'{PREFS_UTIL}: âncora do allowlist não encontrada')
    block = (
        f'  {JS_HOOK_PREFS_MB}\n'
        '  (*s_allowlist)[hacker_js_hook::prefs::kEnabled] =\n'
        '      settings_api::PrefType::kBoolean;\n'
        '  (*s_allowlist)[hacker_js_hook::prefs::kMonitoredUrls] =\n'
        '      settings_api::PrefType::kList;\n'
        '  (*s_allowlist)[hacker_js_hook::prefs::kExcludedClasses] =\n'
        '      settings_api::PrefType::kList;\n'
        '  (*s_allowlist)[hacker_js_hook::prefs::kExcludedScripts] =\n'
        '      settings_api::PrefType::kList;\n'
        '  (*s_allowlist)[hacker_js_hook::prefs::kNativeHooks] =\n'
        '      settings_api::PrefType::kBoolean;\n'
        '  (*s_allowlist)[hacker_js_hook::prefs::kExportKeys] =\n'
        '      settings_api::PrefType::kBoolean;\n'
        '  (*s_allowlist)[hacker_js_hook::prefs::kStacktrace] =\n'
        '      settings_api::PrefType::kBoolean;\n'
        '  (*s_allowlist)[hacker_js_hook::prefs::kStacktraceDepth] =\n'
        '      settings_api::PrefType::kNumber;\n'
        f'  {JS_HOOK_PREFS_ME}\n')
    pu = pu.replace(anchor, anchor + block, 1)
    if pu != orig_pu:
        PREFS_UTIL.write_text(pu, encoding='utf-8')
        changes += 1

    return changes


def customize_proxy_extension() -> int:
    """Embute a extensão de proxy (proxy_src/) como COMPONENT EXTENSION:
    pré-instalada, sempre habilitada, e com pin no toolbar por padrão."""
    if not PROXY_SRC_DIR.is_dir():
        return 0
    changes = 0

    # (1) overlay dos arquivos p/ chrome/browser/resources/hacker_proxy/.
    changes += _overlay_tree(PROXY_SRC_DIR, PROXY_DST_DIR, skip=('README.md',))

    # (2) grd: <include> de cada arquivo (manifest + js + html + ícones).
    grd = COMPONENT_EXT_GRD.read_text(encoding='utf-8')
    if 'IDR_HACKER_PROXY_MANIFEST' not in grd:
        anchor = '      <include name="IDR_GLIC_EXTENSION_MANIFEST"'
        if anchor not in grd:
            raise CustomizeError(f'{COMPONENT_EXT_GRD}: âncora Glic não encontrada')

        def _inc(idr, path):
            return (f'      <include name="{idr}" file="{path}" '
                    f'resource_path="{path}" type="BINDATA" />\n')
        block = (
            _inc('IDR_HACKER_PROXY_MANIFEST', 'hacker_proxy/manifest.json') +
            _inc('IDR_HACKER_PROXY_BACKGROUND_JS', 'hacker_proxy/background.js') +
            _inc('IDR_HACKER_PROXY_POPUP_HTML', 'hacker_proxy/popup.html') +
            _inc('IDR_HACKER_PROXY_POPUP_JS', 'hacker_proxy/popup.js') +
            _inc('IDR_HACKER_PROXY_ICON_16', 'hacker_proxy/icons/icon16.png') +
            _inc('IDR_HACKER_PROXY_ICON_32', 'hacker_proxy/icons/icon32.png') +
            _inc('IDR_HACKER_PROXY_ICON_48', 'hacker_proxy/icons/icon48.png') +
            _inc('IDR_HACKER_PROXY_ICON_128', 'hacker_proxy/icons/icon128.png'))
        grd = grd.replace(anchor, block + anchor, 1)
        COMPONENT_EXT_GRD.write_text(grd, encoding='utf-8')
        changes += 1

    # (3) extension_constants.h: o ID (namespace extension_misc).
    ec = EXT_CONSTANTS_H.read_text(encoding='utf-8')
    if 'kHackerProxyExtensionId' not in ec:
        anchor = ('inline constexpr char kGlicExtensionId[] = '
                  '"admccjkmockfdflocgggjfgdacdodkdf";\n')
        if anchor not in ec:
            raise CustomizeError(f'{EXT_CONSTANTS_H}: âncora kGlicExtensionId não encontrada')
        ec = ec.replace(
            anchor,
            anchor + '\n// Hacker Browser: extensão de proxy embutida (#0010).\n'
            f'inline constexpr char kHackerProxyExtensionId[] = "{PROXY_EXT_ID}";\n',
            1)
        EXT_CONSTANTS_H.write_text(ec, encoding='utf-8')
        changes += 1

    # (4) allowlist.cc: os DOIS overloads (set de IDs + switch de IDR).
    al = COMPONENT_ALLOWLIST_CC.read_text(encoding='utf-8')
    orig_al = al
    if 'kHackerProxyExtensionId' not in al:
        al = al.replace(
            '      extension_misc::kGlicExtensionId,\n',
            '      extension_misc::kGlicExtensionId,\n'
            '      extension_misc::kHackerProxyExtensionId,\n', 1)
    if 'IDR_HACKER_PROXY_MANIFEST' not in al:
        al = al.replace(
            '    case IDR_GLIC_EXTENSION_MANIFEST:\n',
            '    case IDR_GLIC_EXTENSION_MANIFEST:\n'
            '    case IDR_HACKER_PROXY_MANIFEST:\n', 1)
    if al != orig_al:
        COMPONENT_ALLOWLIST_CC.write_text(al, encoding='utf-8')
        changes += 1

    # (5) component_loader.h: declara o método.
    clh = COMPONENT_LOADER_H.read_text(encoding='utf-8')
    if 'AddHackerProxyExtension' not in clh:
        clh = clh.replace('  void AddGlicExtension();\n',
                          '  void AddGlicExtension();\n'
                          '  void AddHackerProxyExtension();\n', 1)
        COMPONENT_LOADER_H.write_text(clh, encoding='utf-8')
        changes += 1

    # (6) component_loader.cc: define e chama. Além de registrar a extensão,
    #     SEMEIA o pin no toolbar (o ToolbarActionsModel lê só o user store da
    #     pref kPinnedExtensions — o default registrado é ignorado), uma única
    #     vez, com marcador booleano p/ permitir opt-out (unpin do usuário).
    clc = COMPONENT_LOADER_CC.read_text(encoding='utf-8')
    orig_clc = clc
    if 'ComponentLoader::AddHackerProxyExtension' not in clc:
        body = (
            'void ComponentLoader::AddHackerProxyExtension() {\n'
            '  Add(IDR_HACKER_PROXY_MANIFEST,\n'
            '      base::FilePath(FILE_PATH_LITERAL("hacker_proxy")));\n'
            '  // Pin no toolbar por padrão (opt-out). O ToolbarActionsModel lê\n'
            '  // SOMENTE o user store da pref kPinnedExtensions (GetUserPrefValue\n'
            '  // ignora o default), então semeamos o ID uma única vez. Um\n'
            '  // marcador booleano evita re-pinar se o usuário desafixar depois.\n'
            '  PrefService* prefs = profile_ ? profile_->GetPrefs() : nullptr;\n'
            '  if (prefs && !prefs->GetBoolean(pref_names::kHackerProxyPinSeeded)) {\n'
            '    ScopedListPrefUpdate update(prefs, pref_names::kPinnedExtensions);\n'
            '    auto& pinned = update.Get();\n'
            '    const base::Value id(extension_misc::kHackerProxyExtensionId);\n'
            '    if (std::ranges::find(pinned, id) == pinned.end()) {\n'
            '      pinned.Append(extension_misc::kHackerProxyExtensionId);\n'
            '    }\n'
            '    prefs->SetBoolean(pref_names::kHackerProxyPinSeeded, true);\n'
            '  }\n'
            '}\n\n')
        clc = clc.replace(
            'void ComponentLoader::AddGlicExtension() {\n',
            body + 'void ComponentLoader::AddGlicExtension() {\n', 1)
        clc = _ensure_include(clc, '#include <algorithm>', COMPONENT_LOADER_CC)
        clc = _ensure_include(
            clc, '#include "components/prefs/scoped_user_pref_update.h"',
            COMPONENT_LOADER_CC)
    if 'AddHackerProxyExtension();' not in clc:
        clc = clc.replace('  AddGlicExtension();\n',
                          '  AddGlicExtension();\n  AddHackerProxyExtension();\n', 1)
    if clc != orig_clc:
        COMPONENT_LOADER_CC.write_text(clc, encoding='utf-8')
        changes += 1

    # (7) pref_names.h: constante do marcador one-time do pin (kHackerProxyPinSeeded).
    pn = PREF_NAMES_H.read_text(encoding='utf-8')
    if 'kHackerProxyPinSeeded' not in pn:
        anchor = ('inline constexpr char kPinnedExtensions[] = '
                  '"extensions.pinned_extensions";\n')
        if anchor not in pn:
            raise CustomizeError(f'{PREF_NAMES_H}: âncora kPinnedExtensions não encontrada')
        pn = pn.replace(
            anchor,
            anchor +
            '\n// Hacker Browser (#0010): marca que o pin inicial da extensão de '
            'proxy\n// embutida já foi semeado no user store (o toolbar ignora o '
            'default da\n// pref de pin, então semeamos uma vez). "Pin por padrão" '
            'com opt-out.\n'
            'inline constexpr char kHackerProxyPinSeeded[] =\n'
            '    "extensions.hacker_proxy_pin_seeded";\n', 1)
        PREF_NAMES_H.write_text(pn, encoding='utf-8')
        changes += 1

    # (8) extension_prefs.cc: registra a pref booleana do marcador (default false).
    #     (O pin em si é semeado no component_loader — o default da pref de pin é
    #     ignorado pelo ToolbarActionsModel.)
    ep = EXTENSION_PREFS_CC.read_text(encoding='utf-8')
    if 'kHackerProxyPinSeeded' not in ep:
        anchor = ('  registry->RegisterListPref(pref_names::kPinnedExtensions,\n'
                  '                             user_prefs::PrefRegistrySyncable::SYNCABLE_PREF);\n')
        if anchor not in ep:
            raise CustomizeError(f'{EXTENSION_PREFS_CC}: âncora kPinnedExtensions não encontrada')
        ep = ep.replace(
            anchor,
            anchor +
            '  // Hacker Browser (#0010): marca one-time do pin inicial da '
            'extensão de proxy.\n'
            '  registry->RegisterBooleanPref(pref_names::kHackerProxyPinSeeded, '
            'false);\n', 1)
        EXTENSION_PREFS_CC.write_text(ep, encoding='utf-8')
        changes += 1

    # (9) ui_util.cc: expõe o component extension da proxy na lista
    #     chrome://extensions (por padrão component extensions ficam ocultos).
    #     Apenas o NOSSO ID — os demais internos do Chrome continuam ocultos.
    uu = UI_UTIL_CC.read_text(encoding='utf-8')
    if PROXY_EXT_ID not in uu:
        anchor = ('bool ShouldDisplayInExtensionSettings(const Extension& extension) {\n'
                  '  return ShouldDisplayInExtensionSettings(extension.GetType(),\n'
                  '                                          extension.location());\n'
                  '}\n')
        if anchor not in uu:
            raise CustomizeError(f'{UI_UTIL_CC}: âncora ShouldDisplayInExtensionSettings não encontrada')
        repl = ('bool ShouldDisplayInExtensionSettings(const Extension& extension) {\n'
                '  // Hacker Browser (#0010): a extensão de proxy embutida é um\n'
                '  // component extension (oculto por padrão da lista), mas queremos\n'
                '  // que apareça em chrome://extensions. Expomos APENAS esse ID.\n'
                f'  if (extension.id() == "{PROXY_EXT_ID}") {{\n'
                '    return true;\n'
                '  }\n'
                '  return ShouldDisplayInExtensionSettings(extension.GetType(),\n'
                '                                          extension.location());\n'
                '}\n')
        uu = uu.replace(anchor, repl, 1)
        UI_UTIL_CC.write_text(uu, encoding='utf-8')
        changes += 1

    return changes


# -- #0011: desliga AppContainer/LPAC (portátil roda sem o ACE) --------------

def customize_disable_appcontainer() -> int:
    """#0011: AppContainer/LPAC OFF — só Windows.

    O Chromium usa AppContainer para alguns processos (o network service
    SEMPRE; proxy resolver; etc.). Antes de criar esses filhos, ele faz um
    AccessCheck do SID do AppContainer sobre o próprio chrome.exe
    (sandbox_win.cc, AddAppContainerProfileToConfig). Num diretório comum —
    como o .zip portátil extraído — falta o ACE "ALL APPLICATION PACKAGES", o
    AccessCheck falha ("Sandbox cannot access executable ... Access is denied")
    e a criação do processo filho é abortada: o navegador sobe e sai sem abrir
    janela. O instalador grava esse ACE no diretório de instalação; um .zip não
    carrega ACLs do Windows. Desligamos o AppContainer para que o portátil rode
    por duplo-clique de qualquer pasta (passa a usar o sandbox de token
    restrito, que não faz esse AccessCheck).

    No-op fora do Windows (o arquivo só existe no checkout com o alvo win)."""
    if not SANDBOX_WIN.is_file():
        return 0
    text = SANDBOX_WIN.read_text(encoding='utf-8')
    orig = text
    text = _replace_body(
        text,
        r'bool\s+SandboxWin::IsAppContainerEnabledForSandbox\s*\([^{]*\)\s*\{',
        '\n  // HACKER_BROWSER (docs/CUSTOM.md #0011): AppContainer/LPAC desligado\n'
        '  // para o navegador portátil (zip) rodar por duplo-clique de qualquer\n'
        '  // pasta, sem depender do ACE "ALL APPLICATION PACKAGES" no diretório.\n'
        '  return false;\n',
        'IsAppContainerEnabledForSandbox')
    if text != orig:
        SANDBOX_WIN.write_text(text, encoding='utf-8')
        return 1
    return 0


def main() -> int:
    if os.environ.get('SKIP_CUSTOMIZE'):
        print('==> SKIP_CUSTOMIZE: customizações puladas')
        return 0
    if not (SRC / 'BUILD.gn').is_file():
        raise CustomizeError(f'checkout do Chromium não encontrado em {SRC} (rode `make bootstrap`)')

    brand = _read_root('BRAND').splitlines()[0].strip()
    about = _read_root('ABOUT')
    ua = _read_root('UA').strip()
    version = _read_root('VERSION').strip()
    bundle_id = os.environ.get('BUNDLE_ID', '').strip()
    token = os.environ.get('UA_PRODUCT_TOKEN', '').strip() \
        or re.sub(r'[^A-Za-z0-9]', '', brand) or 'HackerBrowser'
    ua_suffix = f' {token}/{version}'

    print(f'==> customizando {SRC}')
    print(f'    BRAND  = {brand!r}')
    print(f'    UA     = {ua}')
    print(f'    sufixo = {ua_suffix!r}')

    n_brand = customize_branding(brand, bundle_id)
    n_about = customize_about(about)
    n_pname = customize_product_name(brand)
    n_ua = customize_user_agent(ua, ua_suffix)
    n_cert = customize_ignore_cert_errors()
    n_flags = customize_force_flags()
    n_flags += customize_hide_nosandbox_warning()
    n_flags += customize_hangmonitor_hint()
    n_hsts = customize_disable_hsts()
    n_ui = customize_hide_tls_ui()
    n_newtab = customize_newtab(brand, version)
    n_icons = customize_icons()
    n_jshook = customize_js_hook()
    n_proxy = customize_proxy_extension()
    n_appc = customize_disable_appcontainer()
    print(f'==> OK — branding:{n_brand} about:{n_about} product-name:{n_pname} '
          f'user-agent:{n_ua} cert:{n_cert} force-flags:{n_flags} hsts:{n_hsts} '
          f'ui-tls:{n_ui} newtab:{n_newtab} ícones:{n_icons} js-hook:{n_jshook} '
          f'proxy:{n_proxy} appcontainer-off:{n_appc}')
    return 0


if __name__ == '__main__':
    try:
        sys.exit(main())
    except CustomizeError as e:
        print(f'ERRO de customização: {e}', file=sys.stderr)
        print('Revise docs/CUSTOM.md (âncoras) ou rode com SKIP_CUSTOMIZE=1 para pular.',
              file=sys.stderr)
        sys.exit(1)
