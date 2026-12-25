# Usa o ChunkAlert.exe de verdade no Windows, com uma janela que imita o jogo.
# Nao abre o Minecraft Launcher e nao mexe no options.txt real.
param([Parameter(Mandatory)][string]$Programa, [Parameter(Mandatory)][string]$JogoFalso)
$ErrorActionPreference = 'Stop'

Add-Type -Namespace Teste -Name Janela -MemberDefinition @'
[DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern IntPtr FindWindowW(string classe, string titulo);
[DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr janela);
[DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr janela);
[DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
'@

function AvisoVisivel {
    $aviso = [Teste.Janela]::FindWindowW('ChunkAlertOverlay', [NullString]::Value)
    return ($aviso -ne [IntPtr]::Zero) -and [Teste.Janela]::IsWindowVisible($aviso)
}

# Espera uma condicao por alguns segundos e falha com uma mensagem clara
function Esperar([string]$Nome, [int]$Segundos, [scriptblock]$Condicao) {
    $fim = (Get-Date).AddSeconds($Segundos)
    while ((Get-Date) -lt $fim) {
        if (& $Condicao) { Write-Host "OK: $Nome"; return }
        Start-Sleep -Milliseconds 300
    }
    throw "FALHOU: $Nome"
}

function GravarChunks([int]$Valor) {
    [IO.File]::WriteAllText($opcoes, "version:1`nrenderDistance:$Valor`nfov:0.0`n")
}

$pasta = Join-Path ([IO.Path]::GetTempPath()) ('chunk-alert-' + [guid]::NewGuid())
[void](New-Item -ItemType Directory $pasta)
$opcoes = Join-Path $pasta 'options.txt'
$alerta = $null; $segundo = $null; $jogo = $null
try {
    GravarChunks 24
    $jogo = Start-Process $JogoFalso -PassThru
    Esperar 'a janela do jogo falso abre' 15 { [Teste.Janela]::FindWindowW('JogoFalso', [NullString]::Value) -ne [IntPtr]::Zero }
    $janela = [Teste.Janela]::FindWindowW('JogoFalso', [NullString]::Value)
    $alerta = Start-Process $Programa -ArgumentList '--options', "`"$opcoes`"" -PassThru
    [void][Teste.Janela]::SetForegroundWindow($janela)

    Esperar 'com 24 chunks, o aviso aparece' 15 { AvisoVisivel }
    if ([Teste.Janela]::GetForegroundWindow() -ne $janela) { throw 'FALHOU: o aviso tirou o foco do jogo' }
    Write-Host 'OK: o jogo continua com o foco'

    GravarChunks 16
    Esperar 'com 16 chunks, o aviso some' 10 { -not (AvisoVisivel) }
    GravarChunks 17
    Esperar 'com 17 chunks, o aviso volta' 10 { AvisoVisivel }

    $segundo = Start-Process $Programa -ArgumentList '--limite', '20', '--options', "`"$opcoes`"" -PassThru
    Esperar 'abrir de novo fecha o anterior' 10 { $alerta.HasExited -and -not $segundo.HasExited }
    [void][Teste.Janela]::SetForegroundWindow($janela)
    Start-Sleep -Seconds 3
    if (AvisoVisivel) { throw 'FALHOU: --limite 20 deveria esconder o aviso com 17 chunks' }
    Write-Host 'OK: --limite muda o limite'

    [void]$jogo.CloseMainWindow()
    Esperar 'o alerta fecha sozinho depois do jogo' 30 { $segundo.HasExited }
}
finally {
    foreach ($processo in $alerta, $segundo, $jogo) {
        if ($processo -and -not $processo.HasExited) { $processo.Kill() }
    }
    Remove-Item $pasta -Recurse -Force -ErrorAction SilentlyContinue
}
Write-Host 'Todos os testes passaram.'
