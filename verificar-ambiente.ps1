<#
  verificar-ambiente.ps1 - Conferência do ambiente do projeto Ymir

  Uso (no PowerShell, dentro da pasta do projeto):
    .\verificar-ambiente.ps1           -> começo da sessão (confere programas e baixa novidades)
    .\verificar-ambiente.ps1 -Fim      -> fim da sessão (avisa se algo não foi enviado ao GitHub)

  Se o Windows bloquear o script, rode uma vez:
    Set-ExecutionPolicy -Scope CurrentUser RemoteSigned
#>
param(
    [switch]$Fim,
    [string]$Repo = $(if ($PSScriptRoot) { $PSScriptRoot } else { (Get-Location).Path }),
    [switch]$SemPausa
)

# Se der qualquer erro inesperado, mostra a mensagem e espera antes de fechar
trap {
    Write-Host ""
    Write-Host "ERRO INESPERADO: $_" -ForegroundColor Red
    Write-Host "Linha: $($_.InvocationInfo.ScriptLineNumber)" -ForegroundColor Red
    if (-not $SemPausa) { Read-Host "Pressione Enter para fechar" | Out-Null }
    exit 1
}

$script:problemas = 0
function Ok($msg)    { Write-Host "  [OK]    $msg" -ForegroundColor Green }
function Aviso($msg) { Write-Host "  [AVISO] $msg" -ForegroundColor Yellow }
function Erro($msg)  { Write-Host "  [FALTA] $msg" -ForegroundColor Red; $script:problemas++ }

function Versao($texto) {
    if ($texto -match '(\d+)\.(\d+)(\.(\d+))?') { return [version]("{0}.{1}.{2}" -f $Matches[1], $Matches[2], ($(if ($Matches[4]) { $Matches[4] } else { 0 }))) }
    return $null
}

Write-Host ""
Write-Host "=== Ymir - verificação do ambiente em $env:COMPUTERNAME ===" -ForegroundColor Cyan

# ---------------------------------------------------------------- Programas
if (-not $Fim) {
    Write-Host ""
    Write-Host "Programas:" -ForegroundColor Cyan

    # Git
    $git = Get-Command git -ErrorAction SilentlyContinue
    if ($git) { Ok ("Git " + ((git --version) -replace 'git version ', '')) }
    else      { Erro "Git não encontrado. Instale em https://git-scm.com" }

    # Visual Studio (via vswhere, que vem com o instalador do VS)
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    $vsPath = $null
    if (Test-Path $vswhere) {
        $vsPath = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
        $vsNome = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property displayName
    }
    if ($vsPath) {
        Ok "$vsNome com ferramentas de C++"

        # Clang
        $clang = Join-Path $vsPath "VC\Tools\Llvm\x64\bin\clang.exe"
        if (Test-Path $clang) {
            $v = Versao ((& $clang --version) | Select-Object -First 1)
            if ($v -and $v.Major -ge 15) { Ok "Clang $v" } else { Erro "Clang $v é antigo (o Ymir exige 15 ou mais novo)" }
        } else {
            Erro "Clang não instalado. No Visual Studio Installer, marque 'Ferramentas do compilador C++ Clang para Windows'"
        }

        # CMake do Visual Studio
        $cmake = Join-Path $vsPath "Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
        if (-not (Test-Path $cmake)) { $c = Get-Command cmake -ErrorAction SilentlyContinue; if ($c) { $cmake = $c.Source } else { $cmake = $null } }
        if ($cmake) {
            $v = Versao ((& $cmake --version) | Select-Object -First 1)
            if ($v -ge [version]"3.28.0") { Ok "CMake $v" } else { Erro "CMake $v é antigo (o Ymir exige 3.28 ou mais novo)" }
        } else {
            Erro "CMake não encontrado. No Visual Studio Installer, marque 'Ferramentas do CMake C++ para Windows'"
        }

        # Ninja
        $ninja = Join-Path $vsPath "Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe"
        if (Test-Path $ninja) { Ok ("Ninja " + (& $ninja --version)) } else { Aviso "Ninja não encontrado (opcional, mas deixa a compilação mais rápida)" }
    } else {
        Erro "Visual Studio com C++ não encontrado. Instale o Visual Studio Community com 'Desenvolvimento para desktop com C++'"
    }

    # Windows SDK
    $sdk = "${env:ProgramFiles(x86)}\Windows Kits\10\Include"
    if (Test-Path $sdk) {
        $ultimo = Get-ChildItem $sdk -Directory | Where-Object Name -like '10.*' | Sort-Object { [version]$_.Name } | Select-Object -Last 1
        if ($ultimo) { Ok "Windows SDK $($ultimo.Name)" } else { Erro "Windows SDK não encontrado" }
    } else { Erro "Windows SDK não encontrado" }
}

