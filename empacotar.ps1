<#
  empacotar.ps1 - Monta o ZIP de lançamento do Visionmir

  Uso (no PowerShell, dentro da pasta do projeto, depois do .\compilar.ps1):
    .\empacotar.ps1

  Pega o Visionmir.exe compilado, as DLLs, as licenças e o LEIAME.txt e cria
    dist\Visionmir-<versão>-windows.zip
  Ficam de fora: arquivos de depuração (.pdb), o controle-teste.exe e tudo o que é seu
  (BIOS, saves, capas, configurações, capturas).
#>
$ErrorActionPreference = 'Stop'
$projeto = $PSScriptRoot
$preset = 'Full-x86-64-AVX2-Clang-Release'
$pastaExe = Join-Path $projeto "out\build\$preset\apps\ymir-sdl3"
$exe = Join-Path $pastaExe 'Visionmir.exe'

function Falha($msg) {
    Write-Host ""
    Write-Host "ERRO: $msg" -ForegroundColor Red
    exit 1
}

if (-not (Test-Path $exe)) { Falha "Visionmir.exe não encontrado. Rode antes o .\compilar.ps1" }

# Versão, lida do visionmir_version.hpp
$cabecalho = Get-Content (Join-Path $projeto 'apps\ymir-sdl3\src\app\visionmir_version.hpp') -Raw
if ($cabecalho -notmatch '#define Visionmir_VERSION "([^"]+)"') { Falha "Versão não encontrada em visionmir_version.hpp" }
$versao = $Matches[1]

$dist = Join-Path $projeto 'dist'
$nome = "Visionmir-$versao"
$pasta = Join-Path $dist $nome
$zip = Join-Path $dist "$nome-windows.zip"

Write-Host "==> Montando $nome" -ForegroundColor Cyan
if (Test-Path $pasta) { Remove-Item $pasta -Recurse -Force }
New-Item -ItemType Directory -Force -Path $pasta | Out-Null

# Programa e DLLs
Copy-Item $exe $pasta
Get-ChildItem $pastaExe -Filter '*.dll' | ForEach-Object {
    Copy-Item $_.FullName $pasta
    Write-Host "  DLL: $($_.Name)"
}

# Licenças, créditos e LEIAME
Copy-Item (Join-Path $projeto 'LICENSE') (Join-Path $pasta 'LICENSE.txt')
Copy-Item (Join-Path $projeto 'NOTICE-VISIONMIR.md') $pasta
Copy-Item (Join-Path $projeto 'LEIAME.txt') $pasta
$licencas = Join-Path $projeto 'apps\ymir-sdl3\res\licenses'
if (Test-Path $licencas) {
    Copy-Item $licencas (Join-Path $pasta 'licenses') -Recurse
}

# Pasta BIOS vazia, para a pessoa já saber onde colocar a BIOS
New-Item -ItemType Directory -Force -Path (Join-Path $pasta 'BIOS') | Out-Null
Set-Content -Path (Join-Path $pasta 'BIOS\Coloque a BIOS do Saturn aqui.txt') -Encoding UTF8 -Value @(
    'Coloque nesta pasta o arquivo da BIOS do seu Sega Saturn.',
    'Put your Sega Saturn BIOS file in this folder.'
)

# ZIP
if (Test-Path $zip) { Remove-Item $zip -Force }
Compress-Archive -Path $pasta -DestinationPath $zip -CompressionLevel Optimal

$tamanho = [math]::Round((Get-Item $zip).Length / 1MB, 1)
Write-Host ""
Write-Host "Pronto! $zip ($tamanho MB)" -ForegroundColor Green
Write-Host "Teste antes de lançar: extraia o ZIP numa pasta nova e abra o Visionmir.exe de lá."
