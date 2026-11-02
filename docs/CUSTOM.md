# Customizações do Hacker Browser

Este documento é o **registro canônico** de toda customização feita sobre o
código-fonte original do Chromium. Ele existe por um motivo prático: o fonte do
Chromium (`./src`) **não é versionado** neste repositório e é atualizado com
frequência (`make sync`). A cada atualização do upstream, as mudanças locais
podem ser sobrescritas — é a partir **deste arquivo** que as replicamos.

## Regras

1. **Toda** alteração no fonte do Chromium (`./src`) entra aqui, no mesmo
   commit que a realiza. Sem exceção.
2. Prefira **patches versionados** a edições manuais soltas: salve o diff em
   `docs/patches/NNNN-descricao.patch` e referencie-o na tabela abaixo. Assim,
   reaplicar após um `make sync` é `git apply` (ou `patch`), não memória.
3. Customizações de **build** (flags GN) vão em
   [`../packaging/gn/args.gn`](../packaging/gn/args.gn), não aqui — mas
   registre a intenção na seção *Build / GN* abaixo.
4. Ao rebasear sobre um upstream novo: percorra esta lista de cima a baixo,
   reaplique cada item, e atualize a coluna **Upstream testado** com a versão
   do Chromium validada.

## Convenção de patches

```sh
# Depois de editar arquivos em ./src, gere o patch (a partir da raiz do repo):
git -C src diff -- <caminhos> > docs/patches/0001-minha-mudanca.patch

# Para reaplicar após um make sync:
git -C src apply ../docs/patches/0001-minha-mudanca.patch
```

Mantenha cada patch pequeno e temático (um assunto por arquivo).

---

## Índice de customizações

Aplicadas automaticamente por [`../packaging/customize.py`](../packaging/customize.py)
(idempotente; roda a cada build e `make customize`). Não são patches estáticos:
o script edita o fonte lendo os insumos da raiz, e **falha ruidosamente** se um
âncora mudou no upstream.

