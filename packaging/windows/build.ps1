<#
.SYNOPSIS
    Compila o Hacker Browser (Chromium customizado) no Windows nativo.

.DESCRIPTION
    Dois passos, nesta ordem:
      1. Verifica a toolchain de build do Windows (Visual Studio C++, Windows
         SDK + Debugging Tools, depot_tools, variaveis de ambiente e o checkout
         do Chromium em .\src).
      2. Faz o build: aplica as customizacoes (packaging\customize.py), gera o
         out\win-<cpu>\args.gn, roda `gn gen` e `autoninja chrome mini_installer`.

    E o caminho (A) do BUILD.md (maquina Windows nativa). Para cross-compile a
    partir do Linux/Docker, veja o caminho (B) do BUILD.md.

.PARAMETER Cpu
    Arquitetura alvo: x64 (padrao) ou arm64.

.PARAMETER CheckOnly
    So executa o passo 1 (verificacao da toolchain) e sai.

.PARAMETER Fast
    Build de desenvolvimento (is_component_build=true + sccache se presente):
    relinks incrementais em segundos. Sem esta flag, faz o build de release
    (component off, framework monolitico).

.PARAMETER NoPackage
    Pula o empacotamento: so compila (gera out\win-<cpu>\chrome.exe +
    mini_installer.exe, sem copiar nada p/ .\dist). Por PADRAO o build JA
    empacota (.zip + setup.exe) ao final.

.PARAMETER Package
    DEPRECADO: empacotar passou a ser o padrao, entao esta flag nao tem mais
    efeito (e aceita por compatibilidade). Para NAO empacotar, use -NoPackage.

.EXAMPLE
    .\packaging\windows\build.ps1 -CheckOnly
    .\packaging\windows\build.ps1 -Cpu x64              # compila E empacota (.zip + setup.exe)
    .\packaging\windows\build.ps1 -Cpu x64 -NoPackage   # so compila
    .\packaging\windows\build.ps1 -Cpu arm64 -Fast
