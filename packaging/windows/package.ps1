<#
.SYNOPSIS
  Empacota a build Windows num .zip portatil (+ copia o mini_installer como
  setup.exe). Packer NATIVO do Windows: nao depende de sh/zip (ao contrario
  do packaging/windows/package.sh, usado no cross a partir do Linux).

.DESCRIPTION
  Gera em $DIST:
    <pkg>-<versao>-windows-<cpu>.zip        runtime "portatil" (pasta-raiz <pkg>)
    <pkg>-<versao>-windows-<cpu>-setup.exe   mini_installer (se existir)

  Le o mesmo contrato de ambiente do package.sh (SRC, DIST, PKG_NAME, VERSION),
  com fallbacks. A lista de runtime abaixo e o conjunto minimo que roda um
  Chromium release portatil (inclui chrome.dll e o runtime VC++); ajuste
  conforme as flags GN.

.PARAMETER Cpu
  x64 | arm64
#>
[CmdletBinding()]
param([Parameter(Mandatory = $true)][ValidateSet('x64', 'arm64')][string]$Cpu)

$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'

# Contrato de ambiente (igual ao package.sh); fallbacks p/ uso avulso.
$root    = if ($env:ROOT) { $env:ROOT } else { (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path }
$src     = if ($env:SRC)  { $env:SRC }  else { Join-Path $root 'src' }
$dist    = if ($env:DIST) { $env:DIST } else { Join-Path $root 'dist' }
$pkg     = if ($env:PKG_NAME) { $env:PKG_NAME } else { 'hacker-browser' }
$version = if ($env:VERSION)  { $env:VERSION }  else {
    $v = Get-Content (Join-Path $root 'VERSION') -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($v) { $v.Trim() } else { '0.0.0-dev' }
}

$out = Join-Path $src "out\win-$Cpu"
if (-not (Test-Path (Join-Path $out 'chrome.exe'))) {
    throw "sem $out\chrome.exe - rode o build antes"
}

# --- Conjunto de runtime do portatil -------------------------------------
# Criticos: ausencia aborta (o zip nao rodaria sem eles).
$critical = @(
    'chrome.exe', 'chrome.dll', 'chrome_elf.dll',
    'resources.pak', 'icudtl.dat', 'v8_context_snapshot.bin'
)
# Arquivos soltos (copiados se existirem; criticos marcados acima).
$files = @(
    # executaveis
    'chrome.exe', 'chrome_proxy.exe', 'chrome_pwa_launcher.exe', 'notification_helper.exe',
    # binario principal + loader + relator de erros
    'chrome.dll', 'chrome_elf.dll', 'chrome_wer.dll',
    # runtime VC++ (portatil nao pode depender do redistribuivel instalado)
    'msvcp140.dll', 'msvcp140_atomic_wait.dll', 'vccorlib140.dll',
    'vcruntime140.dll', 'vcruntime140_1.dll',
    # graficos / GPU (ANGLE, SwiftShader, D3D, Vulkan, DXC)
    'libEGL.dll', 'libGLESv2.dll', 'd3dcompiler_47.dll',
    'vk_swiftshader.dll', 'vulkan-1.dll', 'vk_swiftshader_icd.json', 'dxcompiler.dll',
    # dados / recursos
    'chrome_100_percent.pak', 'chrome_200_percent.pak', 'resources.pak',
    'icudtl.dat', 'snapshot_blob.bin', 'v8_context_snapshot.bin'
)
# Pastas de runtime.
$dirs = @('locales', 'resources', 'MEIPreload')

# Falta algum critico?
$missing = $critical | Where-Object { -not (Test-Path (Join-Path $out $_)) }
if ($missing) { throw "faltam arquivos criticos em ${out}: $($missing -join ', ')" }

# --- Staging -> pasta-raiz <pkg> (nome limpo dentro do zip) ---------------
$stageRoot = Join-Path $out 'stage'
$stageTop  = Join-Path $stageRoot $pkg
if (Test-Path $stageRoot) { Remove-Item $stageRoot -Recurse -Force }
New-Item -ItemType Directory -Force -Path $stageTop | Out-Null

foreach ($f in ($files | Select-Object -Unique)) {
    $p = Join-Path $out $f
    if (Test-Path $p) { Copy-Item $p -Destination $stageTop -Force }
}
foreach ($d in $dirs) {
    $p = Join-Path $out $d
    if (Test-Path $p) { Copy-Item $p -Destination $stageTop -Recurse -Force }
}

# Manifesto do assembly SxS da versao (ex.: 159.0.8132.0.manifest). O chrome.exe
# tem um manifesto embutido que declara dependencia desse assembly privado
# win32 (nome = versao do Chromium, ex.: '159.0.8132.0'); o Windows o resolve
# procurando '<versao>.manifest' ao lado do exe. Sem ele, o processo aborta no
# loader com "The application has failed to start because its side-by-side
# configuration is incorrect" (Event Log SideBySide: "Dependent Assembly
# <versao> could not be found"). O nome e dinamico -> copiamos todos os
# *.manifest do topo do out.
$manifests = @(Get-ChildItem -LiteralPath $out -Filter '*.manifest' -File)
if (-not $manifests) {
    throw "sem *.manifest em ${out} (assembly SxS da versao) - build incompleto; o zip nao iniciaria"
}
foreach ($m in $manifests) { Copy-Item $m.FullName -Destination $stageTop -Force }

# --- Zip (nativo, sem dependencias) ---------------------------------------
New-Item -ItemType Directory -Force -Path $dist | Out-Null
$zip = Join-Path $dist "$pkg-$version-windows-$Cpu.zip"
if (Test-Path $zip) { Remove-Item $zip -Force }

Add-Type -AssemblyName System.IO.Compression
Add-Type -AssemblyName System.IO.Compression.FileSystem
# NAO usar CreateFromDirectory: no .NET Framework (PowerShell 5.1) ele grava os
# separadores das entradas com '\', violando o APPNOTE do ZIP (4.4.17 exige '/')
# e quebrando a extracao no unzip/Info-ZIP, no Python e no macOS. Montamos as
# entradas a mao com nomes em '/' (relativos a pasta-raiz <pkg>).
$opt  = [System.IO.Compression.CompressionLevel]::Optimal
$base = (Resolve-Path $stageRoot).Path.TrimEnd('\')   # pai de <pkg>
$za = [System.IO.Compression.ZipFile]::Open($zip, [System.IO.Compression.ZipArchiveMode]::Create)
try {
    Get-ChildItem -LiteralPath $stageTop -Recurse -File | ForEach-Object {
        $rel = $_.FullName.Substring($base.Length + 1).Replace('\', '/')
        [System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile(
            $za, $_.FullName, $rel, $opt) | Out-Null
    }
} finally {
    $za.Dispose()
}

$zipMB = [math]::Round((Get-Item $zip).Length / 1MB, 1)
Write-Host "==> $zip  ($zipMB MB)"

# --- setup.exe: instalador com WIZARD (Inno Setup) ------------------------
# Preferimos o instalador grafico (installer.iss) compilado pelo ISCC: telas de
# boas-vindas / pasta / progresso / conclusao, entrada em "Adicionar/Remover
# programas" e, por usar AppId fixo + limpeza da pasta, SUBSTITUI a versao
# anterior ao reinstalar. Usa como payload o MESMO "stage" do .zip.
# Fallback (ISCC ausente): copia o mini_installer silencioso do Chromium.
$setup = Join-Path $dist "$pkg-$version-windows-$Cpu-setup.exe"
$iss   = Join-Path $PSScriptRoot 'installer.iss'

$iscc = $null
foreach ($p in @("${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe",
                 "$env:ProgramFiles\Inno Setup 6\ISCC.exe")) {
    if (Test-Path $p) { $iscc = $p; break }
}
if (-not $iscc) {
    $found = Get-ChildItem 'C:\Program Files (x86)\', 'C:\Program Files\' `
        -Filter ISCC.exe -Recurse -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($found) { $iscc = $found.FullName }
}

$madeWizard = $false
if ($iscc -and (Test-Path $iss)) {
    if (Test-Path $setup) { Remove-Item $setup -Force }
    & $iscc "/DSrcDir=$stageTop" "/DAppVer=$version" "/DOutDir=$dist" `
            "/DOutName=$pkg-$version-windows-$Cpu-setup" "/DAppCpu=$Cpu" $iss
    if ($LASTEXITCODE -eq 0 -and (Test-Path $setup)) {
        $madeWizard = $true
        $setupMB = [math]::Round((Get-Item $setup).Length / 1MB, 1)
        Write-Host "==> $setup  ($setupMB MB)  [wizard Inno Setup]"
    } else {
        Write-Host "  [WARN] ISCC falhou (exit $LASTEXITCODE); caindo no mini_installer." -ForegroundColor Yellow
    }
} else {
    Write-Host "  [WARN] Inno Setup/ISCC nao encontrado: setup.exe sera o mini_installer SILENCIOSO (sem wizard). Instale o Inno Setup 6 p/ gerar o wizard." -ForegroundColor Yellow
}

if (-not $madeWizard) {
    $mi = Join-Path $out 'mini_installer.exe'
    if (Test-Path $mi) {
        Copy-Item $mi -Destination $setup -Force
        $setupMB = [math]::Round((Get-Item $setup).Length / 1MB, 1)
        Write-Host "==> $setup  ($setupMB MB)  [mini_installer silencioso]"
    }
}

# O stage so e removido DEPOIS do instalador (o ISCC le os arquivos dele).
Remove-Item $stageRoot -Recurse -Force

Get-ChildItem $dist -Filter "*windows-$Cpu*" | Format-Table Name, @{N='MB'; E={[math]::Round($_.Length/1MB,1)}} -AutoSize
