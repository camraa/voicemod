# Camra Voice - telecharge VB-Cable depuis le site officiel et verifie sa signature avant installation.
# Appele par l'installateur : powershell -File vbcable.ps1 -Dest DOSSIER
# Codes de sortie : 0 = DOSSIER\VBCABLE_Setup_x64.exe pret (signe par VB-Audio)
#                   2 = telechargement impossible   3 = signature absente ou invalide (rien n'est lance)
# (fichier en ASCII : Windows PowerShell 5.1 lit les scripts sans BOM en ANSI)
param(
    [Parameter(Mandatory = $true)][string]$Dest,
    [int]$KnownPack = 45
)
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12

# 1. Derniere version publiee sur la page officielle. On ne garde que le numero :
#    l'adresse est toujours construite sur download.vb-audio.com, quel que soit le contenu de la page.
$pack = $KnownPack
try {
    $page = (Invoke-WebRequest -UseBasicParsing -Uri 'https://vb-audio.com/Cable/' -TimeoutSec 30).Content
    foreach ($m in [regex]::Matches($page, 'VBCABLE_Driver_Pack(\d{2,3})\.zip')) {
        $n = [int]$m.Groups[1].Value
        if ($n -gt $pack) { $pack = $n }
    }
} catch {
    Write-Output "Page vb-audio.com illisible, version connue utilisee (Pack$KnownPack)."
}

$zip = "$Dest.zip"
$ok = $false
foreach ($n in @($pack, $KnownPack) | Select-Object -Unique) {
    $url = "https://download.vb-audio.com/Download_CABLE/VBCABLE_Driver_Pack$n.zip"
    Write-Output "Telechargement : $url"
    try {
        Invoke-WebRequest -UseBasicParsing -Uri $url -OutFile $zip -TimeoutSec 300
        if (Test-Path $Dest) { Remove-Item -Recurse -Force $Dest }
        Expand-Archive -Force $zip $Dest
        $ok = $true
        break
    } catch {
        Write-Output "Echec : $($_.Exception.Message)"
    }
}
if (Test-Path $zip) { Remove-Item -Force $zip }
$exe = Join-Path $Dest 'VBCABLE_Setup_x64.exe'
if (-not $ok -or -not (Test-Path $exe)) { exit 2 }

# 2. Signature numerique (Authenticode) : valide, et delivree a VB-Audio (Vincent Burel)
$sig = Get-AuthenticodeSignature $exe
$who = if ($sig.SignerCertificate) { $sig.SignerCertificate.Subject } else { '(aucune signature)' }
Write-Output "Signature : $($sig.Status) - $who"
if ($sig.Status -ne 'Valid' -or $who -notmatch 'VB-Audio|Burel') {
    Remove-Item -Recurse -Force $Dest
    exit 3
}
exit 0