# ---------------------------------------------------------------- Projeto
Write-Host ""
Write-Host "Projeto em: $Repo" -ForegroundColor Cyan

if (-not (Get-Command git -ErrorAction SilentlyContinue)) {
    Erro "Sem Git não dá para conferir o projeto"
}
elseif (-not (Test-Path (Join-Path $Repo ".git"))) {
    Aviso "Esta pasta ainda não é o projeto. Clone com: git clone --recurse-submodules <endereço do seu fork>"
}
else {
    Push-Location $Repo
    try {
        $branch = git rev-parse --abbrev-ref HEAD
        Ok "Branch atual: $branch"

        git fetch --quiet 2>$null
        if ($LASTEXITCODE -ne 0) { Aviso "Não consegui falar com o GitHub (sem internet ou sem login?)" }

        # Mudanças não salvas em commit
        $pendentes = @(git status --porcelain)
        if ($pendentes.Count -gt 0) {
            if ($Fim) { Erro "$($pendentes.Count) arquivo(s) alterado(s) sem commit. Rode: git add -A; git commit -m `"descrição`"" }
            else      { Aviso "$($pendentes.Count) arquivo(s) alterado(s) sem commit neste PC" }
        } else { Ok "Nenhuma alteração pendente" }

        # Comparação com o GitHub
        $upstream = git rev-parse --abbrev-ref '@{u}' 2>$null
        if ($LASTEXITCODE -eq 0 -and $upstream) {
            $contagem = (git rev-list --left-right --count "HEAD...@{u}") -split '\s+'
            $aFrente = [int]$contagem[0]; $atras = [int]$contagem[1]

            if ($atras -gt 0) {
                if ($Fim) { Aviso "O GitHub tem $atras commit(s) que este PC não tem. Rode git pull antes do push" }
                else {
                    if ($pendentes.Count -eq 0) {
                        Write-Host "  Baixando $atras commit(s) do outro PC..." -ForegroundColor Cyan
                        git pull --ff-only --quiet
                        if ($LASTEXITCODE -eq 0) { Ok "Projeto atualizado com o que foi feito no outro PC" }
                        else { Erro "O git pull falhou. Resolva antes de começar a programar" }
                    } else {
                        Erro "Há $atras commit(s) novos no GitHub e alterações locais. Faça commit e depois git pull"
                    }
                }
            } else { Ok "Em dia com o GitHub" }

            if ($aFrente -gt 0) {
                if ($Fim) { Erro "$aFrente commit(s) ainda não enviados. Rode: git push" }
                else      { Aviso "$aFrente commit(s) deste PC ainda não foram enviados ao GitHub" }
            } elseif ($Fim -and $pendentes.Count -eq 0) { Ok "Tudo enviado ao GitHub. Pode trocar de PC" }
        } else {
            Aviso "Branch sem ligação com o GitHub. Na primeira vez, rode: git push -u origin $branch"
        }

        # Submódulos (bibliotecas que o Ymir baixa à parte)
        $semInit = @(git submodule status --recursive | Where-Object { $_ -match '^-' })
        $foraDeSync = @(git submodule status --recursive | Where-Object { $_ -match '^\+' })
        if ($semInit.Count -gt 0 -or $foraDeSync.Count -gt 0) {
            Write-Host "  Atualizando submódulos..." -ForegroundColor Cyan
            git submodule update --init --recursive --quiet
            if ($LASTEXITCODE -eq 0) { Ok "Submódulos atualizados" } else { Erro "Falha ao atualizar submódulos" }
        } else { Ok "Submódulos em dia" }

        # BIOS e jogos não podem ir para o GitHub
        $proibidos = @(git ls-files | Where-Object { $_ -match '\.(bin|iso|cue|chd|ccd|img|mdf|mds)$' -and $_ -notmatch '^(vendor|libs|tests|vcpkg)/' })
        if ($proibidos.Count -gt 0) {
            Erro "Arquivos de BIOS ou jogo dentro do projeto: $($proibidos -join ', '). Tire do repositório"
        }
    }
    finally { Pop-Location }
}

# ---------------------------------------------------------------- Resumo
Write-Host ""
if ($script:problemas -eq 0) {
    if ($Fim) { Write-Host "Tudo certo. Pode desligar e continuar no outro PC." -ForegroundColor Green }
    else      { Write-Host "Tudo certo. Pode começar a programar." -ForegroundColor Green }
} else {
    Write-Host "$script:problemas problema(s) encontrado(s). Veja as linhas [FALTA] acima." -ForegroundColor Red
}
Write-Host ""

if (-not $SemPausa) { Read-Host "Pressione Enter para fechar" | Out-Null }
