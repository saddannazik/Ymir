<#
  compilar.ps1 - Compila o Visionmir com um comando só

  Uso (em qualquer PowerShell, dentro da pasta do projeto):
    .\compilar.ps1            -> compila e abre o emulador no final
    .\compilar.ps1 -SemAbrir  -> só compila

  O script prepara o ambiente de 64 bits do Visual Studio sozinho, configura o projeto na primeira vez,
  compila e copia as DLLs que o emulador precisa. Feche o emulador antes de compilar.
#>
param(
    [switch]$SemAbrir
)

$ErrorActionPreference = 'Stop'
$projeto = $PSScriptRoot
$preset = 'Full-x86-64-AVX2-Clang-Release'
$pastaBuild = Join-Path $projeto "out\build\$preset"
$pastaExe = Join-Path $pastaBuild 'apps\ymir-sdl3'
$exe = Join-Path $pastaExe 'Visionmir.exe'

function Etapa($msg) { Write-Host ""; Write-Host "==> $msg" -ForegroundColor Cyan }
function Falha($msg) {
    Write-Host ""
    Write-Host "ERRO: $msg" -ForegroundColor Red
    if (-not $SemAbrir) { Read-Host "Pressione Enter para fechar" | Out-Null }
    exit 1
}

# 1. O emulador não pode estar aberto, senão o Windows não deixa substituir o .exe
if (Get-Process -Name 'Visionmir', 'ymir-sdl3' -ErrorAction SilentlyContinue) {
    Falha "O emulador está aberto. Feche o Visionmir e rode de novo."
}

# 2. Ambiente de 64 bits do Visual Studio (evita o erro 'machine type x86 conflicts with x64')
Etapa "Preparando o ambiente do Visual Studio (64 bits)"
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
if (-not (Test-Path $vswhere)) { Falha "Visual Studio não encontrado." }
$vsPath = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vsPath) { Falha "Visual Studio com ferramentas de C++ não encontrado." }
Import-Module (Join-Path $vsPath 'Common7\Tools\Microsoft.VisualStudio.DevShell.dll')
Enter-VsDevShell -VsInstallPath $vsPath -SkipAutomaticLocation -DevCmdArguments '-arch=x64 -host_arch=x64' | Out-Null
Set-Location $projeto

# 3. A configuração do projeto é feita pelo Visual Studio (os presets do Ymir são feitos para ele)
if (-not (Test-Path (Join-Path $pastaBuild 'build.ninja'))) {
    Falha ("O projeto ainda não foi configurado. Abra a pasta $projeto no Visual Studio, escolha " +
           "'Full x86-64 AVX2 Clang Release' na barra de cima, use Projeto > Configurar Cache, espere " +
           "'Geração de CMake concluída' e rode este script de novo.")
}

# 4. Compilação
Etapa "Compilando"
cmake --build $pastaBuild --target ymir-sdl3
if ($LASTEXITCODE -ne 0) { Falha "A compilação falhou. Veja as mensagens acima." }

# O executável agora se chama Visionmir.exe: apaga o antigo (ymir-sdl3.exe) para não confundir
foreach ($antigo in 'ymir-sdl3.exe', 'ymir-sdl3.pdb') {
    $caminho = Join-Path $pastaExe $antigo
    if (Test-Path $caminho) {
        Remove-Item $caminho -ErrorAction SilentlyContinue
        Write-Host "  Apagado o antigo: $antigo"
    }
}

# Visionmir: programinha de teste de controles (controle-teste.exe, na mesma pasta do emulador)
cmake --build $pastaBuild --target visionmir-controle
if ($LASTEXITCODE -ne 0) { Write-Host "  AVISO: o teste de controles não compilou (o emulador está ok)" -ForegroundColor Yellow }

# 5. DLLs do compilador de shaders da Microsoft, necessárias para abrir pelo atalho
foreach ($dll in 'dxcompiler.dll', 'dxil.dll') {
    if (-not (Test-Path (Join-Path $pastaExe $dll))) {
        $origem = Get-ChildItem "${env:ProgramFiles(x86)}\Windows Kits\10\bin\*\x64\$dll" -ErrorAction SilentlyContinue |
            Sort-Object FullName | Select-Object -Last 1
        if ($origem) {
            Copy-Item $origem.FullName $pastaExe
            Write-Host "  Copiada: $dll"
        } else {
            Write-Host "  AVISO: $dll não encontrada no Windows SDK" -ForegroundColor Yellow
        }
    }
}

# 6. Licença e créditos junto do executável (GPLv3: o LICENSE e o aviso de modificação vão com o programa)
Copy-Item (Join-Path $projeto 'LICENSE') (Join-Path $pastaExe 'LICENSE.txt') -Force
Copy-Item (Join-Path $projeto 'NOTICE-VISIONMIR.md') (Join-Path $pastaExe 'NOTICE-VISIONMIR.md') -Force
$licencas = Join-Path $projeto 'apps\ymir-sdl3\res\licenses'
if (Test-Path $licencas) {
    $destino = Join-Path $pastaExe 'licenses'
    New-Item -ItemType Directory -Force -Path $destino | Out-Null
    Copy-Item (Join-Path $licencas '*') $destino -Recurse -Force
}

Write-Host ""
Write-Host "Pronto! Emulador em: $exe" -ForegroundColor Green

if (-not $SemAbrir) {
    Start-Process $exe -WorkingDirectory $pastaExe
}
