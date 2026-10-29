# JS Call Hook — encoder de valores (#6)

Como args (#4) e retorno (#5) viram JSON para o `args_json`/`return_json`. Objetos
**conhecidos** ganham um payload estruturado; o resto tem fallback. Ver
[JS_HOOK.md](JS_HOOK.md).

**Onde roda:** no renderer, no caminho do hook (C++). Prioriza o que é legível
só com a API do V8 (sem acoplar ao Blink) e **não** chama de volta para o JS
durante a chamada (reentrância no meio da execução de bytecode = caro e
arriscado). Tipos do Blink (Web APIs/DOM) são reconhecidos pelo wrapper e têm
seus campos extraídos em C++ onde é barato; senão, caem no envelope só com o
nome do tipo.

## Regras gerais

- **Primitivos JSON** (`null`, bool, number finito, string) → valor JSON **nu**
  (sem envelope), para compactar e manter legível.
- **Tudo que JSON não representa** vira **envelope com tag**: `{"__t":"<tipo>", …}`.
- **Objetos/arrays comuns** ficam nus (`{…}` / `[…]`), com os valores internos
  recodificados — **exceto** se o objeto tiver uma chave `__t` de verdade (então
  é envelopado como `object` para não confundir o parser).
- **Limites** (configuráveis; defaults):
  - profundidade `D = 6` → `{"__t":"truncated","why":"depth"}`
  - entradas de array/coleção `N = 100` → primeiros N + `{"__t":"truncated","why":"len","total":<n>}`
  - string `L = 8192` → `{"__t":"str","trunc":true,"len":<orig>,"v":"<L chars>"}`
  - binário base64 `B = 4096` bytes → acima disso, só metadados
  - orçamento total por registro `256 KiB` → corta e marca `truncated`
- **Ciclos:** um `WeakSet` de visitados; na revisita → `{"__t":"circular"}`.

## Primitivos especiais (fora do JSON)

| Valor | Envelope |
|---|---|
| `undefined` | `{"__t":"undef"}` |
| `NaN` / `±Infinity` / `-0` | `{"__t":"num","v":"NaN"\|"Infinity"\|"-Infinity"\|"-0"}` |
| `bigint` | `{"__t":"bigint","v":"<base10>"}` |
| `symbol` | `{"__t":"symbol","v":"Symbol(desc)"}` |
| função | `{"__t":"fn","name":"<nome>","src":"<até 256 chars>"}` |

## Objetos conhecidos

| Tipo | Payload (campos principais) |
|---|---|
| `Date` | `{"__t":"Date","iso":"<ISO>","ms":<epoch>}` |
| `RegExp` | `{"__t":"RegExp","src":"<source>","flags":"<flags>"}` |
| `Error` (+subclasses) | `{"__t":"Error","name","message","stack":"<até 4k>"}` |
| `Map` | `{"__t":"Map","v":[[<k>,<v>],…]}` |
| `Set` | `{"__t":"Set","v":[<…>]}` |
| `WeakMap`/`WeakSet`/`WeakRef` | `{"__t":"WeakMap"}` (conteúdo não enumerável) |
| `Promise` | `{"__t":"Promise","state":"pending\|fulfilled\|rejected","v":<encoded se settled>}` (lido via `v8::Promise::State/Result`) |
| `ArrayBuffer` / `SharedArrayBuffer` | `{"__t":"ArrayBuffer","len":<byteLength>,"b64":"<≤B>","trunc":<bool>}` |
| TypedArray / `DataView` | `{"__t":"<Uint8Array\|…>","len":<byteLength>,"b64":"<≤B>","trunc":<bool>}` |
| `URL` | `{"__t":"URL","href","host","pathname","search"}` |
| `URLSearchParams` | `{"__t":"URLSearchParams","v":[[k,v],…]}` |
| `Headers` | `{"__t":"Headers","v":[[k,v],…]}` |
| `Request` | `{"__t":"Request","method","url","headers":[[…]],"mode","credentials","bodyUsed"}` |
| `Response` | `{"__t":"Response","status","statusText","url","ok","headers":[[…]],"bodyUsed"}` |
| `FormData` | `{"__t":"FormData","v":[[k,<valor\|File-meta>],…]}` |
| `Blob` | `{"__t":"Blob","size","type"}` |
| `File` | `{"__t":"File","name","size","type","lastModified"}` |
| `Node`/`Element` | `{"__t":"Element","tag","id","cls","sel":"<css path>","html":"<outerHTML até 1k>"}` |
| `Document` | `{"__t":"Document","url"}` |
| `Window` | `{"__t":"Window","origin"}` |
| `Event` | `{"__t":"Event","type","isTrusted","target":<Element breve>}` |
| **Cripto** (chaves/certs) | ver seção [Criptografia](#criptografia-chaves-e-certificados) |

> Corpos de `Request`/`Response`/`Blob` são *streams* e sua leitura é assíncrona:
> por padrão só metadados (`bodyUsed`, `size`, `type`). Ler o conteúdo é opcional
> e fica atrás de uma flag (clona + lê async, fora do caminho da chamada).

## Criptografia (chaves e certificados)

Alvo de pesquisa prioritário. Material criptográfico (chaves/certs) **ignora o
cap de binário** — é pequeno e valioso, capturamos inteiro. Detecção em 3 frentes:

### 1) Objetos nativos (Web Crypto)

| Tipo | Payload |
|---|---|
| `CryptoKey` | `{"__t":"CryptoKey","keyType":"public\|private\|secret","alg":<algorithm>,"extractable":<bool>,"usages":[…]}` — `alg` traz, p/ RSA, `name/modulusLength/publicExponent/hash`; p/ EC, `name/namedCurve`. |
| `CryptoKeyPair` | `{"__t":"CryptoKeyPair","publicKey":<CryptoKey>,"privateKey":<CryptoKey>}` |

Se `extractable` e o **"Exportar material de chaves"** estiver ligado (em
`chrome://settings/hook`, ou a flag `--hacker-js-hook-export-keys`), anexa
`"export"` com o material: `subtle.exportKey("jwk"|"pkcs8"|"spki"|"raw")`
(assíncrono, fora do caminho da chamada) → inclui os componentes privados.

### 2) JWK (JsonWebKey)

Objeto comum com campo `kty` → `{"__t":"JWK", …}` capturando **todos** os
params, inclusive privados:
- RSA (`kty:"RSA"`): `n,e` e, se privada, `d,p,q,dp,dq,qi`.
- EC (`kty:"EC"`): `crv,x,y` e `d` (privada).
- oct (`kty:"oct"`): `k`.
Mais `alg,use,key_ops,kid`.

### 3) PEM / DER / PKCS#12 (strings e binários)

Camada de conteúdo aplicada **antes** da codificação genérica de string/binário:

- **String PEM** (`-----BEGIN <X>-----…-----END <X>-----`):
  `{"__t":"PEM","kind":"<CERTIFICATE\|PRIVATE KEY\|RSA PRIVATE KEY\|EC PRIVATE KEY\|PUBLIC KEY\|PKCS7\|…>","b64":"<corpo>","parsed":<ver abaixo\|null>}`.
- **ArrayBuffer/TypedArray com ASN.1** (começa com `0x30` SEQUENCE):
  `{"__t":"DER","guess":"certificate\|publicKey\|privateKey\|pkcs12\|unknown","b64":"<inteiro>","parsed":<…\|null>}`.

**Parsing real (recomendado) via BoringSSL + `net/cert`** — já no tree:
- **X.509** → `{"__t":"X509","subject","issuer","serial","notBefore","notAfter","sanDns":[…],"spkiAlg","keyBits","fpSha256"}`.
- **PKCS#12** (`.p12`/`.pfx`) → `{"__t":"PKCS12","certs":[<X509>…],"hasPrivateKey":<bool>,"friendlyName"?}` (senha: tenta vazia; se cifrado, marca `"encrypted":true`).
- **Chave RSA/EC** (PKCS#8/SPKI/PKCS#1) → `{"__t":"Key","alg":"RSA\|EC","bits":<n>,"private":<bool>,"params":{<n,e[,d,p,q…]\|crv,x,y[,d]>}}`.

Sem o parser (fallback): mantém `b64`/PEM cru e `parsed:null`.

### 4) Objetos de bibliotecas (forge, pkijs, jsrsasign…)

Não há tipo nativo; heurística pelo nome do construtor/props
(`Certificate`, `PrivateKey`, `RSAKey`, `pkcs12`, campos `modulus`/`exponent`…)
→ tag `{"__t":"cryptoMaybe","ctor":"<nome>", …props relevantes}` (best-effort),
caindo no fallback genérico quando não reconhecido.

> ⚠️ Isto **extrai segredos** (chaves privadas, certs) que a página manipula.
> É intencional e destinado SOMENTE a testes autorizados (ver docs/CUSTOM.md).

## Fallback (objeto desconhecido)

`{"__t":"obj","ctor":"<nome da classe>","v":{<props enumeráveis próprias, recodificadas>}}`
respeitando profundidade/limites. Getters que lançam → o campo vira
`{"__t":"throws"}`.

## Exemplo

`fetch(new Request("https://a.com/x", {method:"POST", headers:{Authorization:"Bearer z"}}))`
→ `args_json`:
```json
[{"__t":"Request","method":"POST","url":"https://a.com/x",
  "headers":[["authorization","Bearer z"]],"mode":"cors",
  "credentials":"same-origin","bodyUsed":false}]
```
retorno (uma Promise) → `return_json`:
```json
{"__t":"Promise","state":"pending"}
```

## Implementação (Estágio 2)

- C++ puro-V8: primitivos, array/objeto comum, `Date`, `RegExp`, `Map`, `Set`,
  `Error`, `Promise`, `ArrayBuffer`/TypedArray.
- Blink wrappers: detectar por `V8<Tipo>::HasInstance`/tipo do wrapper e extrair
  campos baratos em C++ (`Blob::size/type`, `Response::status`…).
- Sem reentrância JS no caminho da chamada; leitura de corpo (opcional) é async.
- Limites e envelope num utilitário único (`renderer/js_hook_encoder.*`),
  testável isolado com unit tests.