| #   | Área | Descrição | Fonte | Arquivo em `src/` | Âncora |
| --- | ---- | --------- | ----- | ----------------- | ------ |
| 0001 | Branding | Nome do produto → "Hacker Browser" (+ `MAC_BUNDLE_ID`) | `BRAND` | `chrome/app/theme/chromium/BRANDING` | chaves `PRODUCT_FULLNAME=` / `PRODUCT_SHORTNAME=` / `MAC_BUNDLE_ID=` |
| 0002 | Branding | Linha "Customized by …" no "Sobre" | `ABOUT` | `chrome/app/chromium_strings.grd` | mensagem `IDS_ABOUT_VERSION_COPYRIGHT` |
| 0003 | Rede | User-Agent customizado | `UA` + `VERSION` | `components/embedder_support/user_agent_utils.cc` | definição de `GetUserAgent(...)` |
| 0004 | TLS | Aceitar QUALQUER certificado (ignora erros de cert e de cadeia) | — | `chrome/app/chrome_main_delegate.cc`, `chrome/browser/ui/startup/bad_flags_prompt.cc` | `customize.py` — `BasicStartupComplete()` + lista `kBadFlags` |
| 0005 | TLS | Não validar HSTS (sem upgrade forçado; erros SSL não-fatais) | — | `net/http/transport_security_state.cc` | `customize.py` — `ShouldUpgradeToSSL`/`ShouldSSLErrorsBeFatal` |
| 0006 | UI | Remover das configurações as opções de certificado digital e TLS | — | `…/privacy_page/security/security_page.{css,html.ts}` | `customize.py` — CSS `display:none` nos IDs |
| 0007 | Ícones | Ícones do app/.exe/janela/Sobre gerados da `logo.png` | `assets/logo/logo.png` | `chrome/app/theme/{chromium,default_100_percent,default_200_percent}/…` | `packaging/icons.py` (20 arquivos) |
| 0008 | NTP | New Tab Page customizada (hero com imagem de fundo) | `assets/images/background_image.png` + `packaging/newtab/newtab.template.html` | `chrome/browser/ui/webui/new_tab_page/new_tab_page_ui.cc` | `customize.py` — request filter + CSP na data source |
| 0009 | Instrumentação | Hook de TODA chamada JS → SQLite (host, script, stack, args, retorno) | `components/js_hook/` | `v8/…bytecode-generator.cc` + runtime + Mojo + Blink collector + `components/hacker_js_hook/` | **Estágios 1, 1b e 2 implementados (todas as TUs compilam, incl. lint)**: serviço SQLite, encoder (#6), fork do V8, collector no Blink, binders dos 4 contextos, config via prefs e a página `chrome://settings/hook` (toggle + allowlist + export-keys). **Hook de FUNÇÕES NATIVAS** (shim JS injetado em `LocalWindowProxy::Initialize`: `fetch`/XHR/`btoa`/`atob`/`JSON.stringify`/`crypto.getRandomValues`/`crypto.subtle.*`) via toggle "Enable native function hooks" — independente do monitor de bytecode. **Hook de LIBS JS de cripto** (sem WebCrypto): heurística PEM no retorno de `atob` (chave RSA/EC/cert → tabela `keys`) + hook de `JSEncrypt`/`forge` por observação de global (`encrypt`/`decrypt`/`sign`/`verify` → tabela `crypto` com clear_text+cipher_data). **Hook de TweetNaCl** (`nacl.box`/`box.open`/`secretbox`/`sign`/`sign.detached`/`keyPair`): captura texto-claro, nonce, chave do par e a **secret key** (box X25519 e **sign Ed25519**) → tabelas `crypto`/`keys` (material gated por export_keys), permitindo remontar/decriptar e re-assinar a cadeia; como a lib costuma estar bundlada (sem global), há descoberta por varredura de `window` + enumeração de módulos webpack. **Validado em runtime** (captura args+retorno → SQLite; tabelas `crypto`/`keys` validadas com JSEncrypt + heurística PEM) — ver [JS_HOOK.md](JS_HOOK.md) |
| 0010 | Extensão | Proxy switcher EMBUTIDO (pré-instalado, habilitado, pin no toolbar), Burp 127.0.0.1:8080 pré-cadastrado | `proxy_src/` | `chrome/browser/resources/hacker_proxy/` (overlay) + component_loader + allowlist + component_extension_resources.grd + extension_constants.h + extension_prefs.cc (pin) | **OK (compila)** — component extension via `customize.py` `customize_proxy_extension`. ID `gfkodojckfbfepeeabdhhfbjkpnigjeg` |
| 0011 | Sandbox (Win) | Desliga AppContainer/LPAC p/ o `.zip` portátil rodar por duplo-clique de qualquer pasta (sem o ACE `ALL APPLICATION PACKAGES`) | — | `sandbox/policy/win/sandbox_win.cc` | `customize.py` — `IsAppContainerEnabledForSandbox` → `return false` |
| 0013 | UI/Hook | Dica no diálogo "Page Unresponsive": com o hook de chamadas JS (#0009) ligado a SPA fica lenta e o Chrome marca a página como travada; o texto (`IDS_BROWSER_HANGMONITOR_RENDERER`) agora explica isso e sugere clicar em "Wait" | — | `chrome/app/generated_resources.grd` | `customize.py` — `customize_hangmonitor_hint()` |
| 0012 | Sandbox/GPU | Força `--no-sandbox` e `--disable-gpu` SEMPRE (no startup). Browser de teste: renderiza e captura (#0009) de forma confiável mesmo em RDP/VM sem GPU, onde o sandbox deixa o conteúdo em branco. **Suprime o banner "unsupported command-line flag: --no-sandbox"** (remove `kNoSandbox` de `kBadFlags[]`), já que a flag é forçada sempre | — | `chrome/app/chrome_main_delegate.cc` + `chrome/browser/ui/startup/bad_flags_prompt.cc` | `customize.py` — `BasicStartupComplete()` → `AppendSwitch` + `customize_hide_nosandbox_warning()` |

<!--
Modelo de linha:
| 0001 | Branding | Nome/ícone do produto → "Hacker Browser" | chrome/app/theme/..., chrome/common/... | docs/patches/0001-branding.patch | 142.0.7xxx |
-->

---

## Detalhamento

### Insumos de branding na raiz do repositório

Alguns valores de customização são mantidos em arquivos na **raiz** do repo,
como fonte única de verdade; os patches sobre `src/` devem consumi-los (não
duplicar o texto):

- **`BRAND`** — nome do produto (`Hacker Browser`). O `Makefile` já lê este
  arquivo para nomear o `.app`/volume do `.dmg` (`APP_NAME`). Destino no fonte:
  arquivo `BRANDING` do Chromium.
- **`ABOUT`** — texto do "Sobre"/créditos exibido no navegador.
- **`UA`** — User-Agent completo, com o placeholder `{VERSION}` a ser
  substituído pela versão do Chrome em tempo de build/execução.

### 0003 — User-Agent

Decisão: o placeholder `{VERSION}` no arquivo `UA` é substituído pela **versão
real do Chromium** (`version_info::GetVersionNumber()`), e no fim do UA entra o
**sufixo do produto** `<Token>/<VERSION>` (Token derivado do `BRAND`, sem
espaços; ou `UA_PRODUCT_TOKEN`). Resultado atual:

```
Mozilla/5.0 (Macintosh; Intel Mac OS X 10_15_7) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/<chromium> Safari/537.36 M4v3r1ck-Research HackerBrowser/0.1.0-dev
```

O script injeta um bloco marcado (`// >>> HACKER_BROWSER_UA … // <<<`) no topo de
`GetUserAgent(...)`, com `return` antecipado. Reaplicar é reexecutar o script.

**Superfícies ainda NÃO cobertas** (o UA não é a única pista enviada aos sites):
- **Client Hints** (`Sec-CH-UA`, `Sec-CH-UA-Platform`, …) revelam marca/versão
  reais independentemente do UA string. Para alinhá-los seria preciso mexer em
  `GetUserAgentMetadata()`.
- **UA fixo com token de macOS** é enviado em TODAS as plataformas (Linux/Windows
  também se anunciam como Mac) — intencional p/ fingerprint consistente.

> Os âncoras acima refletem o layout usual do Chromium; confirme-os no fonte
> baixado e ajuste o script se o upstream os mover.

### 0004 / 0005 / 0006 — Bypass de TLS/HSTS e limpeza da UI (IMPLEMENTADAS)

> _Implementadas em `packaging/customize.py` contra o Chromium 159 e aplicadas a
> cada build/`make customize` (idempotentes; falham ruidosamente se um âncora
> mudar). Resumo do que cada uma faz no fonte:_
>
> - **0004** — injeta, no topo de `ChromeMainDelegate::BasicStartupComplete()`,
>   um bloco que faz `AppendSwitch(switches::kIgnoreCertificateErrors)` (todos os
>   processos); e remove a linha `switches::kIgnoreCertificateErrors,` da lista
>   `kBadFlags` (some o aviso de "flag não suportada").
> - **0005** — substitui o corpo de `TransportSecurityState::ShouldUpgradeToSSL`
>   e `::ShouldSSLErrorsBeFatal` por `return false;` (sem dead-code).
> - **0006** — acrescenta ao `security_page.css` um `display:none !important`
>   nos IDs `#manageCertificatesLinkRow`, `#secureConnectionsSection` e
>   `#httpsOnlyModeToggle` (verifica antes que os IDs ainda existem no
>   `security_page.html.ts`). Oculta sem reescrever o template Lit.
>
> ⚠️ **Falta verificação visual/funcional**: a build de macOS está bloqueada
> (ver README: exige Xcode completo). Confirmar num build real que a UI some e
> que sites com certificado inválido/HSTS carregam.

Abordagem (registro histórico):

> ⚠️ **Segurança:** estas mudanças tornam o navegador **inseguro para uso
> geral** — ele passa a confiar em qualquer certificado e a ignorar HSTS, o que
> abre a porta para MITM. É intencional e destinado SOMENTE a testes de
> segurança autorizados com proxy interceptador (uso tipo "Burp Browser"). Não
> use este build para navegação pessoal.

Serão implementadas contra a árvore real (checkout em andamento). Abordagem
recomendada, priorizando estabilidade a cada `make sync`:

**0004 — Aceitar qualquer certificado.** ✅ _Abordagem confirmada pelo usuário:_
forçar `--ignore-certificate-errors` (em vez de patchear o `CertVerifyProc`, que
muda muito entre versões), reaproveitando a plumbing que o Chromium já tem:
- Em `ChromeMainDelegate` (`chrome/app/chrome_main_delegate.cc`), anexar
  `--ignore-certificate-errors` à `base::CommandLine::ForCurrentProcess()` no
  startup, de forma incondicional.
- Remover `kIgnoreCertificateErrors` da lista `kBadFlags` em
  `chrome/browser/ui/startup/bad_flags_prompt.cc` para suprimir o aviso de
  "flag não suportada".
- Efeito: erros de certificado (expirado, auto-assinado, CN/SAN errado, cadeia
  quebrada) deixam de bloquear o carregamento.

**0005 — Não validar HSTS.** Em `net/http/transport_security_state.cc`:
- `ShouldUpgradeToSSL()` → `return false;` (não força http→https).
- `ShouldSSLErrorsBeFatal()` → `return false;` (erros deixam de ser fatais, sem
  interstício sem opção de prosseguir).

**0006 — Remover a UI de certificado/TLS.** WebUI (Polymer/TS) — a parte mais
sensível a versão:
- Em `chrome/browser/resources/settings/privacy_page/security_page.{ts,html}`,
  ocultar a entrada "Gerenciar certificados" e os controles de HTTPS/TLS
  ("Sempre usar conexões seguras" / HTTPS-First Mode).
- Confirmar os nomes/IDs dos elementos no fonte baixado (mudam com frequência).

Como estas são edições de código C++/WebUI (não derivadas de arquivos de insumo
da raiz), serão aplicadas por funções próprias em `packaging/customize.py` com
âncoras verificadas — ou, se a edição for muito posicional, como patch em
`docs/patches/`. Decidimos item a item ao ver a árvore real.

### 0007 — Ícones a partir da logo

Fonte única: **`assets/logo/logo.png`** (full-bleed, ideal ~1024×1024+ quadrada,
fundo transparente). [`../packaging/icons.py`](../packaging/icons.py) regenera e
sobrescreve, a cada build/`make customize`, **20 arquivos** do tema:

- **macOS** `chromium/mac/app.icns` (ícone do `.app`/Dock).
- **Windows** `chromium/win/chromium.ico` (ícone do `chrome.exe`).
- **product_logo** PNG em `chromium/`, `chromium/linux/`,
  `default_100_percent/chromium/{,linux/}` e `default_200_percent/chromium/`
  (ícone de janela no Linux, logo do "Sobre", etc.), nos tamanhos que o Chromium
  espera — os `200_percent` com o dobro de pixels (exigência do grit).
- `product_logo_22_mono.png` (silhueta branca p/ contexto monocromático).

Trocar a `logo.png` e rodar `make customize` (ou qualquer build) replica em
todos. **Não** cobertos (ficam com o padrão do Chromium): o wordmark de texto
`product_logo_name_*.png`, o `product_logo_32.xpm`, o throbber
`product_logo_animation.svg` e o ícone novo do macOS 26
(`mac/Assets.xcassets` · `AppIcon.icon` · `Assets.car` — o `app.icns` cobre a
maioria dos casos; se num macOS recente o ícone do Dock não trocar, é aqui).

### 0008 — New Tab Page customizada

Mostra uma página própria (estilo "Burp Browser") em `chrome://newtab`: um hero
com a imagem **`assets/images/background_image.png`** de fundo, o nome do
produto, uma busca e cards. Fontes:

- **`assets/images/background_image.png`** — fundo do hero (qualquer imagem;
  é recomprimida p/ JPEG e embutida como `data:` URI).
- **`packaging/newtab/newtab.template.html`** — layout (HTML/CSS estático, sem
  JS; placeholders `{{BRAND}}`, `{{BRAND_HTML}}`, `{{VERSION}}`, `{{BG}}`).
  Edite à vontade — trocar o template ou a imagem e rodar `make customize`
  (ou qualquer build) replica tudo.

`customize.py` gera o HTML e injeta, em `CreateAndAddNewTabPageUiHtmlSource`
(`new_tab_page_ui.cc`), um `SetRequestFilter` que serve esse HTML no lugar da
NTP padrão, além de relaxar o CSP (`img-src data:`, `style-src 'unsafe-inline'`,
`form-action https:`). Prévia renderizada em `.cache/newtab.html` após o
`make customize` (abra no navegador).

> ⚠️ **Falta verificação num build real** (bloqueado pelo Xcode): a prévia
> standalone renderiza certo, mas o comportamento servido pela WebUI da NTP (com
> o CSP e a máquina de estado da NTP) precisa ser confirmado no navegador
> compilado — pode exigir ajuste fino de CSP.

Para cada item do índice, abra uma subseção abaixo explicando **o quê**, **por
quê** e **como reaplicar**. Exemplo do formato a seguir:

<!--
### 0001 — Branding (nome e ícones do produto)

**Requisito:** o produto se chama "Hacker Browser", não "Chromium".

**Arquivos tocados em `src/`:**
- `chrome/app/theme/chromium/BRANDING`
- `chrome/common/chrome_constants.cc`

**Como aplicar:**
`git -C src apply ../docs/patches/0001-branding.patch`

**Riscos no rebase:** `BRANDING` muda de formato ocasionalmente; conferir as
chaves `PRODUCT_FULLNAME` / `PRODUCT_SHORTNAME` após o sync.
-->

### 0011 — AppContainer/LPAC OFF (portátil roda sem o ACE) — só Windows

**Sintoma:** o navegador extraído do `.zip` **sobe e sai sem abrir janela**. No
stderr: `sandbox_win.cc ... Sandbox cannot access executable ... Access is
denied (0x5)` seguido de `FATAL ... DCHECK failed` (build com
`DCHECK_ALWAYS_ON`).

**Causa:** o Chromium usa **AppContainer** para alguns processos (o *network
service* SEMPRE; *proxy resolver*; etc.). Antes de criar esses filhos, ele faz
um `AccessCheck` do SID do AppContainer sobre o próprio `chrome.exe`
(`AddAppContainerProfileToConfig`). O mecanismo depende do ACE
**`ALL APPLICATION PACKAGES`** (`S-1-15-2-1`) no diretório — que o **instalador
grava**, mas que um `.zip` **não carrega** (o formato ZIP não guarda ACLs do
Windows). Sem o ACE, o `AccessCheck` falha e a criação do processo filho é
abortada → sem janela. `Program Files` herda esse ACE; uma pasta comum (Desktop,
`%LOCALAPPDATA%`, zip extraído) não.

**Correção (`customize.py` `customize_disable_appcontainer`):** troca o corpo de
`SandboxWin::IsAppContainerEnabledForSandbox` por `return false`, desligando o
AppContainer/LPAC para todos os tipos de processo. Os filhos passam a usar o
sandbox de **token restrito**, que não faz esse `AccessCheck` — então o portátil
roda por **duplo-clique de qualquer pasta**, sem depender do ACE.

**Trade-off:** o *network service* (e os demais que usavam LPAC) perdem a camada
extra do AppContainer, ficando apenas com o sandbox de token restrito. Aceitável
para um navegador de teste de segurança; o instalador continua gravando o ACE,
então quem instalar mantém o diretório pronto de qualquer forma.

**Âncora/risco no rebase:** assinatura
`bool SandboxWin::IsAppContainerEnabledForSandbox(...)` em
`sandbox/policy/win/sandbox_win.cc`. No-op fora do checkout Windows (o arquivo
não existe). Se a função for renomeada/movida no upstream, o `_replace_body`
falha ruidosamente.

## Seção: Build / GN

Flags e opções de build (arquivo [`../packaging/gn/args.gn`](../packaging/gn/args.gn)):

| Flag | Valor | Motivo |
| ---- | ----- | ------ |
| `enable_nacl` | `false` | NaCl é legado; reduz o build. |
| `blink_symbol_level` | `0` | Acelera o link. |