#>
[CmdletBinding()]
param(
    [ValidateSet('x64', 'arm64')]
    [string]$Cpu = 'x64',
    [switch]$Bootstrap,
    [switch]$NoHistory,
    [switch]$CheckOnly,
    [switch]$Fast,
    [switch]$NoPackage,
    [switch]$Package   # DEPRECADO: empacotar e o padrao; aceito por compat (no-op).
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
# PS 7.3+: nao deixe um exit code != 0 de programa nativo virar excecao sozinho;
# tratamos cada um via $LASTEXITCODE (e ha comandos cujo !=0 e esperado, p.ex.
# `git describe` fora de uma tag). Inofensivo no Windows PowerShell 5.1.
$PSNativeCommandUseErrorActionPreference = $false

# --- Caminhos do repo (o script vive em packaging\windows\) ------------------
$Root       = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$Src        = Join-Path $Root 'src'
$DepotTools = Join-Path $Root '.depot_tools'
$OutDir     = "out\win-$Cpu"

# depot_tools no INICIO do PATH (como faz o Makefile).
if (Test-Path $DepotTools) {
    $env:PATH = "$DepotTools;$env:PATH"
}

# --- Helpers de saida --------------------------------------------------------
function Write-Step($msg) { Write-Host "`n==> $msg" -ForegroundColor Cyan }
function Write-Ok($msg)   { Write-Host "  [ OK ] $msg" -ForegroundColor Green }
function Write-Warn2($msg){ Write-Host "  [WARN] $msg" -ForegroundColor Yellow }
function Write-Fail($msg) { Write-Host "  [FAIL] $msg" -ForegroundColor Red }

$script:Problems = @()
function Add-Problem($msg) { $script:Problems += $msg; Write-Fail $msg }

# Diretorio do depot_tools em uso: o que esta no PATH (via gn.bat) ou o .\.depot_tools local.
function Get-DepotToolsDir {
    $gn = Get-Command 'gn' -ErrorAction SilentlyContinue
    if ($gn) { return (Split-Path $gn.Source -Parent) }
    if (Test-Path $DepotTools) { return $DepotTools }
    return $null
}

# Python3 utilizavel: PATH, depois os locais do proprio depot_tools (so existem
# APOS o bootstrap). Guarda o resultado em $script:Python e, se achar no
# python-bin do depot_tools, poe esse diretorio no PATH da sessao.
function Resolve-Python {
    foreach ($c in 'python3', 'python') {
        $cmd = Get-Command $c -ErrorAction SilentlyContinue
        if ($cmd -and $cmd.Source -notmatch 'WindowsApps') { return $cmd.Source }  # ignora o alias da Store
    }
    $dt = Get-DepotToolsDir
    if ($dt) {
        $pyBin = Join-Path $dt 'python-bin'
        foreach ($rel in 'python-bin\python3.bat', 'python-bin\python3.exe', 'python3.bat', 'vpython3.bat') {
            $p = Join-Path $dt $rel
            if (Test-Path $p) {
                if ((Test-Path $pyBin) -and ($env:PATH -notlike "*$pyBin*")) { $env:PATH = "$pyBin;$env:PATH" }
                return $p
            }
        }
        $bundled = Get-ChildItem $dt -Recurse -Filter 'python3.exe' -ErrorAction SilentlyContinue -Depth 4 |
                   Select-Object -First 1
        if ($bundled) { return $bundled.FullName }
    }
    return $null
}
$script:Python = $null

# =============================================================================
# PASSO 1 - Verificacao da toolchain
# =============================================================================
function Test-Toolchain {
    Write-Step "Passo 1/2: verificando a toolchain de build do Windows ($Cpu)"

    # 1. depot_tools (gn / autoninja / gclient / python3) no PATH.
    foreach ($tool in 'gn', 'autoninja', 'gclient') {
        $cmd = Get-Command "$tool" -ErrorAction SilentlyContinue
        if ($cmd) { Write-Ok "$tool encontrado ($($cmd.Source))" }
        else { Add-Problem "$tool nao esta no PATH. Clone o depot_tools e coloque-o no inicio do PATH (BUILD.md, Windows (A) passo 3)." }
    }
    $script:Python = Resolve-Python
    if ($script:Python) {
        $pyver = & $script:Python --version 2>&1
        Write-Ok "Python: $pyver ($script:Python)"
    } else {
        Add-Problem "python3 nao encontrado. O do depot_tools so aparece APOS o bootstrap; rode '.\packaging\windows\build.ps1 -Bootstrap' (BUILD.md, Windows (A) passo 4)."
    }

    # 2. Visual Studio com a toolchain C++ (via vswhere).
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    $vcComponent = 'Microsoft.VisualStudio.Component.VC.Tools.x86.x64'
    if ($Cpu -eq 'arm64') { $vcComponent = 'Microsoft.VisualStudio.Component.VC.Tools.ARM64' }
    $vsInstall = $null
    if (Test-Path $vswhere) {
        $vsInstall = & $vswhere -latest -products * -requires $vcComponent -property installationPath 2>$null | Select-Object -First 1
        if ($vsInstall) {
            $vsVer = & $vswhere -latest -products * -requires $vcComponent -property catalog_productDisplayVersion 2>$null | Select-Object -First 1
            Write-Ok "Visual Studio C++ ($Cpu): $vsInstall  (v$vsVer)"
        } else {
            Add-Problem "Visual Studio com o componente '$vcComponent' nao encontrado. Instale a workload 'Desktop development with C++' (BUILD.md, Windows (A) passo 1)."
        }
    } else {
        Add-Problem "vswhere.exe nao encontrado; o Visual Studio nao parece instalado (BUILD.md, Windows (A) passo 1)."
    }

    # 3. Windows SDK + Debugging Tools (obrigatorio: PDBs com large pages).
    $sdkKey = 'HKLM:\SOFTWARE\WOW6432Node\Microsoft\Microsoft SDKs\Windows\v10.0'
    $sdkRoot = $null
    $sdkProp = Get-ItemProperty -Path $sdkKey -ErrorAction SilentlyContinue
    if ($sdkProp -and ($sdkProp.PSObject.Properties.Name -contains 'InstallationFolder')) {
        $sdkRoot = $sdkProp.InstallationFolder
    }
    if ($sdkRoot -and (Test-Path $sdkRoot)) {
        $vers = @(Get-ChildItem (Join-Path $sdkRoot 'bin') -Directory -ErrorAction SilentlyContinue |
                  Where-Object Name -like '10.*' | Select-Object -ExpandProperty Name)
        if ($vers.Count) { Write-Ok "Windows 11 SDK: $($vers -join ', ')  ($sdkRoot)" }
        else { Write-Warn2 "SDK encontrada em $sdkRoot, mas sem versoes 10.* em .\bin." }

        $cdb = Join-Path $sdkRoot 'Debuggers\x64\cdb.exe'
        if (Test-Path $cdb) {
            Write-Ok "Debugging Tools for Windows presentes ($cdb)"
        } else {
            Add-Problem "Debugging Tools for Windows AUSENTES. Painel de Controle -> a SDK -> Alterar -> marque 'Debugging Tools for Windows' (BUILD.md, Windows (A) passo 2)."
        }

        # VERSAO EXATA que ESTE checkout exige (lida do proprio vs_toolchain.py);
        # e o que causou o erro 'include\10.0.28000.0\um does not exist'. O VS
        # 2026 traz a SDK 26100 por padrao, mas o 159.0.8132.0 pede a 28000.
        $vsToolchain = Join-Path $Src 'build\vs_toolchain.py'
        if (Test-Path $vsToolchain) {
            $m = Select-String -Path $vsToolchain -Pattern "^\s*SDK_VERSION\s*=\s*'([^']+)'" -ErrorAction SilentlyContinue |
                 Select-Object -First 1
            if ($m) {
                $reqSdk = $m.Matches[0].Groups[1].Value
                $inc = Join-Path $sdkRoot "include\$reqSdk\um"
                if (Test-Path $inc) {
                    Write-Ok "SDK exigida pelo checkout ($reqSdk) instalada"
                } else {
                    Add-Problem "SDK $reqSdk exigida por ESTE checkout, mas falta '$inc'. Instale a Windows 11 SDK $reqSdk completa (nao so as Debugging Tools) - BUILD.md, Windows (A) passo 2."
                }
            }
        }
    } else {
        Add-Problem "Windows 11 SDK nao encontrada no registro (BUILD.md, Windows (A) passo 2)."
    }

    # 4. Variaveis de ambiente - define defaults sensatos se faltarem.
    if ($env:DEPOT_TOOLS_WIN_TOOLCHAIN -eq '0') {
        Write-Ok "DEPOT_TOOLS_WIN_TOOLCHAIN=0 (usa o Visual Studio local)"
    } else {
        $env:DEPOT_TOOLS_WIN_TOOLCHAIN = '0'
        Write-Warn2 "DEPOT_TOOLS_WIN_TOOLCHAIN nao era 0; definido para 0 nesta sessao. Torne-o permanente (setx) p/ builds futuros."
    }
    # O Chromium le a variavel vs<ANO>_install conforme o milestone do fonte.
    # A base 159.0.8132.0 ja usa VS 2026 (ver build/vs_toolchain.py). Setamos
    # vs2022_install E vs2026_install para o mesmo caminho por robustez.
    if ($vsInstall) {
        if (-not ($env:vs2022_install -and (Test-Path $env:vs2022_install))) { $env:vs2022_install = $vsInstall }
        if (-not ($env:vs2026_install -and (Test-Path $env:vs2026_install))) { $env:vs2026_install = $vsInstall }
        Write-Ok "vs2022_install / vs2026_install = $vsInstall"
        if ($vsVer) {
            $vsMajor = 0; [void][int]::TryParse(($vsVer -split '\.')[0], [ref]$vsMajor)
            if ($vsMajor -lt 18) {
                Write-Warn2 "VS $vsVer detectada; o Chromium 159.0.8132.0 espera VS 2026 (18.x). Pode falhar no 'gn gen'."
            }
        }
    }

    # 5. Checkout do Chromium.
    if (Test-Path (Join-Path $Src 'BUILD.gn')) {
        Write-Ok "checkout do Chromium presente (.\src)"
    } else {
        Add-Problem ".\src vazio. Rode '.\packaging\windows\build.ps1 -Bootstrap' antes (no Windows; 'make bootstrap' e so Unix) - BUILD.md, Windows (A) passo 4."
    }

    if ($script:Problems.Count) {
        Write-Host "`n==> Toolchain INCOMPLETA: $($script:Problems.Count) problema(s) acima. Resolva e rode de novo." -ForegroundColor Red
        return $false
    }
    Write-Host "`n==> Toolchain OK." -ForegroundColor Green
    return $true
}

# =============================================================================
# PASSO 2 - Build
# =============================================================================
function Invoke-Build {
    Write-Step "Passo 2/2: build de $Cpu (out\win-$Cpu)"

    # Customizacoes do navegador (idempotente; reaplica branding/UA/#0009/#0010).
    if ($env:SKIP_CUSTOMIZE) {
        Write-Warn2 "SKIP_CUSTOMIZE setado: pulando packaging\customize.py"
    } else {
        if (-not $script:Python) { $script:Python = Resolve-Python }
        if (-not $script:Python) { throw "python3 nao encontrado para rodar customize.py (rode -Bootstrap)" }

        # Dependencias Python do host (Pillow p/ icones/NTP). So instala se
        # faltar, no mesmo python3 que roda o customize.py.
        # No Windows PowerShell 5.1, um comando nativo com stderr redirecionado
        # (2>$null) que sai !=0 vira erro TERMINANTE sob ErrorActionPreference=Stop
        # (o $PSNativeCommandUseErrorActionPreference so existe no 7.3+). Como o
        # 'import PIL' sai !=0 quando falta o Pillow, isolamos em try/catch.
        $havePil = $false
        try {
            & $script:Python -c "import PIL" 2>$null
            if ($LASTEXITCODE -eq 0) { $havePil = $true }
        } catch { $havePil = $false }
        if (-not $havePil) {
            Write-Host "  instalando dependencias Python (packaging\requirements.txt)"
            & $script:Python -m pip install -r (Join-Path $Root 'packaging\requirements.txt')
            if ($LASTEXITCODE -ne 0) { Write-Warn2 "falha ao instalar deps Python; icones/NTP podem ser pulados" }
        }

        Write-Host "  aplicando packaging\customize.py"
        & $script:Python (Join-Path $Root 'packaging\customize.py')
        if ($LASTEXITCODE -ne 0) { throw "customize.py falhou (exit $LASTEXITCODE)" }
    }

    $absOut = Join-Path $Src $OutDir
    New-Item -ItemType Directory -Force -Path $absOut | Out-Null

    # args.gn: base (igual ao packaging/build.sh) + packaging\gn\args.gn + GN_ARGS.
    $lines = @(
        '# GERADO por packaging\windows\build.ps1 - nao edite a mao.'
        'is_debug = false'
        $(if ($Fast) { 'is_component_build = true' } else { 'is_component_build = false' })
        'symbol_level = 0'
        'target_os = "win"'
        "target_cpu = `"$Cpu`""
    )
    if ($Fast -and (Get-Command sccache -ErrorAction SilentlyContinue)) {
        $lines += 'cc_wrapper = "sccache"'
        if (-not $env:SCCACHE_CACHE_SIZE) { $env:SCCACHE_CACHE_SIZE = '60G' }
    }
    $baseArgs = Join-Path $Root 'packaging\gn\args.gn'
    if (Test-Path $baseArgs) {
        $lines += '# --- packaging\gn\args.gn ---'
        $lines += (Get-Content $baseArgs)
    }
    if ($env:GN_ARGS) {
        $lines += '# --- GN_ARGS (ambiente) ---'
        $lines += $env:GN_ARGS
    }
    Set-Content -Path (Join-Path $absOut 'args.gn') -Value $lines -Encoding ascii

    Push-Location $Src
    try {
        Write-Host "  gn gen $OutDir"
        & gn gen $OutDir
        if ($LASTEXITCODE -ne 0) { throw "gn gen falhou (exit $LASTEXITCODE)" }

        Write-Host "  autoninja -C $OutDir chrome mini_installer"
        & autoninja -C $OutDir chrome mini_installer
        if ($LASTEXITCODE -ne 0) { throw "autoninja falhou (exit $LASTEXITCODE)" }
    } finally {
        Pop-Location
    }

    Write-Ok "build pronto: $absOut\chrome.exe"
    if (Test-Path (Join-Path $absOut 'mini_installer.exe')) {
        Write-Ok "instalador: $absOut\mini_installer.exe"
    }

    if ($Package) {
        Write-Warn2 "-Package e DEPRECADO (empacotar virou o padrao); ignore-a. Use -NoPackage p/ so compilar."
    }
    if ($NoPackage) {
        Write-Step "empacotamento PULADO (-NoPackage): artefatos em $absOut (copie manualmente se precisar)"
    } else {
        Write-Step "empacotando (.zip + setup.exe) em .\dist"
        $env:ROOT = $Root; $env:SRC = $Src; $env:DIST = (Join-Path $Root 'dist')
        $env:PKG_NAME = 'hacker-browser'
        $env:VERSION = (Get-Content (Join-Path $Root 'VERSION') -ErrorAction SilentlyContinue | Select-Object -First 1)
        if (-not $env:VERSION) { $env:VERSION = '0.0.0-dev' }

        # Preferimos o packer nativo (sem sh/zip); caímos no package.sh só se ele
        # sumir. Git for Windows traz git mas NAO traz zip, entao o .sh falharia.
        $ps1 = Join-Path $Root 'packaging\windows\package.ps1'
        if (Test-Path $ps1) {
            & powershell.exe -NoProfile -ExecutionPolicy Bypass -File $ps1 -Cpu $Cpu
            if ($LASTEXITCODE -ne 0) { throw "package.ps1 falhou (exit $LASTEXITCODE)" }
        } else {
            $sh = Get-Command 'sh' -ErrorAction SilentlyContinue
            if (-not $sh) {
                Write-Warn2 "'sh' nao encontrado (precisa de Git Bash/MSYS) e sem package.ps1. Pulei o empacotamento; copie manualmente de $absOut."
            } else {
                & $sh.Source (Join-Path $Root 'packaging\windows\package.sh') $Cpu
                if ($LASTEXITCODE -ne 0) { throw "package.sh falhou (exit $LASTEXITCODE)" }
            }
        }
    }
}

# =============================================================================
# BOOTSTRAP - depot_tools + fetch chromium (equivalente ao `make bootstrap`,
# que e so Unix). Demora HORAS e ocupa ~100 GB.
# =============================================================================
function Invoke-Bootstrap {
    Write-Step "Bootstrap: depot_tools + fetch chromium (demora horas, ~100 GB)"

    # 1. depot_tools: usa o do PATH; senao clona em .\.depot_tools.
    if (-not (Get-Command 'gn' -ErrorAction SilentlyContinue)) {
        if (-not (Test-Path (Join-Path $DepotTools '.git'))) {
            Write-Host "  clonando depot_tools em $DepotTools"
            & git clone --depth 1 https://chromium.googlesource.com/chromium/tools/depot_tools.git $DepotTools
            if ($LASTEXITCODE -ne 0) { throw "git clone do depot_tools falhou" }
        }
        $env:PATH = "$DepotTools;$env:PATH"
    }
    Write-Ok "depot_tools: $(Get-DepotToolsDir)"
    $env:DEPOT_TOOLS_WIN_TOOLCHAIN = '0'

    # git config global recomendado pelo depot_tools/Chromium. Sem ~/.gitconfig,
    # o depot_tools emite warning a cada comando; alem disso o checkout no Windows
    # exige core.longpaths/autocrlf=false. git.bat vem do depot_tools.
    $gitExe = (Get-Command 'git' -ErrorAction SilentlyContinue).Source
    if (-not $gitExe) {
        $dtDir = Get-DepotToolsDir
        if ($dtDir -and (Test-Path (Join-Path $dtDir 'git.bat'))) { $gitExe = Join-Path $dtDir 'git.bat' }
    }
    if ($gitExe) {
        & $gitExe config --global core.autocrlf false
        & $gitExe config --global core.filemode false
        & $gitExe config --global core.fscache true
        & $gitExe config --global core.preloadindex true
        & $gitExe config --global core.longpaths true
        & $gitExe config --global depot-tools.allowGlobalGitConfig true
        Write-Ok "git config global aplicado (via $gitExe)"
    } else {
        Write-Warn2 "git nao encontrado p/ aplicar o config global recomendado (warning do depot_tools e inofensivo)."
    }

    # 2. gclient uma vez: dispara o bootstrap do Python/CIPD do depot_tools.
    Write-Host "  gclient (bootstrap inicial do depot_tools)"
    & gclient --version
    if ($LASTEXITCODE -ne 0) { throw "gclient falhou no bootstrap" }
    $script:Python = Resolve-Python
    if ($script:Python) { Write-Ok "python3: $script:Python" }
    else { Write-Warn2 "python3 ainda nao visivel; deve aparecer apos o fetch." }

    # 3. Garante o codigo em .\src. `fetch` cria .\src e o .gclient; mas se ja
    #    existe um .gclient (ex.: fetch anterior, src depois removido), o `fetch`
    #    recusa ("'.gclient' file already exists") - ai populamos via gclient sync.
    if (Test-Path (Join-Path $Src 'build\vs_toolchain.py')) {
        Write-Ok "checkout ja presente (.\src) - pulando o fetch"
    } elseif (Test-Path (Join-Path $Root '.gclient')) {
        Write-Warn2 ".gclient ja existe mas .\src esta ausente/incompleto - usando 'gclient sync'."
        Push-Location $Root
        try {
            & gclient sync -D --nohooks --with_branch_heads --with_tags
            if ($LASTEXITCODE -ne 0) { throw "gclient sync (popular src) falhou" }
        } finally { Pop-Location }
    } else {
        # `fetch` NAO aceita --with_branch_heads/--with_tags (sao do gclient sync):
        # a tag de release vira acessivel via `git fetch --tags` no pin abaixo e
        # o sync final usa esses flags.
        $hist = @('--nohooks', 'chromium')
        if ($NoHistory) { $hist = @('--nohooks', '--no-history', 'chromium') }
        Push-Location $Root
        try {
            Write-Host "  fetch $($hist -join ' ')"
            & fetch @hist
            if ($LASTEXITCODE -ne 0) { throw "fetch chromium falhou" }
        } finally { Pop-Location }
    }

    # Fixa o checkout na versao exata do CHROMIUM_VERSION (paridade com o Mac).
    $chromiumVer = (Get-Content (Join-Path $Root 'CHROMIUM_VERSION') -ErrorAction SilentlyContinue | Select-Object -First 1)
    if ($chromiumVer) { $chromiumVer = $chromiumVer.Trim() }
    if ($chromiumVer) {
        Push-Location $Src
        try {
            # git describe sai !=0 e escreve em stderr quando NAO estamos numa
            # tag exata (o caso normal aqui). Com stderr redirecionado (2>$null)
            # isso vira erro terminante no Windows PowerShell 5.1 sob EAP=Stop;
            # o try/catch interno impede o aborto e trata como "sem tag".
            $cur = $null
            try { $cur = (& git describe --tags --exact-match 2>$null) } catch { $cur = $null }
            if ($cur -ne $chromiumVer) {
                Write-Host "  fixando o checkout na tag $chromiumVer"
                & git fetch --tags origin
                & git checkout -f "tags/$chromiumVer"
                if ($LASTEXITCODE -ne 0) { throw "git checkout da tag $chromiumVer falhou (tag existe no remoto?)" }
            } else { Write-Ok "checkout ja na tag $chromiumVer" }
        } finally { Pop-Location }
    } else {
        Write-Warn2 "CHROMIUM_VERSION ausente; o checkout fica no main (sem pin de versao)."
    }

    # Sincroniza as dependencias (DEPS) na versao fixada e roda os hooks.
    Push-Location $Root
    try {
        Write-Host "  gclient sync -D --with_branch_heads --with_tags"
        & gclient sync -D --with_branch_heads --with_tags
        if ($LASTEXITCODE -ne 0) { throw "gclient sync falhou" }
    } finally { Pop-Location }

    Write-Host "`n==> Bootstrap concluido." -ForegroundColor Green
}

# =============================================================================
# Main
# =============================================================================
Write-Host "Hacker Browser - build Windows ($Cpu)  root=$Root" -ForegroundColor Magenta

if ($Bootstrap) { Invoke-Bootstrap }
if (-not (Test-Toolchain)) { exit 1 }
if ($CheckOnly) { Write-Host "`n(-CheckOnly: nada a compilar)"; exit 0 }
Invoke-Build
Write-Host "`n==> Concluido." -ForegroundColor Green
